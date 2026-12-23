// MusyX's DirectSound output (0x004F44A0-0x004F5310). A looping secondary buffer (or the primary buffer itself) is
// filled from a mirror buffer. A thread (every period, with a catch-up of the game's timer hook) or a multimedia
// timer calls ds_MixTick, which runs the library's per-chunk handlers and the mixer for what the device has played.
//
// The flags of sndInit: bits 0-1 mix quality (sal.c), 0x10000 pump thread instead of the multimedia timer and
// latency from bits 28-31, 0x20000 write into the primary buffer (exclusive cooperative level).
#include "re/hook.h"
#include "musyx/lib.h"
#include "dx_glue/windowed.h"

#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <string.h>

RE_VAR(0x0055E400, void* P32, g_dsLockPtr1);
RE_VAR_DEF(0x0055E400, 4, void* P32, g_dsLockPtr1);
RE_VAR(0x0055E404, void* P32, g_dsLockPtr2);
RE_VAR_DEF(0x0055E404, 4, void* P32, g_dsLockPtr2);
#define g_dsDevices          RE_ARRAY(0x0055E408, DS_DEVICE_ENTRY)    // [8]
#define g_dsTimerHookMs      RE_GLOBAL(0x0055ECA8, u32)               // towards the next call of g_halTimerHook
#define g_dsWaveFormat       RE_GLOBAL(0x0055ECAC, WAVEFORMATEX)
#define g_dsLockBytes1       RE_GLOBAL(0x0055ECC0, u32)
#define g_dsLockBytes2       RE_GLOBAL(0x0055ECC4, u32)
#define g_dsIsNT4            RE_GLOBAL(0x0055ECC8, u8)
RE_VAR(0x0055F000, HANDLE P32, g_dsMixSemaphore);
RE_VAR_DEF(0x0055F000, 4, HANDLE P32, g_dsMixSemaphore);
RE_VAR(0x0055F400, IDirectSoundBuffer* P32, g_dsPrimary);
RE_VAR_DEF(0x0055F400, 4, IDirectSoundBuffer* P32, g_dsPrimary);
#define g_dsFpuControlWord   RE_GLOBAL(0x0055F404, u32)
RE_VAR(0x0055F408, IDirectSound* P32, g_dsDevice);
RE_VAR_DEF(0x0055F408, 4, IDirectSound* P32, g_dsDevice);
#define g_dsDeviceCount      RE_GLOBAL(0x0055F40C, u16)
#define g_dsFrameBytes       RE_GLOBAL(0x0055F410, u32)
#define g_dsWriteCursor      RE_GLOBAL(0x0055F414, u32)
RE_VAR(0x0055F800, IDirectSoundBuffer* P32, g_dsSecondary);
RE_VAR_DEF(0x0055F800, 4, IDirectSoundBuffer* P32, g_dsSecondary);
RE_VAR(0x0055F804, u8* P32, g_dsMixBuffer);
RE_VAR_DEF(0x0055F804, 4, u8* P32, g_dsMixBuffer);
#define g_dsSecondaryCaps    RE_GLOBAL(0x0055F808, DSBCAPS)
#define g_dsUsePrimary       RE_GLOBAL(0x0055F834, u8)
#define g_dsSelectedDevice   RE_GLOBAL(0x0055F836, u16)
#define g_dsTimerId          RE_GLOBAL(0x0055F838, u32)
#define g_dsPeriodMs         RE_GLOBAL(0x0055F83C, u32)
#define g_dsUseThread        RE_GLOBAL(0x0055F840, u8)
#define g_dsTimerNeedsFpu    RE_GLOBAL(0x0055F841, u8)
RE_VAR(0x0055F844, HANDLE P32, g_dsReentryGuard);
RE_VAR_DEF(0x0055F844, 4, HANDLE P32, g_dsReentryGuard);
RE_VAR(0x0055F848, HANDLE P32, g_dsThread);
RE_VAR_DEF(0x0055F848, 4, HANDLE P32, g_dsThread);
#define g_dsThreadId         RE_GLOBAL(0x0055F84C, DWORD)
#define g_dsWriteAheadBytes  RE_GLOBAL(0x0055F854, u32)
#define g_salChunkInit       RE_GLOBAL(0x00621744, u32)
#define g_dsSuspended        RE_GLOBAL(0x00628B3C, u8)
RE_VAR(0x00628B38, void* P32, g_halTimerHook);
RE_VAR_DEF(0x00628B38, 4, void* P32, g_halTimerHook);
#define g_dsLatencyTable     RE_ARRAY(0x00533588, u8)        // ms, indexed by flags >> 28

