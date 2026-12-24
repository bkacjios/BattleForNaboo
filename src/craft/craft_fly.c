// Flying a player craft: the step of a frame and the parts it is made of.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/model.h"
#include "main/frame.h"
#include "main/room.h"
#include "musyx/lib.h"
#include "sound/sound.h"
#include "world/move.h"
#include "craft/players.h"
#include "camera/camera_update.h"
#include "craft/secondary.h"
#include "craft/craft_parts.h"
#include "camera/camera.h"
#include "main/controller.h"
#include "world/ground.h"
#include "world/l3d.h"
#include "main/frame_step.h"

#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_InIntro     RE_GLOBAL(0x00542A1F, u8)
#define g_FreeCamera     RE_GLOBAL(0x00548F48, u8)
#define g_StartDelay     RE_GLOBAL(0x00542D50, f32)
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)

RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_GetHeight, (CraftObj* v, CollideHit* out));
RE_FUNC(0x004898E0, void, __thiscall, Players_Recharge, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004899A0, void, __thiscall, Players_Reload, (Players* p, u32 n, f32 dt));
RE_FUNC(0x0048C4C0, void, __thiscall, Players_UpdateDead, (Players* p, u32 n, f32 dt));
RE_FUNC(0x0048EFC0, u8, __thiscall, Craft_IsStopped, (const CraftObj* v, f32 unused));
RE_FUNC(0x0048FA70, void, __fastcall, CraftPart_Reset, (const CraftNodeRef* node, const CraftPart* part));
RE_FUNC(0x0048FAA0, void, __fastcall, CraftPart_Rotate,
        (const CraftPart* part, CraftNodeRef* node, f32 angle, s32 axis));
RE_FUNC(0x0048FD20, void, __fastcall, CraftPart_Slide,
        (const CraftPart* unused, CraftNodeRef* node, f32 dist, u8 axis, u8 ownAxis));
RE_FUNC(0x00491090, x87_ret, __thiscall, Craft_GetBrake, (const void* craft, f32 unused));
RE_FUNC(0x0048FE80, void, __fastcall, Players_FindAim, (CraftVars* c, CraftObj* v));
RE_FUNC(0x00490060, void, __fastcall, Players_FirePrimary, (CraftVars* c));
RE_FUNC(0x004906F0, void, __thiscall, Players_FireSecondary, (CraftVars* c, f32 dt));
RE_FUNC(0x004921C0, void, __thiscall, Players_Level, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00493370, u8, __thiscall, Players_Unk493370, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00493AB0, void, __stdcall, Craft_Nothing_493AB0, (u32 n));
RE_FUNC(0x004977E0, void, __stdcall, Craft_Nothing_4977E0, (u32 n));
RE_FUNC(0x00494150, void, __thiscall, Players_Unk494150, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00494AF0, void, __thiscall, Players_Unk494AF0, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004954E0, void, __thiscall, Players_Unk4954E0, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00497B10, u8, __thiscall, Players_Collide, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));

void __fastcall Vec_Add(HalVec3* v, const HalVec3* add);

#define g_Analog         RE_ARRAY(0x0055D888, f32)            // [9]
#define g_JoyStates      RE_ARRAY(0x005433A8, GsysJoystickState)
#define g_Unk_543080     RE_GLOBAL(0x00543080, u8)
#define g_ViewKeyHeld    RE_GLOBAL(0x0054CA40, u8)
RE_VAR(0x00543120, GroundMap*, g_Map);
#define g_MapScaleX      RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ      RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX     RE_GLOBAL(0x00543134, f32)
#define g_MapOriginZ     RE_GLOBAL(0x0054313C, f32)
#define g_Ceiling        g_Players.ceiling             // the highest a craft goes
#define g_DefaultHeight  g_Players.defaultHeight
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)

void __thiscall Players_Steer(Players* p, u32 n);
u32 __thiscall Players_KeepInBounds(Players* p, u32 n, f32 dt);
u32 __thiscall Players_IsLinedUp(Players* p, u32 n, const ObjFrame* other);
void __thiscall Players_TurnBack(Players* p, u32 n, f32 dt);
u32 __thiscall Players_Bounds(Players* p, u32 n, const HalVec3* lo, const HalVec3* hi, const HalVec3* centre,
                              f32 dt);
void __thiscall Players_Animate(Players* p, u32 n, f32 dt);

static inline CraftVars* Players_Craft(const Players* p, u32 n)
{
    return n < 2 ? p->craft[n] : NULL;
}

// Reads the height under the craft into its variables.
static void Craft_TakeHeight(CraftObj* v)
{
    CollideHit hit;
    v->floor = (f32)Craft_GetHeight(v, &hit);
    v->floorNormal = hit.normal;
}

// Counts a timer down to 0.
static inline void Timer_Run(f32* t, f32 dt)
{
    long double left = (long double)*t - dt;
    *t = (f32)left;
    if (!(left >= 0.0f))
        *t = 0.0f;
}

