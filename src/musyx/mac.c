// MusyX sound macro interpreter. A command is two words; byte 0 is the opcode, the other bytes are
// b1..b7 below (b1..b3 in w0, b4..b7 in w1). A handler returns 1 to end the voice's turn.
#include "musyx/lib.h"

#define g_macCmd     RE_GLOBAL(0x0057A664, MAC_CMD)             // the command being run
RE_VAR(0x0057A648, SND_SAMPLE_INFO, g_macSample);
RE_VAR_DEF(0x0057A648, 0x1C, SND_SAMPLE_INFO, g_macSample);
#define g_macSteps   RE_GLOBAL(0x0061F684, u8)                  // commands run in this turn
#define g_noteRatio  RE_ARRAY(0x0053383C, u16)                  // [13] semitone ratios, 0x1000 = 1.0

static inline u8 Byte(const MAC_CMD* c, u32 i) { return ((const u8*)c)[i]; }
static inline u16 Half(const MAC_CMD* c, u32 i) { return ((const u16*)c)[i]; }    // 1: b2b3, 2: b4b5, 3: b6b7

static inline void Jump(SYNTH_VOICE* sv, MAC_CMD* macro, u16 step)
{
    sv->macStart = macro;
    sv->macPC = macro + step;
}

static inline s32 VolumeHi(const SYNTH_VOICE* sv) { return (u16)(sv->volume >> 16); }

// Wait time operand (b6b7) in voice time units; b5 bit 0: milliseconds, else ticks.
static inline u32 CmdTime(SYNTH_VOICE* sv, const MAC_CMD* c, u16 value)
{
    u32 t = value;
    if (Byte(c, 5) & 1) sndMsToTime(&t);
    else sndTicksToTime(&t, sv);
    return t;
}

// ---------------------------------------------------------------- flow

// b6b7: time (0xffff forever). b1 bit 0: ended by key-off. b2 bit 0: random time. b3 bit 0: ended with the
// sample. b5 bit 0: milliseconds (else ticks, counted from the start of the previous wait).
u8 __fastcall mcmdWait(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 t = Half(c, 3);
    if (!t) return 0;
    if (Byte(c, 1) & 1) {
        if (sv->flags & VOICE_KEYOFF) return 0;
        sv->flags |= VOICE_WAIT_KEYOFF;
    } else {
        sv->flags &= ~VOICE_WAIT_KEYOFF;
    }
    if (Byte(c, 3) & 1) {
        if (!(sv->flags & VOICE_START_HW) && !hwIsActive((u8)sv->vid)) return 0;
        sv->flags |= VOICE_WAIT_SAMPLE;
    } else {
        sv->flags &= ~VOICE_WAIT_SAMPLE;
    }
    if (Byte(c, 2) & 1) t = (sndRand() & 0xffff) % t;
    if (t == 0xffff) {
        sv->waitTime = 0xffffffff;
    } else if (Byte(c, 5) & 1) {
        sndMsToTime(&t);
        sv->waitTime = sv->time + t;
    } else {
        sndTicksToTime(&t, sv);
        sv->waitTime = sv->macTime + t;
        if (sv->waitTime <= sv->time) {
            sv->macTime = sv->waitTime;
            sv->waitTime = 0;
        }
    }
    return sv->waitTime != 0;
}
RE_HOOK(0x004FDBF0, mcmdWait);

u8 __fastcall mcmdWaitMs(SYNTH_VOICE* sv, MAC_CMD* c)
{
    ((u8*)c)[5] = 1;
    return mcmdWait(sv, c);
}
RE_HOOK(0x004FDD30, mcmdWaitMs);

u8 __fastcall mcmdEnd(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)c;
    vidRemoveVoiceReferences(sv);
    voiceFree(sv);
    return 1;
}
RE_HOOK(0x004FDD40, mcmdEnd);

// b1 != 0: return behind the last GOTO.
u8 __fastcall mcmdStop(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (Byte(c, 1) && sv->retMacStart) {
        sv->macStart = sv->retMacStart;
        sv->macPC = sv->retMacPC;
        return 0;
    }
    return mcmdEnd(sv, c);
}
RE_HOOK(0x004FDD60, mcmdStop);

// Splits jump to macro b2b3, step b4b5 if the value reaches the limit in b1.
u8 __fastcall mcmdSplitKey(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (sv->curNote >= (u16)(c->w0 >> 8)) {
        MAC_CMD* m = dataGetMacro(Half(c, 1));
        if (m) Jump(sv, m, Half(c, 2));
    }
    return 0;
}
RE_HOOK(0x004FDD80, mcmdSplitKey);

u8 __fastcall mcmdSplitVel(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (VolumeHi(sv) >= (u16)(c->w0 >> 8)) {
        MAC_CMD* m = dataGetMacro(Half(c, 1));
        if (m) Jump(sv, m, Half(c, 2));
    }
    return 0;
}
RE_HOOK(0x004FDDC0, mcmdSplitVel);

u8 __fastcall mcmdSplitMod(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (sv->midi != 0xff && (u8)(inpGetModulation(sv) >> 7) >= Byte(c, 1)) {
        MAC_CMD* m = dataGetMacro(Half(c, 1));
        if (m) Jump(sv, m, Half(c, 2));
    }
    return 0;
}
RE_HOOK(0x004FDE00, mcmdSplitMod);

