// The level's machines: the handler of the vehicles and structures that move along a path (convoys, satellites,
// tractor beams and the like), some of them with a model animation.
// ghidra: 131
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "world/l3d.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/callouts.h"

// The object's variables (obj->mem), from gsys_malloc.
typedef struct AiMachine {
    LevelActor* P32 actor;          // +00
    AiRec* P32 ai;                  // +04
    SND_EMITTER em;             // +08
    u8 emitterOn;               // +50
    u8 unk_51;
    u8 state;                   // +52 1 alive, above: the ways it goes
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
    f32 unk_6c;
    u8 anim[0x30];              // +70 the animation's state
    u8 animTable[0x40];         // +a0 four entries of 0x10
    u16 unk_e0, unk_e2, unk_e4;
    u8 unk_e6[0xa];
    u8 colour[4];               // +f0
    struct GroundShadow* P32 shadow; // +f4
    AiCallout callout;          // +f8
    union {                     // +104 by the way it goes
        u8 bytes[0x24];
        u32 word;
        f32 seconds;
        HalVec3 heading;
    } u;
    u32 effect;                 // +128 handle of an effect of 0x4DEAA0, 0 none
} AiMachine;                    // 0x12c
_Static_assert(__builtin_offsetof(AiMachine, radius) == 0x60, "AiMachine");
_Static_assert(__builtin_offsetof(AiMachine, animTable) == 0xa0, "AiMachine");
_Static_assert(__builtin_offsetof(AiMachine, callout) == 0xf8, "AiMachine");
_Static_assert(sizeof(AiMachine) == 0x12c, "AiMachine");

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
void __fastcall AiMachine_Hit(GameObj* obj, AiMachine* m, void* hit);
void __fastcall AiMachine_Die(GameObj* obj, AiMachine* m, const void* hit);
void __fastcall AiMachine_Init(GameObj* obj, u32 unused, void* param);
u8 __fastcall AiMachine_Update(AiMachine* m, const FxUpdate* u);
void __fastcall AiMachine_Effects(GameObj* obj, AiMachine* m, f32 seconds);
u32 __fastcall AiMachine_Fire(GameObj* obj, s32 burst);
void __thiscall AiMachine_Brake(ObjBody* body, f32 amount);
void __fastcall AiMachine_Sounds(AiMachine* m, const ObjBody* body, const FxUpdate* u);
