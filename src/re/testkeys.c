// Help for unattended test runs.
// RE_CLOCK=1: logs the game's clock and frame count every second, and where the game hangs when no frame comes for three,
// or where it crashes.
// RE_KEYS="SEC:SCANCODE[:HOLD_MS],...": key presses for unattended test runs, e.g. "8:28,10:28:200" (28 = Enter, 57 = Space,
// 200 = Up). SEC counts from the start and may have a fraction. With HOLD_MS -1 the key stays down until it is pressed again.
#include "re/hook.h"

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN64
#define CODE_AT Rip
#define STACK_AT Rsp
#else
#define CODE_AT Eip
#define STACK_AT Esp
#endif

// Whether a word on a stack is an address in our code [lo, hi) or, in the hook build, the original's.
static bool IsCode(uintptr_t v, uintptr_t lo, uintptr_t hi)
{
#ifndef RE_STANDALONE
    if (v >= 0x401000 && v < 0x519410)
        return true;
#endif
    return v >= lo && v < hi;
}

static void SendKey(int scan, bool up)
{
    INPUT in = { .type = INPUT_KEYBOARD };
    in.ki.wScan = (WORD)(scan & 0x7f);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (scan & 0x80 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    SendInput(1, &in, sizeof in);
}

static DWORD WINAPI KeyThread(LPVOID arg)
{
    DWORD start = GetTickCount();
    for (const char* p = arg; p != NULL; p = strchr(p, ',')) {
        if (*p == ',')
            p++;
        double sec;
        int scan, hold = 150;
        if (sscanf(p, "%lf:%d:%d", &sec, &scan, &hold) < 2)
            break;
        DWORD at = start + (DWORD)(sec * 1000.0);
        while ((LONG)(at - GetTickCount()) > 0)
            Sleep(5);
        SendKey(scan, false);
        if (hold < 0)
            continue;
        Sleep(hold);
        SendKey(scan, true);
    }
    return 0;
}

static void LogHang(void);

// Logs a thread's position and the code addresses on its stack.
static void LogThread(DWORD id)
{
    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, id);
    if (thread == NULL)
        return;
    MEMORY_BASIC_INFORMATION code, stack;
    CONTEXT c = { .ContextFlags = CONTEXT_CONTROL };
    uintptr_t found[40];
    int count = 0;
    VirtualQuery((void*)LogHang, &code, sizeof code);
    const uintptr_t lo = (uintptr_t)code.BaseAddress, hi = lo + code.RegionSize;
    // Nothing that takes a lock while the thread is stopped.
    if (SuspendThread(thread) != (DWORD)-1) {
        if (GetThreadContext(thread, &c) && VirtualQuery((void*)c.STACK_AT, &stack, sizeof stack)) {
            const uintptr_t end = (uintptr_t)stack.BaseAddress + stack.RegionSize;
            for (uintptr_t p = c.STACK_AT & ~(sizeof p - 1); p + sizeof p <= end && count < 40; p += sizeof p) {
                const uintptr_t v = *(uintptr_t*)p;
                if (IsCode(v, lo, hi))
                    found[count++] = v;
            }
        }
        ResumeThread(thread);
    }
    CloseHandle(thread);
    re_Log("hang: thread %lu, at %p, LogHang at %p", id, (void*)c.CODE_AT, (void*)LogHang);
    for (int i = 0; i < count; i++)
        re_Log("hang: stack %p", (void*)found[i]);
}

static void LogHang(void)
{
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 e = { .dwSize = sizeof e };
    for (BOOL ok = Thread32First(all, &e); ok; ok = Thread32Next(all, &e))
        if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != GetCurrentThreadId())
            LogThread(e.th32ThreadID);
    CloseHandle(all);
}

// Logs a crash and the code addresses on the stack, then lets it happen.
static LONG WINAPI LogCrash(EXCEPTION_POINTERS* x)
{
    static bool done;
    if (x->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || done)
        return EXCEPTION_CONTINUE_SEARCH;
    done = true;
    MEMORY_BASIC_INFORMATION code, stack;
    VirtualQuery((void*)LogHang, &code, sizeof code);
    const uintptr_t lo = (uintptr_t)code.BaseAddress, hi = lo + code.RegionSize;
    uintptr_t sp = x->ContextRecord->STACK_AT & ~(sizeof sp - 1);
    re_Log("crash: thread %lu, at %p, LogHang at %p", GetCurrentThreadId(), (void*)x->ContextRecord->CODE_AT, (void*)LogHang);
    if (VirtualQuery((void*)sp, &stack, sizeof stack)) {
        const uintptr_t end = (uintptr_t)stack.BaseAddress + stack.RegionSize;
        for (int n = 0; sp + sizeof sp <= end && n < 40; sp += sizeof sp) {
            const uintptr_t v = *(uintptr_t*)sp;
            if (IsCode(v, lo, hi)) {
                re_Log("crash: stack %p", (void*)v);
                n++;
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static DWORD WINAPI ClockThread(LPVOID arg)
{
    (void)arg;
    unsigned last = 0;
    int still = 0;
    for (int i = 1;; i++) {
        Sleep(1000);
        re_Log("clock %d s: level %u, game time %.2f, frames %u, cutscene %u, mode %u, flags %x", i,
               RE_GLOBAL(0x00542D34, unsigned char), (double)RE_GLOBAL(0x00543040, float), RE_GLOBAL(0x00542D28, unsigned),
               RE_GLOBAL(0x005430FC, unsigned char), RE_GLOBAL(0x00543858, unsigned), RE_GLOBAL(0x00543854, unsigned));
        unsigned frames = RE_GLOBAL(0x00542D28, unsigned);
        still = frames == last ? still + 1 : 0;
        last = frames;
        if (still == 3 || still == 5)
            LogHang();
    }
    return 0;
}

void re_InstallMemoryCheck(void);

void re_InstallTestKeys(void)
{
    re_InstallMemoryCheck();
#ifndef _WIN64
    if (getenv("RE_CLOCK") != NULL)
#endif
        AddVectoredExceptionHandler(1, LogCrash);     // in 64 bits always
    if (getenv("RE_CLOCK") != NULL)
        CloseHandle(CreateThread(NULL, 0, ClockThread, NULL, 0, NULL));
    const char* env = getenv("RE_KEYS");
    if (env == NULL || *env == 0)
        return;
    CloseHandle(CreateThread(NULL, 0, KeyThread, _strdup(env), 0, NULL));
    re_Log("bfn_re: test keys %s", env);
}
