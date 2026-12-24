// What the game tells the platform layer about itself: command line, display device, screen mode.
#include "re/hook.h"
#include "gsys/gsys.h"
#ifdef RE_MODERN_RENDERER
#include "bgfx_glue/modern.h"
#endif
#include "dx_glue/screen_size.h"
#include "dx_glue/windowed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

void __stdcall App_PreInit(VideoDeviceList* list);
void __stdcall Game_ThreadMain(GsysThread* thread);

RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
RE_VAR_DATA(0x00521590, 0x4c, AppDescriptor, g_AppDescriptor,
{
    .preInit = App_PreInit,
    .appMain = Game_ThreadMain,
    .video = { .driverPref = 2, .width = 640, .height = 480, .bpp = 16, .fullscreen = 1 },
    .sound = { .sampleRate = 22050, .numVoices = 20, .musicVoices = 16, .sfxVoices = 7, .auxEnable = 2000, .qualityFlags = 0x50010000 },
    .hal = { .vsync = 1, .flags = 2, .videoDevice = 0xff },
    .dataDir = ".",
    .resHeaderFile = "data.hdr",
    .resDataFile = "data.bin",
});
RE_VAR(0x00542F68, AppDescriptor, g_AppDescCopy);  // for the options screens
RE_VAR_DEF(0x00542F68, 0x4c, AppDescriptor, g_AppDescCopy);
#define g_AppFirstPreInit RE_GLOBAL(0x005215E0, u8)
#define g_RegDetailLevel  RE_GLOBAL(0x005215DC, u32)               // 0-2
RE_VAR(0x0054341C, VideoDeviceList*, g_AppVideoDevices);
RE_VAR_DEF(0x0054341C, 4, VideoDeviceList*, g_AppVideoDevices);
#define g_RegDisplay      RE_ARRAY(0x00543420, char)               // [0x40]
#define g_RegScreen       RE_ARRAY(0x00543460, char)               // [0x40] "640x480 (16 ..."
#define g_RegTexBppHi     RE_GLOBAL(0x005434A0, u32)
#define g_ScreenWidth     RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight    RE_GLOBAL(0x00542D2E, u16)
#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)                // from the command line, 1-19; 0 = none
#define g_DetailLevel     RE_GLOBAL(0x00542FB4, u8)
#define g_HighColorTextures RE_GLOBAL(0x0054303D, u8)
#define g_TextTableLoaded RE_GLOBAL(0x0054303C, u8)
#define g_MoreThan64MB    RE_GLOBAL(0x00542A1E, u8)
#define g_LowMemory   RE_GLOBAL(0x00543418, u8)
#define g_SubtitlesOn     RE_GLOBAL(0x005423F4, u8)

RE_FUNC(0x004F24A0, u8, __fastcall, PcRegistry_ReadValue, (void* out, const char* name, u32 size)); // 0 = ok

// The first device with driver type 2, else none (0xFF).
void __stdcall App_SelectDefaultDevice(VideoDeviceList* list)
{
    for (u8 i = 0; i < list->count; i++) {
        if (list->driverType[i] == 2) {
            g_AppDescriptor.hal.videoDevice = i;
            return;
        }
    }
    g_AppDescriptor.hal.videoDevice = 0xff;
}
RE_HOOK(0x0042BBC0, App_SelectDefaultDevice);

#ifdef RE_ENHANCEMENTS
// Any resolution, in 32 bits. What the launcher did not set is at its best.
static void ChooseScreen(int chosen)
{
    u16 width = g_AppDescriptor.video.width, height = g_AppDescriptor.video.height;
    screen_Choose(&width, &height, chosen);
    g_AppDescriptor.video.width = g_AppDescCopy.video.width = g_ScreenWidth = width;
    g_AppDescriptor.video.height = g_AppDescCopy.video.height = g_ScreenHeight = height;
    if (windowed_Enabled())
        g_AppDescriptor.video.bpp = g_AppDescCopy.video.bpp = 32;
    if (g_RegDisplay[0] == 0) {
        g_DetailLevel = 2;
        g_HighColorTextures = 1;
    }
}
#endif

