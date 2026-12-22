// Position and orientation of objects.
// ghidra: 72
#pragma once
#include "hal/hal.h"
#include "main/object.h"

void __fastcall Frame_ToMatrix(HalMatrix* out, const ObjFrame* f, f32 scale);
void __fastcall Frame_ToMatrixScaled(HalMatrix* out, const ObjFrame* f, const HalVec3* scale);
void __fastcall Frame_FromMatrix(ObjFrame* out, const HalMatrix* m);
void __fastcall Frame_Orthonormalize(ObjFrame* f);
void __fastcall Frame_OrthonormalizeUp(ObjFrame* f);
void __fastcall Frame_OrthonormalizeSnap(ObjFrame* f);
ObjFrame* __fastcall Frame_RotateQuat(ObjFrame* f, const HalQuat* q, u8 withVelocity);
ObjFrame* __fastcall Frame_Rotate(ObjFrame* f, const HalVec3* axis, f32 deg, u8 withVelocity);
void __thiscall Frame_SetRotation(ObjFrame* f, f32 rx, f32 ry, f32 rz);
void __fastcall Frame_GetEuler(const ObjFrame* f, f32* out);