u8 __fastcall mcmdSplitRnd(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if ((u16)(sndRand() & 0xff) >= (u16)(c->w0 >> 8)) {
        MAC_CMD* m = dataGetMacro(Half(c, 1));
        if (m) Jump(sv, m, Half(c, 2));
    }
    return 0;
}
RE_HOOK(0x004FDE40, mcmdSplitRnd);

u8 __fastcall mcmdGoto(SYNTH_VOICE* sv, MAC_CMD* c)
{
    MAC_CMD* m = dataGetMacro(Half(c, 1));
    if (!m) return mcmdEnd(sv, c);
    sv->retMacStart = sv->macStart;
    sv->retMacPC = sv->macPC;
    Jump(sv, m, Half(c, 2));
    return 0;
}
RE_HOOK(0x004FDE80, mcmdGoto);

u8 __fastcall mcmdTrapKeyOff(SYNTH_VOICE* sv, MAC_CMD* c)
{
    MAC_CMD* m = dataGetMacro(Half(c, 1));
    if (m) {
        sv->trapMacStart = m;
        sv->trapMacPC = m + Half(c, 2);
    }
    return 0;
}
RE_HOOK(0x004FDEC0, mcmdTrapKeyOff);

u8 __fastcall mcmdUntrapKeyOff(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)c;
    sv->trapMacPC = NULL;
    sv->trapMacStart = NULL;
    return 0;
}
RE_HOOK(0x004FDEF0, mcmdUntrapKeyOff);

// b6b7 times (0xffff forever, b2 bit 0: random) back to step b4b5. b1 bit 0: ends on key-off;
// b3 bit 0: ends with the sample.
u8 __fastcall mcmdLoop(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (sv->loopCnt == 0) {
        u16 n = (Byte(c, 2) & 1) ? (u16)((s32)(sndRand() & 0xffff) % (s32)Half(c, 3)) : Half(c, 3);
        sv->loopCnt = n;
        if (n != 0xffff) {
            sv->loopCnt = (u16)(n + 1);
            if (--sv->loopCnt == 0) return 0;
        }
    } else if (sv->loopCnt != 0xffff) {
        if (--sv->loopCnt == 0) return 0;
    }
    if ((Byte(c, 1) & 1) && !(sv->flags & VOICE_SUSTAINED) && (sv->flags & VOICE_KEYOFF)) {
        sv->loopCnt = 0;
        return 0;
    }
    if ((Byte(c, 3) & 1) && !(sv->flags & VOICE_START_HW) && !hwIsActive((u8)sv->vid)) {
        sv->loopCnt = 0;
        return 0;
    }
    sv->macPC = sv->macStart + Half(c, 2);
    return 0;
}
RE_HOOK(0x004FDF00, mcmdLoop);

// ---------------------------------------------------------------- other voices

// Starts macro b2b3 at step b4b5 as a child voice: priority b6, max voices b7, key offset b1.
u8 __fastcall mcmdPlayMacro(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 idPrioMax = (u32)Half(c, 1) << 16 | (u32)Byte(c, 6) << 8 | Byte(c, 7);
    s32 key = (s8)Byte(c, 1) + sv->orgNote;
    key = key < 0 ? 0 : (key > 0x7f ? 0x7f : key);
    u8 k = (u8)key;
    if (sv->isFX) k |= 0x80;
    sv->blocked = 1;
    u32 v = macStart(idPrioMax, sv->allocId, k, (u8)(sv->volume >> 16), (u8)(sv->pan[0] >> 16), sv->midi,
                     sv->midiSet, Half(c, 2), sv->trackId, 0, sv->vGroup, sv->studio);
    sv->blocked = 0;
    if (v != 0xffffffff) {
        SYNTH_VOICE* n = &g_synthVoice[v & 0xff];
        n->parentVid = sv->vid;
        if (sv->childVid != 0xffffffff) {
            n->childVid = sv->childVid;
            g_synthVoice[sv->childVid & 0xff].parentVid = v;
        }
        sv->childVid = v;
        if (sv->isFX) inpCopyFXCtrls(n, sv);
    }
    return 0;
}
RE_HOOK(0x004FDFD0, mcmdPlayMacro);

s32 __fastcall synthKeyOffVoice(u32 vid)
{
    if (vid != 0xffffffff) {
        SYNTH_VOICE* sv = &g_synthVoice[vid & 0xff];
        if (sv->vid == vid) {
            sv->flags |= VOICE_KEYOFF;
            return 0;
        }
    }
    return -1;
}
RE_HOOK(0x004FE120, synthKeyOffVoice);

// Keys off every voice running macro b2b3 on the key orgNote + b1.
u8 __fastcall mcmdSendKeyOff(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 id = ((u32)Byte(c, 1) + sv->orgNote) << 8 | (u32)Half(c, 1) << 16;
    for (u32 i = 0; i < g_synthNumVoices; i++)
        if (g_synthVoice[i].vid == (i | id))
            synthKeyOffVoice(i | id);
    return 0;
}
RE_HOOK(0x004FE0C0, mcmdSendKeyOff);

// ---------------------------------------------------------------- priority and age

u8 __fastcall mcmdAddAge(SYNTH_VOICE* sv, MAC_CMD* c)
{
    s32 age = (s32)(sv->age >> 15) + (s16)Half(c, 1);
    if (age < 0) sv->age = 0;
    else if (age > 0xffff) sv->age = 0x7fff8000;
    else sv->age = (u32)age << 15;
    return 0;
}
RE_HOOK(0x004FE160, mcmdAddAge);

u8 __fastcall mcmdSetAge(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->age = (u32)Half(c, 1) << 15;
    return 0;
}
RE_HOOK(0x004FE1A0, mcmdSetAge);

