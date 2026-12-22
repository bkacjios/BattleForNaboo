// HAL, Factor 5's renderer interface: math, display lists, scene, materials.
// ghidra: 20
#pragma once
#include "gsys/base.h"

// ---------------------------------------------------------------- math (hal_misc.c)

typedef struct HalVec3 {
    f32 x, y, z;
} HalVec3;

/* Quaternion stored w first: cos(a/2), then axis * sin(a/2). */
typedef struct HalQuat {
    f32 w, x, y, z;
} HalQuat;

/* Affine transform: 3x3 rotation m (row-major) and translation t. p' = m * p + t. */
typedef struct HalMatrix {
    f32     m[9];               /* +0x00 */
    HalVec3 t;                  /* +0x24 */
} HalMatrix;

/* 4x4 projection / clip matrix, row-major. */
typedef struct HalMatrix44 {
    f32 m[16];
} HalMatrix44;

/* Keyed spline: positions and ascending key times (hal_SplineEval). */
typedef struct HalSpline {
    u32            unk_00;
    const HalVec3 *keys;        /* +0x04 */
    const f32     *times;       /* +0x08 */
} HalSpline;

/* Camera view passed to hal_RenderView and hal_SphereInView. Partial. */
typedef struct HalView {
    u8        unk_00[0x10];
    s16       width;            /* +0x10 pixels */
    s16       height;           /* +0x12 */
    u8        unk_14[4];
    f32       fovDeg;           /* +0x18 */
    f32       zNear;            /* +0x1c */
    f32       zFar;             /* +0x20 */
    HalMatrix view;             /* +0x24 world to view */
} HalView;

// ghidra: off
/* Angle and length functions return in st0 with the precision the FPU has; keep it in C. */
#ifdef __i386__
typedef long double x87;
typedef x87 x87_ret;
#else
typedef f32 x87_ret;
#endif
// ghidra: on

x87_ret __stdcall Math_Asin(f32 x);
x87_ret __stdcall Math_Acos(f32 x);
x87_ret __stdcall Math_Atan2(f32 y, f32 x);
void __fastcall Mtx44_Perspective(HalMatrix44* out, f32 fovDeg, f32 aspect, f32 zNear, f32 zFar);
void __fastcall hal_MtxMul(const HalMatrix* a, const HalMatrix* b, HalMatrix* out);
void __fastcall hal_Mtx44MulMtx(const HalMatrix44* proj, const HalMatrix* m, HalMatrix44* out);
void __fastcall hal_MtxInverse(HalMatrix* out, const HalMatrix* in);
void __fastcall hal_MtxIdentity(HalMatrix* m);
void __thiscall hal_MtxAddTranslation(HalMatrix* m, f32 x, f32 y, f32 z);
void __thiscall hal_MtxSetTranslation(HalMatrix* m, f32 x, f32 y, f32 z);
void __thiscall hal_MtxPreScale(HalMatrix* m, f32 sx, f32 sy, f32 sz);
void __thiscall hal_MtxSetScale(HalMatrix* m, f32 sx, f32 sy, f32 sz);
void __fastcall hal_MtxRotateX(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotX(HalMatrix* m, f32 deg);
void __fastcall hal_MtxRotateY(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotY(HalMatrix* m, f32 deg);
void __fastcall hal_MtxRotateZ(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotZ(HalMatrix* m, f32 deg);
void __fastcall hal_MtxTransformPoint(const HalMatrix* m, const HalVec3* in, HalVec3* out);
void __fastcall hal_MtxRotateVector(const HalMatrix* m, const HalVec3* in, HalVec3* out);
x87_ret __fastcall hal_VecLength(const HalVec3* v);
x87_ret __fastcall hal_VecNormalize(HalVec3* v);
x87_ret __fastcall hal_VecNormalizeTo(HalVec3* out, const HalVec3* in);
x87_ret __fastcall hal_VecDot(const HalVec3* a, const HalVec3* b);
void __fastcall hal_VecCross(HalVec3* out, const HalVec3* a, const HalVec3* b);
x87_ret __fastcall hal_VecCross2D(const f32* a, const f32* b);
void __fastcall hal_QuatFromAxisIndex(HalQuat* q, u8 axis, f32 deg);
void __fastcall hal_QuatFromAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg);
void __fastcall hal_QuatFromUnitAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg);
void __fastcall hal_QuatMul(const HalQuat* a, const HalQuat* b, HalQuat* out);
void __fastcall hal_QuatRotateVector(const HalQuat* q, const HalVec3* v, HalVec3* out);
void __fastcall hal_QuatToMtx(const HalQuat* q, HalMatrix* m);
void __fastcall hal_QuatFromMtx(const HalMatrix* m, HalQuat* q);
void __fastcall hal_QuatSlerp(const HalQuat* a, const HalQuat* b, f32 t, HalQuat* out);
void __fastcall hal_MtxMulQuat(HalMatrix* m, const HalQuat* q);
u32 __fastcall hal_SphereInView(const HalView* view, const HalMatrix* m, const HalVec3* center, f32 radius, f32* outDepth);
void __fastcall hal_SplineEval(const HalSpline* spline, HalVec3* out, f32 t);
void __fastcall hal_SplineSegment(const HalSpline* spline, int index, f32 t, HalVec3* out);
void __fastcall hal_Mtx44MulVec4(f32* out, const f32* mat, const f32* vec);
