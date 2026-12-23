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
#include "world/l3d.h"
#include "main/frame_step.h"

#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_Unk_542A1F     RE_GLOBAL(0x00542A1F, u8)
#define g_Unk_548F48     RE_GLOBAL(0x00548F48, u8)
#define g_StartDelay     RE_GLOBAL(0x00542D50, f32)
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)

RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_GetHeight, (u8* vars, WorldHit* out));
RE_FUNC(0x004898E0, void, __thiscall, Players_Recharge, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004899A0, void, __thiscall, Players_Reload, (Players* p, u32 n, f32 dt));
RE_FUNC(0x0048C4C0, void, __thiscall, Players_UpdateDead, (Players* p, u32 n, f32 dt));
RE_FUNC(0x0048EFC0, u8, __thiscall, Craft_IsStopped, (const u8* vars, f32 unused));
RE_FUNC(0x0048FA70, void, __fastcall, CraftPart_Reset, (const CraftNodeRef* node, const CraftNodeRef* rest));
RE_FUNC(0x0048FAA0, void, __fastcall, CraftPart_Rotate,
        (const CraftPart* part, CraftNodeRef* node, f32 angle, s32 axis));
RE_FUNC(0x0048FD20, void, __fastcall, CraftPart_Slide, (u32 unused, CraftNodeRef* node, f32 dist, u8 axis, u8 ownAxis));
RE_FUNC(0x00491090, x87_ret, __thiscall, Craft_GetBrake, (const void* craft, f32 unused));
RE_FUNC(0x0048FE80, void, __fastcall, Players_FindAim, (CraftVars* c, u8* v));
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
void __thiscall Players_UpdateCraft(Players* p, u32 n, f32 dt);

#define g_Analog         RE_ARRAY(0x0055D888, f32)            // [9]
#define g_Joysticks      RE_ARRAY(0x005433A8, u8)             // GsysJoystickState[], 0x1c bytes each
#define g_Unk_543080     RE_GLOBAL(0x00543080, u8)
#define g_Players        RE_GLOBAL(0x0054C558, Players)
#define g_ViewKeyHeld    RE_GLOBAL(0x0054CA40, u8)
#define g_Map            RE_GLOBAL(0x00543120, u8* P32)           // GroundMap: width and depth first
#define g_MapScaleX      RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ      RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX     RE_GLOBAL(0x00543134, f32)
#define g_MapOriginZ     RE_GLOBAL(0x0054313C, f32)
#define g_Ceiling        RE_GLOBAL(0x0054C68C, f32)           // the highest a craft goes
#define g_DefaultHeight  RE_GLOBAL(0x0054C690, f32)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)

void __thiscall Players_Steer(Players* p, u32 n);
u32 __thiscall Players_KeepInBounds(Players* p, u32 n, f32 dt);
u32 __thiscall Players_IsLinedUp(Players* p, u32 n, const ObjFrame* other);
void __thiscall Players_TurnBack(Players* p, u32 n, f32 dt);
u32 __thiscall Players_Bounds(Players* p, u32 n, const HalVec3* lo, const HalVec3* hi, const HalVec3* centre,
                              f32 dt);
void __thiscall Players_Animate(Players* p, u32 n, f32 dt);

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

static inline CraftVars* Players_Craft(const Players* p, u32 n)
{
    return n < 2 ? p->craft[n] : NULL;
}

