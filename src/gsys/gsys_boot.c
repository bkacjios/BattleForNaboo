// gsys start-up: main window, log, system detection, the game's threads, mode changes.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d_enum.h"
#include "dx_glue/windowed.h"

#include <windows.h>
#include <mmsystem.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

RE_VAR(0x00538BD0, HANDLE P32, g_hAppDoneEvent);
RE_VAR_DEF(0x00538BD0, 4, HANDLE P32, g_hAppDoneEvent);
#define g_AppTimerId         RE_GLOBAL(0x00538BD4, u32)
RE_VAR(0x00538BD8, HANDLE P32, g_hAppQuitEvent);
RE_VAR_DEF(0x00538BD8, 4, HANDLE P32, g_hAppQuitEvent);
#define g_LogPrintfBuf       RE_ARRAY(0x00538BDC, char)     // [0x100]
#define g_FpuControlTraps    RE_GLOBAL(0x00538CDC, u32)
#define g_SoundInitialized   RE_GLOBAL(0x00538CE0, u8)
RE_VAR(0x00538CE4, HANDLE P32, g_hAppTimerSem);
RE_VAR_DEF(0x00538CE4, 4, HANDLE P32, g_hAppTimerSem);
#define g_FpuControl         RE_GLOBAL(0x00538CE8, u32)
#define g_CpuCycles          RE_GLOBAL(0x00538CEC, f32)
#define g_AppThreadId        RE_GLOBAL(0x00538CF0, u32)
#define g_AppName            RE_ARRAY(0x00538CF8, char)     // [0x100]
RE_VAR(0x00538DF8, HANDLE P32, g_hCalibrateEvent);
RE_VAR_DEF(0x00538DF8, 4, HANDLE P32, g_hCalibrateEvent);
#define g_VideoDevices       RE_GLOBAL(0x00538E00, VideoDeviceList)
RE_VAR(0x00539260, HANDLE P32, g_hAppTimerDoneEvent);
RE_VAR_DEF(0x00539260, 4, HANDLE P32, g_hAppTimerDoneEvent);
#define g_LogFileName        RE_ARRAY(0x00539264, char)     // [0x100]
#define g_CalibrateTimer     RE_ARRAY(0x00539364, u32)
#define g_ErrorPrintfBuf     RE_ARRAY(0x0053AFB8, char)     // [0x800]
#define g_ErrorToLog         RE_GLOBAL(0x0053B7B8, u32)
#define g_D3DVendorId        RE_GLOBAL(0x00590AC0, u32)
RE_VAR(0x005F52A4, AppDescriptor* P32, g_AppDesc);
#define g_halDriverType      RE_GLOBAL(0x005F5510, u8)
RE_VAR(0x005FB840, HINSTANCE P32, g_hInstance);
RE_VAR_DEF(0x005FB840, 4, HINSTANCE P32, g_hInstance);
RE_VAR(0x005FB848, HWND P32, g_hMainWnd);
RE_VAR_DEF(0x005FB848, 4, HWND P32, g_hMainWnd);
#define g_LogWindowId        RE_GLOBAL(0x005FB84C, u16)
#define g_OsMinorVersion     RE_GLOBAL(0x005FB850, u32)
#define g_OsMajorVersion     RE_GLOBAL(0x005FB854, u32)
#define g_OsBuild            RE_GLOBAL(0x005FB858, u32)
#define g_PageSize           RE_GLOBAL(0x005FB85C, u32)
#define g_AllocGranularity   RE_GLOBAL(0x005FB860, u32)
#define g_CpuCount           RE_GLOBAL(0x005FB864, u32)
#define g_CpuMask            RE_GLOBAL(0x005FB868, u32)
#define g_OsType             RE_GLOBAL(0x005FB86C, u8)      // 0 Windows 95, 1 98, 2 NT, 3 2000 and later
#define g_CpuType            RE_GLOBAL(0x005FB86D, u8)
#define g_CpuMHz             RE_GLOBAL(0x005FB86E, u16)
#define g_AppActive          RE_GLOBAL(0x005FB870, u8)
#define g_LogWindowEnabled   RE_GLOBAL(0x005FB871, u8)
#define g_LogFileEnabled     RE_GLOBAL(0x005FB872, u8)
#define g_MainWndClass       RE_GLOBAL(0x0061BD40, WNDCLASSA)

