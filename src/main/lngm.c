// The text table ("lngm.dat"): translated texts by key.
//
// Lines "KEY<TAB>text" with C escapes. If the file starts with "RCNE", everything after that is XORed with 0xDD.
// The file stays in one buffer, cut into strings at the line ends and tabs, with a sorted index of the lines.
#include "re/hook.h"
#include "main/lngm.h"

#include <stdio.h>
#include <string.h>

RE_VAR(0x005423D8, char* P32* P32, g_TextLines);   // sorted by key; the text follows the key's NUL
RE_VAR_DEF(0x005423D8, 4, char* P32* P32, g_TextLines);
RE_VAR(0x005423DC, char* P32, g_TextBuffer);
RE_VAR_DEF(0x005423DC, 4, char* P32, g_TextBuffer);
#define g_TextLineCount RE_GLOBAL(0x005423E0, s32)

// The game's own runtime: the buffers are allocated and freed in different functions, and equal keys end up in the
// order its qsort leaves them.
typedef int (__cdecl *CompareFn)(const void* a, const void* b);
RE_FUNC(0x00504C03, void*, __cdecl, crt_malloc, (u32 size));
RE_FUNC(0x00504CB5, void, __cdecl, crt_free, (void* p));
RE_FUNC(0x00504D1E, void, __cdecl, crt_qsort, (void* base, u32 count, u32 size, CompareFn compare));
RE_FUNC(0x005051B8, void*, __cdecl, crt_bsearch, (const void* key, const void* base, u32 count, u32 size, CompareFn compare));
RE_FUNC(0x00511206, char*, __cdecl, crt_strupr, (char* s));

enum { TEXT_MAGIC = 0x454E4352 /* "RCNE" */, TEXT_KEY = 0xDD };

static int __cdecl CompareKeys(const void* a, const void* b)
{
    return strcmp(*(const char* P32 const*)a, *(const char* P32 const*)b);
}
RE_HOOK(0x0042B650, CompareKeys);

// The runtime's character classes. Quirk: indexed with a signed char, so characters from 0x80 up read the data in front
// of the table, and some of them count as digits.
#define g_CtypeTable RE_GLOBAL(0x00534AB0, const u16* P32)
#ifdef RE_FIXES
static bool IsDigit(char c) { return (g_CtypeTable[(u8)c] & 4) != 0; }
static bool IsHexDigit(char c) { return (g_CtypeTable[(u8)c] & 0x80) != 0; }
#else
static bool IsDigit(char c) { return (g_CtypeTable[(s8)c] & 4) != 0; }
static bool IsHexDigit(char c) { return (g_CtypeTable[(s8)c] & 0x80) != 0; }
#endif
static int ToLower(char c) { return c >= 'A' && c <= 'Z' ? c + 0x20 : c; }
static u8 HexValue(char c) { return (u8)(IsDigit(c) ? c - '0' : ToLower(c) - 'a' + 10); }

// Resolves the C escapes; dst may be src. Returns the length.
// Quirks: \\ and a digit always takes three digits, whatever they are; a single hex digit after \\x has to be 0-9; an
// unknown escape only loses its backslash.
s32 __fastcall TextTable_Unescape(char* dst, const char* src)
{
    char* out = dst;
    while (*src != 0) {
        if (*src != '\\') {
            *out++ = *src++;
            continue;
        }
        char c = src[1];
        if (IsDigit(c)) {
            u8 v = 0;
            for (int i = 1; i < 4; i++)
                v = (u8)(v << 3) | (u8)(src[i] - '0');
            *out++ = (char)v;
            src += 4;
            continue;
        }
        switch (c) {
        case 'a': *out++ = '\a'; break;
        case 'b': *out++ = '\b'; break;
        case 'f': *out++ = '\f'; break;
        case 'n': *out++ = '\n'; break;
        case 'r': *out++ = '\r'; break;
        case 't': *out++ = '\t'; break;
        case 'v': *out++ = '\v'; break;
        case '\\': *out++ = '\\'; break;
        case '?': *out++ = '?'; break;
        case '\'': *out++ = '\''; break;
        case '"': *out++ = '"'; break;
        case 'x':
        case 'X':
            if (IsHexDigit(src[2]) && IsHexDigit(src[3])) {
                *out++ = (char)(HexValue(src[2]) << 4 | HexValue(src[3]));
                src += 4;
            } else if (IsDigit(src[2])) {
                *out++ = src[2] - '0';
                src += 3;
            } else {
                src++;
            }
            continue;
        default:
            src++;
            continue;
        }
        src += 2;
    }
    *out = 0;
    return out - dst;
}
RE_HOOK(0x0042B770, TextTable_Unescape);