// Reads the height under the craft into its variables.
static void Craft_TakeHeight(u8* v)
{
    WorldHit hit;
    VF(0x12c) = (f32)Craft_GetHeight(v, &hit);
    V3(0x120) = hit.normal;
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
static void Craft_SetAttitude(u8* v, const HalQuat* turned)
{
    HalQuat* q = (HalQuat*)(v + 0x68);
    *q = *turned;
    f32* k = (f32*)(v + 0x68);
    long double inv = 1.0f / __builtin_sqrtl((long double)k[0] * k[0] + (long double)k[1] * k[1] +
                                             (long double)k[2] * k[2] + (long double)k[3] * k[3]);
    if (!(inv >= 1.0f)) {
        for (s32 i = 0; i < 4; i++)
            k[i] = (f32)(inv * k[i]);
    }
    HalMatrix m;
    hal_QuatToMtx(q, &m);
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    HalVec3* right = (HalVec3*)(v + 0x44);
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
    Mtx_GetAngles(&m, (HalVec3*)(v + 0x50));
    u8* inst = RE_AT(v + 0x30, u8* P32);
    if (inst)
        Frame_ToMatrix((HalMatrix*)(RE_AT(inst + 0x1c, u8* P32) + 4), (const ObjFrame*)v, VF(0x30c));
}

// The angle between the craft's attitude and `goal`, as the dot of the quaternions.
static inline f32 Craft_QuatDot(const u8* v, const HalQuat* goal)
{
    const HalQuat* q = (const HalQuat*)(v + 0x68);
    return hal_Rounded((long double)goal->y * q->y + (long double)goal->x * q->x + (long double)goal->z * q->z +
                       (long double)q->w * goal->w);
}

// Turns the craft towards the attitude at +0x15c while the timer at +0x158 runs.
static void Craft_Level(u8* v)
{
    const HalQuat* goal = (const HalQuat*)(v + 0x15c);
    if (!(__builtin_fabsl(Math_Acos(Craft_QuatDot(v, goal)) * 57.29578f) > 9.999999747378752e-05))
        return;
    HalQuat turned;
#ifdef RE_ENHANCEMENTS
    hal_QuatSlerp((const HalQuat*)(v + 0x68), goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
    hal_QuatSlerp((const HalQuat*)(v + 0x68), goal, 0.1f, &turned);
#endif
    Craft_SetAttitude(v, &turned);
}

// The attitude of a craft at its place that looks along `dir`, the right way up.
static void Craft_AttitudeAlong(const u8* v, const HalVec3* dir, HalQuat* goal)
{
    HalVec3 frame[3] = { V3(0), *dir, { 0.0f, 1.0f, 0.0f } };
    HalMatrix m;
    Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
    hal_QuatFromMtx(&m, goal);
}

// Turns a craft that has left the play area back towards it (the point of +0x330, else the last place inside).
void __thiscall Players_TurnBack(Players* p, u32 n, f32 dt)
{
    CraftVars* c2 = Players_Craft(p, n);
    u8* v = Players_Vars(Players_Craft(p, n));
    for (s32 i = 0; i < 5; i++)
        __builtin_memset(v + 0x3b4 + i * 0x14, 0, 0x10);

    u8* point = RE_AT(v + 0x330, u8* P32);
    HalVec3 d = point ? RE_AT(point + 0x10, HalVec3) : V3(0x388);
    d.x = (f32)((long double)d.x - VF(0));
    d.y = 0.0f;
    d.z = (f32)((long double)d.z - VF(8));
    if (__builtin_fabsl((long double)d.x) < 9.999999747378752e-06 &&
        __builtin_fabsl((long double)d.z) < 9.999999747378752e-06) {
        d = V3(0x314);
    } else {
        hal_VecNormalize(&d);
        if (!((long double)d.z * VF(0x31c) + (long double)d.y * VF(0x318) + (long double)d.x * VF(0x314) >= 0.0f))
            d = V3(0x314);
    }
    HalVec3 dir = d;
    c2->unk_120 |= 0x10000;
    hal_VecNormalize(&dir);

    // The frame is read before the turn moves the craft's axes.
    HalVec3 frame[3] = { V3(0), dir, { 0.0f, 1.0f, 0.0f } };
    if (!(c2->unk_120 & 0x10000000)) {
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
        hal_QuatSlerp((const HalQuat*)(v + 0x68), &goal, t, &turned);
        Craft_SetAttitude(v, &turned);
    }

    CraftVars* c = c2;
    if ((long double)dir.z * VF(0x14) + (long double)dir.y * VF(0x10) + (long double)dir.x * VF(0xc) > 0.1f) {
        VF(0x78) = CF(0x78);
    } else if ((CU(0x120) & 0x10000000) && (CU(0x120) & 8)) {
        VF(0x78) = 0.0f;
        VF(0x28) = 0.0f;
    } else {
        VF(0x78) = 0.1f;
        VF(0x28) = 0.0f;
    }
}

RE_HOOK(0x00491110, Players_TurnBack);

// Holds a craft inside [lo, hi] on a level with ground: turns it towards `centre` when it has gone past a side, and
// bends its path near the floor and the ceiling. Returns 0 when it did either.
u32 __thiscall Players_Bounds(Players* p, u32 n, const HalVec3* lo, const HalVec3* hi, const HalVec3* centre,
                                     f32 dt)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    if (g_HasGround &&
        (!(VF(0) >= lo->x) || VF(0) > hi->x || !(VF(8) >= lo->z) || VF(8) > hi->z)) {
        CU(0x120) |= 0x10000;
        HalVec3 d = *centre;
        d.x = (f32)((long double)d.x - VF(0));
        d.y = 0.0f;
        d.z = (f32)((long double)d.z - VF(8));
        hal_VecNormalize(&d);
        HalQuat goal, turned;
        Craft_AttitudeAlong(v, &d, &goal);
#ifdef RE_ENHANCEMENTS
        hal_QuatSlerp((const HalQuat*)(v + 0x68), &goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
        hal_QuatSlerp((const HalQuat*)(v + 0x68), &goal, 0.1f, &turned);
#endif
        Craft_SetAttitude(v, &turned);
        return 0;
    }
    if (CU(0x120) & 8)
        return 1;
    f32 margin = g_StartLevel == 0x12 ? 10.0f : 75.0f;
    if (!((long double)margin + lo->y > VF(4)) && !(VF(4) > (long double)hi->y - margin))
        return 1;

    f32 depth = 0.0f;    // how far past the edge, negative above the ceiling
    u8 low = 0;
    if ((long double)margin + lo->y > VF(4)) {
        if (VF(4) > lo->y)
            depth = hal_Rounded(1.0f - ((-(long double)VF(4)) - (-(long double)lo->y - margin)) / margin);
        low = 1;
        if (VF(0x10) >= 0.0f)
            return 1;
    } else {
        if (hi->y > VF(4))
            depth = hal_Rounded(1.0f - ((-(long double)VF(4)) - (-(long double)hi->y - margin)) / margin);
        if (!(VF(0x10) > 0.0f))
            return 1;
    }
    if (!(VF(0x78) > 0.0f))
        return 1;

    // Quirk: with a step of a second or more the climb is not damped.
    long double k = 1.0f;
    if (!(dt >= 1.0f))
        k = 1.0f - (long double)dt;
    HalVec3 old = V3(0xc);
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    long double f = depth;
    if (!low)
        f = -f;
#ifdef RE_ENHANCEMENTS
    // Above the ceiling it is one step that turns the craft down, near the ground one in each frame.
    if (low)
        f = Frame_Factor(depth, g_FrameSteps);
    VF(0x10) = (f32)(f * VF(0x10) * k);
#else
    VF(0x10) = (f32)(f * VF(0x10) * k);
#endif
    hal_VecNormalize(fwd);
    HalVec3 axis;
    hal_VecCross(&axis, &old, fwd);
    long double angle = Math_Acos(hal_Rounded(hal_VecDot(&old, fwd))) * 57.295776f;
    f32 turn = hal_Rounded(angle);
    if (__builtin_fabsl(angle) > 9.999999747378752e-05) {
        HalQuat about, turned;
        hal_QuatFromAxisAngle(&about, &axis, turn);
        hal_QuatMul(&about, (const HalQuat*)(v + 0x68), &turned);
        Craft_SetAttitude(v, &turned);
    }
    if (!(depth < 0.0f || depth > 0.0f)) {
        long double k2 = 0.5f;
        if (!(dt >= 1.0f))
            k2 = (long double)dt * 10.0f;
        f32 goal = low ? hi->y : lo->y;
        VF(4) = (f32)(((-(long double)VF(4)) - (-(long double)goal)) * k2 + VF(4));
    }
    return 0;
}

RE_HOOK(0x00491660, Players_Bounds);

// Keeps a craft inside the play area. Returns 0 while it is being turned back.
u32 __thiscall Players_KeepInBounds(Players* p, u32 n, f32 dt)
{
    Players_Craft(p, n)->unk_120 &= ~0x10000u;
    u8* v = Players_Vars(Players_Craft(p, n));
    long double left = (long double)VF(0x384) - dt;
    VF(0x384) = (f32)left;
    if (!(Players_Craft(p, n)->unk_120 & 0x400000) && !(VF(0x384) > 0.0f))
        RE_AT(Players_Vars(Players_Craft(p, n)) + 0x384, f32) = 0.0f;
    else
        Players_TurnBack(p, n, dt);

    HalVec3 lo, hi, centre;
    if (g_HasGround) {
        u16 width = *(const u16*)g_Map, depth = *(const u16*)(g_Map + 2);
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
        lo = (HalVec3){ -1000000.0f, p->unk_134, -1000000.0f };
        if (g_StartLevel == 0x12)
            lo.y = (f32)((long double)lo.y + 50.0f);
        hi = (HalVec3){ 1000000.0f, p->unk_138, 1000000.0f };
    }
    Players_Bounds(p, n, &lo, &hi, &centre, dt);

    CraftVars* c = Players_Craft(p, n);
    if (!(c->unk_120 & 0x10000)) {
        u8* from = Players_Vars(Players_Craft(p, n));
        RE_AT(Players_Vars(Players_Craft(p, n)) + 0x388, HalVec3) = RE_AT(from, HalVec3);
    } else {
        c->unk_120 &= ~0x4000000u;
    }
    return !(Players_Craft(p, n)->unk_120 & 0x10000);
}
RE_HOOK(0x00491E30, Players_KeepInBounds);

// Keeps a craft on the ground or floor when it is low enough, and lets it slide off the slope.
static void Players_HoldAboveGround(Players* p, CraftVars* c, u8* v)
{
    if ((CU(0x120) & 0x100) || (CU(0x120) & 0x20000000))
        return;
    if ((long double)VF(0x130) - VF(4) >= CF(0xf8))
        return;
    HalVec3 lift = { 0.0f, 0.0f, 0.0f };
    lift.y = (f32)((long double)VF(0x130) - CF(0xf8) - VF(4));
    if (__builtin_fabsl(lift.y) >= 9.999999747378752e-05) {
        if (!g_LevelHasRooms) {
            VF(4) = (f32)((long double)lift.y + VF(4));
        } else {
            HalVec3 to = V3(0);
            Vec_Add(&to, &lift);
            u16* room = (u16*)(RE_AT(v + 0x30, u8* P32) + 0xe);
            World_TrackRoom(*room, (const HalVec3*)v, &to, room, 0, 0, 1);
            V3(0) = to;
        }
    }
    if (CU(0x120) & 0x10000)
        return;
    HalVec3 n = V3(0x134);
    n.x = (f32)((long double)n.x * -1.0f);
    n.y = (f32)((long double)n.y * -1.0f);
    n.z = (f32)((long double)n.z * -1.0f);
    Vec_Deflect(p, (HalVec3*)(v + 0x24), &n, 1.0f);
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
    u8* v = Players_Vars(c);
    if (VF(0x158) > 0.0f || VF(0x3a4) > 3.0f)
        return;
    u32 flags = CU(0x120);
    if ((flags & 0x10000) && !(flags & 0x10000000))
        return;

    if (flags & (0x4000000 | 0x400000)) {
        CF(0x24) = 0.0f;
    } else {
        long double t;
        if (Ctrl_IsActionPressed(0, 0xc))
            t = 1.0f;
        else if (g_Analog[2] > 0.1f)
            t = Axis_Past((long double)g_Analog[2] - 0.1f);
        else
            t = 0.0f;
        SET(CF(0x24), t * CF(0x88));
        if (Ctrl_IsActionPressed(0, 9)) {
            SET(CF(0x24), (long double)1.0f * CF(0x90) + CF(0x24));
        } else {
            if (g_Analog[2] < -0.1f)
                t = Axis_Past(-(long double)g_Analog[2] - 0.1f);
            else
                t = 0.0f;
            SET(CF(0x24), t * CF(0x90) + CF(0x24));
        }
    }

    ControlParams* control = &p->control[n];
    const u8* joystick = g_Joysticks + n * 0x1c;
    if (!g_Unk_543080 && joystick[0x1a] == 1 && control->unk_34 && (*(const u32*)joystick & control->unk_34))
        return;

    c = Players_Craft(p, n);
    if (!(c->unk_120 & 0x10000)) {
        c = p->craft[n];
        u32 type = ((CraftVars*)Players_Get(&g_Players, 0))->type;
        if (type == 5) {
            const u8* w = Players_Vars((CraftVars*)Players_Get(&g_Players, n));
            if (Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n))
                return;
        } else if (type == 8) {
            const u8* w = Players_Vars((CraftVars*)Players_Get(&g_Players, n));
            if (Craft_IsStopped(w, 1.0f) && Secondary_IsBusy(n))
                return;
        }
    }
    c = p->craft[n];

    f32 x = g_Analog[0], y = g_Analog[1];
    if (!(x < 0.0f || x > 0.0f) && !(y < 0.0f || y > 0.0f))
        return;
    SET(CF(0x18), (long double)x * CF(0xa0));
    SET(CF(0x1c), (long double)y * CF(0x94));
    SET(CF(0x20), (long double)y * CF(0xb8));

    long double tilt = __builtin_fabsl(__builtin_fabsl((long double)VF(0x50)) - 90.0);
    if ((!(CU(0x120) & 0x8000) && !(CF(0xcc) < tilt)) || Ctrl_IsActionPressed(0, 0x10)) {
        CF(0x1c) = 0.0f;
        if (Ctrl_IsActionPressed(0, 0x10))
            SET(CF(0x20), (long double)control->unk_4c * CF(0x20));
    }

    // Against the climb the pitch is slower and turns into a yaw.
    if (!(VF(0x1c) < 0.0f) && ((VF(0x58) > 0.0f && !(y >= 0.0f)) || (!(VF(0x58) >= 0.0f) && y > 0.0f))) {
        SET(CF(0x1c), (long double)CF(0xc8) * CF(0x1c));
        SET(CF(0x20), (__builtin_fabsl((long double)VF(0x58)) / CF(0xb4) + 1.0) * CF(0xc4) * CF(0x20));
    }

    if (CU(0x118) != 1) {
        if (VF(0x78) >= CF(0x78)) {
            long double k = (long double)VF(0x78) / CF(0x78) + 0.1;
            if (k > 1.0f)
                k = 1.0f;
            else if (k < 0.6f)
                k = 0.6f;
            SET(CF(0x1c), k * CF(0x1c));
        }
    } else if (!(VF(0x78) > CF(0x78))) {
        SET(CF(0x1c), ((1.0f - (long double)VF(0x78) / CF(0x74)) * 0.7f + 1.0f) * CF(0x1c));
    }

    if (Ctrl_IsActionPressed(0, 0x11)) {
        SET(CF(0x1c), (long double)control->unk_54 * CF(0x1c));
        SET(CF(0x20), (long double)control->unk_54 * CF(0x20));
    }

    if (CU(0x120) & 4) {
        if (__builtin_fabsl((long double)VF(0x10)) > 0.800000011920929 && VF(0x1c) > 0.0f) {
            long double more = (0.800000011920929 - __builtin_fabsl((long double)VF(0x1c))) * 1.2499999813735487 *
                               CF(0xac);
            f32 least = CF(0xac);
            if (!(more > least))
                more = least;
            SET(CF(0x18), (more + 1.0f) * CF(0x18));
        } else if (!(VF(0x1c) > 0.0f)) {
            SET(CF(0x18), ((long double)CF(0xac) + 1.0f) * CF(0x18));
            VF(0x344) = 2.0f;
        } else if (VF(0x344) > 0.0f) {
            SET(CF(0x18), ((long double)VF(0x344) * 0.5f * CF(0xac) + 1.0f) * CF(0x18));
        }
    }

    Ctrl_IsActionPressed(0, 0x10);      // the result is not used
    SET(CF(0xc), (long double)CF(0xc) + CF(0x18));
    SET(CF(0x10), (long double)CF(0x1c) + CF(0x10));
    SET(CF(0x14), (long double)CF(0x20) + CF(0x14));
}
RE_HOOK(0x0048E960, Players_Steer);

// Turns the banking parts (the wings) of a craft to `angle`.
static void Craft_BankParts(u8* v, u32 type, f32 angle)
{
    const CraftPart* P32* part = (const CraftPart* P32*)(v + 0x2d8);
    CraftNodeRef* P32* node = (CraftNodeRef* P32*)(v + 0x2e8);
    CraftPart_Rotate(part[0], node[0], angle, 0);
    if (type == 2) {
        CraftPart_Rotate(part[1], node[1], angle, 0);
        CraftPart_Rotate(part[2], node[2], angle, 0);
    } else if (type == 8) {
        CraftPart_Rotate(part[1], node[1], angle, 0);
    } else if (type == 5) {
        CraftPart_Rotate(part[2], node[2], angle, 0);
    }
}

// The wings follow the stick, or settle level.
static void Players_Bank(u8* v, CraftVars* c, u32 n, f32 dt)
{
    f32 x = g_Analog[0];
    u8 aiming = 0;
    if (!(Players_Craft(&g_Players, n)->unk_120 & 0x10000)) {
        u32 type = g_Players.craft[0]->type;
        if (type == 8) {
            const u8* w = Players_Vars((CraftVars*)Players_Get(&g_Players, n));
            aiming = Craft_IsStopped(w, 1.0f) && Secondary_IsBusy(n);
        } else if (type == 5) {
            const u8* w = Players_Vars((CraftVars*)Players_Get(&g_Players, n));
            aiming = Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n);
        }
    }

    if (!aiming && !(x < 0.0f || x > 0.0f)) {
        if ((CU(0x120) & 0x200) && (VF(0x2cc) < 0.0f || VF(0x2cc) > 0.0f)) {
            long double step = (long double)dt * CF(0xd8);
            if (VF(0x2cc) > 0.0f)
                step = -step;
            if (!(__builtin_fabsl((long double)VF(0x2cc)) >= __builtin_fabsl(step)))
                step = -(long double)VF(0x2cc);
            SET(VF(0x2cc), step + VF(0x2cc));
            if (__builtin_fabsl((long double)VF(0x2cc)) >= 9.999999747378752e-05)
                Craft_BankParts(v, c->type, VF(0x2cc));
        }
        return;
    }

    long double goal = x > 0.0f ? (long double)x * CF(0xd0) : (long double)x * CF(0xd4) * -1.0f;
    long double diff = goal - VF(0x2cc);
    if (__builtin_fabsl(diff) > 0.10000000149011612) {
        long double step = (long double)dt * CF(0xd8);
        f32 stored = hal_Rounded(step);
        if (__builtin_fabsl(diff) > step) {
            if (diff > 0.0)
                diff = stored;
            else if (!(diff >= 0.0f))
                diff = -(long double)stored;
        }
        long double next = diff + VF(0x2cc);
        if (next > CF(0xd0))
            VF(0x2cc) = CF(0xd0);
        else if (!(next >= CF(0xd4)))
            VF(0x2cc) = CF(0xd4);
        else
            VF(0x2cc) = (f32)next;
    }
    Craft_BankParts(v, c->type, VF(0x2cc));
}

