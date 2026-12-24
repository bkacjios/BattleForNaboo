// What a shot or a flying bomb runs into.
// ghidra: 111
#pragma once
#include "hal/hal.h"
#include "main/collide.h"
#include "main/model.h"
#include "main/object.h"
#include "world/move.h"

// DamageMsg.kind above the WEAPON_ values
enum { DAMAGE_RAM = 0xe, DAMAGE_GROUND = 0xf, DAMAGE_SCRAPE = 0x10, DAMAGE_WATER = 0x11 };

u8 __fastcall Shot_Sweep(u32 room, const ObjBody* body, f32 dt, u32 ignore1, u32 ignore2, ObjId list, u32* hitId,
                         u32 flags, CollideHit* out);

// Data of the message 5 sent to an object that is hit.
typedef struct DamageMsg {
    u32 sourceId;               /* +0x00 the projectile, 0xffff for a blast */
    u32 ownerId;                /* +0x04 */
    u16 kind;                   /* +0x08 the type of the projectile, 8 for a blast */
    u16 damage;                 /* +0x0a */
    HalVec3 force;              /* +0x0c set for a blast */
    void* hit;                  /* +0x18 the CollideHit, NULL for a blast */
    s32 sound;                  /* +0x1c -1 = none; the receiver may change it */
} DamageMsg;                    /* 0x20 */
RE_LAYOUT32(DamageMsg, 0x20);

void __fastcall Weapon_Blast(const HalVec3* pos, u32 damage, f32 radius, u32 skipId, u32 ownerId, u32 skipId2);