// The exe's import thunks of DSOUND and import slots of WINMM.
RE_FUNC(0x005111FA, HRESULT, __stdcall, game_DirectSoundCreate, (GUID* guid, IDirectSound* P32* ds, void* outer));
RE_FUNC(0x00511200, HRESULT, __stdcall, game_DirectSoundEnumerateA, (LPDSENUMCALLBACKA cb, void* ctx));
#ifdef RE_SDL
#include "sdl/sound.h"
#undef game_DirectSoundCreate
#undef game_DirectSoundEnumerateA
#define game_DirectSoundCreate sdl_DirectSoundCreate
#define game_DirectSoundEnumerateA sdl_DirectSoundEnumerateA
#endif
typedef u32(__stdcall* TimeFn1)(u32);
typedef u32(__stdcall* TimeSetEventFn)(u32 delay, u32 resolution, void* proc, u32 user, u32 event);
#define game_timeKillEvent   RE_GLOBAL(0x0062B834, TimeFn1 P32)
#define game_timeBeginPeriod RE_GLOBAL(0x0062B83C, TimeFn1 P32)
#define game_timeSetEvent    RE_GLOBAL(0x0062B840, TimeSetEventFn P32)
#define game_timeEndPeriod   RE_GLOBAL(0x0062B844, TimeFn1 P32)

// Restores a lost buffer, starts or stops it for the suspend flag, and works out how many bytes the mixer must
// produce to stay the write-ahead in front of the device's write cursor. Returns 1 when there is something to mix.
u8 __fastcall ds_GetWritableBytes(void* P32* outMixBuffer, u32* outBytes)
{
    DWORD status;
    IDirectSoundBuffer_GetStatus(g_dsSecondary, &status);
    if ((status & DSBSTATUS_BUFFERLOST) && IDirectSoundBuffer_Restore(g_dsSecondary) != 0)
        return 0;
    IDirectSoundBuffer_GetStatus(g_dsSecondary, &status);
    if (!(status & DSBSTATUS_PLAYING)) {
        if (g_dsSuspended)
            return 0;
        IDirectSoundBuffer_Play(g_dsSecondary, 0, 0, DSBPLAY_LOOPING);
        g_dsWriteCursor = 0;
    } else if (g_dsSuspended) {
        IDirectSoundBuffer_Stop(g_dsSecondary);
        return 0;
    }

    DWORD play, write;
    if (IDirectSoundBuffer_GetCurrentPosition(g_dsSecondary, &play, &write) != 0)
        return 0;
    u32 target = (g_dsWriteAheadBytes + write) % g_dsSecondaryCaps.dwBufferBytes;
    u32 wc = g_dsWriteCursor;
    s32 n = wc < target ? (s32)(target - wc) : (s32)(target - wc + g_dsSecondaryCaps.dwBufferBytes);
    if (n <= 0)
        return 0;
    s32 block = g_dsWaveFormat.nBlockAlign;
    s32 bytes = (s32)(((u32)(n / block + 0xf) & ~0xfu) * (u32)block);
    // Half the buffer or more: give up and restart at the play cursor.
    if (bytes >= (s32)g_dsSecondaryCaps.dwBufferBytes / 2) {
        g_dsWriteCursor = play;
        return 0;
    }
    *outMixBuffer = g_dsMixBuffer;
    *outBytes = (u32)bytes;
    return 1;
}
RE_HOOK(0x004F44A0, ds_GetWritableBytes);

