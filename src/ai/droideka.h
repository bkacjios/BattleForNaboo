// The droideka: rolls along its path as a wheel, unfolds, puts up its shield and fires in bursts of four.
// ghidra: 139
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"
#include "world/anim.h"

enum {
    DROID_NONE      = 0,
    DROID_ROLL      = 2,    // rolling; standing as it starts after a while
    DROID_ATTACK    = 3,    // unfolded, shield up, turning to the target and firing
    DROID_LOWER     = 4,    // the shield goes down
    DROID_CHANGE    = 5,    // between rolling and standing still; nextState follows
    DROID_WALK      = 6,
    DROID_DEAD      = 8,    // blown up, fading
    DROID_GONE      = 9,    // not drawn any more
};

// The level actor of type 0x16.
typedef struct AiDroidekaActor {
    LevelActor head;
    AiPathBlock path;           // +80
    u32 behaviour;              // +a8 1 walks, else rolls
    u16 shield;                 // +ac the strength of its dsphere
    u16 unk_ae;
    AiWeaponDef weapon;         // +b0
} AiDroidekaActor;
RE_LAYOUT(AiDroidekaActor, 0xd8);

// The object's variables (obj->mem).
typedef struct AiDroideka {
    ModelInst* inst;            // +00
    const AiDroidekaActor* actor; // +04
    AiRec* ai;                  // +08
    AnimState anim;             // +0c
    SND_EMITTER em;             // +3c rolling
    u8 emitterOn;               // +84
    u8 moving;                  // +85 the rolling is heard
    u8 state;                   // +86 DROID_
    u8 nextState;               // +87
    u8 prevState;               // +88
    u8 group[4];                // +89 the locator groups "gn1" to "gn4"
    u8 drawn;                   // +8d in this frame
    u8 aimAnim;                 // +8e the firing pose is held still
    u8 shieldUp;                // +8f
    u8 noShield;                // +90 hits no longer make it put the shield up
    u8 unk_91;
    s16 shots;                  // +92 left
    f32 radius;                 // +94
    f32 scale;                  // +98
    f32 shieldDelay;            // +9c set to 5 when the shield is destroyed
    ObjId shield;               // +a0 the dsphere, 0xffff none
    f32 speed;                  // +a4 of the rolling animation, 0 to 4
    union {
        struct {
            f32 wait;           // +a8 rolling: until it stands as it starts
            u8 posed;           // +ac rolling: that pose is being played
        };
        HalVec3 dir;            // +a8 attacking: the direction before the turn
    };
    f32 turn;                   // +b4 degrees
    f32 turnRest;               // +b8 added to the next turn
    f32 turnLeft;               // +bc 1 to 0
    f32 turnRate;               // +c0 per second
    f32 fireDelay;              // +c4 below 0: in a burst
    f32 spread;                 // +c8 narrows during the burst
    u8 shot;                    // +cc of the burst
    u8 unfolding;               // +cd
    u8 unk_ce[2];
    struct GroundShadow* shadow; // +d0
    u16 unk_d4;
    u16 unk_d6;
} AiDroideka;
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDroideka, em) == 0x3c, "AiDroideka");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDroideka, emitterOn) == 0x84, "AiDroideka");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDroideka, shots) == 0x92, "AiDroideka");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDroideka, turn) == 0xb4, "AiDroideka");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiDroideka, shadow) == 0xd0, "AiDroideka");

u32 __fastcall AiDroideka_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiDroideka_DamageEffect(GameObj* obj, const DamageMsg* hit);
void __fastcall AiDroideka_CallOthers(AiDroideka* d, u32 sourceId);
void __fastcall AiDroideka_SetState(AiDroideka* d, u8 state);
void __fastcall AiDroideka_Blast(GameObj* obj, const HalVec3* pos, f32 radius);
u8 __fastcall AiDroideka_Update(AiDroideka* d, const f32* dt);
void __fastcall AiDroideka_Sound(AiDroideka* d, const ObjBody* body, const FxUpdate* u);
