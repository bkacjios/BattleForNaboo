// MusyX hw layer (0x004F5310-0x004F5370 the lock, 0x004F8FA0-0x004F93F0): library lock, start-up of the output and
// the voice interface the synth uses. The voice functions pass on to the hwd layer (hwd.c).
//
// The lock is a semaphore that the mixer thread also takes, nested by a counter which a critical section guards.
#include "re/hook.h"
#include "musyx/lib.h"

#include <string.h>
#include <windows.h>

RE_VAR(0x0055F81C, CRITICAL_SECTION, g_hwCritSec);
RE_VAR_DEF(0x0055F81C, 0x18, CRITICAL_SECTION, g_hwCritSec);    // 40 bytes in 64-bit Windows
RE_VAR(0x0055F000, HANDLE, g_dsMixSemaphore);
#define g_hwLockDepth    RE_GLOBAL(0x0055F858, u32)
#define g_hwRate         RE_GLOBAL(0x00628900, u32)
#define g_hwStereo       RE_GLOBAL(0x00628904, u8)
#define g_hwBits         RE_GLOBAL(0x00628905, u8)
#define g_hwDeviceName   RE_ARRAY(0x00628906, char)
#define g_hwVersion      RE_ARRAY(0x00628A06, char)          // [32]
#define g_hwVersionText  RE_ARRAY(0x00533604, const char)    // "DirectSound, V2.2 (Jan 19 2001)"
#define g_dsSuspended    RE_GLOBAL(0x00628B3C, u8)

// ---------------------------------------------------------------- lock

void __cdecl hwInitCriticalSection(void)
{
    InitializeCriticalSection(&g_hwCritSec);
}
RE_HOOK(0x004F5310, hwInitCriticalSection);

void __cdecl hwDeleteCriticalSection(void)
{
    DeleteCriticalSection(&g_hwCritSec);
}
RE_HOOK(0x004F5320, hwDeleteCriticalSection);

void __cdecl hwDisableIrq(void)
{
    EnterCriticalSection(&g_hwCritSec);
    if (g_hwLockDepth == 0)
        WaitForSingleObject(g_dsMixSemaphore, INFINITE);
    g_hwLockDepth++;
    LeaveCriticalSection(&g_hwCritSec);
}
RE_HOOK(0x004F5330, hwDisableIrq);

void __cdecl hwEnableIrq(void)
{
    EnterCriticalSection(&g_hwCritSec);
    if (--g_hwLockDepth == 0)
        ReleaseSemaphore(g_dsMixSemaphore, 1, NULL);
    LeaveCriticalSection(&g_hwCritSec);
}
RE_HOOK(0x004F5370, hwEnableIrq);

// ---------------------------------------------------------------- mix tick and start-up

// Everything the library does between two mix calls.
void __cdecl sndTick(void)
{
    s3dHandle();
    streamFixGuards();
    seqHandle();
    synthHandleVoices();
    streamHandle();
}
RE_HOOK(0x004F8FB0, sndTick);

// Opens DirectSound (which may change the rate), then sets the mixer up. Returns 0 on success.
u8 __fastcall hwInit(void* hwnd, u32* rate, u32 voices, u32 unused, u32 auxEnable, u32 flags)
{
    u8 bits = 0x10, stereo = 1;
    u32 bufferFrames;
    g_hwActive = 0;
    u8 result = ds_InitDirectSound(hwnd, rate, &stereo, &bits, &bufferFrames, g_hwDeviceName, flags);
    if (result == 0)
        result = hwSetup(*rate, stereo, bits, bufferFrames, voices, unused, auxEnable, flags);
    return result;
}
RE_HOOK(0x004F8FD0, hwInit);