// The age reaches 0 in w1 ms.
u8 __fastcall mcmdAgeSpeed(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->ageSpeed = c->w1 ? (u16)((sv->age >> 8) / c->w1) : 0;
    return 0;
}
RE_HOOK(0x004FE1B0, mcmdAgeSpeed);

// age = b2b3 + volume * b4b5 / 128
u8 __fastcall mcmdAgeByVolume(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 age = ((u32)VolumeHi(sv) * Half(c, 2) >> 7) + Half(c, 1);
    if (age > 60000) sv->age = 0x75300000;
    else sv->age = age << 15;
    return 0;
}
RE_HOOK(0x004FE1E0, mcmdAgeByVolume);

u8 __fastcall mcmdAddPriority(SYNTH_VOICE* sv, MAC_CMD* c)
{
    s16 p = (s16)(sv->prio + Half(c, 1));
    p = p < 0 ? 0 : (p > 0xff ? 0xff : p);
    voiceSetPriority(sv, (u8)p);
    return 0;
}
RE_HOOK(0x004FE220, mcmdAddPriority);

u8 __fastcall mcmdSetPriority(SYNTH_VOICE* sv, MAC_CMD* c)
{
    voiceSetPriority(sv, Byte(c, 1));
    return 0;
}
RE_HOOK(0x004FE250, mcmdSetPriority);

// Quirk: b1 is not limited to the 16 global variables.
u8 __fastcall mcmdSendFlag(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)sv;
#ifdef RE_FIXES
    if (Byte(c, 1) >= 16)
        return 0;
#endif
    g_synthGlobalVars[Byte(c, 1)] = Byte(c, 2);
    return 0;
}
RE_HOOK(0x004FE260, mcmdSendFlag);

u8 __fastcall mcmdPitchBendRange(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->pbDownRange = Byte(c, 2);
    sv->pbUpRange = Byte(c, 1);
    return 0;
}
RE_HOOK(0x004FE280, mcmdPitchBendRange);

// ---------------------------------------------------------------- notes. They end by waiting on b6b7.

u8 __fastcall mcmdSetNote(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->curNote = (c->w0 >> 8) & 0x7f;
    sv->detune = (s8)Byte(c, 2);
    if (voiceIsLastStarted(sv))
        inpSetMidiLastNote(sv->midi, sv->midiSet, (u8)sv->curNote);
    c->w0 = MCMD_WAIT_TICKS;
    return mcmdWait(sv, c);
}
RE_HOOK(0x004FE2A0, mcmdSetNote);

static inline u16 ClampNote(u16 note)
{
    if ((s16)note < 0) return 0;
    return note > 0x7f ? 0x7f : note;
}

// b3 == 0: add b1 to the current note, else to the original one.
u8 __fastcall mcmdAddNote(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (Byte(c, 3) == 0) sv->curNote += (s8)Byte(c, 1);
    else sv->curNote = (u16)((s8)Byte(c, 1) + sv->orgNote);
    sv->curNote = ClampNote(sv->curNote);
    sv->detune = (s8)Byte(c, 2);
    if (voiceIsLastStarted(sv))
        inpSetMidiLastNote(sv->midi, sv->midiSet, (u8)sv->curNote);
    c->w0 = MCMD_WAIT_TICKS;
    return mcmdWait(sv, c);
}
RE_HOOK(0x004FE2F0, mcmdAddNote);

u8 __fastcall mcmdLastNote(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->curNote = ClampNote((u16)((s8)Byte(c, 1) + sv->lastNote));
    sv->detune = (s8)Byte(c, 2);
    if (sv->midi != 0xff)
        inpSetMidiLastNote(sv->midi, sv->midiSet, (u8)sv->curNote);
    c->w0 = MCMD_WAIT_TICKS;
    return mcmdWait(sv, c);
}
RE_HOOK(0x004FE380, mcmdLastNote);

// A random note between b1 and b3 (b5 != 0: that far around the current note), detune b2
// (b4 != 0: random).
u8 __fastcall mcmdRandomNote(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u8 lo, hi;
    if (Byte(c, 5) == 0) {
        lo = Byte(c, 1);
        hi = Byte(c, 3);
        if (lo > hi) {
            u8 t = lo;
            lo = hi;
            hi = t;
        }
    } else {
        // Quirk: b2 takes part in the lower bound.
        lo = (u8)ClampNote((u16)(sv->curNote - (c->w0 >> 8)));
        hi = (u8)ClampNote((u16)(Byte(c, 3) + sv->curNote));
    }
    u8 detune;
    if (Byte(c, 4)) detune = (u8)((s32)(sndRand() & 0xffff) % 201 - 100);
    else detune = Byte(c, 2);
    s32 note = (s32)(sndRand() & 0xffff) % ((s32)hi - (s32)lo + 1) + lo;
    c->w1 = 0;
    c->w0 = (u32)note << 8 | (u32)detune << 16 | MCMD_SETNOTE;
    mcmdSetNote(sv, c);
    return 0;
}
RE_HOOK(0x004FEB20, mcmdRandomNote);