// The game's own printf: the original code shares its stdout.
RE_FUNC(0x005049FD, int, __cdecl, crt_printf, (const char* fmt, ...));
RE_FUNC(0x0040D5A0, void, __cdecl, hal_FreeAll, (void));
RE_FUNC(0x0040D480, u8, __fastcall, hal_SetMode, (u16 width, u16 height, u16 bpp, u16 p4, u16 p5, u32 zero, u8 p7, u8 driver, u32 p9));
RE_FUNC(0x00422B20, void, __fastcall, hal_DebugFontInit, (u32 threadId));
RE_FUNC(0x00422A60, void, __fastcall, hal_DebugPrint, (const char* text));
RE_FUNC(0x0042BB80, void, __cdecl, hal_TimerStart, (u32* timer));
RE_FUNC(0x0042BB92, u32, __cdecl, hal_TimerLap, (u32* timer));
RE_FUNC(0x004F4120, void, __cdecl, snd_PrepareModeChange, (void));
RE_FUNC(0x004F40A0, s32, __fastcall, snd_ChangeMode, (u32 rate, u8 enabled, u8 voices, u8 channels, u16 p5, u32 quality));

s32 __stdcall gsys_MainWndProc(HWND hwnd, u32 msg, u32 wParam, s32 lParam);

void __fastcall gsys_FatalError(const char* msg)
{
    MessageBoxA(g_hMainWnd, msg, "Fatal Error", MB_ICONHAND | MB_SYSTEMMODAL);
}
RE_HOOK(0x00404E10, gsys_FatalError);

// Called when the main window is destroyed.
void __cdecl gsys_OnWindowDestroyed(void)
{
}
RE_HOOK(0x00404E40, gsys_OnWindowDestroyed);

// Called when the main window has been created.
void __cdecl gsys_OnWindowCreated(void)
{
}
RE_HOOK(0x00404E60, gsys_OnWindowCreated);

u8 __fastcall gsys_CreateMainWindow(const char* name)
{
    g_MainWndClass.style = 0;
    g_MainWndClass.lpfnWndProc = (WNDPROC)gsys_MainWndProc;
    g_MainWndClass.cbClsExtra = 0;
    g_MainWndClass.cbWndExtra = 0;
    g_MainWndClass.hInstance = g_hInstance;
    g_MainWndClass.hIcon = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    g_MainWndClass.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    g_MainWndClass.hbrBackground = GetStockObject(BLACK_BRUSH);
    g_MainWndClass.lpszMenuName = NULL;
    g_MainWndClass.lpszClassName = "HALClass";
    if (RegisterClassA(&g_MainWndClass) == 0)
        return 0;
    int height = GetSystemMetrics(SM_CYSCREEN);
    int width = GetSystemMetrics(SM_CXSCREEN);
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    // A small one from the start: window managers take a popup of the screen's size for full screen, and keep it so.
    if (windowed_Enabled()) {
        RECT r = {0, 0, 640, 480};
        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        AdjustWindowRectEx(&r, style, FALSE, WS_EX_APPWINDOW);
        g_hMainWnd = CreateWindowExA(WS_EX_APPWINDOW, "HALClass", name, style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                                     r.bottom - r.top, NULL, NULL, g_hInstance, NULL);
    } else
#endif
    g_hMainWnd = CreateWindowExA(WS_EX_APPWINDOW, "HALClass", name, WS_POPUP, 0, 0, width, height, NULL, NULL, g_hInstance, NULL);
    if (g_hMainWnd == NULL)
        return 0;
    gsys_OnWindowCreated();
    return 1;
}
RE_HOOK(0x004050F0, gsys_CreateMainWindow);

void __cdecl gsys_ShowMainWindow(void)
{
    ShowWindow(g_hMainWnd, SW_SHOWNORMAL);
    UpdateWindow(g_hMainWnd);
}
RE_HOOK(0x00405200, gsys_ShowMainWindow);

// ---------------------------------------------------------------- log

void __fastcall gsys_OpenLogFile(const char* name)
{
    strcpy(g_LogFileName, name);
    FILE* f = fopen(g_LogFileName, "w");
    if (f != NULL) {
        fprintf(f, "Log starts here:\n-----------------\n");
        fclose(f);
    }
}
RE_HOOK(0x00405230, gsys_OpenLogFile);

