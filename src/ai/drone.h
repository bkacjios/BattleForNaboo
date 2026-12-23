// The drone (actor type 0x24): flies its path or falls to the ground, aims, shoots, dives at the player and blows up
// near it, pushing what is around.
// ghidra: 134
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "main/shadows.h"
#include "musyx/lib.h"
#include "ai/ai.h"

typedef struct AiDrone {
    const LevelActor* P32 actor;    // +00
    AiRec* P32 ai;                  // +04
    u8 state;                   // +08 1 looking, 2 alive, 3 falling, 4 blown up
    u8 kind;                    // +09
    u8 unk_0a[2];
    f32 radius;                 // +0c
    f32 scale;                  // +10
    Shadow* P32 shadow;             // +14
    s32 group;                  // +18 the locator group "gn1", below 0 none
    f32 yaw;                    // +1c
    f32 pitch;                  // +20
    f32 step;                   // +24 most degrees turned in a frame
    f32 playerDist;             // +28
    u8 colour[4];               // +2c
    SND_EMITTER em;             // +30
    u8 emitterOn;               // +78
    u8 unk_79;
    u8 diving;                  // +7a
    u8 unk_7b;
    f32 quiet;                  // +7c seconds since the dive sound
} AiDrone;                      // 0x80
_Static_assert(__builtin_offsetof(AiDrone, em) == 0x30, "AiDrone");
_Static_assert(sizeof(AiDrone) == 0x80, "AiDrone");

u32 __fastcall AiDrone_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiDrone_Explode(AiDrone* d, GameObj* obj);
void __fastcall AiDrone_Init(GameObj* obj, u32 unused, void* param);
u32 __fastcall AiDrone_Fire(GameObj* obj, s32 burst);
u8 __fastcall AiDrone_Update(AiDrone* d, GameObj* obj, const FxUpdate* u);
void __thiscall AiDrone_Look(AiDrone* d, f32 dt);
void __fastcall AiDrone_Aim(AiDrone* d, GameObj* obj);
void __fastcall AiDrone_Sound(AiDrone* d, const ObjBody* body, const FxUpdate* u);
