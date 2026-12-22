// Included in front of every source file (-include re/prelude.h, see CMakeLists.txt): the
// standard C headers every file needs.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef _WIN32
// The game's calling conventions, which the pointers in its data rely on.
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall __attribute__((fastcall))
#define __thiscall __attribute__((thiscall))
#endif
