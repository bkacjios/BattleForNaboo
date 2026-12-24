// What one view shows of the ground: the outline, seen from above, of the camera's pyramid, and the columns of
// the map's squares under it. terrain_draw.c draws from these.
// ghidra: 138
#pragma once
#include "main/gameloop.h"
#include "hal/hal.h"
#include "world/ground.h"

enum { OUTLINE_POINTS = 5, OUTLINE_ORDER = 6 };

// The outline of one view's piece of ground, laid out as in the original: a walk that does not come back to where
// it started runs on from `order` into the points.
typedef struct GroundOutline {
    s32 spans[4];               // [0] 0, [1] the last index in order, [2] [3] where the far side is
    s32 order[OUTLINE_ORDER];       // indices into points, around the outline
    HalVec3 points[OUTLINE_POINTS]; // [0] the eye, [1..4] the far corners
    f32 uv[OUTLINE_ORDER][2];       // of the outline, in squares of the map
} GroundOutline;
RE_CHECK_LAYOUT32(__builtin_offsetof(GroundOutline, points) == 0x28, "GroundOutline");
RE_CHECK_LAYOUT32(__builtin_offsetof(GroundOutline, uv) == 0x64, "GroundOutline");

void __fastcall Ground_DrawView(DrawView* views);
void __fastcall Ground_ClipPyramid(const ModelCamera* camera, HalVec3* out);
void __fastcall Ground_Outline(HalVec3* points, s32* order, s32* spans);
void __fastcall Ground_Window(GroundNode* draw, const HalVec3* points, const s32* order, const s32* spans, f32 (*uv)[2],
                           u32 pass);
