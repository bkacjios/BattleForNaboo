// Help for unattended test runs.
// RE_CLOCK=1: logs the game's clock and frame count every second.
// RE_KEYS="SEC:SCANCODE[:HOLD_MS],...": key presses for unattended test runs, e.g. "8:28,10:28:200" (28 = Enter, 57 = Space,
// 200 = Up). SEC counts from the start and may have a fraction.
#include "re/hook.h"

#include <windows.h>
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
        Sleep(hold);
        SendKey(scan, true);
    }
    return 0;
}

static DWORD WINAPI ClockThread(LPVOID arg)
{
    (void)arg;
    for (int i = 1;; i++) {
        Sleep(1000);
        re_Log("clock %d s: level %u, game time %.2f, frames %u, cutscene %u, mode %u, flags %x", i,
               RE_GLOBAL(0x00542D34, unsigned char), (double)RE_GLOBAL(0x00543040, float), RE_GLOBAL(0x00542D28, unsigned),
               RE_GLOBAL(0x005430FC, unsigned char), RE_GLOBAL(0x00543858, unsigned), RE_GLOBAL(0x00543854, unsigned));
    }
    return 0;
}

void re_InstallTestKeys(void)
{
    if (getenv("RE_CLOCK") != NULL)
        CloseHandle(CreateThread(NULL, 0, ClockThread, NULL, 0, NULL));
    const char* env = getenv("RE_KEYS");
    if (env == NULL || *env == 0)
        return;
    CloseHandle(CreateThread(NULL, 0, KeyThread, _strdup(env), 0, NULL));
    re_Log("bfn_re: test keys %s", env);
}
