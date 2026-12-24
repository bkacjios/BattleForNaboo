// The flapping enemy (actor type 0x25): follows its path and shoots, shown as two models in turn.
// ghidra: 135
#pragma once
#include "main/object.h"
#include "main/shadows.h"
#include "ai/ai.h"
#include "ai/ai_move.h"

// The level actor of type 0x25.
typedef struct AiFlapperActor {
    LevelActor head;
    u32 kind;                   // +80
    u32 shoots;                 // +84
    AiWeaponDef weapon;         // +88
    AiPathBlock path;           // +b0
} AiFlapperActor;
RE_LAYOUT(AiFlapperActor, 0xd8);

// AiFlapper.state.
enum { FLAPPER_ALIVE = 1, FLAPPER_GONE = 4 };

typedef struct AiFlapper {
    const AiFlapperActor* actor; // +00
    AiRec* ai;                  // +04
    u8 state;                   // +08 FLAPPER_
    u8 kind;                    // +09 index of the model names
    u8 unk_0a[2];
    f32 radius;                 // +0c
    f32 scale;                  // +10
    Shadow* shadow;             // +14
    s32 group;                  // +18 the locator group "gn1", below 0 none
    f32 phase;                  // +1c 0..2: which of the two models
    f32 rate;                   // +20 models per second
} AiFlapper;                    // 0x24
RE_CHECK_LAYOUT32(sizeof(AiFlapper) == 0x24, "AiFlapper");

u32 __fastcall AiFlapper_Load(const AiFlapperActor* actor);
u32 __fastcall AiFlapper_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiFlapper_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiFlapper_Fire(GameObj* obj, s32 burst);
u8 __thiscall AiFlapper_Update(AiFlapper* f, const f32* seconds);
