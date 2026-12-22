// Sound and visual effects: the small spawn functions and helpers.
// ghidra: 89
#pragma once
#include "hal/hal.h"

u32 __fastcall Sfx_SpawnDebris(u32 a, u32 b, u32 c, u32 d, u32 e, u16 f);
u32 __fastcall Sfx_SpawnShockwave(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
u32 __fastcall Sfx_SpawnFlashDefault(u32 a, u32 b, u32 c, u32 d, u32 e);
void __fastcall Sfx_SendMsg9(u32 id);
x87_ret __fastcall Sfx_DistanceToView(const HalVec3* pos);
void __fastcall Sfx_SpawnBurningWreck(u32 obj, const HalVec3* pos, f32 size, u8 smoke);
void __thiscall Sfx_SpawnBigExplosion(const HalVec3* pos, f32 size);
u32 __fastcall Sfx_SpawnSprite(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 i, f32 frames);
u32 __fastcall Sfx_SpawnSpriteDefault(u32 a, u32 b, u32 c, u32 d, f32 frames);
void __fastcall Sfx_PointOnRay(const u8* obj, const HalVec3* fallback, HalVec3* out, f32 t);
u32 __fastcall Sfx_RandomSurfacePoint(u32 a, u32 b, u32 c);
u32 __fastcall Sfx_RandomSurfacePointLocal(u32 a, u32 b, u32 c);
u32 __fastcall Sfx_Spawn_4DA3A0(u32 a, u16 b);
u32 __fastcall Sfx_Spawn_4DB630(u32 a, u32 b, u32 c, u32 d, u32 e);
u32 __fastcall Sfx_Spawn_4DBA10(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
x87_ret __thiscall Sfx_GroundHeight(u8 alternate, f32 x, f32 z);
s32 __fastcall Sfx_ClassOfKind(u32 kind);
