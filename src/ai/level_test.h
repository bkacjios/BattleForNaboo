// The unused test object of the level handlers, and the thunk among the sound functions.
// ghidra: 127
#pragma once
#include "main/object.h"

void __cdecl Sound_StopAmbientThunk(void);
s32 __fastcall TestCube_Handler(GameObj* obj, s32 msg, void* data);