void __cdecl ds_CopyDwords(void* dst, const void* src, u32 bytes)
{
    u32* d = dst;
    const u32* s = src;
    for (u32 n = bytes >> 2; n != 0; n--)
        *d++ = *s++;
}
RE_HOOK(0x004F46E0, ds_CopyDwords);

// Copies from the mirror buffer into the DirectSound buffer at the write cursor.
u8 __fastcall ds_CommitMix(u32 bytes)
{
    if (bytes == 0)
        return 0;
    if (IDirectSoundBuffer_Lock(g_dsSecondary, g_dsWriteCursor, bytes, &g_dsLockPtr1, (DWORD*)&g_dsLockBytes1, &g_dsLockPtr2,
                                (DWORD*)&g_dsLockBytes2, 0) != 0)
        return 0;
    g_dsWriteCursor = (g_dsWriteCursor + bytes) % g_dsSecondaryCaps.dwBufferBytes;
    if (g_dsLockBytes1 != 0)
        ds_CopyDwords(g_dsLockPtr1, g_dsMixBuffer, g_dsLockBytes1);
    if (g_dsLockBytes2 != 0)
        ds_CopyDwords(g_dsLockPtr2, g_dsMixBuffer + g_dsLockBytes1, g_dsLockBytes2);
    return IDirectSoundBuffer_Unlock(g_dsSecondary, g_dsLockPtr1, g_dsLockBytes1, g_dsLockPtr2, g_dsLockBytes2) == 0;
}
RE_HOOK(0x004F4600, ds_CommitMix);

// Single precision, for the mixing thread.
void __cdecl ds_InitThreadFPU(void)
{
    u16 cw;
    __asm__ volatile("finit\n\tfnstcw %0\n\tfwait" : "=m"(cw));
    g_dsFpuControlWord = ((g_dsFpuControlWord & 0xffff0000u) | cw) & 0xfffffcff;
    __asm__ volatile("fldcw %0\n\tfwait" : : "m"(*(u16*)&g_dsFpuControlWord));
}
RE_HOOK(0x004F4840, ds_InitThreadFPU);

// One pump wake: mixes what has been played, a chunk at a time.
void __cdecl ds_MixTick(void)
{
    if (!g_hwActive || !g_sndActive)
        return;
    void* P32 mixBuffer;
    u32 bytes;
    if (!ds_GetWritableBytes(&mixBuffer, &bytes))
        return;
    u32 frames = bytes / g_dsFrameBytes;
    u32 done = 0;
    if (frames >= g_salChunkInit) {
        do {
            sndTick();
            hwdMix(g_salChunkInit, (s16*)((u8*)mixBuffer + done));
            done += g_salChunkInit * g_dsFrameBytes;
            frames -= g_salChunkInit;
        } while (frames >= g_salChunkInit);
    }
    ds_CommitMix(done);
}
RE_HOOK(0x004F4870, ds_MixTick);

