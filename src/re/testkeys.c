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
    DWORD found[40];
    int count = 0;
    VirtualQuery((void*)LogHang, &code, sizeof code);
    DWORD lo = (DWORD)code.BaseAddress, hi = lo + (DWORD)code.RegionSize;
    // Nothing that takes a lock while the thread is stopped.
    if (SuspendThread(thread) != (DWORD)-1) {
        if (GetThreadContext(thread, &c) && VirtualQuery((void*)c.Esp, &stack, sizeof stack)) {
            DWORD end = (DWORD)stack.BaseAddress + (DWORD)stack.RegionSize;
            for (DWORD p = c.Esp & ~3u; p + 4 <= end && count < 40; p += 4) {
                DWORD v = *(DWORD*)p;
                if ((v >= lo && v < hi) || (v >= 0x401000 && v < 0x519410))
                    found[count++] = v;
            }
        }
        ResumeThread(thread);
    }
    CloseHandle(thread);
    re_Log("hang: thread %lu, eip %08lX, LogHang at %p", id, c.Eip, (void*)LogHang);
    for (int i = 0; i < count; i++)
        re_Log("hang: stack %08lX", found[i]);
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
    DWORD lo = (DWORD)code.BaseAddress, hi = lo + (DWORD)code.RegionSize, esp = x->ContextRecord->Esp & ~3u;
    re_Log("crash: thread %lu, eip %08lX, LogHang at %p", GetCurrentThreadId(), x->ContextRecord->Eip, (void*)LogHang);
    if (VirtualQuery((void*)esp, &stack, sizeof stack)) {
        DWORD end = (DWORD)stack.BaseAddress + (DWORD)stack.RegionSize;
        for (int n = 0; esp + 4 <= end && n < 40; esp += 4) {
            DWORD v = *(DWORD*)esp;
            if ((v >= lo && v < hi) || (v >= 0x401000 && v < 0x519410)) {
                re_Log("crash: stack %08lX", v);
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
    if (getenv("RE_CLOCK") != NULL) {
        AddVectoredExceptionHandler(1, LogCrash);
        CloseHandle(CreateThread(NULL, 0, ClockThread, NULL, 0, NULL));
    }
    const char* env = getenv("RE_KEYS");
    if (env == NULL || *env == 0)
        return;
    CloseHandle(CreateThread(NULL, 0, KeyThread, _strdup(env), 0, NULL));
    re_Log("bfn_re: test keys %s", env);
}