// AppDescriptor.preInit: takes device and screen mode from the registry, where the launcher puts them.
// Quirk: of several devices with the same name the last one is used.
void __stdcall App_PreInit(VideoDeviceList* list)
{
    if (g_AppFirstPreInit) {
        g_AppFirstPreInit = 0;
        g_AppVideoDevices = list;
        if (PcRegistry_ReadValue(g_RegDisplay, "Display", 0x40) != 0) {
            g_RegDisplay[0] = 0;
            g_RegScreen[0] = 0;
            App_SelectDefaultDevice(list);
#ifdef RE_ENHANCEMENTS
            ChooseScreen(0);
#endif
            return;
        }
        g_RegDisplay[0x3f] = 0;
        if (PcRegistry_ReadValue(g_RegScreen, "Screen", 0x40) != 0)
            g_RegScreen[0] = 0;
        g_RegScreen[0x3f] = 0;
        if (PcRegistry_ReadValue(&g_RegDetailLevel, "Detail Level", 4) != 0 || g_RegDetailLevel > 2)
            g_RegDetailLevel = 1;
        if (PcRegistry_ReadValue(&g_RegTexBppHi, "TexBppHi", 4) != 0)
            g_RegTexBppHi = 0;
    } else if (g_RegDisplay[0] == 0) {
        App_SelectDefaultDevice(list);
        return;
    }

    g_DetailLevel = (u8)g_RegDetailLevel;
    g_HighColorTextures = g_RegTexBppHi != 0;
    bool found = false;
    for (u8 i = 0; i < list->count; i++) {
        if (strcmp(g_RegDisplay, list->devices[i].name) == 0) {
            g_AppDescriptor.hal.videoDevice = i;
            g_AppDescCopy.hal.videoDevice = i;
            gsys_LogPrintf("Found requested device and driver! # %i  (%s)\n", i, list->devices[i].name);
            found = true;
        }
    }
    if (!found) {
        App_SelectDefaultDevice(list);
#ifdef RE_ENHANCEMENTS
        ChooseScreen(0);
#endif
        return;
    }
    int width, height, bpp;
    if (g_RegScreen[0] != 0 && sscanf(g_RegScreen, "%dx%d (%d", &width, &height, &bpp) == 3) {
        g_AppDescriptor.video.width = (u16)width;
        g_AppDescriptor.video.height = (u16)height;
        g_AppDescriptor.video.bpp = (u16)bpp;
        g_AppDescCopy.video.width = (u16)width;
        g_AppDescCopy.video.height = (u16)height;
        g_AppDescCopy.video.bpp = (u16)bpp;
        g_ScreenWidth = (u16)width;
        g_ScreenHeight = (u16)height;
#ifdef RE_ENHANCEMENTS
        ChooseScreen(1);
    } else {
        ChooseScreen(0);
#endif
    }
}
RE_HOOK(0x0042BC30, App_PreInit);

// The command line is the number of the level to start with, or empty.
AppDescriptor* __stdcall App_ParseCommandLine(char* cmdLine)
{
    g_ScreenWidth = g_AppDescriptor.video.width;
    g_ScreenHeight = g_AppDescriptor.video.height;
    g_AppDescCopy = g_AppDescriptor;
    g_LowMemory = 0;
    g_DetailLevel = 1;
    g_MoreThan64MB = 1;
    MEMORYSTATUS st;
    GlobalMemoryStatus(&st);
    if ((st.dwTotalPhys & 0xfffffc00) <= 0x4000000)
        g_MoreThan64MB = 0;
    g_SubtitlesOn = 0;
    g_TextTableLoaded = 0;
#ifdef RE_MODERN_RENDERER
    cmdLine = modern_ChooseApi(cmdLine);
#endif
    char* end;
    s32 level = strtol(cmdLine, &end, 0);
    g_StartLevel = level > 0 && level <= 19 ? (u8)level : 0;
    return &g_AppDescriptor;
}
RE_HOOK(0x0042BEF0, App_ParseCommandLine);

// Screen width (0) or height (1).
f32 __fastcall App_GetScreenSize(u32 axis)
{
    switch (axis) {
    case 0: return (s16)g_AppDescriptor.video.width;
    case 1: return (s16)g_AppDescriptor.video.height;
    }
    return 0.0f;
}
RE_HOOK(0x0042BFD0, App_GetScreenSize);