// The pump thread. Sleeps in 5 ms steps until a period has passed, calls g_halTimerHook once per 20 ms that went
// by, then mixes. Never ends (ds_StopThread terminates it).
DWORD __stdcall ds_ThreadProc(void* param)
{
    (void)param;
    SetThreadPriority(g_dsThread, THREAD_PRIORITY_TIME_CRITICAL);
    ds_InitThreadFPU();
    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    u32 period = (u32)(s64)((double)g_dsPeriodMs * 0.001f * (s32)freq.LowPart);
    QueryPerformanceCounter(&last);
    for (;;) {
        u32 elapsed;
        do {
            Sleep(5);
            QueryPerformanceCounter(&now);
        } while (now.LowPart - last.LowPart < period);
        elapsed = now.LowPart - last.LowPart;
        QueryPerformanceCounter(&last);
        WaitForSingleObject(g_dsReentryGuard, INFINITE);
        if (g_halTimerHook != NULL) {
            // the product is negative, the subtraction adds the elapsed ms
            u32 ms = g_dsTimerHookMs -
                     (u32)(s64)((double)elapsed * -1000.0f / (s32)freq.LowPart);
            if (ms >= 20) {
                u32 count = ms / 20;
                do {
                    ((void(__cdecl*)(void))g_halTimerHook)();
                    ms -= 20;
                } while (--count);
            }
            g_dsTimerHookMs = ms;
        }
        WaitForSingleObject(g_dsMixSemaphore, INFINITE);
        ds_MixTick();
        ReleaseSemaphore(g_dsMixSemaphore, 1, NULL);
        ReleaseSemaphore(g_dsReentryGuard, 1, NULL);
    }
}
RE_HOOK(0x004F4700, ds_ThreadProc);

void __fastcall ds_StartThread(u32 periodMs, u32 bufferFrames, u32 rate)
{
    (void)bufferFrames;
    (void)rate;
    g_dsSuspended = 0;
    g_dsPeriodMs = periodMs;
    g_dsReentryGuard = CreateSemaphoreA(NULL, 1, 1, NULL);
    g_dsThread = CreateThread(NULL, 0, ds_ThreadProc, NULL, 0, &g_dsThreadId);
}
RE_HOOK(0x004F48F0, ds_StartThread);

void __cdecl ds_StopThread(void)
{
    TerminateThread(g_dsThread, 0);
    CloseHandle(g_dsThread);
    CloseHandle(g_dsReentryGuard);
}
RE_HOOK(0x004F4930, ds_StopThread);

// The multimedia timer callback (every g_dsPeriodMs). Calls g_halTimerHook about every 20 ms.
void __stdcall ds_TimerProc(u32 timerId, u32 msg, u32 user, u32 dw1, u32 dw2)
{
    (void)timerId;
    (void)msg;
    (void)user;
    (void)dw1;
    (void)dw2;
    if (WaitForSingleObject(g_dsReentryGuard, 0) != 0)
        return;
    if (g_halTimerHook != NULL) {
        g_dsTimerHookMs -= g_dsPeriodMs;
        if ((s32)g_dsTimerHookMs <= 0) {
            g_dsTimerHookMs = 20;
            ((void(__cdecl*)(void))g_halTimerHook)();
        }
    }
    WaitForSingleObject(g_dsMixSemaphore, INFINITE);
    if (g_dsTimerNeedsFpu) {
        ds_InitThreadFPU();
        g_dsTimerNeedsFpu = 0;
    }
    ds_MixTick();
    ReleaseSemaphore(g_dsMixSemaphore, 1, NULL);
    ReleaseSemaphore(g_dsReentryGuard, 1, NULL);
}
RE_HOOK(0x004F49F0, ds_TimerProc);

void __fastcall ds_StartTimer(u32 periodMs, u32 bufferFrames, u32 rate)
{
    (void)bufferFrames;
    (void)rate;
    g_dsSuspended = 0;
    g_dsReentryGuard = CreateSemaphoreA(NULL, 1, 1, NULL);
    g_dsPeriodMs = periodMs;
    g_dsTimerNeedsFpu = 1;
    game_timeBeginPeriod(periodMs);
    g_dsTimerId = game_timeSetEvent(g_dsPeriodMs, 0, (void*)ds_TimerProc, 0, TIME_PERIODIC);
}
RE_HOOK(0x004F4990, ds_StartTimer);

void __fastcall ds_StartPump(u32 periodMs, u32 bufferFrames, u32 rate, u8 useThread)
{
    g_dsUseThread = useThread;
    if (useThread)
        ds_StartThread(periodMs, bufferFrames, rate);
    else
        ds_StartTimer(periodMs, bufferFrames, rate);
}
RE_HOOK(0x004F4960, ds_StartPump);

