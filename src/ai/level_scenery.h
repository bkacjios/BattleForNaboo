// The level models "cg%s" (actor type unknown by name), among them the core, and the fires on its parts.
// ghidra: 137
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "ai/ai.h"
#include "weapons/shot.h"
#include "world/l3d.h"

typedef struct LevelScenery {
    LevelActor* P32 actor;          // +00
    ModelSimpleInst inst;       // +04 the model instance, made in place
    f32 scale;                  // +a8
    f32 radius;                 // +ac
    ObjBody body;               // +b0
    HalVec3 centre;             // +e0 of the bounding sphere
} LevelScenery;                 // 0xec
_Static_assert(__builtin_offsetof(LevelScenery, body) == 0xb0, "LevelScenery");

// A part of the core: a static actor that burns once it has been hit.
typedef struct CorePart {
    ObjId fire;                 // +00 the object that spawns the explosions
    u16 actor;                  // +04 index of the static actor
    u16 hits;                   // +06 0 does not burn yet
    u8 done;                    // +08
    u8 unk_09[3];
} CorePart;                     // 0x0c

// The memory of a fire object.
typedef struct CoreFire {
    u16 part;                   // +00
    u16 actor;                  // +02
    f32 timer;                  // +04
} CoreFire;

// The parameters of a fire object.
typedef struct CoreFireParams {
    u16 actor;                  // +00
    u8 part;                    // +02
} CoreFireParams;

// The handler of the actor type 0x2a (a static actor): the tractors and the core's deck.
u32 __fastcall StaticActor_Handler2A(u32 index, u32 msg, void* data);
void __stdcall Scenery_Burst(f32 size, const ObjBody* box);
void __stdcall Scenery_BigBurst(f32 size, const ObjBody* box);
void __fastcall Scenery_HitSparks(const DamageMsg* damage);

u32 __fastcall LevelScenery_Handler(GameObj* obj, u16 msg, void* data);
u32 __fastcall CoreFire_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall Scenery_RandomFacePoint(const ModelInst* inst, const ObjBody* box, HalVec3* out, HalVec3* local,
                                        f32 shrink);
void __fastcall Scenery_LocalBox(const ModelInst* inst, const ObjFrame* frame, HalVec3* size, HalVec3* centre);
void __fastcall Scenery_Box(const ModelInst* inst, ObjBody* out);
