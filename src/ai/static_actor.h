// Static actors: the level's scenery. It has no game objects; a table holds a bounding sphere for each, a quadtree
// (open levels without a ground map), a list per room or the ground map's cells find them, and a pool of model
// instances draws and hits the near ones.
// ghidra: 121
#pragma once
#include "hal/hal.h"
#include "main/collide.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/object.h"
#include "weapons/shot.h"
#include "world/ground.h"
#include "world/l3d.h"

enum { STATIC_NUM_SLOTS = 128 };

// StaticActor.flags
enum {
    STATICF_SOLID   = 0x01,
    STATICF_DRAWN   = 0x02,
    STATICF_UPDATE  = 0x08,     // the handler gets message 4 when drawn
    STATICF_DAMAGE  = 0x10,     // the handler gets the damage, message 5
};

// What a level actor handler of a static actor gets; index is the actor's in g_StaticActors.
enum {
    STATICMSG_CREATE = 1,       // data: the LevelActor
    STATICMSG_DRAW = 4,         // data: the views
    STATICMSG_DAMAGE = 5,       // data: the damage message
    STATICMSG_LOAD = 6,         // data: the LevelActor
};

// The level actor of type 0x08, scenery that can be destroyed.
typedef struct SceneryActor {
    LevelActor head;
    u32 flagRef;                /* +0x80 level flag that removes it (LevelRef), 0 none */
    u32 explosion;              /* +0x84 0..3 */
    u32 keepSolid;              /* +0x88 the wreck stays solid */
} SceneryActor;
RE_LAYOUT(SceneryActor, 0x8c);

// One box of an obstacle.
typedef struct ObstacleBox {
    HalVec3 center;             /* +0x00 */
    HalVec3 half;               /* +0x0c half sizes along the axes */
    HalVec3 axis[3];            /* +0x18 */
} ObstacleBox;                  /* 0x3c */
RE_LAYOUT(ObstacleBox, 0x3c);

typedef struct StaticActor {
    HalVec3 pos;                /* +0x00 centre of the bounding sphere */
    f32 radius2;                /* +0x0c */
    ModelDef* model;            /* +0x10 */
    u16 room;                   /* +0x14 0xffff none */
    u8 flags;                   /* +0x16 STATICF_ */
    u8 condition;               /* +0x17 0 = always: a level flag or, from 0x80, a player count; set = gone */
    u32 shapes;                 /* +0x18 boxes in the cache: slot, count << 8, stamp << 16 */
} StaticActor;                  /* 0x1c */
RE_CHECK_LAYOUT32(sizeof(StaticActor) == 0x1c, "StaticActor");

// A model instance lent to a static actor.
typedef struct StaticSlot {
    u16 actor;                  /* +0x00 0xffff free */
    u16 unk_02;
    ModelInst* inst;            /* +0x04 */
    f32 timer;                   /* +0x08 wreck: seconds until the model goes */
    u8 unk_0c[0xc];
} StaticSlot;                   /* 0x18 */

typedef struct StaticPool {
    StaticSlot slots[STATIC_NUM_SLOTS];
    u32 lru[STATIC_NUM_SLOTS + 2]; // +0xc00 next, prev << 8; [128] the head (most recently drawn), [129] the tail
} StaticPool;                   /* 0xe08 */
RE_CHECK_LAYOUT32(sizeof(StaticPool) == 0xe08, "StaticPool");

// The boxes of models in the world, for the sweeps against the ground's obstacles.
typedef struct StaticShapeCache {
    u16 capacity;               /* +0x00 */
    u16 used;                   /* +0x02 */
    u16* stamps;                /* +0x04 */
    ObstacleBox* boxes;         /* +0x08 */
} StaticShapeCache;             /* 0x0c */

// The open levels without ground: which actors are drawn is sorted by distance into lists, a few each frame.
typedef struct StaticBuckets {
    u16 slot[4];                /* +0x00 lists: near (checked every frame), middle, far, spare */
    u16* list[4];               /* +0x08 the count, then the indices */
    u16 phase;                  /* +0x18 */
} StaticBuckets;

// static_actor.c
StaticSlot* __fastcall StaticActor_GetSlot(u32 index);
u8 __fastcall StaticActor_TakeSlot(u32 index);
void __cdecl StaticActors_Init(void);
void __fastcall StaticSlots_InitList(u32* list, s32 count, u16 tag);
void __cdecl StaticActors_InitTable(void);
void __cdecl StaticActors_Nop(void);
void __fastcall Model_SetAlpha(ModelInst* inst, u8 alpha);
void __fastcall Model_SetColor(ModelInst* inst, u8* color);
void __fastcall StaticActors_Draw(ModelView* views, f32 dt);
void __fastcall StaticSlots_Touch(u32* list, u32 index, u32 head);
void __fastcall StaticActors_Sort(u32 which, const HalVec3* eye);
void __fastcall StaticActor_DamageFromHit(DamageMsg* msg);
void __fastcall StaticActor_Damage(u32 id, DamageMsg* msg);
StaticActor* __fastcall StaticActor_GetRecord(u32 id);
LevelActor* __fastcall StaticActor_Get(u32 id);
void __fastcall StaticActor_GetPos(u32 id, ObjFrame* out);
u32 __fastcall StaticActor_First(u32* next);
u32 __fastcall StaticActor_Next(u32* next);
u32 __fastcall StaticActor_GetBoxes(u32 index, const ObstacleBox** out);
void __fastcall StaticActor_Shade(LevelActor* actor, const HalVec3* pos, u16 room);
void __cdecl ScenerySound_InitAll(void);
void __cdecl ScenerySound_FreeAll(void);
void __fastcall StaticActor_Sound(u16 handle, u8 on);
u32 __cdecl ScenerySound_Alloc(void);
void* __fastcall ScenerySound_Get(u16 handle);
u32 __fastcall StaticActor_Handler08(u32 index, u16 msg, void* data);
void __fastcall StaticActor_Explode(const HalVec3* pos, const HalVec3* origin, f32 size, f32 volume,
                                    const HalVec3* sizes, u32 kind, LevelActor* actor);

// static_collide.c
u8 __fastcall StaticActors_HitSegment(const HalVec3* from, const HalVec3* step, CollideHit* hit, f32 maxT);
s32 __fastcall StaticTree_HitSegment(s32 level, const u16* nodes, u16 node, u32 dirs, f32 tx, f32 tz);
u8 __fastcall StaticActors_SweepSphere(const HalVec3* from, const HalVec3* step, f32 radius, CollideHit* hit,
                                       f32 maxT);
s32 __fastcall StaticTree_SweepSphere(s32 level, const u16* nodes, u16 node, u32 dirs, f32 tx, f32 tz);
void __cdecl StaticTree_Build(void);
s32 __thiscall StaticTree_CountNodes(s32 level, f32 minX, f32 maxX, f32 minZ, f32 maxZ);
s32 __fastcall StaticTree_Fill(s32 level, s32* cursor, f32 minX, f32 maxX, f32 minZ, f32 maxZ);
void __cdecl StaticRooms_Build(void);
void __cdecl StaticCells_Build(void);
s32 __fastcall StaticCells_First(const StaticActor* actor);
u8 __fastcall StaticCells_Has(u16 index, s32 column, s32 row);
u8 __fastcall StaticActor_HitSegment(u32 index, const HalVec3* from, const HalVec3* step, f32 maxT, CollideHit* hit,
                                     u32 mask);
