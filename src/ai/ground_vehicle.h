// The ground vehicle enemy of the levels: the droid tank "smg2a", and the "dbmbr" and "dsf" vehicles.
// ghidra: 130
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "world/l3d.h"
#include "world/move.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"
#include "ai/callouts.h"
#include "ai/loop_slots.h"

// The level actors of the types 9, 0xa and 0x2f.
typedef struct AiVehicleActor {
    LevelActor head;
    AiPathBlock path;           // +80
    AiDodgeBlock dodge;         // +a8
    AiWeaponDef weapon;         // +b8
    f32 shotCone;               // +e0 degrees in which a shot follows the target, 0: it does not
    f32 shotTurn;               // +e4 and how fast it turns
} AiVehicleActor;
RE_LAYOUT(AiVehicleActor, 0xe8);

// AiVehicle.state.
enum { VEHICLE_ALIVE = 1, VEHICLE_DYING = 2 };

// The object's variables (obj->mem).
typedef struct AiVehicle {
    AiRec* ai;                  // +00
    SND_EMITTER em;             // +04 engine
    u8 emitterOn;               // +4c
    u8 unk_4d;
    u8 state;                   // +4e VEHICLE_
    u8 kind;                    // +4f AIVEHICLE_
    u8 unk_50[4];
    f32 radius;                 // +54
    f32 scale;                  // +58
    AiVehicleActor* actor;      // +5c
    f32 dying;                  // +60 seconds, at most 1
    struct GroundShadow* shadow; // +64
    u8 colour[4];               // +68
    u8 unk_6c[4];
    HalVec3 spinAxis;           // +70
    f32 spinSpeed;              // +7c degrees per second
    u8 loopSlot;                // +80 in AiLoopSlots, 0xff none
    u8 unk_81[3];
    f32 nearDist2;              // +84 within it the loop sound plays
    f32 farSound;               // +88 the eye's speed from which it starts
    AiCallout callout;          // +8c
} AiVehicle;                    // 0x98
RE_CHECK_LAYOUT32(__builtin_offsetof(AiVehicle, state) == 0x4e, "AiVehicle");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiVehicle, radius) == 0x54, "AiVehicle");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiVehicle, spinAxis) == 0x70, "AiVehicle");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiVehicle, callout) == 0x8c, "AiVehicle");

enum { AIVEHICLE_DSF = 0, AIVEHICLE_DBMBR = 1, AIVEHICLE_SMG2A = 2 };

s32 __fastcall AiVehicle_Handler(GameObj* obj, s32 msg, void* data);
void __fastcall AiVehicle_Wreck(GameObj* obj, AiVehicle* v, const DamageMsg* hit);
void __fastcall AiVehicle_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiVehicle_FireGun(GameObj* obj, s32 burst);
u32 __fastcall AiVehicle_FireBomb(GameObj* obj, s32 burst);
u8 __fastcall AiVehicle_Update(AiVehicle* v, GameObj* obj, const FxUpdate* u);
void __fastcall AiVehicle_HitGround(GameObj* obj, AiVehicle* v, const HalVec3* pos, const CollideHit* hit);
void __fastcall AiVehicle_Sounds(AiVehicle* v, const ObjBody* body, const FxUpdate* u);
