// The drone (actor type 0x24): flies its path or falls to the ground, aims, shoots, dives at the player and blows up
// near it, pushing what is around.
// ghidra: 134
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "main/shadows.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"

// The level actor of type 0x24.
typedef struct AiDroneActor {
    LevelActor head;
    u32 aims;                   // +80 it looks for targets and shoots
    u32 falls;                  // +84 it starts falling
    f32 triggerDist;            // +88 from the player, at which it blows up; 0 never
    f32 blastRadius;            // +8c
    s32 blastDamage;            // +90
    f32 diveRange;              // +94 0: does not dive at the player
    f32 diveSpeed;              // +98 also the distance from which it does
    u32 unk_9c;
    f32 turnStep;               // +a0 most degrees turned in a frame, 0: its frame follows the path
    f32 farScale;               // +a4 times the scale: the distance scale it is drawn with
    AiWeaponDef weapon;         // +a8
    AiPathBlock path;           // +d0
} AiDroneActor;
RE_LAYOUT(AiDroneActor, 0xf8);
// AiDrone.state.
enum { DRONE_LOOKING = 1, DRONE_ALIVE = 2, DRONE_FALLING = 3, DRONE_BLOWN_UP = 4 };

typedef struct AiDrone {
    const AiDroneActor* actor;  // +00
    AiRec* ai;                  // +04
    u8 state;                   // +08 DRONE_
    u8 kind;                    // +09
    u8 unk_0a[2];
    f32 radius;                 // +0c
    f32 scale;                  // +10
    Shadow* shadow;             // +14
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
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDrone, em) == 0x30, "AiDrone");
RE_CHECK_LAYOUT32(sizeof(AiDrone) == 0x80, "AiDrone");

u32 __fastcall AiDrone_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiDrone_Explode(AiDrone* d, GameObj* obj);
void __fastcall AiDrone_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiDrone_Fire(GameObj* obj, s32 burst);
u8 __fastcall AiDrone_Update(AiDrone* d, GameObj* obj, const FxUpdate* u);
void __thiscall AiDrone_Look(AiDrone* d, f32 dt);
void __fastcall AiDrone_Aim(AiDrone* d, GameObj* obj);
void __fastcall AiDrone_Sound(AiDrone* d, const ObjBody* body, const FxUpdate* u);
