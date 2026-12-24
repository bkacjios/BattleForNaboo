// The hovering tank "aat" (actor type 0x19).
// ghidra: 136
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"

// The level actor of type 0x19.
typedef struct AiTankActor {
    LevelActor head;
    AiPathBlock path;           // +80
    AiWeaponDef weapon;         // +a8
} AiTankActor;
RE_LAYOUT(AiTankActor, 0xd0);

// AiTank.state.
enum { TANK_LOOKING = 1, TANK_ALIVE = 2, TANK_FALLING = 3, TANK_ON_GROUND = 4 };

typedef struct AiTank {
    const LevelActor* actor;    // +00
    AiRec* ai;                  // +04
    SND_EMITTER em;             // +08
    u8 emitterOn;               // +50
    u8 state;                   // +51 TANK_
    u8 unk_52[2];
    u8 barrel;                  // +54 counts the shots, its low bit the barrel
    u8 unk_55[3];
    f32 radius;                 // +58
    f32 scale;                  // +5c
    struct GroundShadow* shadow; // +60
    s32 group[3];               // +64 the locator groups "gn1".."gn3"
    f32 yaw;                    // +70
    f32 pitch;                  // +74
    f32 step;                   // +78
    u8 colour[4];               // +7c
} AiTank;                       // 0x80
RE_CHECK_LAYOUT32(__builtin_offsetof(AiTank, emitterOn) == 0x50, "AiTank");
RE_CHECK_LAYOUT32(sizeof(AiTank) == 0x80, "AiTank");

u32 __fastcall AiTank_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiTank_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiTank_Fire(GameObj* obj, s32 burst);
u8 __fastcall AiTank_Update(AiTank* t, GameObj* obj, const f32* seconds);
void __thiscall AiTank_Look(AiTank* t, f32 dt);
void __fastcall AiTank_Sound(AiTank* t, const ObjBody* body, const FxUpdate* u);
void __fastcall AiTank_Silence(AiTank* t);
