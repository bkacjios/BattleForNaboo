// The camera and movement splines of a level, "<level>/spl": records of 0x6c bytes, kept whole in memory or read one by
// one into a small cache.
// ghidra: 92
#pragma once
#include "gsys/base.h"
#include "hal/hal.h"

typedef struct SplineRecord {
    HalVec3 points[4];
    f32 lengths[15];            /* +0x30 series for the parameter from the length */
    u32 offset;                 /* +0x6c in the file */
} SplineRecord;

void __fastcall Spline_LoadFile(const char *level);
void __cdecl Spline_CloseFile(void);

// A spline as its users hold it: knots along the length, and its records in the file.
typedef struct SplineSet {
    s32 numPoints;              /* +0x00 */
    const f32* P32 knots;           /* +0x04 */
    u32 offset;                 /* +0x08 of the first record */
} SplineSet;

// What the users of a spline give: the point, then where the last evaluation was.
typedef struct SplinePoint {
    HalVec3 pos;                /* +0x00 */
    HalVec3 dir;                /* +0x0c the unit tangent */
    HalVec3 turn;               /* +0x18 the part of the second derivative across it */
    HalVec3 fwd;                /* +0x24 the tangent again */
    HalVec3 up;                 /* +0x30 */
    f32 bank;                   /* +0x3c given: banking in turns */
    s32 segment;                /* +0x40 kept */
    u32 cacheHandle;            /* +0x44 kept by Spline_Get */
} SplinePoint;

const SplineRecord* __fastcall Spline_Get(const SplineSet* set, SplinePoint* user, s32 index);
s32 __fastcall Spline_FindSegment(const SplineSet* set, SplinePoint* user, f32 at);
// ghidra: off
x87_ret __thiscall Spline_EvalSeries(const f32* coef, f32 span, f32 x);
// ghidra: on
void __fastcall Spline_Eval(const SplineSet* set, SplinePoint* out, f32 at);
void __fastcall Spline_EvalThrough(const SplineSet* set, SplinePoint* out, f32 at);
