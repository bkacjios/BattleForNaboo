// re_Log: our own log, bfn_hooks.log in the game's folder and OutputDebugString.
#include "re/hook.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static FILE* P32 g_logFile = NULL;

void re_Log(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf - 2, fmt, ap);
    va_end(ap);
    // Some callers end the message with a newline themselves: drop it, so that each message ends with exactly one.
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';
    strcat(buf, "\n");

    OutputDebugStringA(buf);
    if (!g_logFile)
        g_logFile = fopen("bfn_hooks.log", "a");
    if (g_logFile) {
        fputs(buf, g_logFile);
        fflush(g_logFile);
    }
}