u8 __fastcall hwSetup(u32 rate, u8 stereo, u32 bits, u32 bufferFrames, u32 voices, u32 unused, u32 auxEnable, u32 flags)
{
    // One 1/60 s of samples in blocks of 192, rounded down to a multiple of 16. The double division is the
    // original's; its result can differ from n * 192 by the rounding.
    double r = rate;
    s64 blocks = (s64)(r * 0.016666668f * 0.0052083335f + 0.5f);
    double size = (double)(u32)((u32)blocks * 192);
    g_salChunkInit = (u32)(s64)(r / (r / size)) & ~0xfu;

    u32 format = (u8)bits == 0x10 ? 0x11 : 8;
    u8 result = hwdInit((u16)voices, rate, format, unused, bufferFrames, auxEnable, flags);
    if (result == 0) {
        g_hwRate = rate;
        g_hwBits = (u8)bits;
        g_hwStereo = stereo;
        g_hwActive = 1;
        memcpy(g_hwVersion, g_hwVersionText, 32);
    }
    return result;
}
RE_HOOK(0x004F9050, hwSetup);

// As hwInit with the DirectSound object already open.
u8 __fastcall hwReinit(u32* rate, u16 voices, u32 auxEnable, u32 flags)
{
    u8 bits = 0x10, stereo = 1;
    u32 bufferFrames;
    u8 result = ds_CreateBuffers(rate, &stereo, &bits, &bufferFrames, g_hwDeviceName, flags);
    if (result == 0)
        result = hwSetup(*rate, stereo, bits, bufferFrames, voices, 1, auxEnable, flags);
    return result;
}
RE_HOOK(0x004F9130, hwReinit);

void __cdecl hwExit(void)
{
    g_hwActive = 0;
    ds_Shutdown();
    hwdExit();
}
RE_HOOK(0x004F91A0, hwExit);

// Releases the buffers and keeps DirectSound open.
void __cdecl hwSuspendExit(void)
{
    ds_ReleaseBuffers();
    hwdExit();
}
RE_HOOK(0x004F91C0, hwSuspendExit);

// ---------------------------------------------------------------- voices

u8 __fastcall hwIsActive(u8 v)
{
    return hwdIsActive(v);
}
RE_HOOK(0x004F91D0, hwIsActive);

void __fastcall hwInitSamplePlayback(u8 v, u32 unused, const SND_SAMPLE_INFO* info, u8 resetADSR)
{
    (void)unused;
    hwdSetupSample(v, info, resetADSR);
}
RE_HOOK(0x004F91F0, hwInitSamplePlayback);

// Sets the release to 17 ms, and with keyOffNow starts it.
void __fastcall hwFastRelease(u8 v, u8 keyOffNow)
{
    hwdSetRelease(v, 0x11);
    if (keyOffNow)
        hwdBreak(v);
}
RE_HOOK(0x004F9210, hwFastRelease);

void __fastcall hwBreak(u8 v)
{
    hwdStop(v);
}
RE_HOOK(0x004F9240, hwBreak);

void __fastcall hwSetADSR(u8 v, const u16* adsr)
{
    hwdSetADSR(v, adsr);
}
RE_HOOK(0x004F9250, hwSetADSR);

void __fastcall hwStart(u8 v)
{
    hwdStart(v);
}
RE_HOOK(0x004F9260, hwStart);

void __fastcall hwKeyOff(u8 v)
{
    hwdKeyOff(v);
}
RE_HOOK(0x004F9270, hwKeyOff);

void __fastcall hwSetPitch(u8 v, u16 pitch)
{
    hwdSetPitch(v, pitch);
}
RE_HOOK(0x004F9280, hwSetPitch);

void __fastcall hwSetVolume(u8 v, u32 vol, u32 pan, u32 span, u32 auxVol)
{
    hwdSetVolume(v, vol, pan, span, auxVol);
}
RE_HOOK(0x004F9290, hwSetVolume);

void __fastcall hwStopIfActive(u8 v)
{
    if (hwdIsActive(v)) {
        hwdSetRelease(v, 0x11);
        hwdBreak(v);
    }
}
RE_HOOK(0x004F92A0, hwStopIfActive);

void __fastcall hwOff(u8 v)
{
    hwdOff(v);
}
RE_HOOK(0x004F92D0, hwOff);

