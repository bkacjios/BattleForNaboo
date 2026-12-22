// Object frames: a position, a forward and an up vector. Right is up x forward.
#include "re/hook.h"
#include "main/frame.h"

#include <math.h>

// The columns of the matrix are right, up and forward, each times scale.
void __fastcall Frame_ToMatrix(HalMatrix* out, const ObjFrame* f, f32 scale)
{
    out->m[0] = (f->up.y * f->fwd.z - f->up.z * f->fwd.y) * scale;
    out->m[3] = (f->up.z * f->fwd.x - f->up.x * f->fwd.z) * scale;
    out->m[6] = (f->up.x * f->fwd.y - f->up.y * f->fwd.x) * scale;
    out->m[1] = f->up.x * scale;
    out->m[4] = f->up.y * scale;
    out->m[7] = f->up.z * scale;
    out->m[2] = f->fwd.x * scale;
    out->m[5] = f->fwd.y * scale;
    out->m[8] = f->fwd.z * scale;
    out->t = f->pos;
}
RE_HOOK(0x004308A0, Frame_ToMatrix);

// scale: x for right, y for up, z for forward.
void __fastcall Frame_ToMatrixScaled(HalMatrix* out, const ObjFrame* f, const HalVec3* scale)
{
    out->m[0] = (f->up.y * f->fwd.z - f->up.z * f->fwd.y) * scale->x;
    out->m[3] = (f->up.z * f->fwd.x - f->up.x * f->fwd.z) * scale->x;
    out->m[6] = (f->up.x * f->fwd.y - f->up.y * f->fwd.x) * scale->x;
    out->m[1] = f->up.x * scale->y;
    out->m[4] = f->up.y * scale->y;
    out->m[7] = f->up.z * scale->y;
    out->m[2] = f->fwd.x * scale->z;
    out->m[5] = f->fwd.y * scale->z;
    out->m[8] = f->fwd.z * scale->z;
    out->t = f->pos;
}
RE_HOOK(0x00430960, Frame_ToMatrixScaled);

static void SetAxes(ObjFrame* f, const HalMatrix* m)
{
    f->fwd.x = m->m[2];
    f->fwd.y = m->m[5];
    f->fwd.z = m->m[8];
    f->up.x = m->m[1];
    f->up.y = m->m[4];
    f->up.z = m->m[7];
}

void __fastcall Frame_FromMatrix(ObjFrame* out, const HalMatrix* m)
{
    out->pos = m->t;
    SetAxes(out, m);
    Frame_Orthonormalize(out);
}
RE_HOOK(0x00430A20, Frame_FromMatrix);

// Forward keeps its direction, up is made perpendicular to it.
void __fastcall Frame_Orthonormalize(ObjFrame* f)
{
    HalVec3 right;
    hal_VecNormalize(&f->fwd);
    hal_VecCross(&right, &f->up, &f->fwd);
    hal_VecNormalize(&right);
    hal_VecCross(&f->up, &f->fwd, &right);
}
RE_HOOK(0x00430A70, Frame_Orthonormalize);

// Up keeps its direction. If both are parallel, forward stays as it is.
void __fastcall Frame_OrthonormalizeUp(ObjFrame* f)
{
    HalVec3 right;
    hal_VecNormalize(&f->up);
    hal_VecCross(&right, &f->up, &f->fwd);
    x87_ret square = (x87_ret)right.z * right.z + (x87_ret)right.y * right.y + (x87_ret)right.x * right.x;
    if (!(square > 0.0f))
        return;
    x87_ret inv = 1.0f / sqrtl(square);
    right.x = right.x * inv;
    right.y = right.y * inv;
    right.z = right.z * inv;
    hal_VecCross(&f->fwd, &right, &f->up);
}
RE_HOOK(0x00430AE0, Frame_OrthonormalizeUp);

// As Frame_Orthonormalize, and sets tiny components to 0.
void __fastcall Frame_OrthonormalizeSnap(ObjFrame* f)
{
    Frame_Orthonormalize(f);
    f32* c = &f->fwd.x;
    for (int i = 0; i < 6; i++) {
        if (!(fabs(c[i]) >= (double)1e-7f))
            c[i] = 0.0f;
    }
}
RE_HOOK(0x00430BA0, Frame_OrthonormalizeSnap);

// withVelocity: f is an ObjBody, its velocity turns along.
ObjFrame* __fastcall Frame_RotateQuat(ObjFrame* f, const HalQuat* q, u8 withVelocity)
{
    hal_QuatRotateVector(q, &f->fwd, &f->fwd);
    hal_QuatRotateVector(q, &f->up, &f->up);
    if (withVelocity)
        hal_QuatRotateVector(q, &((ObjBody*)f)->vel, &((ObjBody*)f)->vel);
    Frame_Orthonormalize(f);
    return f;
}
RE_HOOK(0x00430C60, Frame_RotateQuat);

ObjFrame* __fastcall Frame_Rotate(ObjFrame* f, const HalVec3* axis, f32 deg, u8 withVelocity)
{
    HalQuat q;
    hal_QuatFromAxisAngle(&q, axis, deg);
    return Frame_RotateQuat(f, &q, withVelocity);
}
RE_HOOK(0x00430CB0, Frame_Rotate);

// Angles in degrees: RotX(rx) * RotY(ry) * RotZ(rz).
void __thiscall Frame_SetRotation(ObjFrame* f, f32 rx, f32 ry, f32 rz)
{
    HalMatrix m;
    hal_MtxSetRotX(&m, rx);
    hal_MtxRotateY(&m, ry);
    hal_MtxRotateZ(&m, rz);
    SetAxes(f, &m);
}
RE_HOOK(0x00430CF0, Frame_SetRotation);

// out: pitch, yaw and roll in degrees. The roll is only 0 or 180 (upside down).
void __fastcall Frame_GetEuler(const ObjFrame* f, f32* out)
{
    HalMatrix m;
    HalVec3 fwd, up;
    out[1] = Math_Atan2(f->fwd.x, f->fwd.z) * 57.29578f;
    hal_MtxSetRotY(&m, -out[1]);
    hal_MtxTransformPoint(&m, &f->fwd, &fwd);
    hal_MtxTransformPoint(&m, &f->up, &up);
    fwd.x = 0.0f;
    out[0] = -(Math_Atan2(fwd.y, fwd.z) * 57.29578f);
    hal_MtxSetRotX(&m, -out[0]);
    hal_MtxTransformPoint(&m, &up, &fwd);
    if (!(fwd.y >= 0.0f)) {
        out[0] = -out[0];
        out[1] = -out[1];
        out[2] = 180.0f;
    } else {
        out[2] = 0.0f;
    }
}
RE_HOOK(0x00430D80, Frame_GetEuler);
