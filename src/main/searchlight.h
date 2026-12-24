// The searchlight towers: two joints swinging to and fro, the beam, and what is left when one is destroyed.
// ghidra: 109
#pragma once
#include "main/model.h"
#include "weapons/shot.h"
#include "main/object.h"

struct SearchlightMem;

s32 __fastcall Searchlight_Handler(GameObj* obj, s32 msg, void* data);
void __fastcall Searchlight_Explode(const HalVec3* pos, ModelInst* inst, u32 unused1, u32 unused2);
void __fastcall Searchlight_Sparks(GameObj* obj, const CollideHit* hit);
void __thiscall Searchlight_Aim(struct SearchlightMem* m, f32 dt);
void __fastcall Searchlight_TurnNode(const ModelNode* def, ModelInstNode* node, f32 angle, u32 axis);
