// Projected shadows: the shadow records and the objects that keep one on the ground.
// ghidra: 89
#pragma once
#include "main/object.h"
#include "main/model.h"
#include "hal/hal.h"

typedef struct Shadow {
    f32 offsetRight;        // +000 of the centre from the owner
    f32 offsetForward;      // +004
    union {
        u32 widthBits;
        f32 width;          // +008 half, to the sides
    };
    union {
        u32 lengthBits;
        f32 length;         // +00c half
    };
    f32 sunFactor;          // +010 how far the sun moves the shadow per unit of height
    f32 fadeHeight;         // +014 the height at which it vanishes, 100.0
    f32 alpha;              // +018 0..1
    s16 strength;           // +01c 0..0xff, negative while something is between it and the camera
    s8 probeTimer;          // +01e frames until the next look
    u8 unk_01f;
    HalNode node;           // +020
    HalNodeData nodeData;   // +030 local.t is where the shadow is
    HalObject obj;          // +064
    HalMesh mesh;           // +0b4
    HalQuad quads[4];       // +0c4
    HalVec3 verts[9];       // +164 a 3 by 3 grid
} Shadow;                   // 0x1d0
RE_CHECK_LAYOUT32(sizeof(Shadow) == 0x1d0, "Shadow");

void __fastcall Shadow_LoadTexture(u32 kind);
Shadow* __thiscall Shadow_Create(u8 kind, u32 width, u32 length);
void __fastcall ShadowObj_Create(const f32* transform, u16 kind, u32 width, u32 length);
u32 __thiscall ShadowObj_CreateFading(u16 kind, f32 x, f32 z, u32 width, u32 length, f32 rate);
s32 __fastcall ShadowObj_Handler(GameObj* obj, u16 msg, void* data);
s32 __fastcall ShadowObj_FadingHandler(GameObj* obj, u16 msg, void* data);
void __fastcall Shadow_InitGeometry(Shadow* shadow, u16 material);
// Puts the shadow on the ground under transform (NULL: where it is) and links it into view (NULL: only fades it).
void __fastcall Shadow_Project(ModelView* view, const ObjFrame* transform, Shadow* shadow, u32 mask, u32 flat);
void __fastcall Shadow_SetAlpha(HalMesh* mesh, u8 alpha);
void __fastcall Shadow_SetCorners(const HalVec3* pos, Shadow* shadow, const ObjFrame* transform, u8 flat);
