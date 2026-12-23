// The object handlers of the player craft types (Players_Create picks one by type) and their spray effects.
// ghidra: 126
#pragma once
#include "craft/craft_vars.h"
#include "main/model.h"
#include "main/object.h"

s32 __fastcall CraftType1_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType2_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType3_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType4_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType5_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType6_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType7_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType8_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType9_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType10_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftType11_Handler(GameObj* obj, s32 msg, void* data);
void __fastcall CraftType1_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType2_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType3_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType4_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType5_Effects(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType6_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType7_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType8_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType9_Spray(GameObj* obj, CraftObj* vars, f32 dt);
void __fastcall CraftType11_Spray(GameObj* obj, CraftObj* vars, f32 dt);
