// Window procedure of the main window, and WinMain.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define g_SoundInitialized   RE_GLOBAL(0x00538CE0, u8)
#define g_MessageLoopRunning RE_GLOBAL(0x00538CF4, u8)
#define g_VideoDevices       RE_GLOBAL(0x00538E00, VideoDeviceList)
#define g_AppQuitting        RE_GLOBAL(0x00539370, u8)
#define g_AppDesc            RE_GLOBAL(0x005F52A4, AppDescriptor*)
#define g_halDriverType      RE_GLOBAL(0x005F5510, u8)
#define g_hInstance          RE_GLOBAL(0x005FB840, HINSTANCE)
#define g_CmdLine            RE_GLOBAL(0x005FB844, char*)
#define g_hMainWnd           RE_GLOBAL(0x005FB848, HWND)
#define g_LogWindowId        RE_GLOBAL(0x005FB84C, u16)
#define g_OsMinorVersion     RE_GLOBAL(0x005FB850, u32)
#define g_OsMajorVersion     RE_GLOBAL(0x005FB854, u32)
#define g_OsBuild            RE_GLOBAL(0x005FB858, u32)
#define g_CpuCount           RE_GLOBAL(0x005FB864, u32)
#define g_OsType             RE_GLOBAL(0x005FB86C, u8)
#define g_CpuType            RE_GLOBAL(0x005FB86D, u8)
#define g_CpuMHz             RE_GLOBAL(0x005FB86E, u16)
#define g_AppActive          RE_GLOBAL(0x005FB870, u8)
#define g_LogWindowEnabled   RE_GLOBAL(0x005FB871, u8)
#define g_LogFileEnabled     RE_GLOBAL(0x005FB872, u8)

RE_FUNC(0x0042BEF0, AppDescriptor*, __stdcall, App_ParseCommandLine, (char* cmdLine));
RE_FUNC(0x004F24A0, u8, __fastcall, PcRegistry_ReadValue, (char* out, const char* name, u32 size)); // 0 = ok
RE_FUNC(0x004263F0, void, __fastcall, gsys_QueueKeyChar, (u32 key, u32 scan, u8 down));
RE_FUNC(0x00426590, u8, __cdecl, gsys_InitInput, (void));
RE_FUNC(0x00426620, u8, __cdecl, gsys_ShutdownInput, (void));
RE_FUNC(0x00427EC0, u8, __stdcall, gsys_SetupPCResourceManager, (u32 cacheSize, u32 zero, const char* header, const char* data));
RE_FUNC(0x00428070, u8, __cdecl, gsys_ShutdownResourceManager, (void));
RE_FUNC(0x004063D0, u8, __cdecl, hal_SelectDriverType, (void));
RE_FUNC(0x00422CA0, u8, __fastcall, ddraw_Init, (u8 driver, u8 fullscreen, u32 device));
RE_FUNC(0x00422F10, void, __cdecl, ddraw_Shutdown, (void));
RE_FUNC(0x0040D140, u8, __fastcall, hal_Init, (u16 width, u16 height, u16 bpp, u16 p4, u16 p5, u32 zero, u8 p7, u8 driver, u32 p9, u32 device));
RE_FUNC(0x0040D500, void, __cdecl, hal_Shutdown, (void));
RE_FUNC(0x0040CE90, void, __cdecl, hal_RenderLock, (void));
RE_FUNC(0x0040CEB0, void, __cdecl, hal_RenderUnlock, (void));
RE_FUNC(0x0040D5F0, void, __cdecl, hal_Suspend, (void));
RE_FUNC(0x0040D620, void, __cdecl, hal_Resume, (void));
RE_FUNC(0x004F3FF0, s32, __fastcall, snd_Init, (u32 rate, u8 enabled, u8 voices, u8 channels, u8 one, u16 p6, u32 quality, HWND hwnd));
RE_FUNC(0x004F4100, void, __cdecl, snd_Quit, (void));
RE_FUNC(0x004F4150, void, __fastcall, snd_SetSuspended, (u8 on));

void __cdecl gsys_OnWindowDestroyed(void);

