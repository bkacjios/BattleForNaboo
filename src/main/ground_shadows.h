// The second set of projected shadows: forty slots in a pool, each a textured square over the ground.
// ghidra: 113
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

typedef struct GroundShadow {
    u8 used;
    u8 large;                       // of the last ten slots
    u8 fresh;
    u8 keepHeight;                  // in rooms, don't look for the ground again
    f32 offsetRight;                // +04
    f32 offsetForward;
    u32 widthBits;                  // +0c floats
    u32 lengthBits;                 // +10
    f32 sunFactor;                  // +14
    f32 fadeHeight;
    f32 alpha;                      // +1c
    s16 strength;                   // +20 negative: hidden from the camera
    s8 probeTimer;                  // +22
    u8 unk_23;
    f32 height;                     // +24
    HalVec3 lastPos;                // +28 of the transform
    HalVec3 lastFwd;                // +34
    HalNodeData nodeData;           // +40
    HalNode node;                   // +74 the draw list entry
    HalObject obj;                  // +84
} GroundShadow;                     // 0xd4
RE_CHECK_LAYOUT32(sizeof(GroundShadow) == 0xd4, "GroundShadow");

void __cdecl GroundShadows_Init(void);
void __cdecl GroundShadows_ClearPool(void);
void __cdecl GroundShadows_FreePool(void);
struct GroundShadow* __fastcall GroundShadow_Create(u32 kind, u8 keepHeight, u32 width, u32 length, u8 large);
void __fastcall GroundShadow_Free(struct GroundShadow* shadow);
void __fastcall GroundShadow_Project(ModelView* view, const ObjFrame* transform, struct GroundShadow* shadow, u32 mask);