// b1b2: frequency in Hz; the note and detune that play the sample at it. The sample's own rate is note
// sampleInfo >> 24.
u8 __fastcall mcmdSetPitch(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 freq = (c->w0 >> 8) & 0xffff;
    u32 rate = sv->sampleInfo & 0xffffff;
    u8 base = (u8)(sv->sampleInfo >> 24);
    if (rate == freq) {
        sv->curNote = base;
        sv->detune = 0;
    } else {
        u32 up = rate < freq;
        u32 ratio = up ? (freq << 12) / rate : (rate << 12) / freq;
        u32 oct;
        for (oct = 0; oct < 11; oct++)
            if ((ratio >> 12) < (u32)(1 << (oct + 1))) break;
        ratio /= (u32)(1 << oct);
        s32 i = 11;
        while (ratio <= g_noteRatio[i]) i--;
        u32 cents = (ratio * 100 - g_noteRatio[i] * 100) / ((u32)g_noteRatio[i + 1] - g_noteRatio[i]);
        if (up) {
            sv->curNote = (u16)(base + oct * 12 + i);
            sv->detune = (s8)cents;
        } else {
            sv->curNote = (u16)(base - oct * 12 - i);
            sv->detune = (s8)-(s32)cents;
        }
    }
    sv->flags |= VOICE_FIXED_PITCH;
    return 0;
}
RE_HOOK(0x004FE660, mcmdSetPitch);

// b1: type, b4b5 bit 8 (b5): ms, b6b7: time.
u8 __fastcall mcmdPortamento(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->portType = Byte(c, 2);
    sv->portDuration = CmdTime(sv, c, Half(c, 3));
    switch (Byte(c, 1)) {
    case 0:
        sv->flags = (sv->flags & ~VOICE_PORTAMENTO) | VOICE_PORTA_OFF;
        if (sv->midi != 0xff)
            inpSetMidiPortaFlag(sv->midi, sv->midiSet, 0);
        break;
    case 1:
        if (!(sv->flags & VOICE_PORTAMENTO)) synthStartPortamento(sv);
        sv->flags |= VOICE_PORTAMENTO | VOICE_PORTA_OFF;
        break;
    }
    return 0;
}
RE_HOOK(0x004FEDF0, mcmdPortamento);

// ---------------------------------------------------------------- modulation

// b1: semitones, b2: cents, b3 != 0: depth follows the modulation wheel, b6b7: period.
u8 __fastcall mcmdVibrato(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (Byte(c, 3) & 3) sv->flags |= VOICE_VIB_MODW;
    else sv->flags &= ~VOICE_VIB_MODW;
    u32 period = CmdTime(sv, c, Half(c, 3));
    if (!period) {
        sv->flags &= ~VOICE_VIBRATO;
        return 0;
    }
    sv->flags |= VOICE_VIBRATO;
    sv->vibPeriod = period;
    u8 keys = Byte(c, 1);
    u8 cents = Byte(c, 2);
    if ((s8)keys < 0) {
        if ((s8)cents < 0) cents = (u8)-cents;
        keys = (u8)-keys;
        sv->vibTime = period >> 1;
    } else if ((s8)cents >= 0) {
        sv->vibTime = 0;
    } else if (keys != 0) {
        keys--;
        cents = (u8)(100 - cents);
        sv->vibTime = 0;
    } else {
        cents = (u8)-cents;
        sv->vibTime = period >> 1;
    }
    sv->vibCentRange = cents;
    sv->vibKeyRange = keys;
    return 0;
}
RE_HOOK(0x004FE4F0, mcmdVibrato);

// b1: LFO, b2b3: period in ms. Quirk: b1 is not limited to the two LFOs.
u8 __fastcall mcmdSetupLfo(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 period = Half(c, 1);
    u32 i = Byte(c, 1);
    sndMsToTime(&period);
#ifdef RE_FIXES
    if (i >= 2)
        return 0;
#endif
    SYNTH_LFO* lfo = &sv->lfo[i];
    if (lfo->period) lfo->time = 0;
    lfo->period = period;
    return 0;
}
RE_HOOK(0x004FE5F0, mcmdSetupLfo);

// Sweep `num`: b1 steps of b2b3 Hz per frame, then from the start again; waits on b6b7.
u8 __fastcall mcmdPitchSweep(SYNTH_VOICE* sv, MAC_CMD* c, u32 num)
{
    sv->sweepCur[num] = 0;
    sv->sweepNum[num] = Byte(c, 1);
    sv->sweepCnt[num] = Byte(c, 1);
    s32 hz = (s16)Half(c, 1);
    s32 step = hz >= 0 ? (s32)hwFreqToPitch(hz) : -(s32)hwFreqToPitch(-hz);
    sv->sweepAdd[num] = (s32)((u32)step << 16);
    c->w0 = 0;
    return mcmdWait(sv, c);
}
RE_HOOK(0x004FE840, mcmdPitchSweep);

u8 __fastcall mcmdSetAdsr(SYNTH_VOICE* sv, MAC_CMD* c)
{
    const u16* curve = dataGetCurve((u16)(c->w0 >> 8));
    if (curve) {
        u16 adsr[4] = { curve[0], curve[1], curve[2], curve[3] };
        hwSetADSR((u8)sv->vid, adsr);
        sv->flags |= VOICE_OWN_ADSR;
    }
    return 0;
}
RE_HOOK(0x004FE7E0, mcmdSetAdsr);

// ---------------------------------------------------------------- panning

// Slides pan[num] from b1 by b4 (signed) within b2b3 ms.
void __fastcall mac_SlidePan(SYNTH_VOICE* sv, MAC_CMD* c, u32 num)
{
    num &= 0xff;
    u32 ms = Half(c, 1);
    sv->panTime[num] = ms;
    sndMsToTime(&sv->panTime[num]);
    u32 width = (u32)((s8)Byte(c, 4)) << 16;
    u32 start = (u32)Byte(c, 1) << 16;
    sv->pan[num] = start;
    sv->panTarget[num] = start + width;
    u32 step = width;
#ifdef RE_FIXES
    if (sv->panTime[num]) step = (u32)((s32)width / (s32)ms);
#else
    if (sv->panTime[num]) step = width / ms;        // Quirk: unsigned, wrong for a negative width
#endif
    sv->panStep[num] = (s32)step;
}
RE_HOOK(0x004FE8C0, mac_SlidePan);

