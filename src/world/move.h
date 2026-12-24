// Movement against the level: sliding along what a body runs into, and a segment against a sphere.
// ghidra: 110
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

// What was hit: WorldHit, CollideHit and ShotHit.
enum { HITTYPE_NONE = 0, HITTYPE_LEVEL = 1 /* the ground or a room */, HITTYPE_STATIC = 2, HITTYPE_WATER = 3, HITTYPE_OBJECT = 4 };

// What the collision query of the level fills.
typedef struct WorldHit {
    u16 unk_00;                 /* +0x00 HITTYPE_ */
    u16 object;                 /* +0x02 entry of the obstacle table */
    HalVec3 pos;                /* +0x04 */
    HalVec3 normal;             /* +0x10 */
    f32 t;                      /* +0x1c fraction of the step before the contact */
    f32 dist;                   /* +0x20 */
    union {
        u8 unk_24[0x10];
        struct {
            f32 volume;         /* +0x24 of the shape hit, as in ModelHit */
            void* part;     /* +0x28 */
            u16 room;           /* +0x2c */
            u16 unk_2e;
            ObjId objId;        /* +0x30 the object that was hit, 0xffff = none */
        };
    };
} WorldHit;                     /* 0x34 */
RE_CHECK_LAYOUT32(sizeof(WorldHit) == 0x34, "WorldHit");

// Result of Segment_HitSphere.
typedef struct SphereHit {
    u32 unk_00;
    HalVec3 point;              /* +0x04 */
    HalVec3 normal;             /* +0x10 */
    f32 t;                      /* +0x1c */
    f32 unk_20;                 /* +0x20 square root of the distance to the point */
} SphereHit;
RE_LAYOUT(SphereHit, 0x24);

u8 __fastcall World_QueryStep(const ModelInst* inst, ObjId skip, const HalVec3* from, const HalVec3* step, f32 radius,
                              WorldHit* hit, u32 mask);
// ghidra: off
u32 __thiscall Vec_Deflect(void* unused, HalVec3* v, const HalVec3* n, f32 k);
// ghidra: on
u8 __fastcall Body_MoveColliding(ObjId skip, ModelInst* inst, ObjBody* body, f32 dt, f32 bounce);
u8 __fastcall Point_MoveColliding(ObjBody* body, u16* room, f32 dt, f32 radius, f32 bounce);
u8 __fastcall Segment_HitSphere(const HalVec3* from, const HalVec3* center, f32 radius, const HalVec3* to,
                                SphereHit* out);
