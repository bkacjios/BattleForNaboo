// MusyX synthesizer: the per-frame update of all voices (LFOs, vibrato, sweeps, portamento, panning,
// envelope, pitch and volume), tempo, volume groups and initialisation. Voice time is in 1/256 ms.
#include "musyx/lib.h"

enum { NUM_VOLGROUPS = 32, VOLGROUP_MUSIC = 0x15, VOLGROUP_FX = 0x16 };

#define g_synthTempo       RE_ARRAY(0x00569B20, u32)             // [9] ticks per second of each set
#define g_volGroup         RE_ARRAY(0x006283E0, SYNTH_VOLGROUP)  // [32]
RE_VAR_DEF(0x006217E0, 0x6C00, SYNTH_VOICE [64], g_synthVoice);


void __fastcall synthSetBpm(u32 bpm, u8 set)
{
    if (set == 0xff) set = 8;
    g_synthTempo[set] = bpm * 0x3000 / 240;
}
RE_HOOK(0x004F9430, synthSetBpm);

u32 __fastcall synthGetTicksPerSecond(SYNTH_VOICE* sv)
{
    return g_synthTempo[sv->midiSet == 0xff ? 8 : sv->midiSet];
}
RE_HOOK(0x004F9470, synthGetTicksPerSecond);

// ---------------------------------------------------------------- pitch

void __fastcall synthStartPortamento(SYNTH_VOICE* sv)
{
    if (!(sv->flags & VOICE_LEGATO)) {
        if (sv->portType == 1)
            sv->portTime = (sv->flags & VOICE_UPDATED) ? sv->portDuration : 0;
        else
            sv->portTime = sv->portDuration;
        sv->portCurPitch = sv->lastNote << 16;
    }
    if (sv->midi != 0xff)
        inpSetMidiPortaFlag(sv->midi, sv->midiSet, 1);
}
RE_HOOK(0x004F94A0, synthStartPortamento);

// Slides the 16.16 note towards `pitch`.
u32 __fastcall synthPortamentoPitch(SYNTH_VOICE* sv, u32 pitch)
{
    if (!(sv->flags & VOICE_PORTAMENTO)) return pitch;
    s32 n = (s32)((sv->portDuration - sv->portTime) >> 8);
    if (n <= 0) return pitch;
    u32 old = sv->portCurPitch;
    u32 cur = old + (u32)(((s32)(pitch - old) >> 8) * (s32)g_synthDeltaTime / n);
    sv->portCurPitch = cur;
    if ((old < pitch && cur < pitch) || (old > pitch && cur > pitch)) {
        sv->portTime += g_synthDeltaTime;
        return cur;
    }
    sv->portTime = sv->portDuration;
    return pitch;
}
RE_HOOK(0x004FA1C0, synthPortamentoPitch);

// 16.16 note to 16.16 mixer pitch for the voice's sample.
u32 __fastcall synthNoteToPitch(SYNTH_VOICE* sv, u32 note)
{
    u32 pitch = sndKeyToPitch((u8)(note >> 16), sv->sampleInfo) << 16;
    u32 frac = note & 0xffff;
    if (frac) {
        u32 low = pitch >> 16;
        pitch += ((sndSemitoneUp((u16)low) & 0xffff) - low) * frac;
    }
    return pitch;
}
RE_HOOK(0x004FA240, synthNoteToPitch);

// ---------------------------------------------------------------- frame update

static inline s16 LfoValue(u32 time, u32 period)
{
    return sndSin((u16)(((time % period) << 4) / (period >> 8)));
}

static inline s32 ClampVolume(s32 v)
{
    return v > 0x7f0000 ? 0x7f0000 : v;
}

// target - time left * step, within 0..0x7f0000
static inline u32 Ramp(u32 target, u32 time, s32 step)
{
    u32 v = target - (time >> 8) * (u32)step;
    if ((s32)v < 0) return 0;
    return v > 0x7f0000 ? 0x7f0000 : v;
}