u8 __fastcall mcmdPanning(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SlidePan(sv, c, 0);
    return 0;
}
RE_HOOK(0x004FE8B0, mcmdPanning);

u8 __fastcall mcmdSurPanning(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SlidePan(sv, c, 1);
    return 0;
}
RE_HOOK(0x004FE930, mcmdSurPanning);

// Pan from the key: (note - b2) * b1 / 128 + b3.
u8 __fastcall mcmdPianoPan(SYNTH_VOICE* sv, MAC_CMD* c)
{
    s32 pan = (s32)(((u32)sv->curNote << 16) - ((u32)Byte(c, 2) << 16)) * (s8)Byte(c, 1) >> 7;
    pan += Byte(c, 3) << 16;
    pan = pan < 0 ? 0 : (pan > 0x7f0000 ? 0x7f0000 : pan);
    sv->panTarget[0] = pan;
    sv->pan[0] = pan;
    return 0;
}
RE_HOOK(0x004FE940, mcmdPianoPan);

// ---------------------------------------------------------------- volume

// Maps a 16.16 volume through a curve of 128 bytes; id 0 = unchanged.
u32 __fastcall mac_ApplyCurve(u32 volume, u16 curveId)
{
    if (curveId) {
        const u8* curve = dataGetCurve(curveId);
        if (curve) {
            u32 i = volume >> 16;
            if (i < 0x7f)
                return (u32)((s32)(curve[i + 1] - curve[i]) * (s32)(volume & 0xffff)) + ((u32)curve[i] << 16);
            return (u32)curve[i] << 16;
        }
    }
    return volume;
}
RE_HOOK(0x004FEA10, mac_ApplyCurve);

// volume = (b5 ? original : current) * b1 / 128 + b2, through curve b3b4.
u8 __fastcall mcmdScaleVolume(SYNTH_VOICE* sv, MAC_CMD* c)
{
    u32 v = Byte(c, 5) == 0 ? sv->volume : sv->orgVolume;
    sv->volume = (Byte(c, 1) * v) >> 7;
    sv->volume += (u32)Byte(c, 2) << 16;
    if (sv->volume > 0x7f0000) sv->volume = 0x7f0000;
    sv->volume = mac_ApplyCurve(sv->volume, (u16)(Byte(c, 3) | Byte(c, 4) << 8));
    return 0;
}
RE_HOOK(0x004FE9A0, mcmdScaleVolume);

// From `start` to volume * b1 / 128 + b2 (curve b3b4) in b6b7 (b5 bit 0: ms).
u8 __fastcall mac_Envelope(SYNTH_VOICE* sv, MAC_CMD* c, u32 start)
{
    sv->envTime = Half(c, 3);
    if (Byte(c, 5) & 1) sndMsToTime(&sv->envTime);
    else sndTicksToTime(&sv->envTime, sv);
    s32 ms = (s32)sndTimeToMs(sv->envTime);
    if (ms == 0) ms = 1;
    u32 target = ((Byte(c, 1) * sv->volume) >> 7) + ((u32)Byte(c, 2) << 16);
    if (target > 0x7f0000) target = 0x7f0000;
    target = mac_ApplyCurve(target, (u16)(Byte(c, 3) | Byte(c, 4) << 8));
    sv->envTarget = target;
    sv->volume = start;
    sv->envStep = (s32)(target - start) / ms;
    sv->flags |= VOICE_ENVELOPE;
    return 0;
}
RE_HOOK(0x004FEA70, mac_Envelope);

u8 __fastcall mcmdEnvelope(SYNTH_VOICE* sv, MAC_CMD* c)
{
    return mac_Envelope(sv, c, sv->volume);
}
RE_HOOK(0x004FEA60, mcmdEnvelope);

u8 __fastcall mcmdFadeIn(SYNTH_VOICE* sv, MAC_CMD* c)
{
    return mac_Envelope(sv, c, 0);
}
RE_HOOK(0x004FEB10, mcmdFadeIn);

u8 __fastcall mcmdScaleReverb(SYNTH_VOICE* sv, MAC_CMD* c)
{
    sv->revVolScale = Byte(c, 1);
    sv->revVolOffset = Byte(c, 2);
    return 0;
}
RE_HOOK(0x004FEC30, mcmdScaleReverb);

u8 __fastcall mcmdSetFlag20000(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)c;
    sv->flags |= VOICE_FLAG_20000;
    return 0;
}
RE_HOOK(0x004FEC20, mcmdSetFlag20000);

// ---------------------------------------------------------------- samples

