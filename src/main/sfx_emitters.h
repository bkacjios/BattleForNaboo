// Effects: fire and spray emitters, jets, and the helpers that place effects on an object or a surface.
// ghidra: 129
#pragma once
#include "main/sfx_local.h"

ObjId __fastcall Sfx_SpawnFireEmitter(const HalVec3* pos, ObjId parent, f32 amount, f32 size, f32 seconds, f32 limit);
void __fastcall Sfx_GetObjectExtents(ObjId id, HalVec3* size, HalVec3* center);
void __fastcall Sfx_RandomSurfacePointEx(ObjId id, HalVec3* world, HalVec3* local, f32 spread);
void __fastcall Sfx_DamageEffect(const void* damage, u32 type);
s32 __fastcall Sfx_JetHandler(GameObj* obj, s32 msg, void* data);
ObjId __fastcall Sfx_SpawnSprayEmitter(ObjId owner, const ObjBody* body, const HalVec3* offset, f32 size, f32 rate,
                                       const u32* colors, f32 unused);
void __fastcall Sfx_SpawnThrust(u32 water, ObjId owner, const ObjBody* body, f32 speed, f32 yaw, f32 pitch, f32 length,
                                f32 seconds, const HalVec3* offset, f32 size, f32 unused, u32 unused2);
x87_ret __fastcall Sfx_SurfaceHeight(const GameObj* obj, const HalVec3* pos, u8 probe);
x87_ret __fastcall Sfx_SurfaceHeightAt(const GameObj* obj, u8 probe);
