// MusyX sound effects: start, key-off and the per-voice controllers. sndFX* are the public, locked
// entry points; synthFX* do the work without the lock.
// A public vid names a chain of voices (vidGetInternalId gives the first, childVid links the rest).
// A controller goes to the voice's controller set; while the voice has not started (flag 2) that is
// orgMidiSet, else midiSet. The setters return 0 if a voice was set, -1 otherwise.
#include "musyx/lib.h"

#define g_synthVoice RE_ARRAY(0x006217E0, SYNTH_VOICE)

#define VOICE_SET(v) ((v)->flags & 2 ? (v)->orgMidiSet : (v)->midiSet)

// Runs `call` with the mixer locked; -1 if the library is off.
#define FX_LOCKED(call)     \
    u32 r = 0xffffffff;     \
    if (g_sndActive) {      \
        hwDisableIrq();     \
        r = call;           \
        hwEnableIrq();      \
    }                       \
    return r

static inline u32 SetCtrlChain(u32 vid, u8 ctrl, u8 value)
{
    u32 result = 0xffffffff;
    u32 id = vidGetInternalId(vid);
    while (id != 0xffffffff) {
        SYNTH_VOICE* v = &g_synthVoice[id & 0xff];
        if (v->vid != id) break;
        inpSetMidiCtrl(ctrl, (u8)id, VOICE_SET(v), value);
        result = 0;
        id = v->childVid;
    }
    return result;
}

// A 14-bit value: the high part to ctrl, the low part to ctrl + 1.
static inline u32 SetCtrlChain14(u32 vid, u8 ctrl, u16 value)
{
    u32 result = 0xffffffff;
    u32 id = vidGetInternalId(vid);
    while (id != 0xffffffff) {
        SYNTH_VOICE* v = &g_synthVoice[id & 0xff];
        if (v->vid != id) break;
        inpSetMidiCtrl(ctrl, (u8)id, VOICE_SET(v), (u8)(value >> 7));
        inpSetMidiCtrl(ctrl + 1, (u8)id, VOICE_SET(v), value & 0x7f);
        result = 0;
        id = v->childVid;
    }
    return result;
}

// Reverb (controller 0x5b).
u32 __fastcall sndFXReverb(u32 vid, u8 reverb)
{
    FX_LOCKED(SetCtrlChain(vid, 0x5b, reverb));
}
RE_HOOK(0x004F5480, sndFXReverb);

u32 __fastcall sndFXKeyOff(u32 vid)
{
    FX_LOCKED(synthFXKeyOff(vid));
}
RE_HOOK(0x004F5500, sndFXKeyOff);

u32 __fastcall sndFXVolume(u32 vid, u8 vol)
{
    FX_LOCKED(synthFXSetVolume(vid, vol));
}
RE_HOOK(0x004F5530, sndFXVolume);

u32 __fastcall sndFXPitchBend(u32 vid, u16 pitchBend)
{
    FX_LOCKED(synthFXSetPitchBend(vid, pitchBend));
}
RE_HOOK(0x004F5560, sndFXPitchBend);

u32 __fastcall sndFXSurroundPanning(u32 vid, u8 span)
{
    FX_LOCKED(synthFXSetSurPanning(vid, span));
}
RE_HOOK(0x004F5590, sndFXSurroundPanning);

u32 __fastcall sndFXDoppler(u32 vid, u16 doppler)
{
    FX_LOCKED(synthFXSetDoppler(vid, doppler));
}
RE_HOOK(0x004F55C0, sndFXDoppler);

u32 __fastcall sndFXPanning(u32 vid, u8 pan)
{
    FX_LOCKED(synthFXSetPanning(vid, pan));
}
RE_HOOK(0x004F55F0, sndFXPanning);

// Sustain pedal (controller 0x40).
u32 __fastcall sndFXPedal(u32 vid, u8 value)
{
    FX_LOCKED(SetCtrlChain(vid, 0x40, value));
}
RE_HOOK(0x004F5620, sndFXPedal);

// vol and pan 0xFF take the defaults of the effect table. Bit 7 of the key marks an effect voice.
u32 __fastcall synthFXStart(u16 fxId, u8 vol, u8 pan, u8 studio)
{
    FX_TAB* fx = dataGetFX(fxId);
    if (!fx) return 0xffffffff;
    if (vol == 0xff) vol = fx->volume;
    if (pan == 0xff) pan = fx->panning;
    return synthStartSound((u32)fx->macro << 16 | (u32)fx->priority << 8 | fx->maxVoices, fx->key | 0x80, vol, pan,
                           0xff, 0xff, 0, 0xff, fx->vGroup, 0, studio);
}
RE_HOOK(0x004FA280, synthFXStart);

u32 __fastcall sndFXStart(u16 fxId, u8 vol, u8 pan, u8 studio)
{
    FX_LOCKED(synthFXStart(fxId, vol, pan, studio));
}
RE_HOOK(0x004F56A0, sndFXStart);

// The vid if its voice is still alive, else -1.
u32 __fastcall sndFXCheck(u32 vid)
{
    return vidGetInternalId(vid) == 0xffffffff ? 0xffffffff : vid;
}
RE_HOOK(0x004F56E0, sndFXCheck);

// vGroup 0xFE selects the default group 0x1F.
void __fastcall sndFXAssignVolGroup2FX(u16 fxId, u8 vGroup)
{
    if (!g_sndActive) return;
    hwDisableIrq();
    FX_TAB* fx = dataGetFX(fxId);
    if (fx) {
        if (vGroup == 0xfe) {
            fx->vGroup = 0x1f;
        } else {
            fx->vGroup = vGroup;
            synthSetVolGroupType(vGroup, 3);
        }
    }
    hwEnableIrq();
}
RE_HOOK(0x004F57F0, sndFXAssignVolGroup2FX);

u32 __fastcall synthFXSetPanning(u32 vid, u8 pan)
{
    return SetCtrlChain(vid, 10, pan);
}
RE_HOOK(0x004FA310, synthFXSetPanning);

u32 __fastcall synthFXSetSurPanning(u32 vid, u8 span)
{
    return SetCtrlChain(vid, 0x83, span);
}
RE_HOOK(0x004FA370, synthFXSetSurPanning);

u32 __fastcall synthFXSetDoppler(u32 vid, u16 doppler)
{
    return SetCtrlChain14(vid, 0x84, doppler);
}
RE_HOOK(0x004FA3D0, synthFXSetDoppler);

u32 __fastcall synthFXSetPitchBend(u32 vid, u16 pitchBend)
{
    return SetCtrlChain14(vid, 0x80, pitchBend);
}
RE_HOOK(0x004FA480, synthFXSetPitchBend);

u32 __fastcall synthFXSetVolume(u32 vid, u8 vol)
{
    return SetCtrlChain(vid, 7, vol);
}
RE_HOOK(0x004FA570, synthFXSetVolume);

// Sets the key-off flag on every voice of the chain. A stale link is skipped but still followed.
u32 __fastcall synthFXKeyOff(u32 vid)
{
    u32 result = 0xffffffff;
    if (!g_sndActive) return result;
    u32 id = vidGetInternalId(vid);
    while (id != 0xffffffff) {
        SYNTH_VOICE* v = &g_synthVoice[id & 0xff];
        if (v->vid == id) {
            v->flags |= 8;
            result = 0;
        }
        id = v->childVid;
    }
    return result;
}
RE_HOOK(0x004FA5D0, synthFXKeyOff);