// Sample b1b2; start offset w1 samples (b3 1: scaled by 127 - volume, 2: by volume).
u8 __fastcall mcmdStartSample(SYNTH_VOICE* sv, MAC_CMD* c)
{
    if (dataGetSample((u16)(c->w0 >> 8), &g_macSample) != 0) return 0;
    u32 offset;
    switch (Byte(c, 3)) {
    case 0:  offset = c->w1; break;
    case 1:  offset = (u32)(0x7f - VolumeHi(sv)) * c->w1 / 127; break;
    case 2:  offset = (u32)VolumeHi(sv) * c->w1 / 127; break;
    default: offset = 0; break;
    }
    g_macSample.extraData = offset;
    if (offset >= g_macSample.length)
        g_macSample.extraData = g_macSample.length - 1;
    hwInitSamplePlayback((u8)sv->vid, sv->studio, &g_macSample, (sv->flags & VOICE_OWN_ADSR) ? 0 : 1);
    sv->sampleInfo = g_macSample.info;
    sv->sampleAddr = g_macSample.addr;
    sv->flags |= VOICE_START_HW;
    return 0;
}
RE_HOOK(0x004FE3F0, mcmdStartSample);

u8 __fastcall mcmdStopSample(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)c;
    hwFastRelease((u8)sv->vid, 1);
    return 0;
}
RE_HOOK(0x004FE4C0, mcmdStopSample);

u8 __fastcall mcmdKeyOff(SYNTH_VOICE* sv, MAC_CMD* c)
{
    (void)c;
    sv->flags |= VOICE_SEND_KEYOFF;
    return 0;
}
RE_HOOK(0x004FE4E0, mcmdKeyOff);

// ---------------------------------------------------------------- controller routing

// Adds source b1 (scale b2b3 percent, combine b4) to a destination. The first select of a
// destination, or one with b4 = 0, replaces the list.
void __fastcall mac_SelectSource(SYNTH_VOICE* sv, CTRL_DEST* dest, MAC_CMD* c, u32 flag)
{
    u8 combine = Byte(c, 4);
    if (!(sv->flags & flag) || combine == 0) {
        sv->flags |= flag;
        dest->numSource = 0;
    }
    if (dest->numSource < 4) {
        CTRL_SOURCE* src = &dest->source[dest->numSource++];
        src->midiCtrl = macTranslateCtrl((u8)(c->w0 >> 8));
        src->combine = combine;
        src->scale = (s16)(((s32)(s16)Half(c, 1) << 8) / 100);
    }
}
RE_HOOK(0x004FEC70, mac_SelectSource);

u8 __fastcall mcmdVolumeSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_VOLUME], c, VOICE_VOL_SELECT);
    return 0;
}
RE_HOOK(0x004FEC50, mcmdVolumeSelect);

u8 __fastcall mcmdPanningSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_PAN], c, VOICE_PAN_SELECT);
    return 0;
}
RE_HOOK(0x004FECF0, mcmdPanningSelect);

u8 __fastcall mcmdPitchWheelSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_PITCHBEND], c, VOICE_PITCHW_SELECT);
    return 0;
}
RE_HOOK(0x004FED10, mcmdPitchWheelSelect);

u8 __fastcall mcmdModWheelSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_MODULATION], c, VOICE_MODW_SELECT);
    return 0;
}
RE_HOOK(0x004FED30, mcmdModWheelSelect);

u8 __fastcall mcmdPedalSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_PEDAL], c, VOICE_PEDAL_SELECT);
    return 0;
}
RE_HOOK(0x004FED50, mcmdPedalSelect);

u8 __fastcall mcmdPortamentoSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_PORTAMENTO], c, VOICE_PORTA_SELECT);
    return 0;
}
RE_HOOK(0x004FED70, mcmdPortamentoSelect);

u8 __fastcall mcmdReverbSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_REVERB], c, VOICE_REVERB_SELECT);
    return 0;
}
RE_HOOK(0x004FED90, mcmdReverbSelect);

u8 __fastcall mcmdSurPanningSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_SURPAN], c, VOICE_SURPAN_SELECT);
    return 0;
}
RE_HOOK(0x004FEDB0, mcmdSurPanningSelect);

u8 __fastcall mcmdDopplerSelect(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SelectSource(sv, &sv->ctrlDest[CTRL_DEST_DOPPLER], c, VOICE_DOPPLER_SELECT);
    return 0;
}
RE_HOOK(0x004FEDD0, mcmdDopplerSelect);

// ---------------------------------------------------------------- variables
// Operands are a variable (0..15 of the voice, 16..31 global) or, with isCtrl, a controller.

s32 __fastcall mac_GetVar(SYNTH_VOICE* sv, u8 isCtrl, u8 index)
{
    if (isCtrl) return (s32)macGetCtrlValue(sv, index);
    index &= 0x1f;
    return index < 16 ? sv->vars[index] : g_synthGlobalVars[index - 16];
}
RE_HOOK(0x004FEF60, mac_GetVar);

void __fastcall mac_SetVar(SYNTH_VOICE* sv, u8 isCtrl, u8 index, s16 value)
{
    if (isCtrl) {
        macSetCtrl(sv, index, value);
        return;
    }
    index &= 0x1f;
    if (index < 16) sv->vars[index] = value;
    else g_synthGlobalVars[index - 16] = value;
}
RE_HOOK(0x004FEFB0, mac_SetVar);

// var(b1,b2) = var(b3,b4) op var(b5,b6); op 4: op = add, second operand b5b6.
u8 __fastcall mac_VarMath(SYNTH_VOICE* sv, MAC_CMD* c, u32 op)
{
    s16 a = (s16)mac_GetVar(sv, Byte(c, 3), Byte(c, 4));
    s16 b;
    if ((u8)op == 4) b = (s16)(c->w1 >> 8);
    else b = (s16)mac_GetVar(sv, Byte(c, 5), Byte(c, 6));
    s32 r = (s32)op;
    switch ((u8)op) {
    case 0:
    case 4: r = a + b; break;
    case 1: r = a - b; break;
    case 2: r = a * b; break;
    case 3:
        if (!b) {
            r = 0;
            break;
        }
        r = a / b;
        break;
    }
    r = r < -0x8000 ? -0x8000 : (r > 0x7fff ? 0x7fff : r);
    mac_SetVar(sv, Byte(c, 1), Byte(c, 2), (s16)r);
    return 0;
}
RE_HOOK(0x004FEE90, mac_VarMath);