void __cdecl ds_StopNotifyThread(void)
{
    if (g_dsUseThread) {
        ds_StopThread();
        return;
    }
    game_timeKillEvent(g_dsTimerId);
    game_timeEndPeriod(g_dsPeriodMs);
    CloseHandle(g_dsReentryGuard);
}
RE_HOOK(0x004F4A80, ds_StopNotifyThread);

// Debug output, empty in release.
void __fastcall ds_ReportError(const char* message, HRESULT hr)
{
    (void)message;
    (void)hr;
}
RE_HOOK(0x004F4ED0, ds_ReportError);

// Sets the primary format, creates the streaming buffer and its mirror, the write-ahead, the semaphore and the
// pump. Returns 0 = ok, 1 = DirectSound error, 3 = out of memory.
u8 __fastcall ds_CreateBuffers(u32* rate, u8* stereo, u8* bits, u32* outBufferFrames, char* outDeviceName,
                               u32 flags)
{
    u8 result = 1;
    g_dsWaveFormat.wFormatTag = WAVE_FORMAT_PCM;
    g_dsWaveFormat.nChannels = (*stereo != 0) + 1;
    g_dsWaveFormat.nSamplesPerSec = *rate;
    g_dsWaveFormat.nBlockAlign = (u16)(g_dsWaveFormat.nChannels * (*bits >> 3));
    g_dsWaveFormat.nAvgBytesPerSec = (u32)g_dsWaveFormat.nBlockAlign * *rate;
    g_dsWaveFormat.wBitsPerSample = *bits;
    g_dsWaveFormat.cbSize = 0;
    HRESULT hr = IDirectSoundBuffer_SetFormat(g_dsPrimary, &g_dsWaveFormat);
    if (hr != 0) {
        ds_ReportError("Could not set format of primary buffer", hr);
        return result;
    }

    if (!(flags & 0x20000)) {
        g_dsUsePrimary = 0;
        DSBUFFERDESC1 desc;
        memset(&desc, 0, sizeof desc);
        desc.dwSize = sizeof desc;
        desc.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_STICKYFOCUS | DSBCAPS_GETCURRENTPOSITION2;   // 0x14080
#ifdef RE_ENHANCEMENTS
        if (windowed_Enabled())                         // the game goes on without the focus
            desc.dwFlags ^= DSBCAPS_STICKYFOCUS | DSBCAPS_GLOBALFOCUS;
#endif
        desc.dwBufferBytes = ((u32)g_dsWaveFormat.nBlockAlign * *rate * 2 + 0xf) & ~0xfu;
        desc.lpwfxFormat = &g_dsWaveFormat;
        if (g_dsIsNT4)
            desc.dwBufferBytes *= 2;
        hr = IDirectSound_CreateSoundBuffer(g_dsDevice, (const DSBUFFERDESC*)&desc, &g_dsSecondary, NULL);
        if (hr != 0) {
            ds_ReportError("Could not create secondary buffer", hr);
            return result;
        }
    } else {
        g_dsUsePrimary = 1;
        g_dsSecondary = g_dsPrimary;
    }

    memset(&g_dsSecondaryCaps, 0, sizeof g_dsSecondaryCaps);
    g_dsSecondaryCaps.dwSize = sizeof g_dsSecondaryCaps;
    hr = IDirectSoundBuffer_GetCaps(g_dsSecondary, &g_dsSecondaryCaps);
    if (hr != 0) {
        ds_ReportError("Could not get caps of secondary buffer", hr);
        return result;
    }

    void* P32 p1;
    void* P32 p2;
    DWORD n1, n2;
    if (IDirectSoundBuffer_Lock(g_dsSecondary, 0, g_dsSecondaryCaps.dwBufferBytes, &p1, &n1, &p2, &n2, 0) == 0) {
        if (p1 != NULL)
            memset(p1, 0, n1);
        if (p2 != NULL)
            memset(p2, 0, n2);
        IDirectSoundBuffer_Unlock(g_dsSecondary, p1, n1, p2, n2);
    }

    g_dsMixBuffer = crt_malloc(g_dsSecondaryCaps.dwBufferBytes);
    if (g_dsMixBuffer == NULL)
        return 3;
    memset(g_dsMixBuffer, 0, g_dsSecondaryCaps.dwBufferBytes);

    u32 latencyMs, periodMs;
    if (flags & 0x10000) {
        latencyMs = g_dsLatencyTable[flags >> 28];
        periodMs = latencyMs >> 1;
        if (periodMs > 20)
            periodMs = 20;
    } else {
        latencyMs = 340;
        periodMs = 40;
    }
#ifdef RE_SDL
    // A block of 1/60 s, the thread's sleep and some reserve. The original needs more for the devices of its time.
    latencyMs = 45;
    periodMs = 10;
#endif
    g_dsWriteCursor = 0;
    g_dsWriteAheadBytes = (u32)(s64)((double)*rate * 0.001f * (s32)latencyMs) * g_dsWaveFormat.nBlockAlign;
    if (g_dsIsNT4)
        g_dsWriteAheadBytes *= 2;
    g_dsWriteAheadBytes = (g_dsWriteAheadBytes + 0xf) & ~0xfu;
    if (g_dsWriteAheadBytes > g_dsSecondaryCaps.dwBufferBytes)
        g_dsWriteAheadBytes = g_dsSecondaryCaps.dwBufferBytes;

    if (!g_dsUsePrimary)
        IDirectSoundBuffer_SetVolume(g_dsSecondary, 0);
    hwInitCriticalSection();
    g_dsMixSemaphore = CreateSemaphoreA(NULL, 1, 1, NULL);
    *outBufferFrames = g_dsSecondaryCaps.dwBufferBytes / g_dsWaveFormat.nBlockAlign;
    g_halTimerHook = NULL;
    g_dsTimerHookMs = 0;
    ds_StartPump(periodMs, *outBufferFrames, *rate, (flags >> 16) & 1);
    strcpy(outDeviceName, g_dsDevices[g_dsSelectedDevice].description);
    if (*stereo == 0)
        g_dsFrameBytes = *bits >> 3;
    else
        g_dsFrameBytes = *bits >> 2;
    return 0;
}
RE_HOOK(0x004F4AD0, ds_CreateBuffers);

