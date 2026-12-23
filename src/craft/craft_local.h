// Shared by the player craft files: the step that rebuilds a craft from its attitude.
#pragma once
#include "re/hook.h"
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "main/frame.h"
#include "craft/players.h"

static inline long double Craft_QuatLengthSq(const CraftObj* v)
{
    const f32* q = &v->quat.w;
    return (long double)q[0] * q[0] + (long double)q[1] * q[1] + (long double)q[2] * q[2] + (long double)q[3] * q[3];
}

// Keeps the quaternion from growing and takes the axes, the angles and the model from it.
static inline void Craft_ApplyQuat(CraftObj* v, HalMatrix* m, long double lengthSq)
{
    HalVec3* fwd = &v->body.frame.fwd;
    HalVec3* up = &v->body.frame.up;
    HalVec3* right = &v->right;
    f32* q = &v->quat.w;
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
    Mtx_GetAngles(m, &v->angles);
    ModelInst* inst = v->inst;
    if (inst)
        Frame_ToMatrix(&inst->nodes[0].node.data->local, &v->body.frame, v->scale);
}
