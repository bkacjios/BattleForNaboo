// The moving parts of the player craft models.
// ghidra: 97
#pragma once
#include "hal/hal.h"
#include "main/object.h"

// A part that turns around a point.
typedef struct CraftPart {
    u8 unk_00[0x44];
    u32 flags;                  /* +0x44 bit 0: has a pivot */
    HalVec3 pivot;              /* +0x48 */
} CraftPart;

// The handle of a model node: its transform is at node + 4.
typedef struct CraftNodeRef {
    u8 unk_00[0xc];
    u8* P32 node;                   /* +0x0c */
    u8 unk_10[4];
    HalMatrix rest;             /* +0x14 */
} CraftNodeRef;
