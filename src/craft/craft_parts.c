// The moving parts of the player craft models, and what a craft object frees when it goes.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "musyx/lib.h"
#include "main/frame.h"
#include "main/controller.h"
#include "craft/craft_parts.h"

#define g_Analog           RE_ARRAY(0x0055D888, f32)

RE_FUNC(0x00432430, void, __fastcall, Model_FreeInst, (void* inst));
RE_FUNC(0x004D1430, void, __fastcall, Fx_Free4d1430, (void* effect));
RE_FUNC(0x004E1700, void, __cdecl, Fx_Stop4e1700, (void));

#define PartNodeMatrix(ref) ((HalMatrix*)((ref)->node + 4))

void __fastcall CraftPart_Reset(const CraftNodeRef* node, const CraftNodeRef* rest)
{
    *PartNodeMatrix(node) = rest->rest;
}
RE_HOOK(0x0048FA70, CraftPart_Reset);

// The turn of a part about one of its axes (0 x, 1 y, 2 z), around its pivot if it has one.
static inline void PartRotation(const CraftPart* part, f32 angle, s32 axis, HalMatrix* m)
{
    hal_MtxIdentity(m);
    if (part->flags & 1)
        hal_MtxAddTranslation(m, -part->pivot.x, -part->pivot.y, -part->pivot.z);
    if (axis == 0)
        hal_MtxRotateX(m, angle);
    else if (axis == 1)
        hal_MtxRotateY(m, angle);
    else if (axis == 2)
        hal_MtxRotateZ(m, angle);
    if (part->flags & 1)
        hal_MtxAddTranslation(m, part->pivot.x, part->pivot.y, part->pivot.z);
}

void __fastcall CraftPart_Rotate(const CraftPart* part, CraftNodeRef* node, f32 angle, s32 axis)
{
    HalMatrix turn, out;
    PartRotation(part, angle, axis, &turn);
    hal_MtxMul(PartNodeMatrix(node), &turn, &out);
    *PartNodeMatrix(node) = out;
}
RE_HOOK(0x0048FAA0, CraftPart_Rotate);

// The same, but only a tenth of the way there.
void __fastcall CraftPart_RotateSmooth(const CraftPart* part, CraftNodeRef* node, f32 angle, s32 axis)
{
    HalMatrix turn, out;
    PartRotation(part, angle, axis, &turn);
    hal_MtxMul(PartNodeMatrix(node), &turn, &out);
    HalQuat to, from, q;
    hal_QuatFromMtx(&out, &to);
    hal_QuatFromMtx(PartNodeMatrix(node), &from);
    hal_QuatSlerp(&to, &from, 0.1f, &q);
    hal_QuatToMtx(&q, &out);
    *PartNodeMatrix(node) = out;
}
RE_HOOK(0x0048FBB0, CraftPart_RotateSmooth);

// Moves a part by `dist` along an axis of the world (ownAxis 0) or of the node itself.
// Quirk: with an own x axis, or an axis above 2, the direction is left unset.
void __fastcall CraftPart_Slide(u32 unused, CraftNodeRef* node, f32 dist, u8 axis, u8 ownAxis)
{
    ObjFrame frame;
    HalVec3 v = { 0.0f, 0.0f, 0.0f };
    Frame_FromMatrix(&frame, PartNodeMatrix(node));
    if (axis == 0) {
        if (!ownAxis)
            v = (HalVec3){ 1.0f, 0.0f, 0.0f };
    } else if (axis == 1) {
        if (ownAxis)
            v = frame.fwd;
        else
            v = (HalVec3){ 0.0f, 1.0f, 0.0f };
    } else if (axis == 2) {
        if (ownAxis)
            v = frame.up;
        else
            v = (HalVec3){ 0.0f, 0.0f, 1.0f };
    }
    v.x = (f32)((long double)v.x * dist);
    v.y = (f32)((long double)v.y * dist);
    v.z = (f32)((long double)v.z * dist);
    hal_MtxAddTranslation(PartNodeMatrix(node), v.x, v.y, v.z);
}
RE_HOOK(0x0048FD20, CraftPart_Slide);

// How hard the brake is held, 0 to 1.
x87_ret __thiscall Craft_GetBrake(const void* craft, f32 unused)
{
    if (Ctrl_IsActionPressed(0, 9))
        return 1.0f;
    if (!(g_Analog[2] < -0.1f))
        return 0.0f;
    long double v = -(long double)g_Analog[2] - 0.1f;
    return v > 1.0f ? 1.0f : v;
}
RE_HOOK(0x00491090, Craft_GetBrake);

// Braking to a stop, or not braking and hardly moving.
u8 __thiscall Craft_IsStopped(const u8* vars, f32 unused)
{
    const HalVec3* vel = (const HalVec3*)(vars + 0x24);
    f32 speed = hal_Rounded(__builtin_sqrtl((long double)vel->x * vel->x + (long double)vel->z * vel->z));
    if (*(const f32*)(vars + 0x7c) < 0.1f)
        return 1;
    if (!Ctrl_IsActionPressed(0, 9)) {
        if (!(g_Analog[2] < -0.1f))
            return 0;
        long double v = -(long double)g_Analog[2] - 0.1f;
        if (v <= 1.0f && v == 0.0f)
            return 0;
    }
    return !(speed > 1.0f);
}
RE_HOOK(0x0048EFC0, Craft_IsStopped);

// Frees the sounds, effects and model of a craft object's variables.
void __fastcall Craft_FreeVars(u32 unused, u32 unused2, u8* vars)
{
    if (vars[0x118]) {
        sndRemoveEmitter((SND_EMITTER*)(vars + 0x88));
        vars[0x118] = 0;
    }
    if (vars[0x119]) {
        sndRemoveEmitter((SND_EMITTER*)(vars + 0xd0));
        vars[0x119] = 0;
    }
    if (*(void* P32*)(vars + 0x80)) {
        gsys_free(*(void* P32*)(vars + 0x80));
        *(void* P32*)(vars + 0x80) = NULL;
    }
    if (*(void* P32*)(vars + 0x84)) {
        Fx_Free4d1430(*(void* P32*)(vars + 0x84));
        *(void* P32*)(vars + 0x84) = NULL;
    }
    if (*(void* P32*)(vars + 0x30)) {
        Model_FreeInst(*(void* P32*)(vars + 0x30));
        *(void* P32*)(vars + 0x30) = NULL;
    }
    Fx_Stop4e1700();
    GameObj* obj = Obj_Get(*(ObjId*)(vars + 0x2f8));
    if (obj)
        obj->mem = NULL;
}
RE_HOOK(0x0048D900, Craft_FreeVars);