// Adds a device to g_dsDevices; at most 8.
BOOL CALLBACK ds_EnumCallback(GUID* guid, const char* description, const char* module, void* context)
{
    (void)module;
    (void)context;
    DS_DEVICE_ENTRY* e = &g_dsDevices[g_dsDeviceCount];
    if (guid != NULL) {
        memcpy(e->guid, guid, 16);
        e->isDefault = 0;
    } else {
        e->isDefault = 1;
    }
    strcpy(e->description, description);
    g_dsDeviceCount++;
    return g_dsDeviceCount < 8;
}
RE_HOOK(0x004F5110, ds_EnumCallback);

// Tries the enumerated devices in order until one works. Returns 0 on success.
u8 __fastcall ds_InitDirectSound(void* hwnd, u32* rate, u8* stereo, u8* bits, u32* outBufferFrames,
                                 char* outDeviceName, u32 flags)
{
    u8 result = 1;
    outDeviceName[0] = 0;
    OSVERSIONINFOA version;
    version.dwOSVersionInfoSize = sizeof version;
    GetVersionExA(&version);
    g_dsIsNT4 = version.dwPlatformId != VER_PLATFORM_WIN32_WINDOWS && version.dwMajorVersion < 5;
    g_dsMixBuffer = NULL;
    g_dsDeviceCount = 0;
    if (game_DirectSoundEnumerateA(ds_EnumCallback, NULL) == 0) {
        for (s32 i = 0; i < (s32)g_dsDeviceCount; i++) {
            DS_DEVICE_ENTRY* e = &g_dsDevices[i];
            if (game_DirectSoundCreate(e->isDefault ? NULL : (GUID*)e->guid, &g_dsDevice, NULL) != 0)
                continue;
            if (IDirectSound_SetCooperativeLevel(g_dsDevice, hwnd,
                                                 (flags & 0x20000) ? DSSCL_WRITEPRIMARY : DSSCL_EXCLUSIVE) == 0) {
                DSCAPS caps;
                memset(&caps, 0, sizeof caps);
                caps.dwSize = sizeof caps;
                if (IDirectSound_GetCaps(g_dsDevice, &caps) == 0) {
                    *stereo = (caps.dwFlags >> 1) & 1;              // DSCAPS_PRIMARYSTEREO
                    *bits = (caps.dwFlags & DSCAPS_PRIMARY16BIT) ? 16 : 8;
                    DSBUFFERDESC1 desc;
                    memset(&desc, 0, sizeof desc);
                    desc.dwSize = sizeof desc;
                    // primary buffer, with volume and sticky focus (not on NT4)
                    desc.dwFlags = g_dsIsNT4 ? 0x81 : 0x4081;
                    if (IDirectSound_CreateSoundBuffer(g_dsDevice, (const DSBUFFERDESC*)&desc, &g_dsPrimary,
                                                       NULL) == 0) {
                        g_dsSelectedDevice = (u16)i;
                        result = ds_CreateBuffers(rate, stereo, bits, outBufferFrames, outDeviceName, flags);
                        if (result == 0)
                            return 0;
                    }
                }
            }
            IDirectSound_Release(g_dsDevice);
        }
    }
    g_dsDevice = NULL;
    return result;
}
RE_HOOK(0x004F4EE0, ds_InitDirectSound);