static bool IsLineEnd(char c) { return c == '\r' || c == '\n'; }

// Returns 0 if there is no such file.
// Quirk: without a line end the last line runs on behind the buffer.
u32 __fastcall TextTable_Load(const char* fileName)
{
    g_TextLineCount = 0;
    FILE* f = fopen(fileName, "rb");
    if (f == NULL)
        return 0;
    u32 magic;
    fread(&magic, 4, 1, f);
    fseek(f, 0, SEEK_END);
    s32 size = ftell(f);
    fseek(f, 0, SEEK_SET);
#ifdef RE_FIXES
    g_TextBuffer = (char*)crt_malloc(size + 1);
#else
    g_TextBuffer = (char*)crt_malloc(size);
#endif
    fread(g_TextBuffer, size, 1, f);
    fclose(f);
    if (magic == TEXT_MAGIC) {
        size -= 4;
        for (s32 i = 0; i < size; i++)
            g_TextBuffer[i] = g_TextBuffer[i + 4] ^ TEXT_KEY;
    }
#ifdef RE_FIXES
    g_TextBuffer[size] = 0;
#endif

    char* end = g_TextBuffer + size;
    char* p = g_TextBuffer;
    do {
        while (p < end && !IsLineEnd(*p))
            p++;
        while (p < end && IsLineEnd(*p))
            p++;
        g_TextLineCount++;
    } while (p < end - 1);

    g_TextLines = (char* P32*)crt_malloc(g_TextLineCount * sizeof(char* P32));
    char* line = g_TextBuffer;
    s32 n = 0;
    do {
        p = line;
        while (p < end && !IsLineEnd(*p))
            p++;
        while (p < end && IsLineEnd(*p))
            *p++ = 0;
        TextTable_Unescape(line, line);
        char* tab = strchr(line, '\t');
        if (tab != NULL)
            *tab = 0;
        crt_strupr(line);
        g_TextLines[n++] = line;
        line = p;
    } while (line < end - 1);
    crt_qsort(g_TextLines, g_TextLineCount, sizeof(char* P32), (CompareFn)RE_CODE(0x0042B650));
    return 1;
}
RE_HOOK(0x0042B440, TextTable_Load);

// Quirk: the pointers keep their values.
void __cdecl TextTable_Free(void)
{
    if (g_TextBuffer != NULL)
        crt_free(g_TextBuffer);
    if (g_TextLines != NULL)
        crt_free(g_TextLines);
#ifdef RE_FIXES
    g_TextBuffer = NULL;
    g_TextLines = NULL;
#endif
}
RE_HOOK(0x0042B6A0, TextTable_Free);

// The text for a key (upper case), NULL if there is none or it is empty.
char* __fastcall TextTable_Find(const char* P32 key)
{
    if (key == NULL || key[0] == 0)
        return NULL;
    char* P32* line = (char* P32*)crt_bsearch(&key, g_TextLines, g_TextLineCount, sizeof(char* P32), (CompareFn)RE_CODE(0x0042B650));
    if (line == NULL)
        return NULL;
    char* text = *line + strlen(*line) + 1;
    return *text != 0 ? text : NULL;
}
RE_HOOK(0x0042B6E0, TextTable_Find);
