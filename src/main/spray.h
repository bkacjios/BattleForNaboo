// The pool of sprite objects behind the sprays, and the random points they are drawn with.
// ghidra: 111
#pragma once
#include "hal/hal.h"

void* __cdecl Spray_Alloc(void);
void __fastcall Spray_RandomPoints(s16 (*points)[4], s32 count, f32 low, f32 high);
