// Sound and visual effects: the small spawn functions and helpers.
// ghidra: 89
#pragma once
#include "main/sfx_local.h"

u32 __fastcall Sfx_SpawnDebris(const HalVec3* pos, const HalVec3* vel, f32 smokeRate, f32 size, f32 smokeLife, u16 room);
u32 __fastcall Sfx_SpawnShockwave(u32 type, const SfxTransform* transform, const u8* color, f32 startSize, f32 endSize,
                                  f32 duration);
u32 __fastcall Sfx_SpawnFlashDefault(const HalVec3* pos, const HalVec3* up, const u8* color, f32 end, f32 duration);
void __fastcall Sfx_SendMsg9(u32 id);
x87_ret __fastcall Sfx_DistanceToView(const HalVec3* pos);
void __fastcall Sfx_SpawnBurningWreck(const HalVec3* pos, ObjId wreck, f32 size, u8 smoke);
void __thiscall Sfx_SpawnBigExplosion(const HalVec3* pos, f32 size);
u32 __fastcall Sfx_SpawnSprite(const HalVec3* pos, u32 unused, f32 startSize, f32 endSize, f32 aspect, f32 widthScale,
                               f32 heightScale, f32 approach, f32 fadeStart, f32 seconds);
u32 __fastcall Sfx_SpawnSpriteDefault(const HalVec3* pos, u32 unused, f32 startSize, f32 endSize, f32 seconds);
void __fastcall Sfx_PointOnRay(const void* hit, const HalVec3* fallback, HalVec3* out, f32 t);
void __fastcall Sfx_RandomSurfacePoint(ObjId id, HalVec3* world, f32 spread);
void __fastcall Sfx_RandomSurfacePointLocal(ObjId id, HalVec3* point, f32 spread);
u32 __fastcall Sfx_Spawn_4DA3A0(const QupaDef* def, u16 room);
u32 __fastcall Sfx_Spawn_4DB630(const HalVec3* pos, const HalVec3* vel, u32 c, u32 size, u32 unk_08);
u32 __fastcall Sfx_Spawn_4DBA10(u32 kind, const HalVec3* pos, u32 delay, const HalVec3* up, const HalVec3* side,
                                const ObjBody* body);
x87_ret __thiscall Sfx_GroundHeight(u8 alternate, f32 x, f32 z);
s32 __fastcall Sfx_ClassOfKind(u32 kind);
s32 __fastcall Sfx_ShockwaveHandler(GameObj* obj, s32 msg, void* data);
u32 __fastcall Sfx_SpawnExplosionFlash(u32 type, const HalVec3* pos, const HalVec3* up, const u8* color, f32 start,
                                       f32 end, f32 height, f32 duration);
u32 __fastcall Sfx_SpawnFlash(const HalVec3* pos, const HalVec3* up, const u8* color, f32 start, f32 end, f32 duration);
s32 __fastcall Sfx_SpriteHandler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Sfx_WreckSmokeHandler(GameObj* obj, s32 msg, void* data);
void __fastcall Sfx_RandomDirFromCamera(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 base, u8 aroundUp);
void __thiscall Sfx_SpawnWaterSplash(const HalVec3* pos, f32 start, f32 end, f32 height, f32 spin, f32 seconds);
ObjId __fastcall Sfx_SpawnSmokeEmitter(const HalVec3* pos, ObjId parent, f32 amount, f32 size, f32 seconds, f32 limit);
ObjId __thiscall Sfx_SpawnDustPuff(const HalVec3* pos, f32 size, f32 rise);
ObjId __fastcall Sfx_CreateTrail(ObjId id, s16 count, u32 width, const HalVec3* offset, const u32* color, u8 d,
                                 u8 perSegment);
ObjId __fastcall Craft_SpawnSmoke(ObjId id, const ObjFrame* frame, f32 life, f32 rate, f32 size);
s32 __fastcall Sfx_DebrisHandler(GameObj* obj, s32 msg, void* data);
void __fastcall Sfx_RandomDownDir(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 tiltX, s32 turnY);
void __fastcall Sfx_RandomDownDirFrom(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 base, s32 tiltX,
                                      s32 turnY);
void __thiscall Sfx_RandomScale(HalVec3* v, f32 low, f32 high);
void __fastcall Sfx_ScatterVector(HalVec3* out, const HalVec3* in, s32 range, f32 low, f32 high);
s32 __fastcall Sfx_WaterSprayHandler(GameObj* obj, s32 msg, void* data);
ObjId __fastcall Sfx_SpawnObjectSpray(ObjId owner, const HalVec3* scale);
HalVec3* __fastcall Sfx_RandomUnitVector(HalVec3* out);
void __fastcall Sfx_PerpendicularVector(HalVec3* out, const HalVec3* in);
void __fastcall Sfx_CreateColorCopies(HalObject** out, const char* name, const u16* colors, s32 count);
s32 __fastcall Sfx_GlowHandler(GameObj* obj, s32 msg, void* data);
void __fastcall Sfx_SpawnRing(const ObjBody* body, const HalVec3* scale, f32 seconds, const HalVec3* accel,
                              f32 unk_18, const u8* color, u16 room);
void __fastcall Sfx_SpawnGlow(const ObjBody* body, const HalVec3* scale, f32 seconds, f32 size, const u8* ramp,
                              u16 room);
void __cdecl Sfx_InitPools(void);
void __cdecl Sfx_Init(void);
void __cdecl Sfx_InitWater(void);
ObjId __fastcall Sfx_SpawnWake(const HalVec3* pos, u32 unused, f32 start, f32 end, f32 height, f32 seconds);
void __fastcall Sfx_SpawnImpactGlows(const ObjBody* body, const HalVec3* scale, f32 seconds, const u8* color,
                                     u16 room);
u8 __fastcall Sfx_SpawnImpact(const HalVec3* pos, const HalVec3* vel, u32 id, u32 unused, u16 room,
                              const ObjBody* body);
void __fastcall Sfx_GetTopFace(ObjId id, HalVec3* corner, HalVec3* edgeA, HalVec3* edgeB, f32 scale);
void __fastcall Sfx_SurfaceBurst(const void* damage);
void __fastcall Sfx_SpawnJet(u32 owner, const ObjBody* body, f32 a, u32 b, u32 c, f32 d, f32 seconds, u32 unused,
                             u32 e);
void __fastcall Sfx_SpawnWaterJet(u32 owner, const ObjBody* body, u32 a, u32 b, u32 c, f32 d, f32 seconds, u32 unused,
                                  u32 e, u32 f);
ObjId __fastcall Sfx_SpawnLocatorTrail(ObjId id, s16 count, u32 width, const char* name, u32 n, const u32* color,
                                       u8 c);
