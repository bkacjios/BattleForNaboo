// The game's random number generator (Park-Miller, 16807 mod 2^31 - 1).
// ghidra: 82
#pragma once
#include "hal/hal.h"

void __fastcall Random_SetSeed(u32 seed);
x87_ret __cdecl Random_Float(void);
u32 __cdecl Random_Next(void);
