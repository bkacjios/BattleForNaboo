// Entry point of the standalone EXE (RE_STANDALONE). The compiler's start-up code calls WinMain; the game's own is
// App_WinMain (src/gsys/gsys_window.c). The original data is linked in as re_image (tools/make_image.py), so nothing has
// to be loaded or patched here.
#ifdef RE_STANDALONE

#include "re/hook.h"

#include <windows.h>
#include <string.h>

RE_FUNC(0x00405CA0, int, __stdcall, App_WinMain, (HINSTANCE inst, HINSTANCE prev, char* cmdLine, int show));
// The C++ constructors of the original, in the order of its table at 0x51D104.
RE_FUNC(0x00439A70, void, __cdecl, FxScroll_StaticInit, (void));
RE_FUNC(0x004891A0, void, __cdecl, Players_StaticInit, (void));
RE_FUNC(0x0048A420, void, __cdecl, CraftRecords_StaticInit, (void));
RE_FUNC(0x004EC020, void, __cdecl, Hangar_SetRise, (void));
RE_FUNC(0x004EC060, void, __cdecl, Hangar_SetDrop, (void));

void re_InstallStartLevel(void);
void re_InstallTestKeys(void);

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdLine, int show)
{
    // The MSVC start-up sets the x87 to 53-bit precision, the MinGW one to 64-bit. New threads start with 53 bits.
    const unsigned short cw = 0x27f;
    __asm__ volatile("fldcw %0" : : "m"(cw));
#if defined RE_ENHANCEMENTS && defined _WIN32
    // Real pixels: otherwise Windows scales the window up on monitors set to more than 100 %.
    BOOL(WINAPI * perMonitor)(HANDLE) = (void*)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext");
    if (!perMonitor || !perMonitor((HANDLE)-4))         // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        SetProcessDPIAware();
#endif
#if defined RE_SDL && defined _WIN32     // on Linux src/linux/main.c does this
    // The game's folder is the EXE's, or its data_pc: no installer has to have set anything, whatever the current one is.
    char folder[MAX_PATH];
    const DWORD n = GetModuleFileNameA(NULL, folder, sizeof folder);
    if (n && n < sizeof folder && strrchr(folder, '\\')) {
        *strrchr(folder, '\\') = 0;
        SetCurrentDirectoryA(folder);
        if (GetFileAttributesA("data.hdr") == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA("data_pc\\data.hdr") != INVALID_FILE_ATTRIBUTES)
            SetCurrentDirectoryA("data_pc");
    }
#endif
    re_Log("bfn_re: standalone EXE (pid %lu)", GetCurrentProcessId());
    FxScroll_StaticInit();
    Players_StaticInit();
    CraftRecords_StaticInit();
    Hangar_SetRise();
    Hangar_SetDrop();
    re_InstallStartLevel();
    re_InstallTestKeys();
    return App_WinMain(inst, prev, cmdLine, show);
}

#endif