// The turret of types 5 and 8: aimed with the stick in the cockpit view, else it swings back.
static void Players_Turret(u8* v, CraftVars* c, u32 n, f32 dt)
{
    f32 y = g_Analog[1];
    u8 cockpit = 0;
    if (!(Players_Craft(&g_Players, n)->unk_120 & 0x10000)) {
        u32 type = g_Players.craft[0]->type;
        if (type == 5) {
            const u8* w = Players_Vars((CraftVars*)Players_Get(&g_Players, n));
            cockpit = Craft_IsStopped(w, 1.0f) && !Secondary_IsBusy(n);
        } else if (type == 8) {
            const u8* w = Players_Vars(Players_Craft(&g_Players, n));
            f32 speed = hal_Rounded(__builtin_sqrtl((long double)RE_AT(w + 0x24, f32) * RE_AT(w + 0x24, f32) +
                                                    (long double)RE_AT(w + 0x2c, f32) * RE_AT(w + 0x2c, f32)));
            u8 slow = 1;
            if (RE_AT(w + 0x7c, f32) >= 0.1f) {
                u32 i = RE_AT(w + 0x140, u32);
                if (!(Craft_GetBrake(&g_Players.control[i], 0.0f) != 0.0f) || speed > 1.0f)
                    slow = 0;
            }
            cockpit = slow && Secondary_IsBusy(n);
        }
    }

    if (cockpit) {
        Camera_StartCockpit(VU(0x140), (ObjId)VU(0x2f8));
        if (y < 0.0f || y > 0.0f) {
            long double d = (long double)y * CF(0xe0) * dt + VF(0x2d0) - VF(0x2d0);
#ifdef RE_ENHANCEMENTS
            if (__builtin_fabsl(d) > 0.10000000149011612 * g_FrameSteps) {
#else
            if (__builtin_fabsl(d) > 0.10000000149011612) {
#endif
                d += VF(0x2d0);
                if (!(d >= CF(0xdc)) && d > -(long double)CF(0xdc))
                    VF(0x2d0) = (f32)d;
            }
        }
    } else {
        Camera_EndCockpit(VU(0x140));
        if (VF(0x2d0) < 0.0f || VF(0x2d0) > 0.0f) {
            long double step = (long double)dt * CF(0xe0);
            if (VF(0x2d0) > 0.0f)
                step *= -2.0f;
            else
                step += step;
            if (!(__builtin_fabsl((long double)VF(0x2d0)) >= __builtin_fabsl(step)))
                step = -(long double)VF(0x2d0);
            VF(0x2d0) = (f32)(step + VF(0x2d0));
        }
    }

    long double turn = __builtin_fmodl((long double)VF(0x2d0) + 180.0f, 360.0);
    if (!(turn >= 0.0f))
        turn += 180.0f;
    else
        turn -= 180.0f;
    SET(VF(0x2d0), turn);
    CraftPart_Rotate(*(const CraftPart* P32*)(v + 0x2e4), *(CraftNodeRef* P32*)(v + 0x2f4), VF(0x2d0), 1);
}

// The parts of the model, the guns and the view keys of one frame.
void __thiscall Players_Animate(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    if ((CU(0x120) & 0x100000) || (CU(0x120) & 0x80000))
        return;
    u8* v = Players_Vars(c);
    Frame_ToMatrix((HalMatrix*)(RE_AT(RE_AT(v + 0x30, u8* P32) + 0x1c, u8* P32) + 4), (const ObjFrame*)v, VF(0x30c));

    u32 type = c->type;
    if (type == 2 || type == 8 || type == 5 || type == 3 || type == 9) {
        CraftNodeRef* P32* node = (CraftNodeRef* P32*)(v + 0x2e8);
        for (s32 i = 0; i < 4; i++) {
            if (node[i])
                CraftPart_Reset(node[i], RE_AT(v + 0x2d8 + i * 4, const CraftNodeRef* P32));
        }
        Players_Bank(v, c, n, dt);
        if (VF(0x398) > 0.0f) {
            long double k = (long double)VF(0x398) * 3.3333333f;
            f32 q = hal_Rounded(k * k * VF(0x39c));
            if (c->type == 3)
                CraftPart_Slide(RE_AT(v + 0x2d8, u32), *(CraftNodeRef* P32*)(v + 0x2e8), -q, 2, 1);
            else if (c->type == 8)
                CraftPart_Slide(RE_AT(v + 0x2d8, u32), *(CraftNodeRef* P32*)(v + 0x2e8), q, 1, 1);
        }
    }
    if (c->type == 8 || c->type == 5)
        Players_Turret(v, c, n, dt);

    Players_FindAim(c, v);
#ifdef RE_ENHANCEMENTS
    const u8 held = VF(0x144) > 0.0f;
    long double wait = (long double)VF(0x144) - dt;
#else
    long double wait = (long double)VF(0x144) - dt;
#endif
    VF(0x144) = (f32)wait;
    if (!(wait > 0.0f)) {
        if (Ctrl_IsActionPressed(0, 0xd)) {
            long double rate = (p->unk_13c >> 9 & 1) ? p->unk_140[n][9] : 1.0f;
#ifdef RE_ENHANCEMENTS
            SET(VF(0x144), rate * CF(0xe4));
            VF(0x144) = Frame_WholeTime(VF(0x144));
            if (g_FrameSteps < 1.0f && held)
                VF(0x144) = (f32)(VF(0x144) + wait);   // what the last shot came too late
#else
            SET(VF(0x144), rate * CF(0xe4));
#endif
            Players_FirePrimary(c);
        } else {
            VF(0x144) = 0.0f;
        }
    }
    Players_FireSecondary(c, dt);
    if ((s32)VU(0x150) < 0)
        VU(0x150) = 0;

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
    const u8* v = Players_Vars(Players_Craft(p, n));
    const HalVec3* at = (const HalVec3*)other;      // the position, then the forward axis
    const HalVec3* ahead = at + 1;
    HalVec3 d = *(const HalVec3*)v;
    d.x = (f32)((long double)d.x - at->x);
    d.y = (f32)((long double)d.y - at->y);
    d.z = (f32)((long double)d.z - at->z);
    if (hal_VecNormalize(&d) > 100.0f)
        return 0;
    f32 toward = hal_Rounded((long double)d.z * ahead->z + (long double)d.y * ahead->y + (long double)d.x * ahead->x);
    if (!(30.0f >= __builtin_fabsl(Math_Acos(toward) * 57.29578f)))
        return 0;
    const HalVec3* fwd = (const HalVec3*)(v + 0xc);
    long double same = (long double)fwd->z * ahead->z + (long double)fwd->y * ahead->y + (long double)fwd->x * ahead->x;
    if (same >= 0.0f)
        return 0;
    return !(__builtin_fabsl(Math_Acos(hal_Rounded(-same)) * 57.29578f) > 45.0);
}
RE_HOOK(0x00492C60, Players_IsLinedUp);

// One frame of a player craft.
void __thiscall Players_UpdateCraft(Players* p, u32 n, f32 dt)
{
    if (g_InCutscene || g_Unk_542A1F || g_StartDelay > 0.0f || (g_LoopFlags & 0x2000))
        return;
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    __builtin_memset(c, 0, 0x28);

    if (Players_Unk493370(p, n, dt)) {
        u8* w = Players_Vars(Players_Craft(p, n));
        Craft_TakeHeight(w);
        if (!g_LevelHasRooms && !g_HasGround)
            return;
        if (!((long double)VF(0x130) - VF(4) >= CF(0xf8)))
            VF(4) = (f32)((long double)VF(0x130) - CF(0xf8));
        return;
    }
    if ((CU(0x120) & 0x100000) || (CU(0x120) & 0x80000)) {
        Players_UpdateDead(p, n, dt);
        Craft_TakeHeight(Players_Vars(Players_Craft(p, n)));
        return;
    }
    if (g_Unk_548F48) {
        Players_KeepInBounds(p, n, dt);
        return;
    }

    long double level = (long double)VF(0x158) - dt;
    VF(0x158) = (f32)level;
    if (!(level >= 0.0f))
        VF(0x158) = 0.0f;
    if (VF(0x158) > 0.0f)
        Craft_Level(v);
    Timer_Run((f32*)(v + 0x344), dt);
    Timer_Run((f32*)(v + 0x398), dt);
    Timer_Run((f32*)(v + 0x3a4), dt);
    Callouts_Tick((Callouts*)p, dt);
    if (!VB(0x118) && VU(0x424) != 0xffffffff) {
        Sfx_AddEmitter((SND_EMITTER*)(v + 0x88), (const HalVec3*)v, (const HalVec3*)(v + 0x18), VU(0x424));
        VB(0x118) = 1;
    }
    for (s32 i = 0; i < 5; i++) {
        f32* t = (f32*)(v + 0x3c0 + i * 0x14);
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

    Craft_TakeHeight(Players_Vars(Players_Craft(p, n)));
    if (g_LevelHasRooms || g_HasGround)
        Players_HoldAboveGround(p, c, v);
    if (!g_LevelHasRooms) {
        u32 flags = CU(0x120);
        if ((flags & 8) && !(flags & (0x100 | 0x4000000 | 0x10000 | 0x40000000))) {
            u8* w = Players_Vars(Players_Craft(p, n));
            if (!(RE_AT(w + 0x138, f32) > 0.8f) || (long double)VF(0x130) - VF(4) > 20.0f) {
                CU(0x120) = flags | 0x4000000;
                // Quirk: always the first player's craft.
                u8* first = Players_Vars(p->craft[0]);
                RE_AT(first + 0x3a0, u32) = RE_AT(first + 4, u32);
            }
        }
    }
    Players_Animate(p, n, dt);
    if (VB(0x118))
        Sound_ReverbOnCraft(n);
    if (CU(0x120) & 0x40000)
        VF(0x428) = 0.0f;
    else
        VF(0x428) = (f32)((long double)dt + VF(0x428));
}
RE_HOOK(0x00489A70, Players_UpdateCraft);
