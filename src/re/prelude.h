// Included in front of every source file (-include re/prelude.h, see CMakeLists.txt): the
// standard C headers every file needs.
#pragma once

// P32: a pointer that is stored in the game's memory, as in "Craft* P32 owner;". It is 4 bytes in every build, so that
// structures and the original's data keep their layout; locals, parameters and results are plain pointers. With RE_64
// (64-bit builds) it is the low half of the address, and the compiler converts at each use (tools/ptr32).
#ifdef RE_64
#define P32 __ptr32
#else
#define P32
#endif

#if defined(RE_64) && defined(RE_GAME_CODE)
// The formats of the game mean 32 bits by %ld: src/re/libs64.c.
#include <stdarg.h>
#include <stdio.h>
#define sprintf re_sprintf
#define vsprintf re_vsprintf
#define printf re_printf
#define fprintf re_fprintf
#define sscanf re_sscanf
int re_sprintf(char* out, const char* format, ...);
int re_vsprintf(char* out, const char* format, va_list args);
int re_printf(const char* format, ...);
int re_fprintf(FILE* f, const char* format, ...);
int re_sscanf(const char* text, const char* format, ...);
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The size of a structure of the original, checked where its layout is the original's.
// RE_LAYOUT: stored pointers are marked P32, so every build of the game has that layout.
// RE_LAYOUT32: a portable structure, with ordinary pointers. Only 32-bit builds have the original's layout, and there it
// matters: the hook DLL shares the structure with the original code. Allocate it with sizeof.
#define RE_LAYOUT(type, size) _Static_assert(sizeof(void* P32) != 4 || sizeof(type) == (size), #type)
#define RE_LAYOUT32(type, size) _Static_assert(sizeof(void*) != 4 || sizeof(type) == (size), #type)

#ifdef RE_64
// long double is double here (-mlong-double-64), but the C library's functions for it take the x87's.
#define __builtin_sinl __builtin_sin
#define __builtin_cosl __builtin_cos
#define __builtin_tanl __builtin_tan
#define __builtin_acosl __builtin_acos
#define __builtin_asinl __builtin_asin
#define __builtin_atanl __builtin_atan
#define __builtin_atan2l __builtin_atan2
#define __builtin_sqrtl __builtin_sqrt
#define __builtin_fabsl __builtin_fabs
#define __builtin_fmodl __builtin_fmod
#define __builtin_ceill __builtin_ceil
#define __builtin_floorl __builtin_floor
#define __builtin_rintl __builtin_rint
#define __builtin_powl __builtin_pow
#endif

#ifndef _WIN32
// The game's calling conventions, which the pointers in its data rely on.
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall __attribute__((fastcall))
#define __thiscall __attribute__((thiscall))
#endif
