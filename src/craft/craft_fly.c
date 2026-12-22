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
RE_FUNC(0x00491E30, void, __thiscall, Players_Unk491E30, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004921C0, void, __thiscall, Players_Unk4921C0, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00493370, u8, __thiscall, Players_Unk493370, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00493AB0, void, __stdcall, Craft_Nothing_493AB0, (u32 n));
RE_FUNC(0x004977E0, void, __stdcall, Craft_Nothing_4977E0, (u32 n));
RE_FUNC(0x00494150, void, __thiscall, Players_Unk494150, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00494AF0, void, __thiscall, Players_Unk494AF0, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004954E0, void, __thiscall, Players_Unk4954E0, (Players* p, u32 n, f32 dt));
RE_FUNC(0x00497B10, void, __thiscall, Players_Unk497B10, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, u32 p5, u32 p6, u32 p7));

void __fastcall Vec_Add(HalVec3* v, const HalVec3* add);
void __thiscall Players_UpdateCraft(Players* p, u32 n, f32 dt);

#define g_Analog         RE_ARRAY(0x0055D888, f32)            // [9]
#define g_Joysticks      RE_ARRAY(0x005433A8, u8)             // GsysJoystickState[], 0x1c bytes each
#define g_Unk_543080     RE_GLOBAL(0x00543080, u8)
#define g_Players        RE_GLOBAL(0x0054C558, Players)
#define g_ViewKeyHeld    RE_GLOBAL(0x0054CA40, u8)

void __thiscall Players_Steer(Players* p, u32 n);
void __thiscall Players_Animate(Players* p, u32 n, f32 dt);

#define VF(off)  RE_AT(v + (off), f32)
#define VU(off)  RE_AT(v + (off), u32)
#define VB(off)  RE_AT(v + (off), u8)
#define V3(off)  RE_AT(v + (off), HalVec3)
#define CF(off)  RE_AT((u8*)c + (off), f32)
#define CU(off)  RE_AT((u8*)c + (off), u32)

static inline u8* Players_Vars(const CraftVars* c)
{
    return *(u8* const*)((const u8*)c + 0x6c);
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

// Turns the craft towards the attitude at +0x15c while the timer at +0x158 runs, and rebuilds its axes and model.
static void Craft_Level(u8* v)
{
    HalQuat* q = (HalQuat*)(v + 0x68);
    const HalQuat* goal = (const HalQuat*)(v + 0x15c);
    f32 dot = hal_Rounded((long double)goal->y * q->y + (long double)goal->x * q->x + (long double)goal->z * q->z +
                          (long double)q->w * goal->w);
    if (!(__builtin_fabsl(Math_Acos(dot) * 57.29578f) > 9.999999747378752e-05))
        return;
    HalQuat turned;
    hal_QuatSlerp(q, goal, 0.1f, &turned);
    *q = turned;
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
    u8* inst = RE_AT(v + 0x30, u8*);
    if (inst)
        Frame_ToMatrix((HalMatrix*)(RE_AT(inst + 0x1c, u8*) + 4), (const ObjFrame*)v, VF(0x30c));
}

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
            u16* room = (u16*)(RE_AT(v + 0x30, u8*) + 0xe);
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
    const CraftPart** part = (const CraftPart**)(v + 0x2d8);
    CraftNodeRef** node = (CraftNodeRef**)(v + 0x2e8);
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
            if (__builtin_fabsl(d) > 0.10000000149011612) {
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
    CraftPart_Rotate(*(const CraftPart**)(v + 0x2e4), *(CraftNodeRef**)(v + 0x2f4), VF(0x2d0), 1);
}

// The parts of the model, the guns and the view keys of one frame.
void __thiscall Players_Animate(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    if ((CU(0x120) & 0x100000) || (CU(0x120) & 0x80000))
        return;
    u8* v = Players_Vars(c);
    Frame_ToMatrix((HalMatrix*)(RE_AT(RE_AT(v + 0x30, u8*) + 0x1c, u8*) + 4), (const ObjFrame*)v, VF(0x30c));

    u32 type = c->type;
    if (type == 2 || type == 8 || type == 5 || type == 3 || type == 9) {
        CraftNodeRef** node = (CraftNodeRef**)(v + 0x2e8);
        for (s32 i = 0; i < 4; i++) {
            if (node[i])
                CraftPart_Reset(node[i], RE_AT(v + 0x2d8 + i * 4, const CraftNodeRef*));
        }
        Players_Bank(v, c, n, dt);
        if (VF(0x398) > 0.0f) {
            long double k = (long double)VF(0x398) * 3.3333333f;
            f32 q = hal_Rounded(k * k * VF(0x39c));
            if (c->type == 3)
                CraftPart_Slide(RE_AT(v + 0x2d8, u32), *(CraftNodeRef**)(v + 0x2e8), -q, 2, 1);
            else if (c->type == 8)
                CraftPart_Slide(RE_AT(v + 0x2d8, u32), *(CraftNodeRef**)(v + 0x2e8), q, 1, 1);
        }
    }
    if (c->type == 8 || c->type == 5)
        Players_Turret(v, c, n, dt);

    Players_FindAim(c, v);
    long double wait = (long double)VF(0x144) - dt;
    VF(0x144) = (f32)wait;
    if (!(wait > 0.0f)) {
        if (Ctrl_IsActionPressed(0, 0xd)) {
            long double rate = (p->unk_13c >> 9 & 1) ? p->unk_140[n][9] : 1.0f;
            SET(VF(0x144), rate * CF(0xe4));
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
        Players_Unk491E30(p, n, dt);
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
    Players_Unk491E30(p, n, dt);
    Craft_Nothing_493AB0(n);
    Players_Unk4921C0(p, n, dt);
    Players_Unk494AF0(p, n, dt);
    Players_Unk494150(p, n, dt);
    Players_Unk4954E0(p, n, dt);
    Players_Unk497B10(p, n, dt);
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