u8 __fastcall mcmdSetVar(SYNTH_VOICE* sv, MAC_CMD* c)
{
    mac_SetVar(sv, Byte(c, 1), Byte(c, 2), (s16)Half(c, 2));
    return 0;
}
RE_HOOK(0x004FF010, mcmdSetVar);

// if var(b1,b2) ==/< var(b3,b4) (b5 != 0: not) goto step b6b7.
u8 __fastcall mac_If(SYNTH_VOICE* sv, MAC_CMD* c, u32 less)
{
    s16 a = (s16)mac_GetVar(sv, Byte(c, 1), Byte(c, 2));
    s16 b = (s16)mac_GetVar(sv, Byte(c, 3), Byte(c, 4));
    u8 result;
    switch ((u8)less) {
    case 0:  result = a == b; break;
    case 1:  result = a < b; break;
    default: result = (u8)less; break;
    }
    if (Byte(c, 5)) result = !result;
    if (result) sv->macPC = sv->macStart + Half(c, 3);
    return 0;
}
RE_HOOK(0x004FF030, mac_If);

// ---------------------------------------------------------------- interpreter

static inline u8 Command(SYNTH_VOICE* sv, MAC_CMD* c)
{
    switch (c->w0 & 0x7f) {
    case MCMD_END:            return mcmdEnd(sv, c);
    case MCMD_STOP:           return mcmdStop(sv, c);
    case MCMD_SPLITKEY:       return mcmdSplitKey(sv, c);
    case MCMD_SPLITVEL:       return mcmdSplitVel(sv, c);
    case MCMD_WAIT_TICKS:     return mcmdWait(sv, c);
    case MCMD_LOOP:           return mcmdLoop(sv, c);
    case MCMD_GOTO:           return mcmdGoto(sv, c);
    case MCMD_WAIT_MS:        return mcmdWaitMs(sv, c);
    case MCMD_PLAYMACRO:      return mcmdPlayMacro(sv, c);
    case MCMD_SENDKEYOFF:     return mcmdSendKeyOff(sv, c);
    case MCMD_SPLITMOD:       return mcmdSplitMod(sv, c);
    case MCMD_PIANOPAN:       return mcmdPianoPan(sv, c);
    case MCMD_SETADSR:        return mcmdSetAdsr(sv, c);
    case MCMD_SCALEVOLUME:    return mcmdScaleVolume(sv, c);
    case MCMD_PANNING:        return mcmdPanning(sv, c);
    case MCMD_ENVELOPE:       return mcmdEnvelope(sv, c);
    case MCMD_STARTSAMPLE:    return mcmdStartSample(sv, c);
    case MCMD_STOPSAMPLE:     return mcmdStopSample(sv, c);
    case MCMD_KEYOFF:         return mcmdKeyOff(sv, c);
    case MCMD_SPLITRND:       return mcmdSplitRnd(sv, c);
    case MCMD_FADEIN:         return mcmdFadeIn(sv, c);
    case MCMD_SURPANNING:     return mcmdSurPanning(sv, c);
    case MCMD_RNDNOTE:        return mcmdRandomNote(sv, c);
    case MCMD_ADDNOTE:        return mcmdAddNote(sv, c);
    case MCMD_SETNOTE:        return mcmdSetNote(sv, c);
    case MCMD_LASTNOTE:       return mcmdLastNote(sv, c);
    case MCMD_PORTAMENTO:     return mcmdPortamento(sv, c);
    case MCMD_VIBRATO:        return mcmdVibrato(sv, c);
    case MCMD_PITCHSWEEP1:    return mcmdPitchSweep(sv, c, 0);
    case MCMD_PITCHSWEEP2:    return mcmdPitchSweep(sv, c, 1);
    case MCMD_SETPITCH:       return mcmdSetPitch(sv, c);
    case MCMD_TRAP_KEYOFF:    return mcmdTrapKeyOff(sv, c);
    case MCMD_UNTRAP_KEYOFF:  return mcmdUntrapKeyOff(sv, c);
    case MCMD_ADDAGECOUNT:    return mcmdAddAge(sv, c);
    case MCMD_SETAGECOUNT:    return mcmdSetAge(sv, c);
    case MCMD_SENDFLAG:       return mcmdSendFlag(sv, c);
    case MCMD_PITCHWHEELR:    return mcmdPitchBendRange(sv, c);
    case MCMD_SCALEREVERB:    return mcmdScaleReverb(sv, c);
    case MCMD_KEEP_WHEEL:     return mcmdSetFlag20000(sv, c);
    case MCMD_SETPRIORITY:    return mcmdSetPriority(sv, c);
    case MCMD_ADDPRIORITY:    return mcmdAddPriority(sv, c);
    case MCMD_AGECNTSPEED:    return mcmdAgeSpeed(sv, c);
    case MCMD_AGECNTVEL:      return mcmdAgeByVolume(sv, c);
    case MCMD_VOL_SELECT:     return mcmdVolumeSelect(sv, c);
    case MCMD_PAN_SELECT:     return mcmdPanningSelect(sv, c);
    case MCMD_PITCHW_SELECT:  return mcmdPitchWheelSelect(sv, c);
    case MCMD_MODW_SELECT:    return mcmdModWheelSelect(sv, c);
    case MCMD_PEDAL_SELECT:   return mcmdPedalSelect(sv, c);
    case MCMD_PORTA_SELECT:   return mcmdPortamentoSelect(sv, c);
    case MCMD_REVERB_SELECT:  return mcmdReverbSelect(sv, c);
    case MCMD_SURPAN_SELECT:  return mcmdSurPanningSelect(sv, c);
    case MCMD_DOPPLER_SELECT: return mcmdDopplerSelect(sv, c);
    case MCMD_SETUP_LFO:      return mcmdSetupLfo(sv, c);
    case MCMD_ADDVARS:        return mac_VarMath(sv, c, 0);
    case MCMD_SUBVARS:        return mac_VarMath(sv, c, 1);
    case MCMD_MULVARS:        return mac_VarMath(sv, c, 2);
    case MCMD_DIVVARS:        return mac_VarMath(sv, c, 3);
    case MCMD_ADDIVARS:       return mac_VarMath(sv, c, 4);
    case MCMD_SETVAR:         return mcmdSetVar(sv, c);
    case MCMD_IFEQUAL:        return mac_If(sv, c, 0);
    case MCMD_IFLESS:         return mac_If(sv, c, 1);
    default:   return 0;
    }
}