// Stops and releases the streaming buffer; the device and the primary buffer stay (for hwReinit).
u8 __cdecl ds_ReleaseBuffers(void)
{
    u8 ok = 0;
    if (IDirectSoundBuffer_Stop(g_dsSecondary) != 0)
        return ok;
    WaitForSingleObject(g_dsReentryGuard, INFINITE);
    WaitForSingleObject(g_dsMixSemaphore, INFINITE);
    ds_StopNotifyThread();
    if (g_dsUsePrimary) {
        ok = 1;
    } else if (IDirectSoundBuffer_Release(g_dsSecondary) == 0) {
        g_dsSecondary = NULL;
        ok = 1;
    }
    ReleaseSemaphore(g_dsMixSemaphore, 1, NULL);
    hwDeleteCriticalSection();
    return ok;
}
RE_HOOK(0x004F51B0, ds_ReleaseBuffers);

u8 __cdecl ds_Shutdown(void)
{
    u8 ok = 0;
    if (g_dsDevice == NULL) {
        ok = 1;
    } else if (IDirectSoundBuffer_Stop(g_dsSecondary) == 0) {
        WaitForSingleObject(g_dsReentryGuard, INFINITE);
        WaitForSingleObject(g_dsMixSemaphore, INFINITE);
        ds_StopNotifyThread();
        if (!g_dsUsePrimary) {
            IDirectSoundBuffer_Release(g_dsSecondary);
            g_dsSecondary = NULL;
        }
        if (IDirectSoundBuffer_Release(g_dsPrimary) == 0) {
            g_dsPrimary = NULL;
            // Quirk: success is reported when the device still has references.
            if (IDirectSound_Release(g_dsDevice) != 0) {
                g_dsDevice = NULL;
                ok = 1;
            }
        }
        ReleaseSemaphore(g_dsMixSemaphore, 1, NULL);
    }
    CloseHandle(g_dsMixSemaphore);
    if (g_dsMixBuffer != NULL)
        crt_free(g_dsMixBuffer);
    return ok;
}
RE_HOOK(0x004F5230, ds_Shutdown);
