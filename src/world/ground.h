// Sweeps against the obstacles that stand on the ground: oriented boxes, listed per map cell.
// ghidra: 113
#pragma once
#include "hal/hal.h"
#include "re/hook.h"
#include "world/move.h"

// One box of an obstacle.
typedef struct ObstacleBox {
    HalVec3 center;             /* +0x00 */
    HalVec3 half;               /* +0x0c half sizes along the axes */
    HalVec3 axis[3];            /* +0x18 */
} ObstacleBox;                  /* 0x3c */
RE_LAYOUT(ObstacleBox, 0x3c);

// A record of the obstacle table at 0x5499AC, the same as StaticActor.
typedef struct Obstacle {
    HalVec3 pos;                /* +0x00 of the bounding sphere */
    f32 radius2;                /* +0x0c */
    ModelDef* model;        /* +0x10 */
    u16 room;                   /* +0x14 */
    u8 flags;                   /* +0x16 bit 0: solid */
    u8 condition;               /* +0x17 0 = always: a level flag or, from 0x80, a player count; set = gone */
    u32 shapes;                 /* +0x18 */
} Obstacle;                     /* 0x1c */
RE_LAYOUT32(Obstacle, 0x1c);

// A cell of the ground map: 4 x 4 squares.
typedef struct MapCell {
    u16 list;                   /* +0x00 of the cell's obstacles in the list table, 0 = none */
    s8  top;                    /* +0x02 highest point */
    u8  unk_03;
    u8  tile[4][4];             /* +0x04 of each square: its colours; the first one also picks the texture */
} MapCell;                      /* 0x14 */
RE_LAYOUT(MapCell, 0x14);

// Squares of one row that are under water.
typedef struct WaterSpan {
    s16 first, last;
} WaterSpan;

typedef struct WaterDef {
    f32 height;                 /* +0x00 in height steps */
    f32 waveX, waveZ;           /* +0x04 of the two waves */
    f32 scrollX, scrollZ;       /* +0x0c speed of the waves */
    u16* rows;                  /* +0x14 first span of each row, and one more */
    WaterSpan* spans;           /* +0x18 */
} WaterDef;                     /* 0x1c */
RE_LAYOUT32(WaterDef, 0x1c);

// Colours at the corners of a square.
typedef struct TileColours {
    u8 corner[4][3];            /* (0,0) (1,0) (0,1) (1,1) */
} TileColours;

// A light that is part of the ground's colours.
typedef struct MapLight {
    HalVec3 pos;                /* without the map's origin */
    f32 radius;                 /* +0x0c */
    u8 rgb[3];                  /* +0x10 */
    u8 flags;                   /* +0x13 1 = takes light away, 2 = square, on all slopes alike */
} MapLight;                     /* 0x14 */
RE_LAYOUT(MapLight, 0x14);

// The ground map: a level's "hmp" file. Its offsets are made into pointers when it is loaded (Terrain_LoadMap).
typedef struct GroundMap {
    u16 cols, rows;             /* +0x00 squares */
    u16 width, height;          /* +0x04 cells */
    u16 numTextures;            /* +0x08 */
    u16 numWater;               /* +0x0a */
    u16 numLights;              /* +0x0c */
    u16 unk_0e;
    HalVec3 origin;             /* +0x10 */
    HalVec3 scale;              /* +0x1c quarter of a square, and a height step */
    HalVec3 ambient;            /* +0x28 */
    HalVec3 lightDir;           /* +0x34 */
    HalVec3 light;              /* +0x40 its colour */
    u8 unk_4c[4];
    s8* heights;                /* +0x50 (cols + 1) per row */
    MapCell* cells;             /* +0x54 */
    u32 unk_58;
    u16* materials;             /* +0x5c filled at run time */
    WaterDef* water;            /* +0x60 */
    TileColours* colours;       /* +0x64 */
    MapLight* lights;           /* +0x68 */
    u16* lightCells;            /* +0x6c by cell: its place in the next */
    u16* lightLists;            /* +0x70 a count, then numbers of lights */
} GroundMap;
RE_LAYOUT32(GroundMap, 0x74);

RE_VAR(0x00543120, GroundMap*, g_Map);

// The node the ground is drawn with, and how far the level is seen.
typedef struct GroundNode {
    HalNode node;               /* +0x00 */
    HalNodeData data;           /* +0x10 */
    HalObject object;           /* +0x44 its lists are the ground and the water */
    f32 distance[5];            /* +0x94 in squares: the end and the start of the fade; the change to the coarse shape */
    f32 sink;                   /* +0xa8 */
} GroundNode;
RE_LAYOUT32(GroundNode, 0xac);

RE_VAR(0x00543140, GroundNode, g_LevelSky);

u8 __fastcall Box_SweepEdges(const f32* start, const f32* dir, f32 radius, const f32* half, f32* out, f32* t, s32* face);
u8 __fastcall Obstacle_Sweep(u32 index, const HalVec3* from, const HalVec3* step, f32 radius, f32 maxT,
                             CollideHit* hit, u32 mask);
u8 __fastcall Ground_SweepCells(const HalVec3* from, const HalVec3* step, f32 radius, s32 count, const u16* lists,
                                const u16* dirs, CollideHit* hit, u32 mask);
u8 __fastcall Ground_Sweep(const HalVec3* from, const HalVec3* step, f32 radius, CollideHit* hit, u32 mask);
