// Globals and outside functions of the level code.
#pragma once
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/players.h"
#include "main/object.h"
#include "world/ground.h"
#include "world/l3d.h"

RE_VAR(0x0054C4B8, LevelFile*, g_Level);
RE_VAR(0x0054C4D4, void*, g_LevelBuf_54C4D4);
RE_VAR(0x0054C508, void*, g_LevelBuf_54C508);
#define g_LevelMinX         RE_GLOBAL(0x0054C4BC, f32)     // the level's box, snapped to the 4 unit grid
#define g_LevelMinZ         RE_GLOBAL(0x0054C4C0, f32)
#define g_LevelMaxX         RE_GLOBAL(0x0054C4C4, f32)
#define g_LevelMaxZ         RE_GLOBAL(0x0054C4C8, f32)
#define g_LevelCellsX       RE_GLOBAL(0x0054C4CC, s32)
#define g_LevelCellsZ       RE_GLOBAL(0x0054C4D0, s32)
#define g_NumStaticActors   RE_GLOBAL(0x0054C500, u32)
RE_VAR(0x0054C52C, LevelActor**, g_StaticActors);

#define g_SpawnRangeSq_54C4B0  RE_GLOBAL(0x0054C4B0, f32)  // range^2
#define g_SpawnFar_54C4FC      RE_GLOBAL(0x0054C4FC, f32)  // range * 1.2
#define g_SpawnFarSq           RE_GLOBAL(0x0054C51C, f32)  // (range * 1.2)^2
#define g_SpawnRange           RE_GLOBAL(0x0054C524, f32)
#define g_SpawnCenter          RE_GLOBAL(0x0054C4E0, HalVec3)
#define g_SpawnWaiting         RE_GLOBAL(0x0054C4D8, u16)  // records in the cells
#define g_SpawnedCount         RE_GLOBAL(0x0054C522, u16)
#define g_SpawnFreeHead        RE_GLOBAL(0x0054C4F8, u16)
#define g_SpawnWatchHead       RE_GLOBAL(0x0054C520, u16)  // records without a cell
RE_VAR(0x0054C504, SpawnGrid*, g_SpawnGrid);
RE_VAR(0x0054C528, SpawnNode*, g_SpawnNodes);
#define g_GroupDepth           RE_GLOBAL(0x0054C530, s32)

#define g_LevelFlags        RE_ARRAY(0x00543110, u32)      // [4]
#define g_LevelCounters     RE_ARRAY(0x00542D54, s32)      // [0x80]

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_DetailLevel       RE_GLOBAL(0x00542FB4, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_SingleLevelTextures        RE_GLOBAL(0x00543419, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)      // the number of the cutscene + 1
#define c_Skipping          RE_GLOBAL(0x0055B718, u8)      // the cutscene is being skipped
RE_VAR(0x005499AC, StaticActor*, g_StaticTable);     // by object index
#define g_Obstacles g_StaticTable
RE_VAR(0x0054C558, Players, g_Players);
#define g_PlayerCraft       g_Players.craft[0]

#define ACTOR_NONE 0xffff

// A value that the original stores as f32 and reads back: rounds it, which the compiler would otherwise skip.
static inline f32 F32(long double v)
{
    volatile f32 stored = (f32)v;
    return stored;
}
