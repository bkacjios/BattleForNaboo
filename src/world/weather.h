// The memory of the sky object and of the particles around the viewer.
#pragma once
#include "hal/hal.h"

enum { WEATHER_POINTS = 32, SKY_SECTORS = 8, SKY_SKIRT_QUADS = 30, SKY_PLANETS = 3 };

// Rain, snow or confetti.
typedef struct Weather {
    HalHeightCell* P32 cells;       // +0x000 g_WeatherCount points in all
    HalPointState state[32];    // +0x004 of the points of every cell
    s16 fall[32][4];            // +0x104 their velocities
    HalHeightmap map;           // +0x204
    HalNode node;               // +0x264
    HalNodeData data;           // +0x274
    HalObject object;           // +0x2a8
    HalVec3 eye;                // +0x2f8 the camera in the last frame
} Weather;
RE_LAYOUT(Weather, 0x304);

// A quad of the skirt: a polygon record of a HalMesh.
typedef struct SkirtPoly {
    u32 flags;                  // +0x00
    u32 offsets;
    u32 material;
    u16 index[4];               // +0x0c
    u32 colour[4];              // +0x14
} SkirtPoly;
_Static_assert(sizeof(SkirtPoly) == 0x24, "SkirtPoly");

typedef struct SkyExtra {
    u8 unk_00[0x26b4];
    void* P32 unk_26b4;
} SkyExtra;

typedef struct Sky {
    s32 draws;                  // +0x000
    f32 scale;                  // +0x004
    f32 height;                 // +0x008
    f32 follow;                 // +0x00c the camera's height is divided by it
    f32 rimY;                   // +0x010
    f32 rimX;                   // +0x014
    u32 space;                  // +0x018
    struct ModelInst* P32 inst;            // +0x01c the dome; NULL: none
    HalObject sectors[SKY_SECTORS * 2];     // +0x020 of the dome, then of the skirt
    HalMesh meshes[SKY_SECTORS * 2];        // +0x520
    SkirtPoly skirtPolys[SKY_SKIRT_QUADS];  // +0x620
    s16 skirtVerts[SKY_SKIRT_QUADS][4][4];  // +0xa58
    struct ModelInst* P32 planets[SKY_PLANETS];    // +0xe18
    s32 numPlanets;             // +0xe24
    HalVec3 planetDir[SKY_PLANETS];     // +0xe28
    f32 planetScale[SKY_PLANETS];       // +0xe4c
    SkyExtra* P32 unk_e58;          // +0xe58 never set
    u32 unk_e5c[3];
    Weather* P32 weather;           // +0xe68
    u32 voice;                  // +0xe6c the level's continuous sound
    f32 timer;                  // +0xe70 until the next random sound
} Sky;
RE_LAYOUT(Sky, 0xe74);

void __fastcall Sky_LinkVisible(const struct ObjFrame* view, Sky* sky);
void __fastcall LevelParams_StopSound(const Sky* sky);