s32 __stdcall gsys_MainWndProc(HWND hwnd, u32 msg, u32 wParam, s32 lParam)
{
    switch (msg) {
    case WM_CREATE:
        return 0;

    case WM_DESTROY:
        if (!g_MessageLoopRunning)
            return 0;
        gsys_OnWindowDestroyed();
        hal_RenderLock();
        g_AppQuitting = 1;
        g_AppActive = 0;
        hal_RenderUnlock();
        PostQuitMessage(0);
        return 0;

    case WM_ACTIVATEAPP:
        if (!g_MessageLoopRunning || g_AppQuitting)
            break;
        if (wParam != 0) {
            hal_RenderLock();
            g_AppActive = 1;
            gsys_ShowMainWindow();
            hal_Resume();
            hal_RenderUnlock();
            snd_SetSuspended(0);
        } else {
            snd_SetSuspended(1);
            hal_RenderLock();
            g_AppActive = 0;
            hal_Suspend();
            hal_RenderUnlock();
        }
        return 1;

    case WM_SETCURSOR:
        if (g_MessageLoopRunning)
            SetCursor(NULL);
        return 1;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (!g_MessageLoopRunning)
            break;
        gsys_QueueKeyChar(wParam, (lParam >> 16) & 0x1FF, 1);
        return 0;

    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (!g_MessageLoopRunning)
            break;
        gsys_QueueKeyChar(wParam, (lParam >> 16) & 0x1FF, 0);
        return 0;

    case WM_SYSCOMMAND:
        if (wParam == SC_MINIMIZE || wParam == SC_NEXTWINDOW || wParam == SC_PREVWINDOW || wParam == SC_TASKLIST)
            return 0;
        break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}
RE_HOOK(0x00404E80, gsys_MainWndProc);

static u8 DDrawDevice(void)
{
    u8 device = g_AppDesc->hal.videoDevice;
    return device == 0xFF ? 0 : g_VideoDevices.ddrawDevice[device];
}

// Starts everything, runs the message loop, and shuts down in the opposite order.
static void RunApp(MSG* msg)
{
    if (!gsys_InitMemory(0x4000000)) {
        gsys_FatalError("Could not initialize GSYS memory manager.");
        return;
    }
    gsys_LogLine("Memory manager initialized.");
    if (!gsys_InitThreads()) {
        gsys_FatalError("Could not initialize GSYS thread manager.");
        goto shutdownMemory;
    }
    gsys_LogLine("Thread manager initialized.");
    if (!gsys_InitFileSystem(g_AppDesc->dataDir)) {
        gsys_FatalError("Could not initialize GSYS file system.");
        goto shutdownThreads;
    }
    gsys_LogLine("Filesystem initialized.");
    if (!gsys_SetupPCResourceManager(g_AppDesc->resCacheSize, 0, g_AppDesc->resHeaderFile, g_AppDesc->resDataFile)) {
        gsys_FatalError("Could not initialize GSYS resource manager.");
        goto shutdownFiles;
    }
    gsys_LogLine("Resource manager initialized.");
    if (!gsys_InitInput()) {
        gsys_FatalError("Could not initialize GSYS input manager.");
        goto shutdownResources;
    }
    gsys_LogLine("GSYS input system initialized.");

    const AppSoundConfig* sound = &g_AppDesc->sound;
    if (sound->enabled) {
        g_SoundInitialized = 1;
        if (snd_Init(sound->sampleRate, sound->enabled, sound->voices, sound->channels, 1, sound->unk_08, sound->qualityFlags, g_hMainWnd) != 0) {
            gsys_FatalError("Could not initialize SAL/MOSysFX.");
            goto shutdownInput;
        }
        gsys_LogLine("SAL/MOSysFX initialized.");
    } else {
        g_SoundInitialized = 0;
    }

    gsys_ShowMainWindow();
    u8 driver = hal_SelectDriverType();
    if (!ddraw_Init(driver, (u8)(g_AppDesc->hal.flags >> 31), DDrawDevice())) {
        gsys_FatalError("Could not initialize DirectDraw.");
        goto shutdownInput;     // Quirk: without snd_Quit.
    }
    gsys_LogLine("DirectDraw initialized.");
    if (!hal_Init(g_AppDesc->video.width, g_AppDesc->video.height, g_AppDesc->video.bpp, g_AppDesc->hal.unk_08, g_AppDesc->hal.unk_0a, 0,
                  g_AppDesc->video.unk_09, driver, g_AppDesc->hal.unk_00, DDrawDevice())) {
        ddraw_Shutdown();
        gsys_FatalError("Could not initialize HAL.");
        goto quitSound;
    }
    gsys_LogLine("HAL initialized.");

    gsys_StartAppThreads();
    g_MessageLoopRunning = 1;
    while (GetMessageA(msg, NULL, 0, 0)) {
        TranslateMessage(msg);
        DispatchMessageA(msg);
    }
    gsys_StopAppThreads();
    hal_Shutdown();
    ddraw_Shutdown();
quitSound:
    snd_Quit();     // Quirk: also when sound is off.
shutdownInput:
    gsys_ShutdownInput();
shutdownResources:
    gsys_ShutdownResourceManager();
shutdownFiles:
    gsys_ShutdownFileSystem();
shutdownThreads:
    gsys_ShutdownThreads();
shutdownMemory:
    gsys_ShutdownMemory();
}

int __stdcall App_WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, char* cmdLine, int showCmd)
{
    MSG msg;
    char appName[0x200];
    char buf[0x280];

    (void)hPrevInstance, (void)showCmd;
    msg.wParam = 0;     // The original leaves it uninitialized: exit code after a failed start.
    g_hInstance = hInstance;
    g_CmdLine = cmdLine;
    strcpy(appName, HAL_GetAppName());
    g_halDriverType = 0xFF;
    g_MessageLoopRunning = 0;
    g_LogWindowEnabled = 0;
    sprintf(buf, "%s_ENABLE_LOG", appName);
    if (getenv(buf) != NULL && LogWin_RegisterClass())
        g_LogWindowEnabled = 1;

    // The game's disc must be in the drive it was installed from.
    if (PcRegistry_ReadValue(buf, "Source Dir", 0x100) != 0)
        return 0;
    if (strlen(buf) < 3)
        strcat(buf, "\\");
    buf[3] = '\0';
    if (!GetVolumeInformationA(buf, buf, 0x104, NULL, NULL, NULL, NULL, 0))
        return 0;
    if (_stricmp(buf, "BFN_PC") != 0)
        return 0;

    if (!gsys_CreateMainWindow(appName))
        return 0;
    sprintf(buf, "%s_ENABLE_LOGFILE", appName);
    if (getenv(buf) != NULL || g_LogWindowEnabled) {
        g_LogFileEnabled = 1;
        sprintf(buf, "%s.LOG", appName);
        gsys_OpenLogFile(buf);
        if (g_LogWindowEnabled)
            g_LogWindowId = LogWin_Create("Main log", 0, 0, 80, 30, 120, 200, 1);
    } else {
        g_LogFileEnabled = 0;
    }

    gsys_LogLine("HAL/GSYS - Windows95/98 0.342 - Thu Feb  8 17:21:59 2001\n");
    gsys_DetectSystem();
    const char* cpu = g_CpuType == 0 ? "386" : g_CpuType == 1 ? "486" : g_CpuType == 2 ? "Pentium" : "unknown";
    const char* os = g_OsType == 0 ? "95" : g_OsType == 1 ? "98" : g_OsType == 3 ? "2000" : "NT";
    gsys_LogPrintf("System information:\nWindows %s Version %d.%d Build %d\n%d processor(s) (%s,%dMhz)\n\n", os, g_OsMajorVersion,
                   g_OsMinorVersion, g_OsBuild, g_CpuCount, cpu, g_CpuMHz);

    g_AppDesc = App_ParseCommandLine(g_CmdLine);
    if (g_AppDesc->preInit != NULL) {
        gsys_EnumerateVideoDevices();
        g_AppDesc->preInit(&g_VideoDevices);
    }
    RunApp(&msg);
    if (g_LogWindowEnabled)
        LogWin_DestroyAll();
    return msg.wParam;
}
RE_HOOK(0x00405CA0, App_WinMain);
