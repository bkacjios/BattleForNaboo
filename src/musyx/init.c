// MusyX library start-up and shut-down (0x004F3FF0-0x004F4160).
#include "re/hook.h"
#include "musyx/lib.h"

#define g_synthMaxMusicVoices RE_GLOBAL(0x00628B10, u8)
#define g_synthMaxSfxVoices   RE_GLOBAL(0x00620022, u8)
#define g_voiceAllocDisabled  RE_GLOBAL(0x00628B08, u8)

// Resets every module and marks the library active.
s32 __fastcall synthInitAll(u32 rate)
{
    dataInit();
    sndResetState();
    seqInit();
    g_voiceAllocDisabled = 0;
    synthInit(rate);
    streamInit();
    s3dInit();
    g_sndActive = 1;
    return 0;
}
RE_HOOK(0x004F4060, synthInitAll);

// Voices are clamped to 64. Opens DirectSound (which may change the rate), then synthInitAll. 0 = success.
s32 __fastcall sndInit(u32 rate, u8 voices, u8 musicVoices, u8 sfxVoices, u32 unused, u16 auxEnable, u32 quality,
                       void* hwnd)
{
    g_sndActive = 0;
    if (voices > 0x40)
        voices = 0x40;
    g_synthMaxSfxVoices = sfxVoices;
    g_synthMaxMusicVoices = musicVoices;
    g_synthNumVoices = voices;
    u32 r = rate;
    s32 err = hwInit(hwnd, &r, voices, unused, auxEnable, quality);
    if (err == 0)
        err = synthInitAll(r);
    return err;
}
RE_HOOK(0x004F3FF0, sndInit);

// As sndInit, using the DirectSound object already open.
s32 __fastcall sndReinit(u32 rate, u8 voices, u8 musicVoices, u8 sfxVoices, u16 auxEnable, u32 quality)
{
    g_sndActive = 0;
    if (voices > 0x40)
        voices = 0x40;
    g_synthMaxSfxVoices = sfxVoices;
    g_synthMaxMusicVoices = musicVoices;
    g_synthNumVoices = voices;
    u32 r = rate;
    s32 err = hwReinit(&r, voices, auxEnable, quality);
    if (err == 0)
        err = synthInitAll(r);
    return err;
}
RE_HOOK(0x004F40A0, sndReinit);

void __cdecl sndQuit(void)
{
    if (!g_sndActive)
        return;
    hwExit();
    s3dExit();
    g_sndActive = 0;
}
RE_HOOK(0x004F4100, sndQuit);

void __cdecl sndQuitKeepDevice(void)
{
    if (!g_sndActive)
        return;
    hwSuspendExit();
    s3dExit();
    g_sndActive = 0;
}
RE_HOOK(0x004F4120, sndQuitKeepDevice);

void __fastcall sndSetSuspended(u8 suspended)
{
    if (g_sndActive)
        hwSetSuspended(suspended);
}
RE_HOOK(0x004F4150, sndSetSuspended);
