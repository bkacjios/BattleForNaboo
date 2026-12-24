// A moving sphere against polygons: the boxes of a model, and meshes made from models for objects.
// ghidra: 77
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

// What the collision queries of the level fill. Begins like ModelHit.
typedef struct CollideHit {
    u16     type;               // +00 HITTYPE_; 4 = a mesh of this file, an object
    u16     room;               // +02 0xffff = none
    HalVec3 pos;                // +04 where the centre of the sphere is
    HalVec3 normal;             // +10
    f32     t;                  // +1c along the movement, 1 = its end
    f32     dist;               // +20
    f32     volume;             // +24 of what was hit
    ModelNodeName* part;    // +28
    u16     inRoom;             // +2c of a level with rooms: where the movement ends
    u16     unk_2e;
    ObjId   object;             // +30
} CollideHit;
RE_CHECK_LAYOUT32(__builtin_offsetof(CollideHit, object) == 0x30, "CollideHit");

typedef struct CollidePoly {
    const HalVec3* verts[4];    // +00 the last is NULL for a triangle
    HalVec3 normal;             // +10
} CollidePoly;                  // 0x1c

typedef struct CollideMesh {
    ObjId        object;        // +00
    HalVec3      min;           // +04
    HalVec3      max;           // +10
    u32          unk_1c;
    u32          numPolys;      // +20
    CollidePoly* polys;         // +24
    u32          numVerts;      // +28
    HalVec3* verts;         // +2c in world space
    struct CollideMesh* next;   // +30
} CollideMesh;                  // 0x34
RE_CHECK_LAYOUT32(sizeof(CollideMesh) == 0x34, "CollideMesh");

x87_ret __fastcall Model_RaySphereDist(ModelInst* inst, const HalVec3* pos, const HalVec3* delta);
void __fastcall Model_GetCentre(const ModelInst* inst, HalVec3* out);
s32 __fastcall Model_SweepSphere(ModelInst* inst, const HalVec3* pos, const HalVec3* delta, f32 radius, ModelHit* out, u32 unused);

void __cdecl CollideMesh_Reset(void);
void __cdecl CollideMesh_FreeAll(void);
void __fastcall CollideMesh_Remove(ObjId object);
void __fastcall CollideMesh_Add(ObjId object, const ModelInst* inst);
u8 __fastcall CollideMesh_SweepSphere(const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 unused);
