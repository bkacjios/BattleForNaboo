// RE_LEVEL=1-19: starts with that level instead of the intro and the menus. For tests: the game still parses a level
// number on its command line, but its start-up overwrites it.
#include "re/hook.h"
#include "gsys/base.h"

#include <windows.h>
#include <stdlib.h>
#include <string.h>

static u8 s_level;

#define g_SelectedLevel RE_GLOBAL(0x005430A5, u8)   // set by the menus

#ifndef RE_STANDALONE
// The calls at the start of the original's Game_ThreadMain; ours asks re_GetStartLevel.
enum { COPYRIGHT_CALL = 0x0042C0FB, INTRO_CALL = 0x0042C100, TITLE_CALL = 0x0042C105 };

static void __cdecl Skip(void)
{
}

static u8 __cdecl SkipTitle(void)
{
    g_SelectedLevel = s_level;
    return 0;
}

static void RedirectCall(uintptr_t call, void* target)
{
    s32 rel = (s32)((uintptr_t)target - (call + 5));
    DWORD old;
    if (!VirtualProtect((void*)call, 5, PAGE_EXECUTE_READWRITE, &old))
        return;
    memcpy((void*)(call + 1), &rel, 4);
    VirtualProtect((void*)call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)call, 5);
}

#endif

// 0 = none.
u8 re_GetStartLevel(void)
{
    return s_level;
}

void re_InstallStartLevel(void)
{
    const char* env = getenv("RE_LEVEL");
    int level = env != NULL ? atoi(env) : 0;
    if (level < 1 || level > 19)
        return;
    s_level = (u8)level;
#ifndef RE_STANDALONE
    RedirectCall(COPYRIGHT_CALL, (void*)Skip);
    RedirectCall(INTRO_CALL, (void*)Skip);
    RedirectCall(TITLE_CALL, (void*)SkipTitle);
#endif
    re_Log("bfn_re: starts with level %d", level);
}
