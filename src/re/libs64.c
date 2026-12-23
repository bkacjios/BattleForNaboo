// RE_64: the C library for the game's code. The original's tables and code call it with addresses in 32 bits.
#ifdef RE_64

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "re/hook.h"

// ---- C library ----
// The game's scripts and tables call these with addresses as 32-bit numbers. The compiler plugin (tools/ptr32) completes the
// parameters of functions compiled here, not those of the system's library.

#include <ctype.h>
#include <string.h>
#include <strings.h>

char* _strupr(char* s);

void* re_memset(void* p, int c, uint32_t n) { return memset(p, c, n); }
void* re_memcpy(void* d, const void* s, uint32_t n) { return memcpy(d, s, n); }
void* re_memmove(void* d, const void* s, uint32_t n) { return memmove(d, s, n); }
int re_strcmp(const char* a, const char* b) { return strcmp(a, b); }
char* re_strcpy(char* d, const char* s) { return strcpy(d, s); }
char* re_strcat(char* d, const char* s) { return strcat(d, s); }
uint32_t re_strlen(const char* s) { return (uint32_t)strlen(s); }
char* re_strchr(const char* s, int c) { return strchr(s, c); }
int re_atol(const char* s) { return atoi(s); }
int re_atoi(const char* s) { return atoi(s); }
char* re__strupr(char* s) { return _strupr(s); }
int re__stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
int re__strnicmp(const char* a, const char* b, uint32_t n) { return strncasecmp(a, b, n); }

// printf of a 32-bit program: "l" changes nothing, "ll" and "I64" are 64 bits. One conversion after another, by the
// system's snprintf. Returns the length; writes at most `size` bytes.
#undef sprintf
#undef vsprintf
#undef printf
#undef fprintf
#undef sscanf
static int Format(char* out, size_t size, const char* f, va_list args)
{
    va_list ap;
    va_copy(ap, args);
    size_t n = 0;
    while (*f) {
        char* to = n < size ? out + n : NULL;
        const size_t room = n < size ? size - n : 0;
        if (*f != '%' || f[1] == '%') {
            if (room > 1)
                *to = *f;
            f += *f == '%' ? 2 : 1;
            n++;
            continue;
        }
        char spec[32] = "%";
        size_t k = 1;
        int wide = 0;
        for (f++; *f && strchr("-+ #0123456789.*", *f); f++) {
            if (*f == '*')
                k += (size_t)snprintf(spec + k, k < 20 ? 12 : 0, "%d", va_arg(ap, int));
            else if (k < 20)
                spec[k++] = *f;
        }
        if (strncmp(f, "I64", 3) == 0)
            f += 3, wide = 1;
        else if (strncmp(f, "ll", 2) == 0)
            f += 2, wide = 1;
        else if (*f == 'l' || *f == 'L')
            f++;
        else
            while (*f == 'h')
                spec[k++] = *f++;
        if (wide)
            spec[k++] = 'l', spec[k++] = 'l';
        if (!*f)
            break;
        const char c = *f++;
        spec[k++] = c;
        spec[k] = 0;
        int got = 0;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
        if (strchr("eEfFgG", c))
            got = snprintf(to, room, spec, va_arg(ap, double));
        else if (c == 's' || c == 'p')
            got = snprintf(to, room, spec, (void*)va_arg(ap, uintptr_t));   // completed by the plugin
        else if (wide)
            got = snprintf(to, room, spec, va_arg(ap, long long));
        else if (strchr("diouxXc", c))
            got = snprintf(to, room, spec, va_arg(ap, int));
#pragma clang diagnostic pop
        n += got > 0 ? (size_t)got : 0;
    }
    va_end(ap);
    if (size)
        out[n < size ? n : size - 1] = 0;
    return (int)n;
}

int re_vsprintf(char* out, const char* format, va_list args) { return Format(out, 0x7fffffff, format, args); }

int re_sprintf(char* out, const char* format, ...)
{
    va_list a;
    va_start(a, format);
    const int n = Format(out, 0x7fffffff, format, a);
    va_end(a);
    return n;
}

static int Print(FILE* f, const char* format, va_list a)
{
    const int n = Format(NULL, 0, format, a);
    char* text = malloc((size_t)n + 1);
    Format(text, (size_t)n + 1, format, a);
    fwrite(text, 1, (size_t)n, f);
    free(text);
    return n;
}

int re_printf(const char* format, ...)
{
    va_list a;
    va_start(a, format);
    const int n = Print(stdout, format, a);
    va_end(a);
    return n;
}

int re_fprintf(FILE* f, const char* format, ...)
{
    va_list a;
    va_start(a, format);
    const int n = Print(f, format, a);
    va_end(a);
    return n;
}

// scanf: "%ld" stores 32 bits too. "%lf" stays a double.
int re_sscanf(const char* text, const char* format, ...)
{
    char f[512];
    size_t k = 0;
    int spec = 0;
    void* to[16];
    for (const char* s = format; *s && k < sizeof f - 1; s++) {
        if (*s == '%')
            spec = !spec;
        else if (spec && *s == 'l' && s[1] && strchr("dioux", tolower((unsigned char)s[1])))
            continue;
        else if (spec && (isalpha((unsigned char)*s) || *s == '['))
            spec = *s == 'l' || *s == 'h';
        f[k++] = *s;
    }
    f[k] = 0;
    va_list a;
    va_start(a, format);
    for (int i = 0; i < 16; i++)     // more than are there does no harm: sscanf takes those of its format
        to[i] = (void*)va_arg(a, uintptr_t);
    va_end(a);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
#pragma clang diagnostic ignored "-Wformat-security"
    return sscanf(text, f, to[0], to[1], to[2], to[3], to[4], to[5], to[6], to[7], to[8], to[9], to[10], to[11], to[12], to[13],
        to[14], to[15]);
#pragma clang diagnostic pop
}

#endif
