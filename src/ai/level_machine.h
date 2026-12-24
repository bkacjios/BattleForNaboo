// The level's machines: the handler of the vehicles and structures that move along a path (convoys, satellites,
// tractor beams and the like), some of them with a model animation.
// ghidra: 131
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "world/l3d.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"
#include "ai/callouts.h"
#include "world/anim.h"

// The level actor of type 0xb.
typedef struct AiMachineActor {
    LevelActor head;
    f32 farScale;               // +80 AiMachine.farScale
    u32 cls;                    // +84 AiMachine.cls
    u32 unk_88;
    AiPathBlock path;           // +8c
    AiDodgeBlock dodge;         // +b4
    AiWeaponDef weapon;         // +c4
    f32 shotCone;               // +ec degrees in which a shot follows the target, below 1: it does not
    f32 shotTurn;               // +f0 and how fast it turns
} AiMachineActor;
RE_LAYOUT(AiMachineActor, 0xf4);

// The level actor of type 0x1b, a machine with an animation.
typedef struct AiAnimMachineActor {
    LevelActor head;
    u32 cls;                    // +80 AiMachine.cls - 0xb
    s32 span;                   // +84 1 to 4: of the model's spans; else the one that follows
    u16 start;                  // +88
    u16 unk_8a;
    u16 end;                    // +8c
    u16 unk_8e;
    f32 rate;                   // +90 frames per second
    f32 rateSpeed;              // +94 the speed at which it plays at that rate
    AiPathBlock path;           // +98
    AiDodgeBlock dodge;         // +c0
    AiWeaponDef weapon;         // +d0
} AiAnimMachineActor;
RE_LAYOUT(AiAnimMachineActor, 0xf8);

// What the lightning sphere has caught, from gsys_malloc.
typedef struct AiMachineSphere {
    u32 ids[8];                 // +00 the lightnings, 0xffff none
    HalVec3 points[8];          // +20 their ends, from the centre
    HalVec3 tip;                // +80 turns, and they with it
    f32 wait;                   // +8c until the next one
    f32 spin;                   // +90 degrees
} AiMachineSphere;
RE_LAYOUT(AiMachineSphere, 0x94);

// AiMachine.state: alive, or the way it goes.
enum {
    MACHINE_ALIVE = 1,
    MACHINE_SINKS = 2,          // then blows up
    MACHINE_SPINS_DOWN = 3,
    MACHINE_STANDS = 4,         // only its effects run
    MACHINE_SOLID = 5,          // the same; hits are heard and counted
    MACHINE_BURSTS = 6,         // along its hull
    MACHINE_EXPLODES = 7,       // one blast
    MACHINE_BLASTS = 8,         // the satellite's chain of them
    MACHINE_FALLS_IN_WATER = 9,
    MACHINE_TUMBLES = 10
};

// The object's variables (obj->mem), from gsys_malloc.
typedef struct AiMachine {
    LevelActor* actor;          // +00
    AiRec* ai;                  // +04
    SND_EMITTER em;             // +08
    u8 emitterOn;               // +50
    u8 unk_51;
    u8 state;                   // +52 MACHINE_
    u8 animated;                // +53 actor type 0x1b
    u8 moving;                  // +54
    u8 structure;               // +55
    u16 special;                // +56 AIMACHINE_
    u32 cls;                    // +58 index of the sound tables at 0x51AD28
    u8 drawn;                   // +5c
    u8 unk_5d[3];
    f32 radius;                 // +60
    f32 scale;                  // +64
    f32 farScale;               // +68 above 0: added to the scale for the distance of the draw
    f32 wreckTime;
    AnimState anim;             // +70
    AnimSpan spans[5];          // +a0 four of the model's and one from the level actor
    u8 colour[4];               // +f0
    struct GroundShadow* shadow; // +f4
    AiCallout callout;          // +f8
    union {                     // +104 by the way it goes
        f32 seconds;            // to the next effect
        AiMachineSphere* sphere;
        struct {
            f32 seconds;
            u32 id;             // +04 of the fireworks, 0xffff none
        } fireworks;
        struct {
            f32 seconds;
            ModelInstNode* wheel; // +04
            ModelNode* wheelDef;  // +08 in the model
            f32 turned;         // +0c degrees
        } convoy;
        struct {
            u8 counter;         // of the level: how far it fades
            u8 alpha;           // +01
            u8 value;           // +02 of the counter
        } beam;
        struct {
            HalVec3 heading;
            f32 turned;         // +0c degrees; tumbling away: seconds
        } satrot;
        struct {                // going down
            f32 seconds;
            u32 unk_04[3];
            f32 spun;           // +10 degrees
            f32 dust;           // +14 seconds to the next
            HalVec3 axis;       // +18
        } spin;
        struct {                // bursting
            f32 seconds;
            u8 left;            // +04
        } burst;
        struct {                // the satellite's blasts
            f32 seconds;
            f32 age;            // +04
            u8 flashed;         // +08
            u8 ended;           // +09
        } blasts;
    } u;
    u8 ripples[4];              // +128 where the sphere was hit: slots of main/dsphere.c, 0 free
} AiMachine;                    // 0x12c
RE_CHECK_LAYOUT32(__builtin_offsetof(AiMachine, radius) == 0x60, "AiMachine");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiMachine, spans) == 0xa0, "AiMachine");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiMachine, callout) == 0xf8, "AiMachine");
RE_CHECK_LAYOUT32(sizeof(AiMachine) == 0x12c, "AiMachine");

// AiMachine.special, by the model
enum {
    AIMACHINE_NONE = 0,
    AIMACHINE_CONVOY = 1,       // "cnvy_lod_2"
    AIMACHINE_COMSAT = 2,       // "comsat_main"
    AIMACHINE_SPHERE = 3,       // "cssphere"
    AIMACHINE_BEAM = 4,         // "dcstracbeam"
    AIMACHINE_SATROT = 5,       // "minisat_rot"
    AIMACHINE_SATBS = 6,        // "minisat_bs"
};

s32 __fastcall AiMachine_Handler(GameObj* obj, s32 msg, void* data);
void __fastcall AiMachine_StartSpecial(GameObj* obj, AiMachine* m);
void __cdecl AiMachine_Nop(void);
void __fastcall AiMachine_Hit(GameObj* obj, AiMachine* m, DamageMsg* hit);
void __fastcall AiMachine_Die(GameObj* obj, AiMachine* m, const void* hit);
void __fastcall AiMachine_Init(GameObj* obj, void* unused, void* param);
u8 __fastcall AiMachine_Update(AiMachine* m, const FxUpdate* u);
void __fastcall AiMachine_Effects(GameObj* obj, AiMachine* m, f32 seconds);
u32 __fastcall AiMachine_Fire(GameObj* obj, s32 burst);
void __thiscall AiMachine_Brake(ObjBody* body, f32 amount);
void __fastcall AiMachine_Sounds(AiMachine* m, const ObjBody* body, const FxUpdate* u);