// Makes `turned` the attitude of the craft, and rebuilds its axes and model from it.
static void Craft_SetAttitude(CraftObj* v, const HalQuat* turned)
{
    HalQuat* q = &v->quat;
    *q = *turned;
    f32* k = &v->quat.w;
    long double inv = 1.0f / __builtin_sqrtl((long double)k[0] * k[0] + (long double)k[1] * k[1] +
                                             (long double)k[2] * k[2] + (long double)k[3] * k[3]);
    if (!(inv >= 1.0f)) {
        for (s32 i = 0; i < 4; i++)
            k[i] = (f32)(inv * k[i]);
    }
    HalMatrix m;
    hal_QuatToMtx(q, &m);
    HalVec3* fwd = &v->body.frame.fwd;
    HalVec3* up = &v->body.frame.up;
    HalVec3* right = &v->right;
    fwd->x = m.m[2];
    fwd->y = m.m[5];
    fwd->z = m.m[8];
    hal_VecNormalize(fwd);
    up->x = m.m[1];
    up->y = m.m[4];
    up->z = m.m[7];
    hal_VecNormalize(up);
    hal_VecCross(right, up, fwd);
    hal_VecNormalize(right);
    Mtx_GetAngles(&m, &v->angles);
    ModelInst* inst = v->inst;
    if (inst)
        Frame_ToMatrix(&inst->nodes[0].node.data->local, &v->body.frame, v->scale);
}

// The angle between the craft's attitude and `goal`, as the dot of the quaternions.
static inline f32 Craft_QuatDot(const CraftObj* v, const HalQuat* goal)
{
    const HalQuat* q = &v->quat;
    return hal_Rounded((long double)goal->y * q->y + (long double)goal->x * q->x + (long double)goal->z * q->z +
                       (long double)q->w * goal->w);
}

