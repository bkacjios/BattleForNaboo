// Globals and outside functions of the level code.
#pragma once
#include "re/hook.h"
#include "gsys/gsys.h"
#include "world/l3d.h"

#define g_Level             RE_GLOBAL(0x0054C4B8, LevelFile* P32)
#define g_LevelBuf_54C4D4   RE_GLOBAL(0x0054C4D4, void* P32)
#define g_LevelBuf_54C508   RE_GLOBAL(0x0054C508, void* P32)
#define g_LevelMinX         RE_GLOBAL(0x0054C4BC, f32)     // the level's box, snapped to the 4 unit grid
#define g_LevelMinZ         RE_GLOBAL(0x0054C4C0, f32)
#define g_LevelMaxX         RE_GLOBAL(0x0054C4C4, f32)
#define g_LevelMaxZ         RE_GLOBAL(0x0054C4C8, f32)
#define g_LevelCellsX       RE_GLOBAL(0x0054C4CC, s32)
#define g_LevelCellsZ       RE_GLOBAL(0x0054C4D0, s32)
#define g_NumStaticActors   RE_GLOBAL(0x0054C500, u32)
#define g_StaticActors      RE_GLOBAL(0x0054C52C, LevelActor* P32* P32)

#define g_SpawnRangeSq_54C4B0  RE_GLOBAL(0x0054C4B0, f32)  // range^2
#define g_SpawnFar_54C4FC      RE_GLOBAL(0x0054C4FC, f32)  // range * 1.2
#define g_SpawnFarSq           RE_GLOBAL(0x0054C51C, f32)  // (range * 1.2)^2
#define g_SpawnRange           RE_GLOBAL(0x0054C524, f32)
#define g_SpawnCenter          RE_GLOBAL(0x0054C4E0, HalVec3)
#define g_SpawnWaiting         RE_GLOBAL(0x0054C4D8, u16)  // records in the cells
#define g_SpawnedCount         RE_GLOBAL(0x0054C522, u16)
#define g_SpawnFreeHead        RE_GLOBAL(0x0054C4F8, u16)
#define g_SpawnWatchHead       RE_GLOBAL(0x0054C520, u16)  // records without a cell
#define g_SpawnGrid            RE_GLOBAL(0x0054C504, SpawnGrid* P32)
#define g_SpawnNodes           RE_GLOBAL(0x0054C528, SpawnNode* P32)
#define g_GroupDepth           RE_GLOBAL(0x0054C530, s32)

#define g_LevelFlags        RE_ARRAY(0x00543110, u32)      // [4]
#define g_LevelCounters     RE_ARRAY(0x00542D54, s32)      // [0x80]

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_DetailLevel       RE_GLOBAL(0x00542FB4, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_AppUnk_543418     RE_GLOBAL(0x00543418, u8)
#define g_Unk_543419        RE_GLOBAL(0x00543419, u8)
#define g_Unk_5430FC        RE_GLOBAL(0x005430FC, u8)      // set: actors are split between two owners
#define g_Unk_55B718        RE_GLOBAL(0x0055B718, u8)      // which of the two this game is
#define g_Unk_5499AC        RE_GLOBAL(0x005499AC, u8* P32)     // 0x1c bytes per object index, flags at +0x16
#define g_GameConfig        RE_GLOBAL(0x0054C700, u8* P32)

RE_FUNC(0x0042FE60, ObjId, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));
RE_FUNC(0x00430130, void, __fastcall, Obj_Delete, (ObjId id));
RE_FUNC(0x00430420, u8*, __fastcall, Obj_Get, (ObjId id));

#define ACTOR_NONE 0xffff

// A value that the original stores as f32 and reads back: rounds it, which the compiler would otherwise skip.
static inline f32 F32(long double v)
{
    volatile f32 stored = (f32)v;
    return stored;
}
