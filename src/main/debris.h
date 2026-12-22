// The bits drifting in the air around the player, and the textured ground sheet under the camera.
// ghidra: 114
#pragma once
#include "main/model.h"

void __cdecl Debris_Init(void);
void __cdecl Debris_LoadSheet(void);
void __fastcall Debris_Update(ModelView* views);