// The voice takes over what macStart stored for it.
static inline void StartMacro(SYNTH_VOICE* sv)
{
    inpInit(sv);
    sv->pan[0] = sv->panTarget[0] = (u32)sv->orgPan << 16;
    sv->pan[1] = 0;
    sv->panTarget[1] = 0;
    sv->volume = sv->orgVolume = (u32)sv->orgVol << 16;
    sv->midi = sv->orgMidi;
    sv->midiSet = sv->orgMidiSet;
    sv->trackId = sv->orgTrackId;
    u8 last = inpGetMidiLastNote(sv->orgMidi, sv->orgMidiSet);
    sv->lastNote = last != 0xff ? last : (u8)sv->orgNote;
    inpSetMidiLastNote(sv->midi, sv->midiSet, (u8)sv->orgNote);
    voiceSetLastStarted(sv);
    sv->vGroup = sv->orgVGroup;
    sv->studio = sv->orgStudio;
    sv->flags &= VOICE_KEYOFF;
    sv->portTime = 0;
    sv->portDuration = 100;
    sv->portType = 0;
    sv->pbDownRange = 2;
    sv->pbUpRange = 2;
    sv->revVolScale = 0x80;
    sv->revVolOffset = 0;
    sv->loopCnt = 0;
    sv->sweepNum[0] = sv->sweepNum[1] = 0;
    sv->sweepCur[0] = sv->sweepCur[1] = 0;
    sv->lfo[0].period = 0;
    sv->lfo[0].value = 0;
    sv->lfo[1].period = 0;
    sv->lfo[1].value = 0;
    sv->trapMacStart = NULL;
    sv->trapMacPC = NULL;
    sv->sampleInfo = 0x4000ac44;
    sv->curPitchWheel = 0x2000;
    sv->outVolume = 0;
    for (u32 i = 0; i < 16; i++) sv->vars[i] = 0;
    sv->macTime = 0;
    sv->time = 0;
}

// Runs a voice's macro up to the next wait (at most 32 commands) or checks whether its wait is over.
void __fastcall macHandle(SYNTH_VOICE* sv)
{
    if (sv->flags & (VOICE_HW_BUSY | VOICE_START)) {
        if (sv->flags & VOICE_HW_BUSY) {
            sv->flags &= ~VOICE_HW_BUSY;
            hwBreak((u8)sv->vid);
        }
        if (sv->flags & VOICE_KILL) {
            sv->flags = 0;
            voiceFree(sv);
            return;
        }
        StartMacro(sv);
    }
    if (sv->trapMacPC && !(sv->flags & VOICE_SUSTAINED) && (sv->flags & VOICE_KEYOFF)) {
        sv->macPC = sv->trapMacPC;
        sv->macStart = sv->trapMacStart;
        sv->waitTime = 0;
        sv->trapMacPC = NULL;
        sv->trapMacStart = NULL;
    }
    if (sv->waitTime == 0) {
        g_macSteps = 0;
        while (++g_macSteps <= 0x20) {
            g_macCmd.w0 = sv->macPC->w0;
            g_macCmd.w1 = sv->macPC->w1;
            sv->macPC++;
            if (Command(sv, &g_macCmd)) break;
        }
        sv->time += g_synthDeltaTime;
    } else {
        sv->time += g_synthDeltaTime;
        if ((sv->flags & VOICE_WAIT_KEYOFF) && !(sv->flags & VOICE_SUSTAINED) && (sv->flags & VOICE_KEYOFF)) {
            sv->flags &= ~VOICE_WAIT_KEYOFF;
            sv->macTime = sv->time;
            sv->waitTime = 0;
        }
        if ((sv->flags & VOICE_WAIT_SAMPLE) && !hwIsActive((u8)sv->vid)) {
            sv->flags &= ~VOICE_WAIT_SAMPLE;
            sv->macTime = sv->time;
            sv->waitTime = 0;
        }
        if (sv->waitTime != 0xffffffff && sv->waitTime <= sv->time) {
            sv->macTime = sv->waitTime;
            sv->waitTime = 0;
        }
    }
}
RE_HOOK(0x004FD3E0, macHandle);