void __fastcall gsys_LogFileWrite(const char* text)
{
    if (!g_LogFileEnabled)
        return;
    FILE* f = fopen(g_LogFileName, "a");
    if (f != NULL) {
        fprintf(f, "%s", text);
        fclose(f);
    }
}
RE_HOOK(0x004052B0, gsys_LogFileWrite);

void __fastcall gsys_LogLine(const char* text)
{
    if (g_LogWindowEnabled) {
        LogWin_Print(g_LogWindowId, text);
        LogWin_Print(g_LogWindowId, "\n");
    }
    gsys_LogFileWrite(text);
    gsys_LogFileWrite("\n");
}
RE_HOOK(0x00405300, gsys_LogLine);

void __cdecl gsys_LogPrintf(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsprintf(g_LogPrintfBuf, fmt, ap);
    va_end(ap);
    if (g_LogWindowEnabled)
        LogWin_Print(g_LogWindowId, g_LogPrintfBuf);
    gsys_LogFileWrite(g_LogPrintfBuf);
}
RE_HOOK(0x00405350, gsys_LogPrintf);

// To the log after gsys_SetErrorToLog(1), else to stdout.
int __cdecl gsys_ErrorPrintf(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsprintf(g_ErrorPrintfBuf, fmt, ap);
    va_end(ap);
    if (g_ErrorToLog)
        gsys_LogPrintf("%s", g_ErrorPrintfBuf);
    else
        crt_printf("%s", g_ErrorPrintfBuf);
    return n;
}
RE_HOOK(0x00422F30, gsys_ErrorPrintf);

// Like gsys_ErrorPrintf, but onto the screen instead of into the log.
int __cdecl gsys_ScreenPrintf(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsprintf(g_ErrorPrintfBuf, fmt, ap);
    va_end(ap);
    if (g_ErrorToLog)
        hal_DebugPrint(g_ErrorPrintfBuf);
    else
        crt_printf("%s", g_ErrorPrintfBuf);
    return n;
}
RE_HOOK(0x00422FC0, gsys_ScreenPrintf);

void __stdcall gsys_SetErrorToLog(u32 on)
{
    g_ErrorToLog = on;
}
RE_HOOK(0x00422FA0, gsys_SetErrorToLog);

// ---------------------------------------------------------------- system

// Resets the FPU: 24-bit precision, and division by zero and overflow raise exceptions.
void __cdecl gsys_SetFpuControl(void)
{
    u16 cw;
    __asm__ volatile("finit\n\tfstcw %0" : "=m"(cw));
    g_FpuControlTraps = ((g_FpuControlTraps & 0xFFFF0000) | cw) & 0xFFFFFCF3;
    cw = (u16)g_FpuControlTraps;
    __asm__ volatile("fldcw %0" : : "m"(cw));
}
RE_HOOK(0x004053A0, gsys_SetFpuControl);

// Same without the exceptions.
void __cdecl gsys_SetFpuControlNoTraps(void)
{
    u16 cw;
    __asm__ volatile("finit\n\tfstcw %0" : "=m"(cw));
    g_FpuControl = ((g_FpuControl & 0xFFFF0000) | cw) & 0xFFFFFCFF;
    cw = (u16)g_FpuControl;
    __asm__ volatile("fldcw %0" : : "m"(cw));
}
RE_HOOK(0x004053E0, gsys_SetFpuControlNoTraps);

// Multimedia timer callback, 50 ms after hal_TimerStart.
void __stdcall gsys_CalibrateTimerCb(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
    (void)id, (void)msg, (void)user, (void)p1, (void)p2;
    g_CpuCycles = (f32)((s64)hal_TimerLap(g_CalibrateTimer) * 0.02f + g_CpuCycles);
    SetEvent(g_hCalibrateEvent);
}
RE_HOOK(0x00405420, gsys_CalibrateTimerCb);

// Counts the processor's cycles over 20 times 50 ms. The result is a multiple of 5.
int __cdecl gsys_MeasureCpuMHz(void)
{
    g_hCalibrateEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    for (int i = 20; i != 0; i--) {
        hal_TimerStart(g_CalibrateTimer);
        MMRESULT timer = timeSetEvent(50, 0, (LPTIMECALLBACK)gsys_CalibrateTimerCb, 0, TIME_ONESHOT);
        WaitForSingleObject(g_hCalibrateEvent, INFINITE);
        timeKillEvent(timer);
        ResetEvent(g_hCalibrateEvent);
    }
    CloseHandle(g_hCalibrateEvent);
    timeEndPeriod(1);
    g_CpuCycles = g_CpuCycles * 5e-05f;
    return (int)(g_CpuCycles * 0.2f) * 5;
}
RE_HOOK(0x00405490, gsys_MeasureCpuMHz);

