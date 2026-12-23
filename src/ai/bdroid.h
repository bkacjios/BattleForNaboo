// The battle droids ("bdroid", red ones, and the standing and kneeling figures): they stand, walk their path,
// turn to a target and shoot, stumble when hit, and come apart or are thrown down when they die.
// ghidra: 138
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"
#include "weapons/shot.h"
#include "world/anim_play.h"

// The values of state (the animation and what is going on).
enum {
    BDROID_IDLE = 1, BDROID_AIM = 2, BDROID_FLINCH = 3, BDROID_WALK = 5, BDROID_DEAD = 7, BDROID_DUCK = 8,
    BDROID_STILL = 9
};

// The level actor of type 0x14.
typedef struct AiBdroidActor {
    LevelActor head;
    AiPathBlock path;           // +80
    u32 behaviour;              // +a8 1 walks, 2 aims, else stands
    f32 alertRange;             // +ac within it he attacks the player, 0 never
    u32 red;                    // +b0 the red model
    u32 standing;               // +b4 a standing figure
    u32 kneeling;               // +b8 a kneeling one
    AiWeaponDef weapon;         // +bc
} AiBdroidActor;
RE_LAYOUT(AiBdroidActor, 0xe4);

// The object's variables (obj->mem).
typedef struct AiBdroid {
    ModelInst* P32 inst;            // +00
    AiBdroidActor* P32 actor;       // +04
    AiRec* P32 ai;                  // +08
    AnimState anim;             // +0c
    SND_EMITTER em;             // +3c steps
    u8 emitterOn;               // +84
    u8 walking;                 // +85
    u8 state;                   // +86 BDROID_
    u8 resume;                  // +87 the state after a flinch
    u8 previous;                // +88
    u8 gunGroup;                // +89 of the locators "gn1"
    u8 drawn;                   // +8a
    u8 hittable;                // +8b in the second list of things hit
    u8 figure;                  // +8c standing or kneeling model: no animation, no path
    u8 unk_8d[3];
    f32 radius;                 // +90
    f32 scale;                  // +94
    f32 walkSpeed;              // +98 of the walk animation
    union {                     // +9c
        HalVec3 swing;          // aiming and flinching: the heading the turn starts from
        struct {                // idle
            f32 wait;
            u8 shifting;        // +a0 playing the idle movement
        } idle;
        struct {                // dead
            u8 reels;           // +9c times to loop before falling
            u8 falling;         // +9d playing the last animation
            u8 sliding;         // +9e
            u8 airborne;        // +9f
        } death;
    } u;
    f32 turn;                   // +a8 degrees
    f32 retarget;               // +ac degrees of a further turn
    f32 turnLeft;               // +b0 1 .. 0 of the turn or the flinch
    f32 turnRate;               // +b4
    f32 wait;                   // +b8 to the next shot
    f32 spread;                 // +bc of the shots
    u8 colour[3];               // +c0
    u8 unk_c3;
    struct GroundShadow* P32 shadow; // +c4
    u16 unk_c8;
    u16 unk_ca;
} AiBdroid;                     // 0xcc
_Static_assert(__builtin_offsetof(AiBdroid, em) == 0x3c, "AiBdroid");
_Static_assert(__builtin_offsetof(AiBdroid, turn) == 0xa8, "AiBdroid");
_Static_assert(sizeof(AiBdroid) == 0xcc, "AiBdroid");

// Message 0x1000: a droid near by was hit.
typedef struct BdroidAlarm {
    u32 source;                 // +00 object id of who did it
    u32 sender;                 // +04
    const ObjBody* P32 body;        // +08 of the sender
    s32 index;                  // +0c
    u8 struck;                  // +10 by a shot: duck when it is near and ahead
    u8 unk_11[3];
} BdroidAlarm;

u32 __fastcall AiBdroid_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiBdroid_AlarmNear(AiBdroid* b, u32 source, u8 struck);
void __fastcall AiBdroid_SetState(AiBdroid* b, u8 state);
u8 __fastcall AiBdroid_Update(AiBdroid* b, const FxUpdate* u);
void __fastcall AiBdroid_Cry(const HalVec3* pos);
void __fastcall AiBdroid_Burst(GameObj* obj, const HalVec3* pos, f32 radius, u32 kind);
void __fastcall AiBdroid_Die(AiBdroid* b, GameObj* obj, DamageMsg* hit);
u8 __thiscall AiBdroid_Slide(AiBdroid* b, f32 dt);
void __fastcall AiBdroid_Sound(AiBdroid* b, const ObjBody* body, const FxUpdate* u);
