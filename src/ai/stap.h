// The "stap", the battle droids' flying platform: it follows its movement, shoots, and falls when it is shot down.
// ghidra: 138
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"

// The level actor of type 0x18.
typedef struct AiStapActor {
    LevelActor head;
    AiPathBlock path;           // +80
    AiDodgeBlock dodge;         // +a8
    AiWeaponDef weapon;         // +b8
} AiStapActor;
RE_LAYOUT(AiStapActor, 0xe0);

// AiStap.state.
enum { STAP_FLYING = 1, STAP_FALLING = 2 };

// The object's variables (obj->mem).
typedef struct AiStap {
    AiRec* ai;                  // +00
    SND_EMITTER em;             // +04 engine
    u8 emitterOn;               // +4c
    u8 unk_4d[3];
    s32 group[2];               // +50 the locator groups "gn1", "gn2"
    u8 state;                   // +58 STAP_
    u8 unk_59[2];
    u8 drawn;                   // +5b
    f32 radius;                 // +5c
    f32 scale;                  // +60
    f32 unk_64;                 // +64 1.0
    u8 unk_68[0xc];
    struct GroundShadow* shadow; // +74
    u8 colour[3];               // +78
    u8 unk_7b;
} AiStap;
RE_CHECK_LAYOUT32(__builtin_offsetof(AiStap, emitterOn) == 0x4c, "AiStap");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiStap, state) == 0x58, "AiStap");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiStap, shadow) == 0x74, "AiStap");

u32 __fastcall AiStap_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiStap_Init(GameObj* obj, void* unused, void* param);
void __fastcall AiStap_AlarmNear(AiStap* s);
u8 __fastcall AiStap_Update(AiStap* s, const f32* dt);
u32 __fastcall AiStap_Fire(GameObj* obj, s32 burst);
void __fastcall AiStap_Sound(AiStap* s, const ObjBody* body, const FxUpdate* u);
