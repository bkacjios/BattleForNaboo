// bfn_re.dll entry: check the host EXE, then install the hooks.
#ifndef RE_STANDALONE
#include "re/hook.h"

#include <windows.h>

void re_InstallStartLevel(void);
void re_InstallTestKeys(void);

// PE TimeDateStamp of BFN.exe (PC 1.0, 2001-02-08).
static const DWORD kGameTimestamp = 0x3A8347FB;

// Exported so that the patched EXE has something to import (tools/patch_exe.py). Never called.
__declspec(dllexport) int RE_Attach(void)
{
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(inst);
    const BYTE* base = (const BYTE*)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS32* nt = (const IMAGE_NT_HEADERS32*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    if (base != (const BYTE*)0x400000 || nt->FileHeader.TimeDateStamp != kGameTimestamp) {
        re_Log("bfn_re: the host is not BFN.exe 1.0 at 0x400000: no hooks");
        return TRUE;
    }
    int n = InstallHooks();
    re_InstallStartLevel();
    re_InstallTestKeys();
    re_Log("bfn_re: %d hook(s) installed", n);
    return TRUE;
}

#endif
