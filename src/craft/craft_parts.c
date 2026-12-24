// The moving parts of the player craft models, and what a craft object frees when it goes.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "musyx/lib.h"
#include "main/frame.h"
#include "main/controller.h"
#include "craft/craft_parts.h"

#define g_Analog           RE_ARRAY(0x0055D888, f32)

RE_FUNC(0x004D1430, void, __fastcall, EngineGlow_Free, (struct EngineGlow* glow));
RE_FUNC(0x004E1700, void, __cdecl, Secondary_StopAll, (void));

#define PartNodeMatrix(ref) (&(ref)->node.data->local)

void __fastcall CraftPart_Reset(const CraftNodeRef* node, const CraftPart* part)
{
    *PartNodeMatrix(node) = part->draw.local;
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
void __fastcall CraftPart_Slide(const CraftPart* unused, CraftNodeRef* node, f32 dist, u8 axis, u8 ownAxis)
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
    if (Ctrl_IsActionPressed(0, ACT_BRAKE))
        return 1.0f;
    if (!(g_Analog[2] < -0.1f))
        return 0.0f;
    long double v = -(long double)g_Analog[2] - 0.1f;
    return v > 1.0f ? 1.0f : v;
}
RE_HOOK(0x00491090, Craft_GetBrake);

// Braking to a stop, or not braking and hardly moving.
u8 __thiscall Craft_IsStopped(const CraftObj* v, f32 unused)
{
    const HalVec3* vel = &v->body.vel;
    f32 speed = hal_Rounded(__builtin_sqrtl((long double)vel->x * vel->x + (long double)vel->z * vel->z));
    if (v->rawSpeed < 0.1f)
        return 1;
    if (!Ctrl_IsActionPressed(0, ACT_BRAKE)) {
        if (!(g_Analog[2] < -0.1f))
            return 0;
        long double held = -(long double)g_Analog[2] - 0.1f;
        if (held <= 1.0f && held == 0.0f)
            return 0;
    }
    return !(speed > 1.0f);
}
RE_HOOK(0x0048EFC0, Craft_IsStopped);

// Frees the sounds, effects and model of a craft object's variables.
void __fastcall Craft_FreeVars(u32 unused, u32 unused2, CraftObj* v)
{
    if (v->emitterOn) {
        sndRemoveEmitter(&v->emitter);
        v->emitterOn = 0;
    }
    if (v->emitter2On) {
        sndRemoveEmitter(&v->emitter2);
        v->emitter2On = 0;
    }
    if (v->shadow) {
        gsys_free(v->shadow);
        v->shadow = NULL;
    }
    if (v->glow) {
        EngineGlow_Free(v->glow);
        v->glow = NULL;
    }
    if (v->inst) {
        Model_FreeInst(v->inst);
        v->inst = NULL;
    }
    Secondary_StopAll();
    GameObj* obj = Obj_Get(v->id);
    if (obj)
        obj->mem = NULL;
}
RE_HOOK(0x0048D900, Craft_FreeVars);