// 0 on Win32s.
u8 __cdecl gsys_DetectSystem(void)
{
    OSVERSIONINFOA os;
    SYSTEM_INFO si;

    memset(&os, 0, sizeof(os));
    os.dwOSVersionInfoSize = sizeof(os);
    GetVersionExA(&os);
    switch (os.dwPlatformId) {
    case VER_PLATFORM_WIN32s:
        return 0;
    case VER_PLATFORM_WIN32_WINDOWS:
        g_OsMinorVersion = os.dwMinorVersion;
        g_OsType = os.dwMinorVersion == 10;
        g_OsMajorVersion = os.dwMajorVersion;
        g_OsBuild = os.dwBuildNumber & 0xFFFF;
        break;
    case VER_PLATFORM_WIN32_NT:
        g_OsMinorVersion = os.dwMinorVersion;
        g_OsMajorVersion = os.dwMajorVersion;
        g_OsType = os.dwMajorVersion > 4 ? 3 : 2;
        g_OsBuild = os.dwBuildNumber & 0xFFFF;
        break;
    }

    GetSystemInfo(&si);
    g_AllocGranularity = si.dwAllocationGranularity;
    g_PageSize = si.dwPageSize;
    g_CpuMask = si.dwActiveProcessorMask;
    g_CpuCount = si.dwNumberOfProcessors;
    switch (si.dwProcessorType) {
    case PROCESSOR_INTEL_386:
        g_CpuType = 0;
        g_CpuMHz = 0;
        break;
    case PROCESSOR_INTEL_486:
        g_CpuType = 1;
        g_CpuMHz = 0;
        break;
    case PROCESSOR_INTEL_PENTIUM:
        g_CpuType = 2;
        g_CpuMHz = (u16)gsys_MeasureCpuMHz();
        break;
    default:
        g_CpuType = 0xFF;
        g_CpuMHz = (u16)gsys_MeasureCpuMHz();
        break;
    }
    return 1;
}
RE_HOOK(0x00405570, gsys_DetectSystem);

void __cdecl gsys_EnumerateVideoDevices(void)
{
    g_VideoDevices.count = 0;
    d3d_EnumerateDevices(&g_VideoDevices);
}
RE_HOOK(0x00405720, gsys_EnumerateVideoDevices);

// ---------------------------------------------------------------- the game's threads

DWORD __stdcall gsys_AppThreadProc(GsysThread* thread)
{
    // FPU exceptions stay off with 3dfx cards.
    if (g_D3DVendorId == 0x121A)
        gsys_SetFpuControlNoTraps();
    else
        gsys_SetFpuControl();
    hal_DebugFontInit(thread->id);
    gsys_SetErrorToLog(1);
    g_AppDesc->appMain(thread);
    return 0;
}
RE_HOOK(0x00405750, gsys_AppThreadProc);

// Every timerPeriodMs. Stops itself once the game quits.
void __stdcall gsys_AppTimerCb(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
    (void)id, (void)msg, (void)user, (void)p1, (void)p2;
    if (WaitForSingleObject(g_hAppQuitEvent, 0) == WAIT_OBJECT_0) {
        CloseHandle(g_hAppTimerSem);
        timeKillEvent(g_AppTimerId);
        timeEndPeriod(g_AppDesc->timerPeriodMs);
        SetEvent(g_hAppTimerDoneEvent);
        return;
    }
    WaitForSingleObject(g_hAppTimerSem, INFINITE);
    g_AppDesc->timerFn();
    ReleaseSemaphore(g_hAppTimerSem, 1, NULL);
}
RE_HOOK(0x00405890, gsys_AppTimerCb);

