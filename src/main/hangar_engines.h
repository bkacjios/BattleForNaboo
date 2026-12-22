// The glow and particles of the engines of the craft that flies out of the hangar.
// ghidra: 110
#pragma once
#include "main/model.h"
#include "main/object.h"

void __fastcall HangarEngines_Create(ModelInst* inst, const ObjFrame* frame, u32 craft);
void __cdecl HangarEngines_InitParticles(void);
void __fastcall HangarEngines_Draw(ModelView* views);
void __fastcall HangarEngines_Nop(const HalVec3* pos, u32 unused, f32 dt);