void __fastcall hwSetReverb(u32 unused, const SAL_REVERB* reverb)
{
    (void)unused;
    hwdSetReverb(reverb);
}
RE_HOOK(0x004F92E0, hwSetReverb);

void __cdecl hwDisableReverb(void)
{
    hwdDisableReverb();
}
RE_HOOK(0x004F92F0, hwDisableReverb);

u32 __fastcall hwGetPos(u8 v)
{
    return hwdGetPos(v);
}
RE_HOOK(0x004F9360, hwGetPos);

// Empty on this platform: the mixer reads the buffer directly.
void __fastcall hwFlushStream(s16* buf, u32 n)
{
    (void)buf;
    (void)n;
}
RE_HOOK(0x004F9370, hwFlushStream);

// The 4 samples past the end of a looping buffer repeat its start.
void __fastcall hwCopyLoopGuard(s16* buf, u32 numSamples)
{
    for (s32 i = 0; i < 4; i++)
        buf[numSamples + i] = buf[i];
}
RE_HOOK(0x004F9380, hwCopyLoopGuard);

void __fastcall hwSetSuspended(u8 suspended)
{
    g_dsSuspended = suspended;
}
RE_HOOK(0x004F93C0, hwSetSuspended);

// Playback frequency to 4.12 pitch at the output rate, rounded.
u32 __cdecl hwFreqToPitch(u32 freq)
{
    u64 n = (u64)freq << 13;
#if defined(__i386__) || defined(__x86_64__)
    u32 q;
    __asm__("divl %4" : "=a"(q), "=d"(freq) : "a"((u32)n), "d"((u32)(n >> 32)), "rm"(g_synthOutputRate) : "cc");
#else
    u32 q = (u32)(n / g_synthOutputRate);
#endif
    return (q + 1) >> 1;
}
RE_HOOK(0x004F93D0, hwFreqToPitch);

// Sample memory transfers of other platforms; on PC samples are played from where they are.
void __cdecl hwSyncSampleMemory(void)
{
}
RE_HOOK(0x004F93F0, hwSyncSampleMemory);

void __fastcall hwSaveSample(void** header, void** addr)
{
    (void)header;
    (void)addr;
}
RE_HOOK(0x004F9400, hwSaveSample);

void __fastcall hwRemoveSample(void* header, void* addr)
{
    (void)header;
    (void)addr;
}
RE_HOOK(0x004F9410, hwRemoveSample);

// Called after all voices were updated.
void __cdecl hwFrameDone(void)
{
}
RE_HOOK(0x004F9420, hwFrameDone);

// ---------------------------------------------------------------- studios (nothing to do on the PC)

u8 __cdecl hwIsBusy(void) { return 0; }
RE_HOOK(0x004F91E0, hwIsBusy);

void __fastcall hwActivateStudio(u8 studio, u8 isMaster) { (void)studio; (void)isMaster; }
RE_HOOK(0x004F9300, hwActivateStudio);

void __fastcall hwSetStudioVolume(u8 studio, u8 vol) { (void)studio; (void)vol; }
RE_HOOK(0x004F9310, hwSetStudioVolume);

void __fastcall hwDeactivateStudio(u8 studio) { (void)studio; }
RE_HOOK(0x004F9320, hwDeactivateStudio);

void __fastcall hwSetVoiceStudio(u8 v, u8 studio) { (void)v; (void)studio; }
RE_HOOK(0x004F9330, hwSetVoiceStudio);

u8 __fastcall hwAddStudioInput(u8 studio, SND_STUDIO_INPUT* input) { (void)studio; (void)input; return 1; }
RE_HOOK(0x004F9340, hwAddStudioInput);

u8 __fastcall hwRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input) { (void)studio; (void)input; return 1; }
RE_HOOK(0x004F9350, hwRemoveStudioInput);

void* __fastcall hwTransAddr(void* samples) { return samples; }
RE_HOOK(0x004F93B0, hwTransAddr);