void __cdecl synthHandleVoices(void)
{
    if (!g_salChunkInit) return;
    g_synthDeltaTime = (u32)((s32)(g_salChunkInit * 32000) / (s32)g_synthOutputRate) << 3;     // ms * 256

    for (s32 i = 0; i < (s32)g_synthNumVoices; i++) {
        SYNTH_VOICE* sv = &g_synthVoice[i];
        if (sv->macStart) macHandle(sv);
        else if (!hwIsActive((u8)i)) continue;
        if (sv->blocked) continue;

        for (u32 k = 0; k < 2; k++) {
            SYNTH_LFO* lfo = &sv->lfo[k];
            if (lfo->period) {
                lfo->time += g_synthDeltaTime;
                lfo->value = LfoValue(lfo->time, lfo->period);
            }
        }
        if (sv->flags & VOICE_VIBRATO) {
            sv->vibTime += g_synthDeltaTime;
            sv->vibOffset = LfoValue(sv->vibTime, sv->vibPeriod);
        }
        for (u32 k = 0; k < 2; k++) {
            if (!sv->sweepNum[k]) continue;
            if (--sv->sweepCnt[k] == 0) {
                sv->sweepCnt[k] = sv->sweepNum[k];
                sv->sweepCur[k] = 0;
            } else {
                sv->sweepCur[k] += sv->sweepAdd[k];
            }
        }

        if (sv->midi != 0xff && inpGetPedal(sv) > 0x1f80) sv->flags |= VOICE_SUSTAINED;
        else sv->flags &= ~VOICE_SUSTAINED;

        if (!(sv->flags & VOICE_PORTA_OFF)) {
            if (sv->midi != 0xff) {
                if (inpGetPortamento(sv) <= 0x1f80) {
                    sv->flags &= ~VOICE_PORTAMENTO;
                    inpSetMidiPortaFlag(sv->midi, sv->midiSet, 0);
                } else if (!(sv->flags & VOICE_PORTAMENTO)) {
                    synthStartPortamento(sv);
                    sv->flags |= VOICE_PORTAMENTO;
                }
            }
            sv->flags |= VOICE_UPDATED;
        }

        if (sv->flags & VOICE_START_HW) {
            sv->flags = (sv->flags & ~VOICE_START_HW) | VOICE_PLAYING;
            hwStart((u8)i);
        }
        if ((sv->flags & VOICE_SEND_KEYOFF) && !(sv->flags & VOICE_SUSTAINED)) {
            sv->flags &= ~(VOICE_SEND_KEYOFF | VOICE_PLAYING);
            hwKeyOff((u8)i);
        }

        if (sv->age) {
            sv->age -= sv->ageSpeed * g_synthDeltaTime;
            if ((s32)sv->age < 0) sv->age = 0;
        }

        for (u32 k = 0; k < 2; k++) {
            if (sv->pan[k] == sv->panTarget[k]) continue;
            sv->pan[k] = Ramp(sv->panTarget[k], sv->panTime[k], sv->panStep[k]);
            sv->panTime[k] -= g_synthDeltaTime;
            if (sv->panTime[k] == 0) sv->pan[k] = sv->panTarget[k];
        }

        // pitch as a 16.16 note
        u32 pitch = sv->detune * 0x10000 / 100 + (sv->curNote << 16);
        s32 wheel = 0x2000;
        if (!(sv->flags & (VOICE_KEEP_WHEEL | VOICE_PLAYING))) {
            wheel = sv->curPitchWheel;
        } else if (sv->midi != 0xff) {
            wheel = inpGetPitchBend(sv);
            sv->curPitchWheel = (u16)wheel;
        }
        if (wheel != 0x2000) {
            wheel -= 0x2000;
            pitch += (wheel < 0 ? sv->pbDownRange : sv->pbUpRange) * wheel * 8;
        }
        u32 flags = sv->flags;
        if (flags & VOICE_VIBRATO) {
            s32 depth = (sv->vibCentRange << 8) / 100 + (sv->vibKeyRange << 8);
            s32 v = sv->vibOffset;
            if ((flags & VOICE_VIB_MODW) && sv->midi != 0xff)
                v = (s32)(inpGetModulation(sv) >> 7) * sv->vibOffset >> 7;
            pitch += (u32)((v * depth) >> 4);
        }
        u32 p = synthNoteToPitch(sv, synthPortamentoPitch(sv, pitch));
        p += (u32)(sv->sweepCur[0] + sv->sweepCur[1]);
        if (sv->midi != 0xff) p = (inpGetDoppler(sv) * (p >> 16)) >> 13;
        else p >>= 16;
        hwSetPitch((u8)i, (u16)p);

        // volume
        if (sv->flags & VOICE_ENVELOPE) {
            u32 time = sv->envTime;
            sv->volume = Ramp(sv->envTarget, time, sv->envStep);
            time -= g_synthDeltaTime;
            sv->envTime = time;
            if ((s32)time <= 0) {
                sv->volume = sv->envTarget;
                sv->flags &= ~VOICE_ENVELOPE;
            }
        }
        s32 vol = (g_volGroup[sv->vGroup].volume2 >> 16) * ((s32)sv->volume >> 7) >> 7;
        vol = vol * (g_volGroup[sv->vGroup].volume >> 16) >> 7;
        vol *= g_volGroup[sv->isFX ? VOLGROUP_FX : VOLGROUP_MUSIC].volume >> 16;
        if (sv->trackId != 0xff) vol = (vol >> 7) * g_synthTrackVolume[sv->trackId];
        s32 pan = (s32)sv->pan[0];
        s32 span = (s32)sv->pan[1];
        s32 reverb = 0;
        u8 midi = sv->midi;

        if (!g_synthMono) {
            if (midi != 0xff) {
                vol = (vol >> 7) * (s32)(inpGetVolume(sv) >> 7);
                if (pan != 0x800000) {
                    pan += (s32)(((u32)(inpGetPanning(sv) & 0xff80) - 0x2000) << 9);
                    pan = pan < 0 ? 0 : ClampVolume(pan);
                }
                span = ClampVolume(span + (inpGetSurPanning(sv) << 9));
            }
        } else {
            if (midi != 0xff) vol = (vol >> 7) * (s32)(inpGetVolume(sv) >> 7);
            pan = 0x400000;
            span = 0;
        }
        if (midi != 0xff) {
            s32 r = ClampVolume((s32)(inpGetReverb(sv) >> 7) * vol >> 7);
            r = ClampVolume(sv->revVolScale * (r >> 7));
            reverb = ClampVolume(r + (sv->revVolOffset << 16));
        }
        sv->outVolume = (u16)(vol >> 8);
        hwSetVolume((u8)i, vol, pan, span, reverb);
    }

    for (u32 g = 0; g < NUM_VOLGROUPS; g++) {
        SYNTH_VOLGROUP* vg = &g_volGroup[g];
        u32 time = vg->time;
        if (time) {
            vg->volume = (s32)((u32)vg->target - (time >> 8) * (u32)vg->step);
            if (vg->volume < 0) vg->volume = 0;
            time -= g_synthDeltaTime;
            vg->time = time;
            if ((s32)time <= 0) {
                vg->volume = vg->target;
                vg->time = 0;
                switch (vg->endAction) {
                case SEQ_END_STOP: seqStop(vg->seqId); break;
                case SEQ_END_PAUSE: seqPause(vg->seqId); break;
                case SEQ_END_MUTE: seqMute(vg->seqId, 0, 0); break;
                }
            }
        }
        time = vg->time2;
        if (time) {
            vg->volume2 = (s32)((u32)vg->target2 - (time >> 8) * (u32)vg->step2);
            if (vg->volume2 < 0) vg->volume2 = 0;
            time -= g_synthDeltaTime;
            vg->time2 = time;
            if ((s32)time <= 0) {
                vg->volume2 = vg->target2;
                vg->time2 = 0;
            }
        }
    }
    hwFrameDone();
}
RE_HOOK(0x004F9B70, synthHandleVoices);

