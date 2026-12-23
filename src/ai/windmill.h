// The windmills: their sails turn, together for those with the same speed, until they are shot to pieces.
// ghidra: 137
#pragma once
#include "main/object.h"
#include "weapons/shot.h"
#include "main/particle.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "world/l3d.h"

typedef struct LevelWindmill {
    ModelInst* P32 inst;            // +00
    LevelActor* P32 actor;          // +04
    f32 radius;                 // +08
    f32 scale;                  // +0c
    s32 wheel;                  // +10 in the shared angles, 4: none
    ObjBody body;               // +14
    SND_EMITTER em;             // +44
    u8 emitterOn;               // +8c
    u8 unk_8d[3];
} LevelWindmill;                // 0x90
_Static_assert(__builtin_offsetof(LevelWindmill, body) == 0x14, "LevelWindmill");
_Static_assert(__builtin_offsetof(LevelWindmill, emitterOn) == 0x8c, "LevelWindmill");

u32 __fastcall LevelWindmill_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall LevelWindmill_Break(const HalVec3* pos, ModelInst* inst, u32 pieces, u32 byPlayer);
void __fastcall LevelWindmill_HitBurst(GameObj* obj, const ShotHit* hit);
void __fastcall LevelWindmill_Sound(LevelWindmill* m, const ObjBody* body, const FxUpdate* u);
