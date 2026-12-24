// MusyX controller inputs: the MIDI controller values per channel (and per voice for sound effects),
// and the routing of controllers to volume, panning, pitch and the other voice parameters.
#include "musyx/lib.h"

enum { NUM_CTRL = 0x86 };

#define g_fxCtrl          ((u8(*)[NUM_CTRL])RE_ADDR(0x00574048))         // [64] per voice
#define g_midiCtrl        ((u8(*)[16][NUM_CTRL])RE_ADDR(0x00576308))     // [8][16]
#define g_midiLastNote    ((u8(*)[16])RE_ADDR(0x005761C8))
#define g_fxLastNote      RE_ARRAY(0x0057A608, u8)
#define g_midiPortaFlag   ((u8(*)[16])RE_ADDR(0x00576288))
#define g_fxPortaFlag     RE_ARRAY(0x00576248, u8)

static inline u8* CtrlRow(u8 channel, u8 set)
{
    return set != 0xff ? g_midiCtrl[set][channel] : g_fxCtrl[channel];
}

void __fastcall inpSetMidiCtrl(u8 ctrl, u8 channel, u8 set, u8 value)
{
    CtrlRow(channel, set)[ctrl] = value & 0x7f;
}
RE_HOOK(0x004FC630, inpSetMidiCtrl);

// 14 bit: controllers below 0x40 have the fine part 0x20 above, 0x80/0x81 and 0x84/0x85 are pairs.
void __fastcall inpSetMidiCtrl14(u8 ctrl, u8 channel, u8 set, u32 value)
{
    if (ctrl < 0x40) {
        inpSetMidiCtrl(ctrl & 0x1f, channel, set, (u8)(value >> 7));
        inpSetMidiCtrl((ctrl & 0x1f) + 0x20, channel, set, value & 0x7f);
    } else if (ctrl == 0x80 || ctrl == 0x81 || ctrl == 0x84 || ctrl == 0x85) {
        inpSetMidiCtrl(ctrl & 0xfe, channel, set, (u8)(value >> 7));
        inpSetMidiCtrl((ctrl & 0xfe) + 1, channel, set, value & 0x7f);
    } else {
        inpSetMidiCtrl(ctrl, channel, set, (u8)(value >> 7));
    }
}
RE_HOOK(0x004FC690, inpSetMidiCtrl14);

void __fastcall inpResetMidiCtrl(u8 channel, u8 set)
{
    u8* row = CtrlRow(channel, set);
    for (u32 i = 0; i < NUM_CTRL; i++) row[i] = 0;
    inpSetMidiCtrl(MIDI_CTRL_VOLUME, channel, set, 0x7f);
    inpSetMidiCtrl(MIDI_CTRL_PAN, channel, set, 0x40);
    inpSetMidiCtrl(MIDI_CTRL_PITCHBEND, channel, set, 0x40);
    inpSetMidiCtrl(MIDI_CTRL_PITCHBEND + 1, channel, set, 0);
    inpSetMidiCtrl(MIDI_CTRL_PEDAL, channel, set, 0);
    inpSetMidiCtrl(MIDI_CTRL_PORTAMENTO, channel, set, 0);
    inpSetMidiCtrl(MIDI_CTRL_REVERB, channel, set, 0);
    inpSetMidiCtrl(MIDI_CTRL_SURPAN, channel, set, 0);
    inpSetMidiCtrl(MIDI_CTRL_DOPPLER, channel, set, 0x40);
    inpSetMidiCtrl(MIDI_CTRL_DOPPLER + 1, channel, set, 0);
    inpSetMidiLastNote(channel, set, 0xff);
    inpSetMidiPortaFlag(channel, set, 0);
}
RE_HOOK(0x004FC740, inpResetMidiCtrl);

// 14 bit value of a controller; switches (below 0x46) give 0 or 0x3fff.
u16 __fastcall inpGetMidiCtrl(u8 ctrl, u8 channel, u8 set)
{
    const u8* row = CtrlRow(channel, set);
    if (ctrl < 0x40) return (u16)(row[ctrl & 0x1f] << 7 | row[(ctrl & 0x1f) + 0x20]);
    if (ctrl == 0x80 || ctrl == 0x81 || ctrl == 0x84 || ctrl == 0x85)
        return (u16)(row[ctrl & 0xfe] << 7 | row[(ctrl & 0xfe) + 1]);
    if (ctrl < 0x46) return row[ctrl] < 0x40 ? 0 : 0x3fff;
    if (ctrl >= 0x60 && ctrl < 0x66) return 0;
    return (u16)(row[ctrl] << 7);
}
RE_HOOK(0x004FC860, inpGetMidiCtrl);

