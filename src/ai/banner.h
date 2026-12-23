// The banners of the levels, which wave: the depth of each vertex of an own copy of the cloth is moved every frame.
// ghidra: 137
#pragma once
#include "main/object.h"
#include "hal/hal.h"
#include "main/model.h"
#include "world/l3d.h"

// What the level actor of a banner has in the place of the condition.
typedef struct BannerFields {
    u32 unk_64;
    f32 amplitude;              // +68 of the waves
} BannerFields;

typedef struct LevelBanner {
    ModelInst* P32 inst;            // +00
    LevelActor* P32 actor;          // +04
    f32 radius;                 // +08
    f32 scale;                  // +0c
    ObjBody body;               // +10
    HalObject* P32 cloth;           // +40 the own copy that is drawn
    HalObject* P32 source;          // +44 the model's
    f32 wave;                   // +48 radians
    f32 unk_4c;                 // +4c radians, advanced and not read
    f32 sway;                   // +50 radians, of the first kind: how fast unk_4c advances
    u8 kind;                    // +54 1 "banner_new03", 2 the others
    u8 unk_55[3];
} LevelBanner;                  // 0x58
_Static_assert(__builtin_offsetof(LevelBanner, cloth) == 0x40, "LevelBanner");
_Static_assert(sizeof(LevelBanner) == 0x58, "LevelBanner");

u32 __fastcall LevelBanner_Handler(GameObj* obj, u16 msg, void* data);
void __thiscall LevelBanner_Wave(LevelBanner* b, f32 seconds);