// ---------------------------------------------------------------- volume groups
// `group` 0..31, or 0xfa..0xff for all groups of a type: 0xfa type 2, 0xfb type 3, 0xfc types 2 and 3,
// 0xfd type 0, 0xfe type 1, 0xff types 0 and 1.

static inline u8 GroupMatches(u8 group, u8 type)
{
    switch (group) {
    case 0xfa: return type == 2;
    case 0xfb: return type == 3;
    case 0xfc: return type == 2 || type == 3;
    case 0xfd: return type == 0;
    case 0xfe: return type == 1;
    default:   return type == 0 || type == 1;
    }
}

// Fades a volume group; a single group can stop, pause or mute a sequence at the end.
void __fastcall synthVolume(u8 vol, u16 timeMs, u8 group, u8 endAction, u32 seqId)
{
    u32 ms = timeMs ? timeMs : 1;
    u32 time = ms;
    sndMsToTime(&time);
    s32 target = vol << 16;
    if (group >= 0xfa) {
        for (u32 g = 0; g < NUM_VOLGROUPS; g++) {
            SYNTH_VOLGROUP* vg = &g_volGroup[g];
            if (!GroupMatches(group, vg->type)) continue;
            vg->time = time;
            vg->target = target;
            vg->seqId = 0xffffffff;
            vg->step = (target - vg->volume) / (s32)ms;
        }
    } else {
        SYNTH_VOLGROUP* vg = &g_volGroup[group];
        vg->time = time;
        vg->target = target;
        vg->step = (target - vg->volume) / (s32)ms;
        vg->seqId = seqId;
        vg->endAction = endAction;
    }
}
RE_HOOK(0x004FA670, synthVolume);

