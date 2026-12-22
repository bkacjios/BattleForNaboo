// The second set of projected shadows: forty slots in a pool, each a textured square over the ground.
// ghidra: 113
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

struct GroundShadow;

void __cdecl GroundShadows_Init(void);
void __cdecl GroundShadows_ClearPool(void);
void __cdecl GroundShadows_FreePool(void);
struct GroundShadow* __fastcall GroundShadow_Create(u32 kind, u8 keepHeight, u32 width, u32 length, u8 large);
void __fastcall GroundShadow_Free(struct GroundShadow* shadow);
void __fastcall GroundShadow_Project(ModelView* view, const ObjFrame* transform, struct GroundShadow* shadow, u32 mask);