void __cdecl gsys_StartAppThreads(void)
{
    g_AppActive = 1;
    if (g_AppDesc->timerFn != NULL) {
        g_hAppTimerDoneEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_hAppTimerSem = CreateSemaphoreA(NULL, 1, 1, NULL);
        timeBeginPeriod(g_AppDesc->timerPeriodMs);
        g_AppTimerId = timeSetEvent(g_AppDesc->timerPeriodMs, 0, (LPTIMECALLBACK)gsys_AppTimerCb, 0, TIME_PERIODIC);
    }
    if (g_AppDesc->appMain != NULL) {
        g_hAppQuitEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_hAppDoneEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_AppThreadId = gsys_CreateThread(8, 0x2000, 10, (void*)gsys_AppThreadProc);
        gsys_StartThread(g_AppThreadId);
    }
}
RE_HOOK(0x004057A0, gsys_StartAppThreads);

// Asks the game thread and the timer to stop and waits for them.
void __cdecl gsys_StopAppThreads(void)
{
    HANDLE P32 done[2];
    if (g_AppDesc->appMain == NULL)
        return;
    u16 count = 1;
    done[0] = g_hAppDoneEvent;
    if (g_AppDesc->timerFn != NULL) {
        count = 2;
        done[1] = g_hAppTimerDoneEvent;
    }
    SetEvent(g_hAppQuitEvent);
    WaitForMultipleObjects(count, done, TRUE, INFINITE);
    gsys_DeleteThread(g_AppThreadId);
    CloseHandle(g_hAppDoneEvent);
    CloseHandle(g_hAppQuitEvent);
    if (g_AppDesc->timerFn != NULL)
        CloseHandle(g_hAppTimerDoneEvent);
}
RE_HOOK(0x00405930, gsys_StopAppThreads);

u32 __cdecl gsys_IsQuitRequested(void)
{
    return WaitForSingleObject(g_hAppQuitEvent, 0) == WAIT_OBJECT_0;
}
RE_HOOK(0x00405A00, gsys_IsQuitRequested);

// The game thread is finished: waits here to be deleted.
void __cdecl gsys_AppThreadDone(void)
{
    SetEvent(g_hAppDoneEvent);
    Sleep(INFINITE);
}
RE_HOOK(0x00405A30, gsys_AppThreadDone);

// Ends the program, from the game thread.
void __cdecl gsys_QuitApp(void)
{
    g_LogWindowEnabled = 0;
    PostMessageA(g_hMainWnd, WM_DESTROY, 0, 0);
    WaitForSingleObject(g_hAppQuitEvent, INFINITE);
    gsys_AppThreadDone();
}
RE_HOOK(0x00405A60, gsys_QuitApp);

// ----------------------------------------------------------------

// Frees all temporary memory and sets a new video and sound mode.
// Quirk: g_AppDesc gets the new settings only when sound is on.
u8 __fastcall gsys_ChangeMode(const AppVideoMode* video, const AppHalConfig* hal, const AppSoundConfig* sound)
{
    snd_PrepareModeChange();
    hal_FreeAll();
    if (!gsys_FreeTempMemory())
        return 0;
    if (!hal_SetMode(video->width, video->height, video->bpp, hal->unk_08, hal->unk_0a, 0, video->unk_09, g_halDriverType, hal->unk_00))
        return 0;
    hal_DebugFontInit(g_AppThreadId);
    if (!g_SoundInitialized || !sound->enabled)
        return 1;
    if (snd_ChangeMode(sound->sampleRate, sound->enabled, sound->voices, sound->channels, sound->unk_08, sound->qualityFlags) != 0)
        return 0;
    g_AppDesc->video = *video;
    g_AppDesc->hal = *hal;
    g_AppDesc->sound = *sound;
    return 1;
}
RE_HOOK(0x00405AA0, gsys_ChangeMode);

// Name of the EXE in upper case, without directory and extension.
// Quirk: cuts the whole command line at its last dot and first blank, so quotes and arguments may end up in it.
char* __cdecl HAL_GetAppName(void)
{
#ifdef RE_STANDALONE
    return strcpy(g_AppName, "BFN");        // whatever the EXE and its folder are called
#endif
    const char* cmdLine = GetCommandLineA();
    if (cmdLine == NULL)
        return "HAL";
    strcpy(g_AppName, cmdLine);
    char* name = strrchr(g_AppName, '\\');
    name = name != NULL ? name + 1 : g_AppName;
    char* p = strrchr(g_AppName, '.');
    if (p != NULL)
        *p = '\0';
    p = strchr(g_AppName, ' ');
    if (p != NULL)
        *p = '\0';
    _strupr(name);
    return name;
}
RE_HOOK(0x00405BE0, HAL_GetAppName);