// Copies an effect controller from the voice `src` to the voice `dst`.
void __fastcall inpCopyFXCtrl(u8 ctrl, SYNTH_VOICE* dst, SYNTH_VOICE* src)
{
    u8* d = g_fxCtrl[(u8)dst->vid];
    const u8* s = g_fxCtrl[(u8)src->vid];
    if (ctrl < 0x40) {
        d[ctrl & 0x1f] = s[ctrl & 0x1f];
        d[(ctrl & 0x1f) + 0x20] = s[(ctrl & 0x1f) + 0x20];
    } else if (ctrl == 0x80 || ctrl == 0x81 || ctrl == 0x84 || ctrl == 0x85) {
        d[ctrl & 0xfe] = s[ctrl & 0xfe];
        d[(ctrl & 0xfe) + 1] = s[(ctrl & 0xfe) + 1];
    } else {
        d[ctrl] = s[ctrl];
    }
}
RE_HOOK(0x004FCA60, inpCopyFXCtrl);

void __fastcall inpCopyFXCtrls(SYNTH_VOICE* dst, SYNTH_VOICE* src)
{
    inpCopyFXCtrl(MIDI_CTRL_VOLUME, dst, src);
    inpCopyFXCtrl(MIDI_CTRL_PAN, dst, src);
    inpCopyFXCtrl(MIDI_CTRL_REVERB, dst, src);
    inpCopyFXCtrl(MIDI_CTRL_PITCHBEND, dst, src);
    inpCopyFXCtrl(MIDI_CTRL_DOPPLER, dst, src);
}
RE_HOOK(0x004FA530, inpCopyFXCtrls);

void __fastcall inpSetMidiLastNote(u8 channel, u8 set, u8 note)
{
    if (set != 0xff) g_midiLastNote[set][channel] = note;
    else g_fxLastNote[channel] = note;
}
RE_HOOK(0x004FCB70, inpSetMidiLastNote);

u8 __fastcall inpGetMidiLastNote(u8 channel, u8 set)
{
    return set != 0xff ? g_midiLastNote[set][channel] : g_fxLastNote[channel];
}
RE_HOOK(0x004FCBB0, inpGetMidiLastNote);

void __fastcall inpSetMidiPortaFlag(u8 channel, u8 set, u8 flag)
{
    if (set != 0xff) g_midiPortaFlag[set][channel] = flag;
    else g_fxPortaFlag[channel] = flag;
}
RE_HOOK(0x004FCBE0, inpSetMidiPortaFlag);

u8 __fastcall inpGetMidiPortaFlag(u8 channel, u8 set)
{
    return set != 0xff ? g_midiPortaFlag[set][channel] : g_fxPortaFlag[channel];
}
RE_HOOK(0x004FCC20, inpGetMidiPortaFlag);

// The default routing: each voice parameter follows its standard controller.
void __fastcall inpInit(SYNTH_VOICE* sv)
{
    static const u8 ctrl[CTRL_DEST_COUNT] = {
        MIDI_CTRL_VOLUME, MIDI_CTRL_PAN, MIDI_CTRL_SURPAN, MIDI_CTRL_PITCHBEND, MIDI_CTRL_DOPPLER,
        MIDI_CTRL_MODULATION, MIDI_CTRL_PEDAL, MIDI_CTRL_PORTAMENTO, MIDI_CTRL_REVERB
    };
    for (u32 i = 0; i < CTRL_DEST_COUNT; i++) {
        sv->ctrlDest[i].source[0].midiCtrl = ctrl[i];
        sv->ctrlDest[i].source[0].combine = 0;
        sv->ctrlDest[i].source[0].scale = 0x100;
        sv->ctrlDest[i].numSource = 1;
    }
}
RE_HOOK(0x004FCC50, inpInit);

static inline s32 ClampBipolar(s32 v) { return v < -0x2000 ? -0x2000 : (v > 0x1fff ? 0x1fff : v); }

