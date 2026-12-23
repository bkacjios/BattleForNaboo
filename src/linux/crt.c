// Native Linux build: library functions that only Windows has.
#include "linux.h"

#include <ctype.h>
#include <stdlib.h>

char* _strupr(char* s)
{
    for (char* p = s; *p; p++)
        *p = (char)(*p >= 'a' && *p <= 'z' ? *p - 0x20 : *p);
    return s;
}

void _splitpath(const char* path, char* drive, char* dir, char* name, char* ext)
{
    const char* p = path;
    if (p[0] && p[1] == ':')
        p += 2;
    const char *base = p, *dot = NULL;
    for (const char* q = p; *q; q++)
        if (*q == '\\' || *q == '/')
            base = q + 1;
    for (const char* q = base; *q; q++)
        if (*q == '.')
            dot = q;
    if (!dot)
        dot = base + strlen(base);
    if (drive)
        sprintf(drive, "%.*s", (int)(p - path), path);
    if (dir)
        sprintf(dir, "%.*s", (int)(base - p), p);
    if (name)
        sprintf(name, "%.*s", (int)(dot - base), base);
    if (ext)
        strcpy(ext, dot);
}

char* WINAPI lstrcpynA(char* out, const char* in, int size)
{
    if (size > 0)
        snprintf(out, (size_t)size, "%s", in);
    return out;
}

// ole32
int WINAPI StringFromGUID2(const void* guid, uint16_t* out, int size)
{
    const u8* g = guid;
    char s[39];
    sprintf(s, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", *(const u32*)g, *(const u16*)(g + 4), *(const u16*)(g + 6),
            g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    if (size < 39)
        return 0;
    for (int i = 0; i < 39; i++)
        out[i] = (u8)s[i];
    return 39;
}

// The import stubs of DirectDraw and DirectSound: there is no DirectDraw, the sound is SDL's (sdl/sound.c).
s32 WINAPI DirectDrawEnumerateExA(void* callback, void* context, u32 flags) { (void)callback, (void)context, (void)flags; return 0; }
s32 WINAPI DirectDrawCreate(void* guid, void* P32* out, void* outer) { (void)guid, (void)out, (void)outer; return (s32)0x80004005; }
s32 WINAPI DirectDrawCreateEx(void* guid, void* P32* out, void* iid, void* outer) { (void)guid, (void)out, (void)iid, (void)outer; return (s32)0x80004005; }
s32 WINAPI DirectSoundCreate(void* guid, void* P32* out, void* outer) { (void)guid, (void)out, (void)outer; return (s32)0x80004005; }
s32 WINAPI DirectSoundEnumerateA(void* callback, void* context) { (void)callback, (void)context; return 0; }
