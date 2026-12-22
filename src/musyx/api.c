// MusyX public calls on global state, volumes and studios.
#include "musyx/lib.h"

u16 __fastcall sndGetGlobalVar(u32 num)
{
    return g_synthGlobalVars[num & 0xf];
}
RE_HOOK(0x004F5700, sndGetGlobalVar);

// Returns the old value.
u16 __fastcall sndSetGlobalVar(u8 num, u16 value)
{
    u32 i = num & 0xf;
    hwDisableIrq();
    u16 old = g_synthGlobalVars[i];
    g_synthGlobalVars[i] = value;
    hwEnableIrq();
    return old;
}
RE_HOOK(0x004F5710, sndSetGlobalVar);

void __cdecl sndSilence(void)
{
    if (!g_sndActive) return;
    hwDisableIrq();
    seqStopAll();
    s3dRemoveAllEmitters();
    synthKillAllVoices(0);
    hwEnableIrq();
}
RE_HOOK(0x004F5750, sndSilence);

// 1 when no voice is sounding (and when the library is not running).
u8 __cdecl sndIsIdle(void)
{
    u8 busy = 0;
    if (g_sndActive) {
        g_voiceAllocDisabled = 1;
        if (!hwIsBusy()) {
            for (u32 v = 0; v < g_synthNumVoices; v++)
                busy |= hwIsActive((u8)v);
        } else {
            busy = 1;
        }
        g_voiceAllocDisabled = 0;
    }
    return !busy;
}
RE_HOOK(0x004F5780, sndIsIdle);

void __fastcall sndVolume2(u8 vol, u16 timeMs, u8 group)
{
    if (!g_sndActive) return;
    hwDisableIrq();
    synthVolume2(vol, timeMs, group);
    hwEnableIrq();
}
RE_HOOK(0x004F5840, sndVolume2);

void __fastcall sndVolume(u8 vol, u16 timeMs, u8 group)
{
    if (!g_sndActive) return;
    hwDisableIrq();
    synthVolume(vol, timeMs, group, 0, 0);
    hwEnableIrq();
}
RE_HOOK(0x004F5870, sndVolume);

// Fades the two master groups, 0x15 (music) and 0x16 (effects).
void __fastcall sndMasterVolume(u8 vol, u16 timeMs, u8 music, u8 fx)
{
    if (!g_sndActive) return;
    hwDisableIrq();
    if (music) synthVolume(vol, timeMs, 0x15, 0, 0);
    if (fx) synthVolume(vol, timeMs, 0x16, 0, 0);
    hwEnableIrq();
}
RE_HOOK(0x004F58A0, sndMasterVolume);

void __fastcall sndOutputMode(u8 mono)
{
    g_synthMono = mono;
}
RE_HOOK(0x004F58F0, sndOutputMode);

// ---------------------------------------------------------------- reverb and studios

void __fastcall synthSetReverb(u32 unused, const SAL_REVERB* reverb)
{
    hwSetReverb(unused, reverb);
}
RE_HOOK(0x004F5900, synthSetReverb);

void __fastcall sndSetReverb(u32 unused, const SAL_REVERB* reverb)
{
    if (g_sndActive) hwSetReverb(unused, reverb);
}
RE_HOOK(0x004F5910, sndSetReverb);

void __cdecl synthDisableReverb(void)
{
    hwDisableReverb();
}
RE_HOOK(0x004F5920, synthDisableReverb);

void __fastcall sndDisableReverb(u8 studio)
{
    (void)studio;
    if (!g_sndActive) return;
    hwDisableIrq();
    synthDisableReverb();
    hwEnableIrq();
}
RE_HOOK(0x004F5930, sndDisableReverb);

void __fastcall synthActivateStudio(u8 studio, u8 isMaster)
{
    hwActivateStudio(studio, isMaster);
}
RE_HOOK(0x004F5950, synthActivateStudio);

// Studio 0 is always active.
void __fastcall sndActivateStudio(u8 studio, u8 isMaster)
{
    if (!studio) return;
    hwDisableIrq();
    synthActivateStudio(studio, isMaster);
    hwEnableIrq();
}
RE_HOOK(0x004F5960, sndActivateStudio);

// Stops every voice that plays into the studio.
void __fastcall synthDeactivateStudio(u8 studio)
{
    for (u32 v = 0; v < g_synthNumVoices; v++) {
        SYNTH_VOICE* sv = &g_synthVoice[v];
        if (sv->studio != studio) continue;
        if (sv->vid != 0xffffffff) synthKillVoicesByVid(sv->vidList->vid);
        else if (hwIsActive((u8)v)) hwOff((u8)v);
    }
    hwDeactivateStudio(studio);
}
RE_HOOK(0x004F5990, synthDeactivateStudio);

void __fastcall sndDeactivateStudio(u8 studio)
{
    if (!studio) return;
    hwDisableIrq();
    synthDeactivateStudio(studio);
    hwEnableIrq();
}
RE_HOOK(0x004F59F0, sndDeactivateStudio);

void __fastcall synthSetStudioVolume(u8 studio, u8 vol)
{
    hwSetStudioVolume(studio, vol);
}
RE_HOOK(0x004F5A10, synthSetStudioVolume);

void __fastcall sndSetStudioVolume(u8 studio, u8 vol)
{
    if (!studio) return;
    hwDisableIrq();
    synthSetStudioVolume(studio, vol);
    hwEnableIrq();
}
RE_HOOK(0x004F5A20, sndSetStudioVolume);

u8 __fastcall synthAddStudioInput(u8 studio, SND_STUDIO_INPUT* input)
{
    return hwAddStudioInput(studio, input);
}
RE_HOOK(0x004F5A50, synthAddStudioInput);

u8 __fastcall sndAddStudioInput(u8 studio, SND_STUDIO_INPUT* input)
{
    hwDisableIrq();
    u8 r = synthAddStudioInput(studio, input);
    hwEnableIrq();
    return r;
}
RE_HOOK(0x004F5A60, sndAddStudioInput);

u8 __fastcall synthRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input)
{
    return hwRemoveStudioInput(studio, input);
}
RE_HOOK(0x004F5A80, synthRemoveStudioInput);

u8 __fastcall sndRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input)
{
    hwDisableIrq();
    u8 r = synthRemoveStudioInput(studio, input);
    hwEnableIrq();
    return r;
}
RE_HOOK(0x004F5A90, sndRemoveStudioInput);
