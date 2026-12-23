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
    u8* P32 object;                     // +40
    HalMatrix matrix;               // +44
    u32 node[4];                    // +74 the draw list entry: next, unk, 0, the object and matrix above
    u8 obj[0x50];                   // +84
} GroundShadow;                     // 0xd4
_Static_assert(sizeof(GroundShadow) == 0xd4, "GroundShadow");

void __cdecl GroundShadows_Init(void);
void __cdecl GroundShadows_ClearPool(void);
void __cdecl GroundShadows_FreePool(void);
struct GroundShadow* __fastcall GroundShadow_Create(u32 kind, u8 keepHeight, u32 width, u32 length, u8 large);
void __fastcall GroundShadow_Free(struct GroundShadow* shadow);
void __fastcall GroundShadow_Project(ModelView* view, const ObjFrame* transform, struct GroundShadow* shadow, u32 mask);
