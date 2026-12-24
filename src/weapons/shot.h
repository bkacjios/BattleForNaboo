// What a shot or a flying bomb runs into.
// ghidra: 111
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

// DamageMsg.kind above the WEAPON_ values
enum { DAMAGE_RAM = 0xe, DAMAGE_GROUND = 0xf, DAMAGE_SCRAPE = 0x10, DAMAGE_WATER = 0x11 };

enum { SHOTHIT_SCENERY = 2, SHOTHIT_OBJECT = 4 };

// The result of Shot_Sweep. The first 0x2c bytes are a ModelHit with the kind in its unused word.
typedef struct ShotHit {
    u16 kind;                   /* +0x00 SHOTHIT_ */
    u16 unk_02;
    HalVec3 pos;                /* +0x04 */
    HalVec3 normal;             /* +0x10 */
    f32 t;                      /* +0x1c fraction of the move */
    f32 dist;                   /* +0x20 */
    f32 volume;                 /* +0x24 */
    void* part;                 /* +0x28 */
    u16 room;                   /* +0x2c where the move ends */
    u16 unk_2e;
    u32 objId;                  /* +0x30 the object hit, 0xffff = none */
} ShotHit;                      /* 0x34 */
RE_LAYOUT32(ShotHit, 0x34);

u8 __fastcall Shot_Sweep(u32 room, const ObjBody* body, f32 dt, u32 ignore1, u32 ignore2, ObjId list, u32* hitId,
                         u32 flags, ShotHit* out);

// Data of the message 5 sent to an object that is hit.
typedef struct DamageMsg {
    u32 sourceId;               /* +0x00 the projectile, 0xffff for a blast */
    u32 ownerId;                /* +0x04 */
    u16 kind;                   /* +0x08 the type of the projectile, 8 for a blast */
    u16 damage;                 /* +0x0a */
    HalVec3 force;              /* +0x0c set for a blast */
    void* hit;                  /* +0x18 the ShotHit, NULL for a blast */
    s32 sound;                  /* +0x1c -1 = none; the receiver may change it */
} DamageMsg;                    /* 0x20 */
RE_LAYOUT32(DamageMsg, 0x20);

void __fastcall Weapon_Blast(const HalVec3* pos, u32 damage, f32 radius, u32 skipId, u32 ownerId, u32 skipId2);
