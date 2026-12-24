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

// The commands that hold pointers. They are larger in 64-bit builds and, as all commands, only aligned to 4 bytes.
typedef struct DLCmdPointer {   // 1 jump, 2 call, 5 6 0x53 matrices, 0x63-0x66 0x69 of the points
    u8 op;
    u8 unk_01[3];
    const void* ptr;            // +0x04
} DLCmdPointer;
RE_LAYOUT32(DLCmdPointer, 8);

typedef struct DLCmdVertices {
    u8 op;                      // 0x0b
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
    u8 op;                      // 0x50
    u8 viewLight;               // of the view, not of the object
    u8 unk_02[2];
    HalLight light;             // +0x04
} DLCmdLight;
RE_LAYOUT32(DLCmdLight, 0x48);

typedef struct DLCmdPoints {
    u8 op;                      // 0x60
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
    u8 op;                      // 0x61
    u8 unk_01[3];
    HalPoint* points;           // +0x04
    HalPointState* state;       // +0x08
    s16 velocity[4];            // +0x0c
    s32 dt;                     // +0x14 in 1/4096 s
    u32 flags;                  // +0x18 HalHeightmap.flags
    HalHeightCell* cell;        // +0x1c
} DLCmdMovePoints;
RE_LAYOUT32(DLCmdMovePoints, 0x20);

// Room for a command of `size` bytes at p: p, or the start of a new block after a "next block" command (0xff).
// Quirk: a failed allocation is not noticed.
static inline u8* DLReserve(u8* p, u32 size)
{
    if (p + size > g_halDLEnd) {
        *p = 0xFF;
        p = hal_DLAllocBlock()->data;
        g_halDLEnd = p + 0xFFF;
    }
    return p;
}
