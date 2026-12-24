// ghidra: 131
// Effects: the ribbon trails of engines and missiles.
#pragma once

#include "hal/hal.h"
#include "re/hook.h"
#include "main/object.h"

// What starts a trail. A negative group: the trail leaves from offset in the object's frame.
typedef struct TrailCreate {
    u32 obj;                    // copied as a whole word
    s16 count;                  // +04 the phase runs 7 / count points per unit
    u8 locator;                 // +06
    u8 unk_07;
    s32 group;                  // +08
    f32 width;                  // +0c
    const HalVec3* offset;      // +10 may be NULL with a locator
    const u32* color;           // +14 may be NULL
    u8 unk_18;
    u8 perSegment;              // +19 color is a list, one per cross line
} TrailCreate;
RE_LAYOUT32(TrailCreate, 0x1c);

// The strip of seven polygons that all effects of one kind share.
typedef struct StripPoly {
    u32 flags;                  // HALPOLY_
    u32 layout;
    u32 material;               // +08 in the upper half
    u16 index[4];               // +0c
    s16 uv[4][2];               // +14
    u8 rgba[4][4];              // +24
} StripPoly;                    // 0x34

typedef struct Strip {
    HalNode node;
    HalNodeData data;           // +10
    HalObject object;           // +44
    HalMesh mesh;               // +94
    StripPoly polys[7];         // +a4
} Strip;
RE_CHECK_LAYOUT32(offsetof(Strip, polys) == 0xa4, "Strip");
RE_CHECK_LAYOUT32(sizeof(Strip) == 0x210, "Strip");

RE_VAR(0x00558598, Strip, g_Strip);

u32 __fastcall Sfx_TrailHandler(GameObj* obj, s32 msg, void* data);
