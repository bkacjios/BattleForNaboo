// The object handlers of the player craft types (Players_Create picks one by type) and their spray effects.
// ghidra: 126
#pragma once
#include "craft/craft_vars.h"
#include "main/model.h"
#include "main/object.h"

s32 __fastcall CraftStap_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftGian_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftFlash_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftNaboo_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftGunboat_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftCruiser_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftBomber_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftAat_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftSwamp_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftRoyal_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall CraftInfiltrator_Handler(GameObj* obj, s32 msg, void* data);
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
