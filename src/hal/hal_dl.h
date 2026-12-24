// Writing display-list commands: every command goes through DLReserve, which continues in a fresh block when the
// current one is full.
#pragma once
#include "re/hook.h"
#include "hal/hal.h"

// Last usable byte of the block being written.
RE_VAR(0x00616D04, u8*, g_halDLEnd);
// First and last block of the chain being built.
RE_VAR(0x006010A0, HalDLBlock**, g_halDLHeadPtr);
RE_VAR(0x006024CC, HalDLBlock**, g_halDLTailPtr);

// What the views of the frame draw (hal_scene.c, hal_sprite.c).
RE_VAR(0x005FB880, HalSolidEntry[0x400], g_halSolidList);
RE_VAR(0x00602500, HalTransEntry[0x200], g_halTransList);
RE_VAR(0x005FF8A0, HalViewBuckets[16], g_halViewBuckets);
RE_VAR(0x005F52C0, HalBitmapNode[64], g_halBitmapNodes);
RE_VAR(0x005F5520, HalSortNode[3000], g_halSortNodes);          // for one object

// The first byte of a command.
enum {
    DLOP_END = 0x00,              // return, or the end of the list
    DLOP_JUMP = 0x01,             // DLCmdPointer: continue there
    DLOP_CALL = 0x02,             // DLCmdPointer: 8 deep
    DLOP_CLEAR = 0x03,            // {target, depth, -, R, G, B, A}
    DLOP_VIEWPORT = 0x04,         // inclusive rectangle, depth range
    DLOP_LOAD_MATRIX = 0x05,      // DLCmdPointer: model to view
    DLOP_PROJECTION = 0x06,       // DLCmdPointer: HalMatrix44
    DLOP_RENDER_MODE = 0x07,      // dithering, DLRM_*, fixed depth
    DLOP_SORT_PASS = 0x08,
    DLOP_DEPTH = 0x09,            // depth write, depth test
    DLOP_MATERIAL = 0x0a,         // without a texture
    DLOP_VERTICES = 0x0b,         // DLCmdVertices
    DLOP_SCREEN = 0x0c,           // centre and size of the view
    DLOP_CULL = 0x0d,
    DLOP_BLEND = 0x0e,            // 0 off, 1 alpha, 2 additive
    DLOP_TEXTURE = 0x0f,          // the texture of a material
    DLOP_TEXENV = 0x10,           // 0 texture, 1 times the vertex colour, 2 alpha too; use alpha
    DLOP_BEGIN_VIEW = 0x11,
    DLOP_TRI_G = 0x20,            // D3DCmdTriG
    DLOP_TRI_GT = 0x21,           // D3DCmdTriGT
    DLOP_TRI_F = 0x22,            // flat, without a texture
    DLOP_TRI_FT = 0x23,           // D3DCmdTriFT
    DLOP_QUAD_G = 0x30,           // D3DCmdQuadG
    DLOP_QUAD_GT = 0x31,          // D3DCmdQuadGT
    DLOP_QUAD_F = 0x32,           // D3DCmdQuadF
    DLOP_QUAD_FT = 0x33,          // D3DCmdQuadFT
    DLOP_RECT2D = 0x40,           // on the screen
    DLOP_LIGHT = 0x50,            // DLCmdLight
    DLOP_POP_LIGHTS = 0x51,       // drops the lights of the object
    DLOP_LIGHTING = 0x52,         // on or off
    DLOP_LIGHT_MATRIX = 0x53,     // DLCmdPointer: view to model
    DLOP_POINTS = 0x60,           // DLCmdPoints
    DLOP_MOVE_POINTS = 0x61,      // DLCmdMovePoints
    DLOP_MODULATE = 0x62,         // R, G, B, A for every vertex
    DLOP_RESPAWN_BOX = 0x63,      // DLCmdPointer
    DLOP_VELOCITY_A = 0x64,       // DLCmdPointer
    DLOP_VELOCITY_B = 0x65,       // DLCmdPointer
    DLOP_POINT_STATE = 0x66,      // DLCmdPointer: nothing reads it
    DLOP_FORCE_UNLIT = 0x67,
    DLOP_NO_VIEW_LIGHTS = 0x68,   // only those of the object
    DLOP_WRAP_BOX = 0x69,         // DLCmdPointer
    DLOP_BLEND_ALWAYS = 0x70,     // alpha, whatever DLOP_BLEND says
    DLOP_NEXT_BLOCK = 0xff        // continue in the next block
};

// The flags of DLOP_RENDER_MODE.
enum { DLRM_POINT = 1, DLRM_FIXED_DEPTH = 2, DLRM_FOG = 4 };

// The commands that hold pointers. They are larger in 64-bit builds and, as all commands, only aligned to 4 bytes.
typedef struct DLCmdPointer {   // see DLOP_*
    u8 op;
    u8 unk_01[3];
    const void* ptr;            // +0x04
} DLCmdPointer;
RE_LAYOUT32(DLCmdPointer, 8);

typedef struct DLCmdVertices {
    u8 op;                      // DLOP_VERTICES
    u8 floatVerts;
    u8 floatNormals;
    u8 unk_03;
    const void* verts;          // +0x04
    const void* normals;        // +0x08
    u32 numVerts;               // +0x0c
    u32 numNormals;             // +0x10
} DLCmdVertices;
RE_LAYOUT32(DLCmdVertices, 0x14);

typedef struct DLCmdLight {
    u8 op;                      // DLOP_LIGHT
    u8 viewLight;               // of the view, not of the object
    u8 unk_02[2];
    HalLight light;             // +0x04
} DLCmdLight;
RE_LAYOUT32(DLCmdLight, 0x48);

typedef struct DLCmdPoints {
    u8 op;                      // DLOP_POINTS
    u8 unk_01[3];
    const HalPoint* points;     // +0x04
    u32 rows;                   // +0x08 of 32 points
    u8 rgba[4];                 // +0x0c
    f32 texWidth, texHeight;    // +0x10
    f32 width, height;          // +0x18 as in the heightmap
    f32 maxWidth, maxHeight;    // +0x20
    u32 enabled;                // +0x28 a bit for each point of a row
    const HalHeightmap* map;    // +0x2c
} DLCmdPoints;
RE_LAYOUT32(DLCmdPoints, 0x30);

typedef struct DLCmdMovePoints {
    u8 op;                      // DLOP_MOVE_POINTS
    u8 unk_01[3];
    HalPoint* points;           // +0x04
    HalPointState* state;       // +0x08
    s16 velocity[4];            // +0x0c
    s32 dt;                     // +0x14 in 1/4096 s
    u32 flags;                  // +0x18 HalHeightmap.flags
    HalHeightCell* cell;        // +0x1c
} DLCmdMovePoints;
RE_LAYOUT32(DLCmdMovePoints, 0x20);

// Room for a command of `size` bytes at p: p, or the start of a new block after a DLOP_NEXT_BLOCK.
// Quirk: a failed allocation is not noticed.
static inline u8* DLReserve(u8* p, u32 size)
{
    if (p + size > g_halDLEnd) {
        *p = DLOP_NEXT_BLOCK;
        p = hal_DLAllocBlock()->data;
        g_halDLEnd = p + 0xFFF;
    }
    return p;
}
