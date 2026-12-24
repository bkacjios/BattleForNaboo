// Included in front of every source file (-include re/prelude.h, see CMakeLists.txt): the
// standard C headers every file needs.
#pragma once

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

// The size of a structure of the original.
// RE_LAYOUT: one without pointers, or in a file: the same in every build.
// RE_LAYOUT32: one with pointers. Only 32-bit builds have the original's layout, and there it matters: the hook DLL shares the
// structure with the original code. Allocate it with sizeof.
// RE_CHECK_LAYOUT, RE_CHECK_LAYOUT32: any other condition on a layout, for example an offset.
#define RE_LAYOUT(type, size) _Static_assert(sizeof(type) == (size), #type)
#define RE_LAYOUT32(type, size) _Static_assert(sizeof(void*) != 4 || sizeof(type) == (size), #type)
#define RE_CHECK_LAYOUT(cond, msg) _Static_assert(cond, msg)
#define RE_CHECK_LAYOUT32(cond, msg) _Static_assert(sizeof(void*) != 4 || (cond), msg)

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
#include <math.h>
#define sinl sin
#define cosl cos
#define tanl tan
#define acosl acos
#define asinl asin
#define atanl atan
#define atan2l atan2
#define sqrtl sqrt
#define fabsl fabs
#define fmodl fmod
#define ceill ceil
#define floorl floor
#define rintl rint
#define powl pow
#endif

#ifndef _WIN32
// The game's calling conventions, which the pointers in its data rely on.
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall __attribute__((fastcall))
#define __thiscall __attribute__((thiscall))
#endif
