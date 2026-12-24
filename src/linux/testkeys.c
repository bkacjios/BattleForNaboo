// Native Linux build: re/testkeys.c. RE_CLOCK=1 logs the game's clock and frame count every second, and where it crashes;
// RE_KEYS="SEC:SCANCODE[:HOLD_MS],..." presses keys.
#include "linux.h"

#include <SDL3/SDL.h>
#include <execinfo.h>
#include <signal.h>
#include <ucontext.h>

#include "linux/guard.h"
#include "linux/sdl_window.h"

static DWORD WINAPI KeyThread(LPVOID arg)
{
    const DWORD start = GetTickCount();
    for (const char* p = arg; p != NULL; p = strchr(p, ',')) {
        if (*p == ',')
            p++;
        double sec;
        int scan, hold = 150;
        if (sscanf(p, "%lf:%d:%d", &sec, &scan, &hold) < 2)
            break;
        const DWORD at = start + (DWORD)(sec * 1000.0);
        while ((LONG)(at - GetTickCount()) > 0)
            Sleep(5);
        linux_PressKey(scan, true);
        if (hold < 0)
            continue;
        Sleep((DWORD)hold);
        linux_PressKey(scan, false);
    }
    return 0;
}

extern char __executable_start[];           // addr2line -e battle_for_naboo_re wants the distance from here
static void OnCrash(int sig, siginfo_t* info, void* context)
{
    const ucontext_t* c = context;
    signal(sig, SIG_DFL);                   // happens again on return, for good
#ifdef RE_64
    re_Log("crash: signal %d at %p, rip %llx", sig, info->si_addr, c->uc_mcontext.gregs[REG_RIP]);
#else
    re_Log("crash: signal %d at %p, eip %08x", sig, info->si_addr, (unsigned)c->uc_mcontext.gregs[REG_EIP]);
#endif
    linux_ExplainAddress(info->si_addr);
    void* stack[40];
    const int n = backtrace(stack, 40);
    for (int i = 0; i < n; i++)
        re_Log("crash: stack %p (+%lx)", stack[i], (long)((char*)stack[i] - __executable_start));
}

// Where the variables were that are C variables now (RE_VAR_DEF). A pattern there shows code that still goes through the
// original's data: a write changes it, a pointer read from it crashes.
extern const struct { unsigned at, size; } re_moved[];
#define MOVED_PATTERN 0x0BADF00Du

static void MarkMoved(void)
{
    for (int i = 0; re_moved[i].size != 0; i++)
        for (unsigned k = 0; k < re_moved[i].size; k += 4)
            *(unsigned*)(re_image + re_moved[i].at + k) = MOVED_PATTERN;
}

static void CheckMoved(void)
{
    for (int i = 0; re_moved[i].size != 0; i++)
        for (unsigned k = 0; k < re_moved[i].size; k += 4) {
            unsigned* p = (unsigned*)(re_image + re_moved[i].at + k);
            if (*p != MOVED_PATTERN)
                re_Log("moved: something wrote %08x to %#x", *p, 0x51A000 + re_moved[i].at + k);
            *p = MOVED_PATTERN;
        }
}

static DWORD WINAPI ClockThread(LPVOID arg)
{
    (void)arg;
    for (int i = 1;; i++) {
        Sleep(1000);
        CheckMoved();
        re_Log("clock %d s: level %u, game time %.2f, frames %u, cutscene %u, mode %u, flags %x", i,
               RE_GLOBAL(0x00542D34, unsigned char), (double)RE_GLOBAL(0x00543040, float), RE_GLOBAL(0x00542D28, unsigned),
               RE_GLOBAL(0x005430FC, unsigned char), RE_GLOBAL(0x00543858, unsigned), RE_GLOBAL(0x00543854, unsigned));
    }
    return 0;
}

void re_InstallMemoryCheck(void);

void re_InstallTestKeys(void)
{
    re_InstallMemoryCheck();
    void* warm[1];
    backtrace(warm, 1);                     // loads its library now, not in the handler
    const struct sigaction act = {.sa_sigaction = OnCrash, .sa_flags = SA_SIGINFO};
    sigaction(SIGSEGV, &act, NULL);
    sigaction(SIGBUS, &act, NULL);
    sigaction(SIGFPE, &act, NULL);
    sigaction(SIGILL, &act, NULL);
    sigaction(SIGABRT, &act, NULL);       // a damaged stack or heap
    if (getenv("RE_CLOCK") != NULL) {
        MarkMoved();
        CloseHandle(CreateThread(NULL, 0, ClockThread, NULL, 0, NULL));
    }
    const char* env = getenv("RE_KEYS");
    if (env == NULL || *env == 0)
        return;
    CloseHandle(CreateThread(NULL, 0, KeyThread, strdup(env), 0, NULL));
    re_Log("bfn_re: test keys %s", env);
}