// Value of a routed parameter: its sources scaled and combined. 14 bit; bipolar sources are around
// 0x2000. Quirk: with a combine mode other than 0..2 a bipolar source repeats the previous result.
u16 __fastcall inpGetExCtrlValue(SYNTH_VOICE* sv, const CTRL_DEST* dest)
{
    u32 value = 0;
    s32 bipolar = 0;
    for (u32 i = 0; i < dest->numSource; i++) {
        const CTRL_SOURCE* src = &dest->source[i];
        u8 c = src->midiCtrl;
        if (c == MIDI_CTRL_PITCHBEND || c == MIDI_CTRL_MODULATION || c == MIDI_CTRL_PAN || c == MIDI_CTRL_LFO1 ||
            c == MIDI_CTRL_LFO2 || c == MIDI_CTRL_SURPAN || c == MIDI_CTRL_DOPPLER) {
            s32 v;
            if (c == MIDI_CTRL_LFO1) v = sv->lfo[0].value * 2;
            else if (c == MIDI_CTRL_LFO2) v = sv->lfo[1].value * 2;
            else v = (s32)inpGetMidiCtrl(c, sv->midi, sv->midiSet) - 0x2000;
            v = ClampBipolar((v * src->scale) >> 8);
            if (src->combine == 0)
                bipolar = v;
            else if (src->combine == 1)
                bipolar = ClampBipolar(v + (s32)value - 0x2000);
            else if (src->combine == 2)
                bipolar = ClampBipolar((((s32)value - 0x2000) * v) >> 13);
            value = bipolar + 0x2000;
        } else {
            s32 v = ((s32)inpGetMidiCtrl(c, sv->midi, sv->midiSet) * src->scale) >> 8;
            if (v > 0x3fff) v = 0x3fff;
            if (src->combine == 0) {
                value = v;
            } else if (src->combine == 1) {
                value += v;
                if (value > 0x3fff) value = 0x3fff;
            } else if (src->combine == 2) {
                value = (value * (u32)v) >> 14;
                if (value > 0x3fff) value = 0x3fff;
            }
        }
    }
    return (u16)value;
}
RE_HOOK(0x004FCD60, inpGetExCtrlValue);

u16 __fastcall inpGetVolume(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_VOLUME]);
}
RE_HOOK(0x004FCD50, inpGetVolume);

u16 __fastcall inpGetPanning(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_PAN]);
}
RE_HOOK(0x004FCEE0, inpGetPanning);

u16 __fastcall inpGetSurPanning(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_SURPAN]);
}
RE_HOOK(0x004FCEF0, inpGetSurPanning);

u16 __fastcall inpGetPitchBend(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_PITCHBEND]);
}
RE_HOOK(0x004FCF00, inpGetPitchBend);

u16 __fastcall inpGetDoppler(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_DOPPLER]);
}
RE_HOOK(0x004FCF10, inpGetDoppler);

u16 __fastcall inpGetModulation(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_MODULATION]);
}
RE_HOOK(0x004FCF20, inpGetModulation);

u16 __fastcall inpGetPedal(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_PEDAL]);
}
RE_HOOK(0x004FCF30, inpGetPedal);

u16 __fastcall inpGetPortamento(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_PORTAMENTO]);
}
RE_HOOK(0x004FCF40, inpGetPortamento);

u16 __fastcall inpGetReverb(SYNTH_VOICE* sv)
{
    return inpGetExCtrlValue(sv, &sv->ctrlDest[CTRL_DEST_REVERB]);
}
RE_HOOK(0x004FCF50, inpGetReverb);

// Controller numbers as sound macros count them.
u8 __fastcall macTranslateCtrl(u8 ctrl)
{
    switch (ctrl) {
    case 0x80: return MIDI_CTRL_PITCHBEND;
    case 0x81: return 0x82;
    case 0x82: return MIDI_CTRL_LFO1;
    case 0x83: return MIDI_CTRL_LFO2;
    case 0x84: return MIDI_CTRL_SURPAN;
    case 0x85: return MIDI_CTRL_DOPPLER;
    default:   return ctrl;
    }
}
RE_HOOK(0x004FCF60, macTranslateCtrl);

u32 __fastcall macGetCtrlValue(SYNTH_VOICE* sv, u8 ctrl)
{
    u8 t = macTranslateCtrl(ctrl);
    if (t == MIDI_CTRL_LFO1) return (u16)(sv->lfo[0].value + 0x1000) * 2;
    if (t == MIDI_CTRL_LFO2) return (u16)(sv->lfo[1].value + 0x1000) * 2;
    if (sv->midi == 0xff) return 0;
    return inpGetMidiCtrl(ctrl, sv->midi, sv->midiSet);     // Quirk: the number before translation
}
RE_HOOK(0x004FCFB0, macGetCtrlValue);

void __fastcall macSetCtrl(SYNTH_VOICE* sv, u8 ctrl, s16 value)
{
    u32 v = value < 0 ? 0 : (value > 0x3fff ? 0x3fff : value);
    u8 t = macTranslateCtrl(ctrl);
    if (t != MIDI_CTRL_LFO1 && t != MIDI_CTRL_LFO2 && sv->midi != 0xff)
        inpSetMidiCtrl14(ctrl, sv->midi, sv->midiSet, v);
}
RE_HOOK(0x004FD010, macSetCtrl);
