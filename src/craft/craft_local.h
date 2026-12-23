// Shared by the player craft files: access to the craft object's variables by offset, and the step that rebuilds
// a craft from its attitude.
#pragma once
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/frame.h"
#include "craft/players.h"

#define VF(off)  RE_AT(v + (off), f32)
#define VU(off)  RE_AT(v + (off), u32)
#define VB(off)  RE_AT(v + (off), u8)
#define V3(off)  RE_AT(v + (off), HalVec3)
#define CF(off)  RE_AT((u8*)c + (off), f32)
#define CU(off)  RE_AT((u8*)c + (off), u32)

static inline u8* Players_Vars(const CraftVars* c)
{
    return *(u8* P32 const*)((const u8*)c + 0x6c);
}

static inline long double Craft_QuatLengthSq(const u8* v)
{
    const f32* q = (const f32*)(v + 0x68);
    return (long double)q[0] * q[0] + (long double)q[1] * q[1] + (long double)q[2] * q[2] + (long double)q[3] * q[3];
}

// Keeps the quaternion at +68 from growing and takes the axes, the angles and the model from it.
static inline void Craft_ApplyQuat(u8* v, HalMatrix* m, long double lengthSq)
{
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    HalVec3* right = (HalVec3*)(v + 0x44);
    f32* q = (f32*)(v + 0x68);
    long double inv = 1.0f / __builtin_sqrtl(lengthSq);
    if (!(inv >= 1.0f)) {
        q[0] = (f32)(inv * q[0]);
        q[1] = (f32)(inv * q[1]);
        q[2] = (f32)(inv * q[2]);
        q[3] = (f32)(inv * q[3]);
    }
    hal_QuatToMtx((const HalQuat*)q, m);
    fwd->x = m->m[2];
    fwd->y = m->m[5];
    fwd->z = m->m[8];
    hal_VecNormalize(fwd);
    up->x = m->m[1];
    up->y = m->m[4];
    up->z = m->m[7];
    hal_VecNormalize(up);
    hal_VecCross(right, up, fwd);
    hal_VecNormalize(right);
    Mtx_GetAngles(m, (HalVec3*)(v + 0x50));
    u8* inst = RE_AT(v + 0x30, u8* P32);
    if (inst)
        Frame_ToMatrix((HalMatrix*)(RE_AT(inst + 0x1c, u8* P32) + 4), (const ObjFrame*)v, VF(0x30c));
}
