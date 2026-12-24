// The radar: a scrolling map of the terrain around the player and the blips on it.
// ghidra: 88
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "world/l3d.h"

// One triangle of the radar's mesh: the first eight are the direction pointer, the other eight show the map.
typedef struct RadarTri {
    u32 flags;              // +00 0x86
    u32 offsets;            // +04 0x090c8005
    u32 material;           // +08 in the upper 16 bits
    u16 vtx[3];             // +0c the centre, ring i, ring i + 1
    u16 unk_12;
    s16 uv[3][2];           // +14 0x1000 = 1.0
    u8 rgba[4];             // +20
} RadarTri;
RE_LAYOUT(RadarTri, 0x24);

typedef struct RadarVtx {
    s16 x, y, z;
    s16 unk_06;
} RadarVtx;

// The texels saved under a blip.
typedef struct RadarBlip {
    u16 ofs;                // byte offset in the image
    u8 saved[4];            // at ofs, ofs + 1, ofs + 0x20, ofs + 0x21
} RadarBlip;

// A level flag and a counter of a marker, 0 = none (LevelRef).
typedef struct RadarCondition {
    u32 flagRef;
    u32 counterRef;         // +04
    u32 op;                 // +08 the comparison: 0 ==, 1 !=, 2 <, 3 <=, 4 >, 5 >=
    s32 count;              // +0c
} RadarCondition;

// A level actor that the pointer leads to.
typedef struct RadarMarker {
    u16 type;
    u8 state;
    u8 owner;
    u16 id;                 // +04
    u16 unk_06;
    u32 unk_08;
    RecordRef name;         // +0c (Actor_Name)
    HalVec3 pos;            // +10
    u8 unk_1c[0x10];
    u32 follow;             // +2c id of the actor whose place it takes
    RadarCondition show;    // +30 have to hold
    RadarCondition hide;    // +40 hide it
} RadarMarker;
RE_CHECK_LAYOUT(__builtin_offsetof(RadarMarker, show) == 0x30, "RadarMarker");

typedef struct Radar {
    u8 pixels[0x800];       // +000 64 rows of 32, two 4 bit texels a byte
    u8* texture;            // +800
    HalMaterial material;   // +804 "radar_disp"
    HalTexInfo tex;         // +828
    u16 mapMaterial;        // +860
    u16 dirMaterial;        // +862 "ov/ov_rdir"
    HalMatrix screenMtx;    // +864
    HalNode node;           // +894
    HalNodeData nodeData;   // +8a4
    HalObject obj;          // +8d8
    HalMesh mesh;           // +928
    RadarVtx verts[11];     // +938 a ring of eight and the centre (10)
    u8 unk_990[0x58];       // +990
    RadarTri tris[16];      // +9e8
    RadarBlip blips[64];    // +c28
    u16 numBlips;           // +da8
    u8 unk_daa[2];
    f32 heading;            // +dac degrees to the nearest marker
    f32 spread;             // +db0 half width of the pointer, wider when nearer
    f32 pointing;           // +db4 alpha of the pointer, 0: nothing to point at
    s16 marker;             // +db8 index in the marker list, -1: none
    u8 unk_dba[2];
    f32 fade;               // +dbc 0..1 after the marker changes
    f32 scaleX;             // +dc0 map cells per unit
    f32 scaleZ;             // +dc4
    f32 stepX;              // +dc8 map data cells per radar cell
    f32 stepZ;              // +dcc
    f32 originX;            // +dd0
    f32 originZ;            // +dd4
    s32 row;                // +dd8 cell at the centre of the image, even: along x
    s32 column;             // +ddc along z
    u8* mapRes;             // +de0 levels with rooms: the map bitmap
    u8* mapBits;            // +de4
    u16 mapWidth;           // +de8
    u16 mapHeight;          // +dea
    u8 unk_dec;
    u8 unk_ded[3];
} Radar;                    // 0xdf0
RE_CHECK_LAYOUT32(sizeof(Radar) == 0xdf0, "Radar");

u8 __fastcall Radar_GetFlag(const Radar* radar);
x87_ret __fastcall Radar_GetAlignment(const Radar* radar);
void __thiscall Radar_UpdateTimers(Radar* radar, f32 dt);
void __cdecl Radar_Reset(void);
void __cdecl Radar_ClearList(void);
void __fastcall Radar_AddToList(RadarMarker* marker);
void __fastcall Radar_Alert(const LevelActor* actor);
void __fastcall Radar_SwizzleTexture(u8* dst, const u8* src);
Radar* __fastcall Radar_Load(HalNode** node, HalMatrix** mtx);
void __fastcall Radar_Update(Radar* radar);
void __fastcall Radar_TerrainRow(Radar* radar, s32 row);
u32 __fastcall Radar_SampleTerrain(const s8* heights, s32 x0, s32 x1, s32 z);
void __fastcall Radar_RoomRow(Radar* radar, s32 row);
void __fastcall Radar_TerrainColumn(Radar* radar, s32 column);
void __fastcall Radar_RoomColumn(Radar* radar, s32 column);
void __fastcall Radar_MapTerrain(Radar* radar, const ObjFrame* frame, f32 dirX, f32 dirZ, f32 alpha);
void __fastcall Radar_ClearBlips(Radar* radar);
void __fastcall Radar_CollectBlips(Radar* radar, const ObjFrame* frame);
void __fastcall Radar_UpdateMarker(Radar* radar, const ObjFrame* frame, const HalVec3* forward, f32 alpha);
void __thiscall Radar_DrawPointer(Radar* radar, f32 dirX, f32 dirZ);
