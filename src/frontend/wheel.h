// The wheel of letters that the pages with a name to type turn: a drum of 29 quads, one for each letter.
// ghidra: 141
#pragma once

#include "hal/hal.h"

void __stdcall Wheel_Create(f32 x, f32 y, f32 tilt, f32 scale);
void __cdecl Wheel_Free(void);
void __fastcall Wheel_PlaceLetter(u8 letter, f32 scale);
void __stdcall Wheel_SetPlace(f32 x, f32 y, f32 tilt, f32 scale);
u8 __fastcall Wheel_Update(u8 input, u8 pulse, f32 visibility);
void __stdcall Wheel_SetAlpha(f32 alpha);
