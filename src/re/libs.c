// RE_STANDALONE only: the library functions the game was linked with, under their original addresses (src/re/hook.h). The
// C library (MSVC 6) becomes the compiler's, except where the game can see a difference: qsort and bsearch, whose order
// of equal elements depends on how they are written.
#ifdef RE_STANDALONE

#include "re/hook.h"
#include "gsys/base.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined _WIN32 && !defined _WIN64
#define LIB_NAME(fn) "_" #fn
#define STDCALL(fn, bytes) fn@bytes
#else
#define LIB_NAME(fn) #fn
#define STDCALL(fn, bytes) fn       // src/linux
#endif
#define RE_LIB2(addr, fn) \
    __asm__(".text\n.p2align 2\n.globl re_fn_" #addr "\nre_fn_" #addr ":\n\tjmp " LIB_NAME(fn) "\n");
#define RE_LIB(addr, fn) RE_LIB2(addr, fn)
#define KEEP __attribute__((used))

typedef int(__cdecl* re_CompareFn)(const void*, const void*);

static void re_Swap(char* a, char* b, u32 width)
{
    if (a != b)
        while (width--) {
            char t = *a;
            *a++ = *b;
            *b++ = t;
        }
}

// Selection sort of up to 8 elements.
static void re_ShortSort(char* lo, char* hi, u32 width, re_CompareFn comp)
{
    while (hi > lo) {
        char* max = lo;
        for (char* p = lo + width; p <= hi; p += width)
            if (comp(p, max) > 0)
                max = p;
        re_Swap(max, hi, width);
        hi -= width;
    }
}

KEEP void __cdecl re_qsort(void* base, u32 num, u32 width, re_CompareFn comp)
{
    char * loStack[30], * hiStack[30];
    int sp = 0;
    if (num < 2 || width == 0)
        return;
    char* lo = base;
    char* hi = lo + width * (num - 1);
    for (;;) {
        u32 size = (u32)(hi - lo) / width + 1;
        if (size <= 8) {
            re_ShortSort(lo, hi, width, comp);
        } else {
            char* mid = lo + (size / 2) * width;
            re_Swap(mid, lo, width);
            char* l = lo;
            char* h = hi + width;
            for (;;) {
                do
                    l += width;
                while (l <= hi && comp(l, lo) <= 0);
                do
                    h -= width;
                while (h > lo && comp(h, lo) >= 0);
                if (h < l)
                    break;
                re_Swap(l, h, width);
            }
            re_Swap(lo, h, width);
            if (h - 1 - lo >= hi - l) {
                if (lo + width < h) {
                    loStack[sp] = lo;
                    hiStack[sp] = h - width;
                    sp++;
                }
                if (l < hi) {
                    lo = l;
                    continue;
                }
            } else {
                if (l < hi) {
                    loStack[sp] = l;
                    hiStack[sp] = hi;
                    sp++;
                }
                if (lo + width < h) {
                    hi = h - width;
                    continue;
                }
            }
        }
        if (--sp < 0)
            return;
        lo = loStack[sp];
        hi = hiStack[sp];
    }
}

KEEP void* __cdecl re_bsearch(const void* key, const void* base, u32 num, u32 width, re_CompareFn compare)
{
    if (num == 0)
        return NULL;
    char* lo = (char*)base;
    char* hi = (char*)base + (num - 1) * width;
    while (lo <= hi) {
        u32 half = num >> 1;
        if (half != 0) {
            char* mid = lo + ((num & 1) ? half : half - 1) * width;
            int r = compare(key, mid);
            if (r == 0)
                return mid;
            if (r < 0) {
                hi = mid - width;
                num = (num & 1) ? half : half - 1;
            } else {
                lo = mid + width;
                num = half;
            }
        } else if (num != 0) {
            return compare(key, lo) ? NULL : lo;
        } else {
            break;
        }
    }
    return NULL;
}

RE_LIB(0x00504644, sprintf)
RE_LIB(0x005049FD, printf)
RE_LIB(0x00504C03, malloc)
RE_LIB(0x00504CB5, free)
RE_LIB(0x00504D1E, re_qsort)
RE_LIB(0x005051B8, re_bsearch)
RE_LIB(0x005055F6, free)            // operator delete
RE_LIB(0x00505601, malloc)          // operator new
RE_LIB(0x005056EF, atexit)
RE_LIB(0x0050596A, atoi)
RE_LIB(0x00505A37, toupper)
RE_LIB(0x00511206, _strupr)

RE_LIB(0x004F2C94, STDCALL(DirectDrawEnumerateExA, 12))
RE_LIB(0x004F2C9A, STDCALL(DirectDrawCreate, 12))
RE_LIB(0x004F2CA0, STDCALL(DirectDrawCreateEx, 16))
RE_LIB(0x004F3FE0, STDCALL(DirectInputCreateA, 16))
RE_LIB(0x005111FA, STDCALL(DirectSoundCreate, 12))
RE_LIB(0x00511200, STDCALL(DirectSoundEnumerateA, 8))

#endif
