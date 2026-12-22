// Effects: balls of quads, particle streams, debris chunks and the large explosions.
// ghidra: 130
#pragma once
#include "main/sfx_local.h"

void __cdecl Sfx_InitBurstQuads(void);
void __cdecl Sfx_InitQupa(void);
u32 __fastcall Sfx_SpawnBurstSphere(const HalVec3* pos, const u8* color, f32 seconds, f32 radius, f32 startSize,
                                    f32 endSize, u32 room, f32 gravity);
u32 __fastcall Sfx_SpawnBurstSphereBody(const ObjBody* body, const u8* color, f32 seconds, f32 radius, f32 startSize,
                                        f32 endSize, u32 room, f32 gravity);
s32 __fastcall Sfx_BurstSphereHandler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Sfx_QupaHandler(GameObj* obj, s32 msg, void* data);
void __fastcall Sfx_SpawnExplosionCluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 size, f32 size2);
void __fastcall Sfx_SpawnDebrisCluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 rateLow, f32 rateRange,
                                       f32 sizeLow, f32 sizeRange, f32 lifeLow, f32 lifeRange, f32 speedLow,
                                       f32 speedRange, s32 base, s32 range, u32 room);
void __fastcall Sfx_ScriptExplosion(u32 which, const HalVec3* pos);
s32 __fastcall Sfx_ChunkHandler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Sfx_TimedHandler(GameObj* obj, s32 msg, void* data);
