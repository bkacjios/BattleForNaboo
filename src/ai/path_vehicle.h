// The vehicles that follow a path (actor type unknown by name): "bstap", "gian", "fspdr", "nstar", "tfwc", "npc",
// "nbmbr", "aat", "swspdr" and "sinf". They shoot, and each kind goes down in its own way.
// ghidra: 138
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"
#include "ai/callouts.h"

// AiPathVehicle.kind.
enum {
    PATHVEHICLE_BSTAP, PATHVEHICLE_GIAN, PATHVEHICLE_FSPDR, PATHVEHICLE_NSTAR, PATHVEHICLE_TFWC, PATHVEHICLE_NPC,
    PATHVEHICLE_NBMBR, PATHVEHICLE_AAT, PATHVEHICLE_SWSPDR, PATHVEHICLE_SINF, PATHVEHICLE_SINF2, PATHVEHICLE_KINDS
};

// The level actor of type 0x2c.
typedef struct AiPathVehicleActor {
    LevelActor head;
    u32 kind;                   // +80 PATHVEHICLE_
    f32 frameDist;              // +84 AiPathVehicle.frameDist
    AiPathBlock path;           // +88
    AiDodgeBlock dodge;         // +b0
    AiWeaponDef weapon;         // +c0
} AiPathVehicleActor;
RE_LAYOUT(AiPathVehicleActor, 0xe8);

// AiPathVehicle.state.
enum { PATHV_ALIVE = 1, PATHV_GOES_DOWN = 2 };

// The object's variables (obj->mem).
typedef struct AiPathVehicle {
    const LevelActor* actor;    // +00
    AiRec* ai;                  // +04
    SND_EMITTER em;             // +08 engine
    u8 emitterOn;               // +50
    u8 unk_51;
    u8 state;                   // +52 PATHV_
    u8 barrel;                  // +53 its low bit the locator group of the next shot
    u32 kind;                   // +54 PATHVEHICLE_
    u8 moving;                  // +58 it has a movement
    u8 soundOn;                 // +59 0 in a cutscene while it stands
    u8 drawn;                   // +5a
    u8 unk_5b;
    f32 radius;                 // +5c
    f32 scale;                  // +60
    f32 frameDist;              // +64 above 0: drawn by its frame, with this added to the distance scale
    f32 wreckTime;              // +68
    s32 group[2];               // +6c the locator groups "gn1", "gn2"
    struct GroundShadow* shadow; // +74
    u8 colour[3];               // +78
    u8 loopSlot;                // +7b in AiLoopSlots, 0xff none
    f32 nearDist2;              // +7c within it the pass-by sound can play
    f32 passSpeed;              // +80 the speed relative to the eye from which it does
    AiCallout callout;          // +84
    f32 jetTimer;               // +90 of the "tfwc"
    HalVec3 spinAxis;           // +94
    f32 spun;                   // +a0 degrees of the "tfwc" and "swspdr" going down
    f32 dustTimer;              // +a4
    f32 airTime;                // +a8 going down where there is no ground
} AiPathVehicle;                // 0xac
RE_CHECK_LAYOUT32(__builtin_offsetof(AiPathVehicle, emitterOn) == 0x50, "AiPathVehicle");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiPathVehicle, callout) == 0x84, "AiPathVehicle");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiPathVehicle, spinAxis) == 0x94, "AiPathVehicle");
RE_CHECK_LAYOUT32(sizeof(AiPathVehicle) == 0xac, "AiPathVehicle");

// The ground shadow of each kind, at 0x527CE0.
typedef struct PathVehicleShadow {
    f32 fadeHeight;             // +00 0: no shadow
    f32 sunFactor;              // +04
    f32 width;                  // +08 times the radius: the length argument of GroundShadow_Create
    f32 length;                 // +0c times the radius: its width argument
    f32 offsetForward;          // +10
    f32 alpha;                  // +14
    u16 texture;                // +18
    u16 unk_1a;
} PathVehicleShadow;            // 0x1c

u32 __fastcall AiPathVehicle_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiPathVehicle_ResetJets(AiPathVehicle* v);
void __cdecl AiPathVehicle_Nop(void);
void __fastcall AiPathVehicle_Jets(GameObj* obj, AiPathVehicle* v, f32 seconds);
void __fastcall AiPathVehicle_DamageEffect(const DamageMsg* damage);
void __fastcall AiPathVehicle_Wreck(GameObj* obj, AiPathVehicle* v);
void __fastcall AiPathVehicle_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiPathVehicle_Fire(GameObj* obj, s32 burst);
u8 __fastcall AiPathVehicle_Update(AiPathVehicle* v, const FxUpdate* u);
u8 __fastcall AiPathVehicle_GoDown(GameObj* obj, AiPathVehicle* v, f32 seconds);
void __thiscall AiPathVehicle_Slow(ObjBody* body, f32 amount);
void __fastcall AiPathVehicle_Sounds(AiPathVehicle* v, const ObjBody* body, const FxUpdate* u);
