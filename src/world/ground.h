// Sweeps against the obstacles that stand on the ground: oriented boxes, listed per map cell.
// ghidra: 113
#pragma once
#include "hal/hal.h"
#include "world/move.h"

// One box of an obstacle.
typedef struct ObstacleBox {
    HalVec3 center;             /* +0x00 */
    HalVec3 half;               /* +0x0c half sizes along the axes */
    HalVec3 axis[3];            /* +0x18 */
} ObstacleBox;                  /* 0x3c */

// A record of the obstacle table at 0x5499AC.
typedef struct Obstacle {
    HalVec3 pos;                /* +0x00 of the bounding sphere */
    f32 radius2;                /* +0x0c */
    u8 unk_10[6];
    u8 flags;                   /* +0x16 bit 0: solid */
    u8 condition;               /* +0x17 0 = always: a level flag or, from 0x80, a player count; set = gone */
    u8 unk_18[4];
} Obstacle;                     /* 0x1c */

// A cell of the ground map.
typedef struct MapCell {
    u16 list;                   /* +0x00 of the cell's obstacles in the list table, 0 = none */
    u8 unk_02[0x12];
} MapCell;                      /* 0x14 */

// The ground map at *0x543120, as far as the sweeps read it.
typedef struct GroundMap {
    u8 unk_00[4];
    u16 width, height;          /* +0x04 */
    u8 unk_08[0x4c];
    MapCell* cells;             /* +0x54 */
} GroundMap;

u8 __fastcall Box_SweepEdges(const f32* start, const f32* dir, f32 radius, const f32* half, f32* out, f32* t, s32* face);
u8 __fastcall Obstacle_Sweep(u32 index, const HalVec3* from, const HalVec3* step, f32 radius, f32 maxT,
                             WorldHit* hit, u32 mask);
u8 __fastcall Ground_SweepCells(const HalVec3* from, const HalVec3* step, f32 radius, s32 count, const u16* lists,
                                const u16* dirs, WorldHit* hit, u32 mask);
u8 __fastcall Ground_Sweep(const HalVec3* from, const HalVec3* step, f32 radius, WorldHit* hit, u32 mask);