u8 __fastcall synthIsFadeOutActive(u8 group)
{
    SYNTH_VOLGROUP* vg = &g_volGroup[group];
    return vg->type != 4 && vg->time != 0 && vg->step < 0;
}
RE_HOOK(0x004FA840, synthIsFadeOutActive);

// The same for the second volume factor of the groups.
void __fastcall synthVolume2(u8 vol, u16 timeMs, u8 group)
{
    u32 ms = timeMs ? timeMs : 1;
    u32 time = ms;
    sndMsToTime(&time);
    s32 target = vol << 16;
    if (group >= 0xfa) {
        for (u32 g = 0; g < NUM_VOLGROUPS; g++) {
            SYNTH_VOLGROUP* vg = &g_volGroup[g];
            if (!GroupMatches(group, vg->type)) continue;
            vg->time2 = time;
            vg->target2 = target;
            vg->step2 = (target - vg->volume2) / (s32)ms;
        }
    } else {
        SYNTH_VOLGROUP* vg = &g_volGroup[group];
        vg->time2 = time;
        vg->target2 = target;
        vg->step2 = (target - vg->volume2) / (s32)ms;
    }
}
RE_HOOK(0x004FA870, synthVolume2);

void __fastcall synthSetVolGroupType(u8 group, u8 type)
{
    if (g_sndActive) g_volGroup[group].type = type;
}
RE_HOOK(0x004FAA00, synthSetVolGroupType);

// ---------------------------------------------------------------- start-up

void __fastcall synthInit(u32 rate)
{
    g_synthOutputRate = rate;
    synthSetBpm(120, 0xff);
    g_synthMono = 0;
    for (u32 i = 0; i < 64; i++) {
        SYNTH_VOICE* sv = &g_synthVoice[i];
        sv->vid = 0xffffffff;
        sv->macStart = NULL;
        sv->flags = 0;
        sv->age = 0;
        sv->prio = 0;
        sv->loopCnt = 0;
        sv->midi = 0xff;
        sv->volume = 0;
        sv->revVolScale = 0x80;
        sv->revVolOffset = 0;
        sv->panTarget[0] = 0x400000;
        sv->pan[0] = 0x400000;
        sv->panTarget[1] = 0;
        sv->pan[1] = 0;
        sv->sweepCur[0] = 0;
        sv->sweepCur[1] = 0;
        sv->sweepNum[0] = 0;
        sv->sweepNum[1] = 0;
        sv->blocked = 0;
        sv->vGroup = 0x17;
        sv->lfo[0].period = 0;
        sv->lfo[0].value = 0;
        sv->lfo[1].period = 0;
        sv->lfo[1].value = 0;
        sv->portTime = 100;
        sv->portType = 0;
        sv->studio = 0;
    }
    for (u32 g = 0; g < NUM_VOLGROUPS; g++) {
        g_volGroup[g].volume = 0;
        g_volGroup[g].target = 0;
        g_volGroup[g].time = 0;
        g_volGroup[g].type = 4;
        g_volGroup[g].volume2 = 0x7f0000;
    }
    g_volGroup[31].type = 1;                  // master groups of the sequencer and effect volumes
    for (u32 g = 23; g < 31; g++)
        g_volGroup[g].type = 0;
    g_volGroup[VOLGROUP_MUSIC].volume = 0x7f0000;
    g_volGroup[VOLGROUP_FX].volume = 0x7f0000;
    vidInit();
    voiceInit();
    for (u32 i = 0; i < 16; i++)
        g_synthGlobalVars[i] = 0;
    voiceInitLastStarted();
}
RE_HOOK(0x004FAA20, synthInit);
