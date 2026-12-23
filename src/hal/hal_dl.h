// Writing display-list commands: every command goes through DLReserve, which continues in a fresh block when the
// current one is full.
#pragma once
#include "re/hook.h"
#include "hal/hal.h"

// Last usable byte of the block being written.
#define g_halDLEnd RE_GLOBAL(0x00616D04, u8* P32)

// The commands that hold pointers.
typedef struct DLCmdPointer {   // 1 jump, 2 call, 5 6 0x53 matrices, 0x63-0x66 0x69 of the points
    u8 op;
    u8 unk_01[3];
    const void* P32 ptr;            // +0x04
} DLCmdPointer;
RE_LAYOUT(DLCmdPointer, 8);

typedef struct DLCmdVertices {
    u8 op;                      // 0x0b
    u8 floatVerts;
    u8 floatNormals;
    u8 unk_03;
    const void* P32 verts;          // +0x04
    const void* P32 normals;        // +0x08
    u32 numVerts;               // +0x0c
    u32 numNormals;             // +0x10
} DLCmdVertices;
RE_LAYOUT(DLCmdVertices, 0x14);

typedef struct DLCmdPoints {
    u8 op;                      // 0x60
    u8 unk_01[3];
    const HalPoint* P32 points;     // +0x04
    u32 rows;                   // +0x08 of 32 points
    u8 rgba[4];                 // +0x0c
    f32 texWidth, texHeight;    // +0x10
    f32 width, height;          // +0x18 as in the heightmap
    f32 maxWidth, maxHeight;    // +0x20
    u32 enabled;                // +0x28 a bit for each point of a row
    const HalHeightmap* P32 map;    // +0x2c
} DLCmdPoints;
RE_LAYOUT(DLCmdPoints, 0x30);

typedef struct DLCmdMovePoints {
    u8 op;                      // 0x61
    u8 unk_01[3];
    HalPoint* P32 points;           // +0x04
    HalPointState* P32 state;       // +0x08
    s16 velocity[4];            // +0x0c
    s32 dt;                     // +0x14 in 1/4096 s
    u32 flags;                  // +0x18 HalHeightmap.flags
    HalHeightCell* P32 cell;        // +0x1c
} DLCmdMovePoints;
RE_LAYOUT(DLCmdMovePoints, 0x20);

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
