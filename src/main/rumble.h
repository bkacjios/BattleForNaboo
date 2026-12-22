// Force feedback for the players' craft: the effects of the joystick.
// ghidra: 108
#pragma once
#include "craft/players.h"

void __thiscall Players_Rumble(Players* players, u32 n, s32 effect);
void __thiscall Players_StopRumble(Players* players, u32 n);
void __thiscall Players_InitRumble(Players* players, u32 n);
