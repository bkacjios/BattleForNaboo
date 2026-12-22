// Globals and outside functions of the static actor code.
#pragma once
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "ai/ai.h"
#include "ai/static_actor.h"

#define g_NumStaticActors   RE_GLOBAL(0x0054C500, u32)
#define g_StaticActors      RE_GLOBAL(0x0054C52C, LevelActor**)
#define g_StaticTable       RE_GLOBAL(0x005499AC, StaticActor*)
#define g_StaticPool        RE_GLOBAL(0x005493A8, StaticPool*)
#define g_StaticBuckets     RE_GLOBAL(0x005493A4, StaticBuckets*)
#define g_StaticShapes      RE_GLOBAL(0x00549970, StaticShapeCache*)

// The running query.
#define g_SweepMaxT         RE_GLOBAL(0x00549958, f32)
#define g_SweepHit          RE_GLOBAL(0x00549960, CollideHit*)
#define g_SweepFrom         RE_GLOBAL(0x00549964, const HalVec3*)
#define g_SweepRadius       RE_GLOBAL(0x00549968, f32)
#define g_SweepStep         RE_GLOBAL(0x0054996C, const HalVec3*)
#define g_SweepHalfX        RE_ARRAY(0x005493B0, f32)              // [5] by tree level: half a node, in t of the step
#define g_SweepHalfZ        RE_ARRAY(0x005493C4, f32)
#define g_TreeSizes         RE_ARRAY(0x005278A0, f32)              // [5] half a node of a level, 1 = the whole tree

// The quadtree. A node is 4 entries (-x-z, +x-z, -x+z, +x+z), a leaf a list ended by 0xffff.
#define g_TreeMinX          RE_GLOBAL(0x00549978, f32)
#define g_TreeMinZ          RE_GLOBAL(0x0054997C, f32)
#define g_TreeSizeX         RE_GLOBAL(0x00549980, f32)
#define g_TreeSizeZ         RE_GLOBAL(0x00549984, f32)
#define g_TreeInvX          RE_GLOBAL(0x00549988, f32)
#define g_TreeInvZ          RE_GLOBAL(0x0054998C, f32)
#define g_SweepStamp        RE_GLOBAL(0x00549990, u16)
#define g_SweepStamp32      RE_GLOBAL(0x00549990, u32)
#define g_SweepVisited      RE_GLOBAL(0x00549994, u16*)            // per static actor
#define g_TreeNodes         RE_GLOBAL(0x00549998, u16*)
#define g_RoomLists         RE_GLOBAL(0x0054999C, u16*)            // per room the offset of its list, 0xffff none

// The walk over the ground map's cells under an actor.
#define g_CellColumn0       RE_GLOBAL(0x005499A8, s32)
#define g_CellColumn1       RE_GLOBAL(0x005493A0, s32)
#define g_CellColumn        RE_GLOBAL(0x005499A4, s32)
#define g_CellRow0          RE_GLOBAL(0x0054995C, s32)
#define g_CellRow1          RE_GLOBAL(0x005499A0, s32)
#define g_CellRow           RE_GLOBAL(0x005493AC, s32)

#define g_Map               RE_GLOBAL(0x00543120, u8*)             // GroundMap, the light direction at +0x34
#define g_CellLists         RE_GLOBAL(0x00543124, u16*)
#define g_MapScaleX         RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ         RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX        RE_GLOBAL(0x00543134, f32)
#define g_MapOriginZ        RE_GLOBAL(0x0054313C, f32)

#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_LevelFlags        RE_ARRAY(0x00543110, u32)              // [4]
#define g_LevelData         RE_GLOBAL(0x00544914, u8**)            // +0 header (+0x14 u16 rooms), +0x10 rooms of 0x40
#define g_VisibleRooms      RE_GLOBAL(0x0054490C, const u16*)
#define g_ShadeScale        RE_GLOBAL(0x00521BBC, f32)
#define g_ShadeBase         RE_ARRAY(0x00521BC0, u8)               // [3]

// Fields of the actors of type 0x08 behind the common ones.
typedef struct SceneryFields {
    u8 unk_64[0x10];
    u32 script;                 /* +0x74 run when destroyed: offset from the actor, 0 none */
    u8 unk_78[8];
    u32 flagRef;                /* +0x80 level flag that removes it (LevelRef), 0 none */
    u32 explosion;              /* +0x84 0..3 */
    u32 keepSolid;              /* +0x88 the wreck stays solid */
} SceneryFields;                /* at LevelActor +0x64 */
enum { ACTOR_WRECKED = 0x2000 };

RE_FUNC(0x004A2CF0, void, __fastcall, Fx_Explosion_4A2CF0,
        (const HalVec3* pos, u8 type, f32 size, u16 room, u32 a, u32 b));
RE_FUNC(0x004DA8E0, void, __fastcall, Sfx_Unk_4DA8E0,
        (const HalVec3* pos, u32 kind, f32 a, u32 b, f32 c, f32 d));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));

// The handler of the actor type 0x2a.
RE_FUNC(0x0046CF80, u32, __fastcall, StaticActor_Handler2A, (u32 index, u32 msg, void* data));
RE_FUNC(0x004D8920, void, __fastcall, Fx_Damage_4D8920, (void* msg, u32 type));
// ghidra: off
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Static_TerrainHeight, (void* hit, f32 x, f32 z));
// ghidra: on

// Whether the flag that removes a static actor is set.
static inline u8 StaticActor_Gone(u32 c)
{
    if (c == 0)
        return 0;
    if (c < 0x80)
        return (g_LevelFlags[c >> 5 & 3] & 1u << (c & 0x1f)) != 0;
    return Ai_IsTwo((s32)c - 0x80);
}

// The matrix of a static actor's model: scale, the rotations that are not 0, the position.
static inline void StaticActor_Matrix(const ModelDef* def, const LevelActor* a, HalMatrix* m)
{
    long double s = *(const f32*)&def->unk_3c;
    f32 sz = hal_Rounded(s * a->scale.z);
    f32 sy = hal_Rounded(s * a->scale.y);
    f32 sx = hal_Rounded(s * a->scale.x);
    hal_MtxSetScale(m, sx, sy, sz);
    if (a->euler.x < 0.0f || a->euler.x > 0.0f)
        hal_MtxRotateX(m, a->euler.x);
    if (a->euler.y < 0.0f || a->euler.y > 0.0f)
        hal_MtxRotateY(m, a->euler.y);
    if (a->euler.z < 0.0f || a->euler.z > 0.0f)
        hal_MtxRotateZ(m, a->euler.z);
    hal_MtxAddTranslation(m, a->pos.x, a->pos.y, a->pos.z);
}