// Turns the craft towards the attitude at +0x15c while the timer at +0x158 runs.
static void Craft_Level(CraftObj* v)
{
    const HalQuat* goal = &v->levelQuat;
    if (!(__builtin_fabsl(Math_Acos(Craft_QuatDot(v, goal)) * 57.29578f) > 9.999999747378752e-05))
        return;
    HalQuat turned;
#ifdef RE_ENHANCEMENTS
    hal_QuatSlerp(&v->quat, goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
    hal_QuatSlerp(&v->quat, goal, 0.1f, &turned);
#endif
    Craft_SetAttitude(v, &turned);
}

// The attitude of a craft at its place that looks along `dir`, the right way up.
static void Craft_AttitudeAlong(const CraftObj* v, const HalVec3* dir, HalQuat* goal)
{
    HalVec3 frame[3] = { v->body.frame.pos, *dir, { 0.0f, 1.0f, 0.0f } };
    HalMatrix m;
    Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
    hal_QuatFromMtx(&m, goal);
}

// Turns a craft that has left the play area back towards it (the point of the zone it left, else the last place inside).
void __thiscall Players_TurnBack(Players* p, u32 n, f32 dt)
{
    CraftVars* c2 = Players_Craft(p, n);
    CraftObj* v = Players_Craft(p, n)->obj;
    for (s32 i = 0; i < 5; i++)
        __builtin_memset(&v->knocks[i], 0, offsetof(CraftKnock, once));

    const LevelActor* point = v->zoneActor;
    HalVec3 d = point ? point->pos : v->insidePos;
    d.x = (f32)((long double)d.x - v->body.frame.pos.x);
    d.y = 0.0f;
    d.z = (f32)((long double)d.z - v->body.frame.pos.z);
    if (__builtin_fabsl((long double)d.x) < 9.999999747378752e-06 &&
        __builtin_fabsl((long double)d.z) < 9.999999747378752e-06) {
        d = v->zoneNormal;
    } else {
        hal_VecNormalize(&d);
        if (!((long double)d.z * v->zoneNormal.z + (long double)d.y * v->zoneNormal.y +
              (long double)d.x * v->zoneNormal.x >= 0.0f))
            d = v->zoneNormal;
    }
    HalVec3 dir = d;
    c2->statusFlags |= CRAFTST_OUT_OF_BOUNDS;
    hal_VecNormalize(&dir);

    // The frame is read before the turn moves the craft's axes.
    HalVec3 frame[3] = { v->body.frame.pos, dir, { 0.0f, 1.0f, 0.0f } };
    if (!(c2->statusFlags & CRAFTST_NO_TURN_BACK)) {
        HalMatrix m;
        HalQuat goal, turned;
        Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
        hal_QuatFromMtx(&m, &goal);
        long double angle = Math_Acos(Craft_QuatDot(v, &goal)) * 57.29578f;
        f32 whole = hal_Rounded(angle);
        long double k = (long double)dt + dt;
        if (k > 1.0f)
            k = 1.0f;
        long double step = angle * k;
        f32 t = 1.0f;
        if (__builtin_fabsl(step) > 9.999999747378752e-05)
            t = hal_Rounded(step / whole);
        hal_QuatSlerp(&v->quat, &goal, t, &turned);
        Craft_SetAttitude(v, &turned);
    }

    CraftVars* c = c2;
    if ((long double)dir.z * v->body.frame.fwd.z + (long double)dir.y * v->body.frame.fwd.y +
            (long double)dir.x * v->body.frame.fwd.x > 0.1f) {
        v->speed = c->cruiseSpeed;
    } else if ((c->statusFlags & CRAFTST_NO_TURN_BACK) && (c->statusFlags & CRAFTST_GROUND)) {
        v->speed = 0.0f;
        v->body.vel.y = 0.0f;
    } else {
        v->speed = 0.1f;
        v->body.vel.y = 0.0f;
    }
}

RE_HOOK(0x00491110, Players_TurnBack);

// Holds a craft inside [lo, hi] on a level with ground: turns it towards `centre` when it has gone past a side, and
// bends its path near the floor and the ceiling. Returns 0 when it did either.
u32 __thiscall Players_Bounds(Players* p, u32 n, const HalVec3* lo, const HalVec3* hi, const HalVec3* centre,
                                     f32 dt)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if (g_HasGround &&
        (!(v->body.frame.pos.x >= lo->x) || v->body.frame.pos.x > hi->x ||
         !(v->body.frame.pos.z >= lo->z) || v->body.frame.pos.z > hi->z)) {
        c->statusFlags |= CRAFTST_OUT_OF_BOUNDS;
        HalVec3 d = *centre;
        d.x = (f32)((long double)d.x - v->body.frame.pos.x);
        d.y = 0.0f;
        d.z = (f32)((long double)d.z - v->body.frame.pos.z);
        hal_VecNormalize(&d);
        HalQuat goal, turned;
        Craft_AttitudeAlong(v, &d, &goal);
#ifdef RE_ENHANCEMENTS
        hal_QuatSlerp(&v->quat, &goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
        hal_QuatSlerp(&v->quat, &goal, 0.1f, &turned);
#endif
        Craft_SetAttitude(v, &turned);
        return 0;
    }
    if (c->statusFlags & CRAFTST_GROUND)
        return 1;
    f32 margin = g_StartLevel == 0x12 ? 10.0f : 75.0f;
    if (!((long double)margin + lo->y > v->body.frame.pos.y) && !(v->body.frame.pos.y > (long double)hi->y - margin))
        return 1;

    f32 depth = 0.0f;    // how far past the edge, negative above the ceiling
    u8 low = 0;
    if ((long double)margin + lo->y > v->body.frame.pos.y) {
        if (v->body.frame.pos.y > lo->y)
            depth = hal_Rounded(1.0f - ((-(long double)v->body.frame.pos.y) - (-(long double)lo->y - margin)) / margin);
        low = 1;
        if (v->body.frame.fwd.y >= 0.0f)
            return 1;
    } else {
        if (hi->y > v->body.frame.pos.y)
            depth = hal_Rounded(1.0f - ((-(long double)v->body.frame.pos.y) - (-(long double)hi->y - margin)) / margin);
        if (!(v->body.frame.fwd.y > 0.0f))
            return 1;
    }
    if (!(v->speed > 0.0f))
        return 1;

    // Quirk: with a step of a second or more the climb is not damped.
    long double k = 1.0f;
    if (!(dt >= 1.0f))
        k = 1.0f - (long double)dt;
    HalVec3 old = v->body.frame.fwd;
    HalVec3* fwd = &v->body.frame.fwd;
    long double f = depth;
    if (!low)
        f = -f;
#ifdef RE_ENHANCEMENTS
    // Above the ceiling it is one step that turns the craft down, near the ground one in each frame.
    if (low)
        f = Frame_Factor(depth, g_FrameSteps);
    v->body.frame.fwd.y = (f32)(f * v->body.frame.fwd.y * k);
#else
    v->body.frame.fwd.y = (f32)(f * v->body.frame.fwd.y * k);
#endif
    hal_VecNormalize(fwd);
    HalVec3 axis;
    hal_VecCross(&axis, &old, fwd);
    long double angle = Math_Acos(hal_Rounded(hal_VecDot(&old, fwd))) * 57.295776f;
    f32 turn = hal_Rounded(angle);
    if (__builtin_fabsl(angle) > 9.999999747378752e-05) {
        HalQuat about, turned;
        hal_QuatFromAxisAngle(&about, &axis, turn);
        hal_QuatMul(&about, &v->quat, &turned);
        Craft_SetAttitude(v, &turned);
    }
    if (!(depth < 0.0f || depth > 0.0f)) {
        long double k2 = 0.5f;
        if (!(dt >= 1.0f))
            k2 = (long double)dt * 10.0f;
        f32 goal = low ? hi->y : lo->y;
        v->body.frame.pos.y = (f32)(((-(long double)v->body.frame.pos.y) - (-(long double)goal)) * k2 +
                                      v->body.frame.pos.y);
    }
    return 0;
}

RE_HOOK(0x00491660, Players_Bounds);

// Keeps a craft inside the play area. Returns 0 while it is being turned back.
u32 __thiscall Players_KeepInBounds(Players* p, u32 n, f32 dt)
{
    Players_Craft(p, n)->statusFlags &= ~(u32)CRAFTST_OUT_OF_BOUNDS;
    CraftObj* v = Players_Craft(p, n)->obj;
    long double left = (long double)v->turnBackTime - dt;
    v->turnBackTime = (f32)left;
    if (!(Players_Craft(p, n)->statusFlags & CRAFTST_HELD_BY_ZONE) && !(v->turnBackTime > 0.0f))
        Players_Craft(p, n)->obj->turnBackTime = 0.0f;
    else
        Players_TurnBack(p, n, dt);

    HalVec3 lo, hi, centre;
    if (g_HasGround) {
        u16 width = g_Map->cols, depth = g_Map->rows;
        long double right = ((long double)(s32)width - g_MapOriginX) * 4.0f / g_MapScaleX - 10.0f;
        long double left2 = -(long double)g_MapOriginX * 4.0f / g_MapScaleX + 10.0f;
        f32 far = hal_Rounded(((long double)(s32)depth - g_MapOriginZ) * 4.0f / g_MapScaleZ - 10.0f);
        f32 near = hal_Rounded(-(long double)g_MapOriginZ * 4.0f / g_MapScaleZ + 10.0f);
        lo = (HalVec3){ (f32)left2, g_Ceiling, near };
        // Quirk: the far x edge is the far z edge.
        hi = (HalVec3){ far, g_DefaultHeight, far };
        centre.x = (f32)((right - left2) * 0.5f);
        centre.y = (f32)((long double)g_Ceiling * 0.5f);
        centre.z = (f32)(((long double)far - near) * 0.5f);
    } else {
        lo = (HalVec3){ -1000000.0f, p->ceiling, -1000000.0f };
        if (g_StartLevel == 0x12)
            lo.y = (f32)((long double)lo.y + 50.0f);
        hi = (HalVec3){ 1000000.0f, p->defaultHeight, 1000000.0f };
    }
    Players_Bounds(p, n, &lo, &hi, &centre, dt);

    CraftVars* c = Players_Craft(p, n);
    if (!(c->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        CraftObj* from = Players_Craft(p, n)->obj;
        Players_Craft(p, n)->obj->insidePos = from->body.frame.pos;
    } else {
        c->statusFlags &= ~(u32)CRAFTST_FALLING;
    }
    return !(Players_Craft(p, n)->statusFlags & CRAFTST_OUT_OF_BOUNDS);
}
RE_HOOK(0x00491E30, Players_KeepInBounds);

// Keeps a craft on the ground or floor when it is low enough, and lets it slide off the slope.
static void Players_HoldAboveGround(Players* p, CraftVars* c, CraftObj* v)
{
    if ((c->statusFlags & CRAFTST_WATER) || (c->statusFlags & CRAFTST_ON_WATER))
        return;
    if ((long double)v->ground - v->body.frame.pos.y >= c->minHeight)
        return;
    HalVec3 lift = { 0.0f, 0.0f, 0.0f };
    lift.y = (f32)((long double)v->ground - c->minHeight - v->body.frame.pos.y);
    if (__builtin_fabsl(lift.y) >= 9.999999747378752e-05) {
        if (!g_LevelHasRooms) {
            v->body.frame.pos.y = (f32)((long double)lift.y + v->body.frame.pos.y);
        } else {
            HalVec3 to = v->body.frame.pos;
            Vec_Add(&to, &lift);
            u16* room = &v->inst->room;
            World_TrackRoom(*room, &v->body.frame.pos, &to, room, 0, 0, 1);
            v->body.frame.pos = to;
        }
    }
    if (c->statusFlags & CRAFTST_OUT_OF_BOUNDS)
        return;
    HalVec3 n = v->groundNormal;
    n.x = (f32)((long double)n.x * -1.0f);
    n.y = (f32)((long double)n.y * -1.0f);
    n.z = (f32)((long double)n.z * -1.0f);
    Vec_Deflect(p, &v->body.vel, &n, 1.0f);
}

// How far a pedal or stick axis is past its dead zone, at most 1.
static inline long double Axis_Past(long double past)
{
    return past > 1.0f ? 1.0f : past;
}

#define SET(lv, value) ((lv) = hal_Rounded(value))

// The controls of one frame: the throttle and the turning of a craft, from the sticks, into the record.
void __thiscall Players_Steer(Players* p, u32 n)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if (v->levelTime > 0.0f || v->startDelay > 3.0f)
        return;
    u32 flags = c->statusFlags;
    if ((flags & CRAFTST_OUT_OF_BOUNDS) && !(flags & CRAFTST_NO_TURN_BACK))
        return;

    if (flags & (CRAFTST_FALLING | CRAFTST_HELD_BY_ZONE)) {
        c->throttle = 0.0f;
    } else {
        long double t;
        if (Ctrl_IsActionPressed(0, ACT_BOOST))
            t = 1.0f;
        else if (g_Analog[2] > 0.1f)
            t = Axis_Past((long double)g_Analog[2] - 0.1f);
        else
            t = 0.0f;
        SET(c->throttle, t * c->accelStep);
        if (Ctrl_IsActionPressed(0, ACT_BRAKE)) {
            SET(c->throttle, (long double)1.0f * c->brakeStep + c->throttle);
        } else {
            if (g_Analog[2] < -0.1f)
                t = Axis_Past(-(long double)g_Analog[2] - 0.1f);
            else
                t = 0.0f;
            SET(c->throttle, t * c->brakeStep + c->throttle);
        }
    }

    ControlParams* control = &p->control[n];
    const GsysJoystickState* joystick = &g_JoyStates[n];
    if (!g_Unk_543080 && joystick->valid == 1 && control->joystickButtons && (joystick->buttons & control->joystickButtons))
        return;

    c = Players_Craft(p, n);
    if (!(c->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        c = p->craft[n];
        u32 type = ((CraftVars*)Players_Get(&g_Players, 0))->craftType;
        if (type == CRAFT_GUNBOAT) {
            const CraftObj* w = ((CraftVars*)Players_Get(&g_Players, n))->obj;
            if (Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n))
                return;
        } else if (type == CRAFT_AAT) {
            const CraftObj* w = ((CraftVars*)Players_Get(&g_Players, n))->obj;
            if (Craft_IsStopped(w, 1.0f) && Secondary_IsBusy(n))
                return;
        }
    }
    c = p->craft[n];

    f32 x = g_Analog[0], y = g_Analog[1];
    if (!(x < 0.0f || x > 0.0f) && !(y < 0.0f || y > 0.0f))
        return;
    SET(c->stick.x, (long double)x * c->pitchRate);
    SET(c->stick.y, (long double)y * c->yawRate);
    SET(c->stick.z, (long double)y * c->rollRate);

    long double tilt = __builtin_fabsl(__builtin_fabsl((long double)v->angles.x) - 90.0);
    if ((!(c->statusFlags & CRAFTST_FREE_PITCH) && !(c->steepPitch < tilt)) || Ctrl_IsActionPressed(0, ACT_VIEW)) {
        c->stick.y = 0.0f;
        if (Ctrl_IsActionPressed(0, ACT_VIEW))
            SET(c->stick.z, (long double)control->rollButtonGain * c->stick.z);
    }

    // Against the climb the pitch is slower and turns into a yaw.
    if (!(v->body.frame.up.y < 0.0f) && ((v->angles.z > 0.0f && !(y >= 0.0f)) || (!(v->angles.z >= 0.0f) && y > 0.0f))) {
        SET(c->stick.y, (long double)c->yawAgainstGain * c->stick.y);
        SET(c->stick.z, (__builtin_fabsl((long double)v->angles.z) / c->maxRoll + 1.0) * c->rollAgainstGain * c->stick.z);
    }

    if (c->craftType != CRAFT_STAP) {
        if (v->speed >= c->cruiseSpeed) {
            long double k = (long double)v->speed / c->cruiseSpeed + 0.1;
            if (k > 1.0f)
                k = 1.0f;
            else if (k < 0.6f)
                k = 0.6f;
            SET(c->stick.y, k * c->stick.y);
        }
    } else if (!(v->speed > c->cruiseSpeed)) {
        SET(c->stick.y, ((1.0f - (long double)v->speed / c->maxSpeed) * 0.7f + 1.0f) * c->stick.y);
    }

    if (Ctrl_IsActionPressed(0, ACT_SPECIAL)) {
        SET(c->stick.y, (long double)control->sharpTurnGain * c->stick.y);
        SET(c->stick.z, (long double)control->sharpTurnGain * c->stick.z);
    }

    if (c->statusFlags & CRAFTST_FLIES) {
        if (__builtin_fabsl((long double)v->body.frame.fwd.y) > 0.800000011920929 && v->body.frame.up.y > 0.0f) {
            long double more = (0.800000011920929 - __builtin_fabsl((long double)v->body.frame.up.y)) * 1.2499999813735487 *
                               c->invertedPitchGain;
            f32 least = c->invertedPitchGain;
            if (!(more > least))
                more = least;
            SET(c->stick.x, (more + 1.0f) * c->stick.x);
        } else if (!(v->body.frame.up.y > 0.0f)) {
            SET(c->stick.x, ((long double)c->invertedPitchGain + 1.0f) * c->stick.x);
            v->invertedTime = 2.0f;
        } else if (v->invertedTime > 0.0f) {
            SET(c->stick.x, ((long double)v->invertedTime * 0.5f * c->invertedPitchGain + 1.0f) * c->stick.x);
        }
    }

    Ctrl_IsActionPressed(0, ACT_VIEW);      // the result is not used
    SET(c->turn.x, (long double)c->turn.x + c->stick.x);
    SET(c->turn.y, (long double)c->stick.y + c->turn.y);
    SET(c->turn.z, (long double)c->stick.z + c->turn.z);
}
RE_HOOK(0x0048E960, Players_Steer);

// Turns the banking parts (the wings) of a craft to `angle`.
static void Craft_BankParts(CraftObj* v, u32 type, f32 angle)
{
    CraftPart** part = v->partDefs;
    CraftNodeRef** node = v->parts;
    CraftPart_Rotate(part[0], node[0], angle, 0);
    if (type == CRAFT_GIAN) {
        CraftPart_Rotate(part[1], node[1], angle, 0);
        CraftPart_Rotate(part[2], node[2], angle, 0);
    } else if (type == CRAFT_AAT) {
        CraftPart_Rotate(part[1], node[1], angle, 0);
    } else if (type == CRAFT_GUNBOAT) {
        CraftPart_Rotate(part[2], node[2], angle, 0);
    }
}

// The wings follow the stick, or settle level.
static void Players_Bank(CraftObj* v, CraftVars* c, u32 n, f32 dt)
{
    f32 x = g_Analog[0];
    u8 aiming = 0;
    if (!(Players_Craft(&g_Players, n)->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        u32 type = g_Players.craft[0]->craftType;
        if (type == CRAFT_AAT) {
            const CraftObj* w = ((CraftVars*)Players_Get(&g_Players, n))->obj;
            aiming = Craft_IsStopped(w, 1.0f) && Secondary_IsBusy(n);
        } else if (type == CRAFT_GUNBOAT) {
            const CraftObj* w = ((CraftVars*)Players_Get(&g_Players, n))->obj;
            aiming = Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n);
        }
    }

    if (!aiming && !(x < 0.0f || x > 0.0f)) {
        if ((c->statusFlags & CRAFTST_PARTS_CENTRE) && (v->bank < 0.0f || v->bank > 0.0f)) {
            long double step = (long double)dt * c->bankSpeed;
            if (v->bank > 0.0f)
                step = -step;
            if (!(__builtin_fabsl((long double)v->bank) >= __builtin_fabsl(step)))
                step = -(long double)v->bank;
            SET(v->bank, step + v->bank);
            if (__builtin_fabsl((long double)v->bank) >= 9.999999747378752e-05)
                Craft_BankParts(v, c->craftType, v->bank);
        }
        return;
    }

    long double goal = x > 0.0f ? (long double)x * c->maxBank : (long double)x * c->minBank * -1.0f;
    long double diff = goal - v->bank;
    if (__builtin_fabsl(diff) > 0.10000000149011612) {
        long double step = (long double)dt * c->bankSpeed;
        f32 stored = hal_Rounded(step);
        if (__builtin_fabsl(diff) > step) {
            if (diff > 0.0)
                diff = stored;
            else if (!(diff >= 0.0f))
                diff = -(long double)stored;
        }
        long double next = diff + v->bank;
        if (next > c->maxBank)
            v->bank = c->maxBank;
        else if (!(next >= c->minBank))
            v->bank = c->minBank;
        else
            v->bank = (f32)next;
    }
    Craft_BankParts(v, c->craftType, v->bank);
}

// The turret of types 5 and 8: aimed with the stick in the cockpit view, else it swings back.
static void Players_Turret(CraftObj* v, CraftVars* c, u32 n, f32 dt)
{
    f32 y = g_Analog[1];
    u8 cockpit = 0;
    if (!(Players_Craft(&g_Players, n)->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        u32 type = g_Players.craft[0]->craftType;
        if (type == CRAFT_GUNBOAT) {
            const CraftObj* w = ((CraftVars*)Players_Get(&g_Players, n))->obj;
            cockpit = Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n);
        } else if (type == CRAFT_AAT) {
            const CraftObj* w = Players_Craft(&g_Players, n)->obj;
            f32 speed = hal_Rounded(__builtin_sqrtl((long double)w->body.vel.x * w->body.vel.x +
                                                    (long double)w->body.vel.z * w->body.vel.z));
            u8 slow = 1;
            if (w->rawSpeed >= 0.1f) {
                u32 i = w->player;
                if (!(Craft_GetBrake(&g_Players.control[i], 0.0f) != 0.0f) || speed > 1.0f)
                    slow = 0;
            }
            cockpit = slow && Secondary_IsBusy(n);
        }
    }

    if (cockpit) {
        Camera_StartCockpit(v->player, v->id);
        if (y < 0.0f || y > 0.0f) {
            long double d = (long double)y * c->turretSpeed * dt + v->turret - v->turret;
#ifdef RE_ENHANCEMENTS
            if (__builtin_fabsl(d) > 0.10000000149011612 * g_FrameSteps) {
#else
            if (__builtin_fabsl(d) > 0.10000000149011612) {
#endif
                d += v->turret;
                if (!(d >= c->turretLimit) && d > -(long double)c->turretLimit)
                    v->turret = (f32)d;
            }
        }
    } else {
        Camera_EndCockpit(v->player);
        if (v->turret < 0.0f || v->turret > 0.0f) {
            long double step = (long double)dt * c->turretSpeed;
            if (v->turret > 0.0f)
                step *= -2.0f;
            else
                step += step;
            if (!(__builtin_fabsl((long double)v->turret) >= __builtin_fabsl(step)))
                step = -(long double)v->turret;
            v->turret = (f32)(step + v->turret);
        }
    }

    long double turn = __builtin_fmodl((long double)v->turret + 180.0f, 360.0);
    if (!(turn >= 0.0f))
        turn += 180.0f;
    else
        turn -= 180.0f;
    SET(v->turret, turn);
    CraftPart_Rotate(v->partDefs[3], v->parts[3], v->turret, 1);
}

// The parts of the model, the guns and the view keys of one frame.
void __thiscall Players_Animate(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    if ((c->statusFlags & CRAFTST_DYING) || (c->statusFlags & CRAFTST_EXPLODED))
        return;
    CraftObj* v = c->obj;
    Frame_ToMatrix(&v->inst->nodes[0].node.data->local, &v->body.frame, v->scale);

    u32 type = c->craftType;
    if (type == CRAFT_GIAN || type == CRAFT_AAT || type == CRAFT_GUNBOAT || type == CRAFT_FLASH || type == CRAFT_SWAMP) {
        CraftNodeRef** node = v->parts;
        for (s32 i = 0; i < 4; i++) {
            if (node[i])
                CraftPart_Reset(node[i], v->partDefs[i]);
        }
        Players_Bank(v, c, n, dt);
        if (v->recoilTime > 0.0f) {
            long double k = (long double)v->recoilTime * 3.3333333f;
            f32 q = hal_Rounded(k * k * v->recoil);
            if (c->craftType == CRAFT_FLASH)
                CraftPart_Slide(v->partDefs[0], v->parts[0], -q, 2, 1);
            else if (c->craftType == CRAFT_AAT)
                CraftPart_Slide(v->partDefs[0], v->parts[0], q, 1, 1);
        }
    }
    if (c->craftType == CRAFT_AAT || c->craftType == CRAFT_GUNBOAT)
        Players_Turret(v, c, n, dt);

    Players_FindAim(c, v);
#ifdef RE_ENHANCEMENTS
    const u8 held = v->reload > 0.0f;
    long double wait = (long double)v->reload - dt;
#else
    long double wait = (long double)v->reload - dt;
#endif
    v->reload = (f32)wait;
    if (!(wait > 0.0f)) {
        if (Ctrl_IsActionPressed(0, ACT_FIRE)) {
            long double rate = (p->upgrades >> UPGRADE_RELOAD & 1) ? p->upgradeFactors[n][UPGRADE_RELOAD] : 1.0f;
#ifdef RE_ENHANCEMENTS
            SET(v->reload, rate * c->refireDelay);
            v->reload = Frame_WholeTime(v->reload);
            if (g_FrameSteps < 1.0f && held)
                v->reload = (f32)(v->reload + wait);   // what the last shot came too late
#else
            SET(v->reload, rate * c->refireDelay);
#endif
            Players_FirePrimary(c);
        } else {
            v->reload = 0.0f;
        }
    }
    Players_FireSecondary(c, dt);
    if ((s32)v->ammo < 0)
        v->ammo = 0;

    if (Ctrl_IsActionPressed(0, 1)) {
        if (!g_ViewKeyHeld)
            Camera_SwitchByMode(n);
        g_ViewKeyHeld = 1;
        return;
    }
    g_ViewKeyHeld = 0;
    if (Ctrl_IsActionPressed(0, 4))
        Camera_SwitchFirst(n, 6);
    else if (Ctrl_IsActionPressed(0, 5))
        Camera_SwitchFirst(n, 5);
    else if (Ctrl_IsActionPressed(0, 6))
        Camera_SwitchFirst(n, 1);
}
RE_HOOK(0x0048F090, Players_Animate);

// Nonzero when the craft of player n is close behind `other` and points much the same way.
u32 __thiscall Players_IsLinedUp(Players* p, u32 n, const ObjFrame* other)
{
    const CraftObj* v = Players_Craft(p, n)->obj;
    const HalVec3* at = (const HalVec3*)other;      // the position, then the forward axis
    const HalVec3* ahead = at + 1;
    HalVec3 d = v->body.frame.pos;
    d.x = (f32)((long double)d.x - at->x);
    d.y = (f32)((long double)d.y - at->y);
    d.z = (f32)((long double)d.z - at->z);
    if (hal_VecNormalize(&d) > 100.0f)
        return 0;
    f32 toward = hal_Rounded((long double)d.z * ahead->z + (long double)d.y * ahead->y + (long double)d.x * ahead->x);
    if (!(30.0f >= __builtin_fabsl(Math_Acos(toward) * 57.29578f)))
        return 0;
    const HalVec3* fwd = &v->body.frame.fwd;
    long double same = (long double)fwd->z * ahead->z + (long double)fwd->y * ahead->y + (long double)fwd->x * ahead->x;
    if (same >= 0.0f)
        return 0;
    return !(__builtin_fabsl(Math_Acos(hal_Rounded(-same)) * 57.29578f) > 45.0);
}
RE_HOOK(0x00492C60, Players_IsLinedUp);

// One frame of a player craft.
void __thiscall Players_UpdateCraft(Players* p, u32 n, f32 dt)
{
    if (g_InCutscene || g_InIntro || g_StartDelay > 0.0f || (g_LoopFlags & 0x2000))
        return;
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    __builtin_memset(c, 0, offsetof(CraftVars, mount));

    if (Players_Unk493370(p, n, dt)) {
        CraftObj* w = Players_Craft(p, n)->obj;
        Craft_TakeHeight(w);
        if (!g_LevelHasRooms && !g_HasGround)
            return;
        if (!((long double)v->ground - v->body.frame.pos.y >= c->minHeight))
            v->body.frame.pos.y = (f32)((long double)v->ground - c->minHeight);
        return;
    }
    if ((c->statusFlags & CRAFTST_DYING) || (c->statusFlags & CRAFTST_EXPLODED)) {
        Players_UpdateDead(p, n, dt);
        Craft_TakeHeight(Players_Craft(p, n)->obj);
        return;
    }
    if (g_FreeCamera) {
        Players_KeepInBounds(p, n, dt);
        return;
    }

    long double level = (long double)v->levelTime - dt;
    v->levelTime = (f32)level;
    if (!(level >= 0.0f))
        v->levelTime = 0.0f;
    if (v->levelTime > 0.0f)
        Craft_Level(v);
    Timer_Run(&v->invertedTime, dt);
    Timer_Run(&v->recoilTime, dt);
    Timer_Run(&v->startDelay, dt);
    Callouts_Tick(&p->callouts, dt);
    if (!v->emitterOn && v->engineSound != -1) {
        Sfx_AddEmitter(&v->emitter, &v->body.frame.pos, &v->body.frame.up, v->engineSound);
        v->emitterOn = 1;
    }
    for (s32 i = 0; i < 5; i++) {
        f32* t = &v->knocks[i].time;
        long double left = (long double)*t - dt;
        *t = (f32)left;
        if (!(left > 0.0f))
            *t = 0.0f;
    }
    Players_Recharge(p, n, dt);
    Players_Reload(p, n, dt);
    Players_Steer(p, n);
    Players_KeepInBounds(p, n, dt);
    Craft_Nothing_493AB0(n);
    Players_Level(p, n, dt);
    Players_Unk494AF0(p, n, dt);
    Players_Unk494150(p, n, dt);
    Players_Unk4954E0(p, n, dt);
    Players_Collide(p, n, dt);
    Craft_Nothing_4977E0(n);

    Craft_TakeHeight(Players_Craft(p, n)->obj);
    if (g_LevelHasRooms || g_HasGround)
        Players_HoldAboveGround(p, c, v);
    if (!g_LevelHasRooms) {
        u32 flags = c->statusFlags;
        if ((flags & CRAFTST_GROUND) &&
            !(flags & (CRAFTST_WATER | CRAFTST_FALLING | CRAFTST_OUT_OF_BOUNDS | CRAFTST_UNDER_BRIDGE))) {
            CraftObj* w = Players_Craft(p, n)->obj;
            if (!(w->groundNormal.y > 0.8f) || (long double)v->ground - v->body.frame.pos.y > 20.0f) {
                c->statusFlags = flags | CRAFTST_FALLING;
                // Quirk: always the first player's craft.
                CraftObj* first = p->craft[0]->obj;
                first->fallHeight = first->body.frame.pos.y;
            }
        }
    }
    Players_Animate(p, n, dt);
    if (v->emitterOn)
        Sound_ReverbOnCraft(n);
    if (c->statusFlags & CRAFTST_TOUCHING)
        v->sinceTouch = 0.0f;
    else
        v->sinceTouch = (f32)((long double)dt + v->sinceTouch);
}
RE_HOOK(0x00489A70, Players_UpdateCraft);
