// The speed of a player craft: gravity and the floor under it, then throttle, limits and the move itself.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/controller.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "world/move.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_BobPhase       RE_GLOBAL(0x0052BB00, f32)    // the first entry of the table of levels, which no level uses
#define g_SteepNormal    RE_GLOBAL(0x0054CA48, HalVec3)
#define g_OnSteep        RE_GLOBAL(0x0054CA54, u8)
#define g_Analog         RE_ARRAY(0x0055D888, f32)     // [9]
#define g_PlayerObjIds   RE_ARRAY(0x0054C708, u32)

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayOnCraft, (void* owner, s32 sound));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x0048C2B0, void, __thiscall, Players_Kill, (Players* p, u32 n, u32 kind, const void* hit));
RE_FUNC(0x00493AD0, u8, __fastcall, Craft_ProbeGround, (const u8* v, const HalVec3* dir, HalVec3* out));
RE_FUNC(0x004968B0, u8, __thiscall, Players_ApplyKnocks, (u8* v, f32 dt));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const void* pos, const HalVec3* move, WorldHit* hit, u32 mask));

// The damage message of a hard landing.
typedef struct LandingHit {
    u32 from, to;
    u16 kind;
    u16 damage;
    HalVec3 push;
    const WorldHit* P32 hit;
    s32 sound;                  // set by the receiver, below 0 for none
} LandingHit;

void __thiscall Players_Fall(Players* p, u32 n, f32 dt);
void __thiscall Players_Accelerate(Players* p, u32 n, f32 dt);

static inline HalVec3 Vec_Negated(const HalVec3* v)
{
    return (HalVec3){ hal_Rounded((long double)v->x * -1.0f), hal_Rounded((long double)v->y * -1.0f),
                      hal_Rounded((long double)v->z * -1.0f) };
}

// What gravity and the floor do to a craft's velocity: a wall too steep to stand on throws it off, a slope slides it
// down, and near the floor it hovers on a spring.
void __thiscall Players_Fall(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    f32 gravity = RE_AT((u8*)p + 0x18, f32);
    if (c->unk_120 & 0x10000)
        return;

    f32 grip = VF(0x380);
    VF(0x380) = 1.0f;
    HalVec3 pos = V3(0);
    HalVec3* vel = (HalVec3*)(v + 0x24);
    HalVec3 step = { hal_Rounded((long double)vel->x * dt), hal_Rounded((long double)vel->y * dt),
                     hal_Rounded((long double)vel->z * dt) };
    pos.y = hal_Rounded((long double)step.y + pos.y);
    WorldHit hit;
    if (g_LevelHasRooms && World_HitRoom(RE_AT(RE_AT(v + 0x30, u8* P32) + 0xe, u16), v, &step, &hit, 0xff))
        pos = hit.pos;

    f32 floor = VF(0x12c);
    HalVec3 normal = Vec_Negated((const HalVec3*)(v + 0x134));
    HalVec3 away;
    if ((c->unk_120 & 0x100) && Craft_ProbeGround(v, vel, &away)) {
        g_SteepNormal = Vec_Negated(&away);
        g_OnSteep = 1;
        VF(0x28) = 0.0f;
        return;
    }

    f32 depth = hal_Rounded((long double)floor - pos.y);
    u32 flags = c->unk_120;
    if ((flags & 8) && (flags & 0x4000000) && (long double)VF(4) - VF(0x3a0) > 20.0f) {
        if (!(g_LoopFlags & 0x4000)) {
            VU(0x34) = 0;
            Players_Kill(p, n, 1, NULL);
        }
        return;
    }

    if (!g_LevelHasRooms && (flags & 8) && !(flags & 0x100) && !(flags & 0x10000) && !(flags & 0x400000) &&
        normal.y >= -0.8f && !(flags & 0x40000000) && !(flags & 0x20000000)) {
        // Slides down the slope.
        long double along = (long double)normal.x * 5.0f;
        f32 side = hal_Rounded((long double)normal.z * 5.0f);
        f32 sink = hal_Rounded((long double)gravity * 0.2f);
        long double time = (long double)dt * 20.0f;
        f32 timef = hal_Rounded(time);
        vel->x = hal_Rounded(time * along + vel->x);
        vel->y = hal_Rounded((long double)timef * sink + vel->y);
        vel->z = hal_Rounded((long double)timef * side + vel->z);
        Vec_Deflect(p, vel, &normal, 1.0f);
        if (!(c->unk_120 & 0x4000000))
            VF(0x3a0) = VF(4);
        c->unk_120 |= 0x4000000;
        return;
    }

    if ((long double)CF(0xf4) + CF(0xf4) > depth)
        c->unk_120 = flags & 0xfbffffff;
    if (c->unk_120 & 0x4000000)
        VF(0x28) = hal_Rounded((long double)dt * gravity * 4.0f + VF(0x28));
    if (c->unk_120 & 0x4000000)
        return;

    normal = Vec_Negated((const HalVec3*)(v + 0x120));
    g_OnSteep = 0;
    flags = c->unk_120;
    if (!(flags & 8) || (flags & 0x8000))
        return;

    long double phase = ((long double)VF(0x78) / CF(0x74) + 3.0f) * dt + g_BobPhase;
    g_BobPhase = hal_Rounded(phase);
    if (phase > 100000.0f)
        g_BobPhase = -100000.0f;
    f32 bob = 0.0f;
    if (!(c->unk_120 & 0x40000) && c->type != 8) {
        long double wave = g_BobPhase;
        __asm__("fsin" : "=t"(wave) : "0"(wave));
        bob = hal_Rounded(wave * 0.1f);
    }
    flags = c->unk_120;
    if (flags & 0x100)
        bob = 0.0f;
    if (!(grip >= 0.5f))
        bob = 0.0f;

    HalVec3 flat = *vel;
    flat.y = 0.0f;
    u8 uphill = 0;
    if (!g_LevelHasRooms && !(flags & 0x10000) && !(flags & 0x400000) && normal.y > -0.8f &&
        (long double)flat.z * normal.z + (long double)flat.x * normal.x >= 0.0f)
        uphill = 1;

    long double lift = 0.0f;
    if (!(flags & 0x8000))
        lift = -((long double)depth * gravity * 0.1f / CF(0xfc));
    f32 rest = hal_Rounded((long double)bob + CF(0xf4));
    if (!(depth >= rest) && !uphill) {
        long double diff = (long double)depth - rest;
        f32 difff = hal_Rounded(diff);
        long double sign = !(diff >= 0.0) ? -1.0f : 1.0f;
        long double size = __builtin_fabsl(difff);
        if (size > 0.004999999888241291) {
            long double damp = ((long double)VF(0x28) - ((long double)floor - VF(0x130))) * sign * CF(0x108);
            lift = lift - (damp + (long double)CF(0x104) * size) * sign;
        }
    }
    if ((flags & 0x100) && lift > 0.0f && lift > 10.0f)
        lift = 10.0f;
    if (!((long double)gravity >= __builtin_fabsl(lift)))
        lift = !(lift >= 0.0f) ? -(long double)gravity : (long double)gravity;
    if (!(dt > 0.05f))
        lift = lift * dt * 20.0f;
    VF(0x28) = hal_Rounded((long double)VF(0x28) - lift);

    // On a ceiling-steep slope the craft that runs into it loses grip.
    if (!g_LevelHasRooms && normal.y > -0.95f &&
        !((long double)flat.z * normal.z + (long double)flat.x * normal.x > 0.0f)) {
        HalVec3 t = flat;
        hal_VecNormalize(&t);
        long double k = (-0.75f - (long double)normal.y) * 5.000000000000001;
        if (!(k >= 0.0f))
            k = 0.0f;
        long double dot = (long double)t.z * normal.z + (long double)t.x * normal.x + (long double)t.y * normal.y;
        VF(0x380) = hal_Rounded(1.0f - (1.0f - k) * -dot);
        return;
    }
    VF(0x380) = 1.0f;
}
RE_HOOK(0x00494150, Players_Fall);

static inline long double AtMost(long double x, f32 limit)
{
    return x > limit ? limit : x;
}

// Brings `speed` towards `goal`, by the acceleration or the braking of the craft.
static inline long double Speed_Toward(const CraftVars* c, long double goal, long double speed, f32 dt)
{
    if (goal > speed)
        return goal - AtMost(goal - speed, CF(0x8c)) * dt * 20.0f;
    if (!(goal >= speed))
        return AtMost(speed - goal, CF(0x8c)) * dt * 20.0f + goal;
    return goal;
}

// The throttle of a frame: the speed (+0x78, unclamped by grip at +0x7c), the velocity and the craft's move, and a
// hard landing.
void __thiscall Players_Accelerate(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    if (!(c->unk_120 & 0x10000) && Players_ApplyKnocks(v, dt)) {
        c->unk_120 |= 0x4000;
        VU(0x78) = 0;
        VU(0x7c) = 0;
    } else {
        c->unk_120 &= ~0x4000u;
    }

    long double step = (long double)dt * CF(0x24) * 20.0f;
    f32 stepf = hal_Rounded(step);
    long double goal = step + VF(0x78);
    u8 coasting = !(CF(0x24) < 0.0f || CF(0x24) > 0.0f);
    u32 flags = c->unk_120;
    if (coasting && (goal < CF(0x78) || goal > CF(0x78)) && !(flags & 0x10000) && !(flags & 0x4000000))
        goal = Speed_Toward(c, goal, CF(0x78), dt);
    if (!(flags & 0x10000) && !(flags & 0x4000000)) {
        if (goal > CF(0x74))
            goal = CF(0x74);
        else if (!(goal >= CF(0x70)))
            goal = CF(0x70);
    }

    f32 base = hal_Rounded((long double)stepf + VF(0x7c));
    VF(0x7c) = base;
    if (coasting && (base < CF(0x78) || base > CF(0x78)) && !(flags & 0x10000) && !(flags & 0x4000000)) {
        if (base > CF(0x78))
            VF(0x7c) = hal_Rounded(base - AtMost((long double)base - CF(0x78), CF(0x8c)) * dt * 20.0f);
        else if (!(base >= CF(0x78)))
            VF(0x7c) = hal_Rounded(AtMost((long double)CF(0x78) - base, CF(0x8c)) * dt * 20.0f + base);
    }
    if (!(c->unk_120 & 0x10000)) {
        if (VF(0x7c) > CF(0x74))
            VF(0x7c) = CF(0x74);
        else if (!(VF(0x7c) >= CF(0x70)))
            VF(0x7c) = CF(0x70);
    }
    flags = c->unk_120;
    if (!(flags & 0x10000) && !(flags & 0x4000000) && (flags & 8) && !(VF(0x7c) < 0.0f || VF(0x7c) > 0.0f))
        goal = 0.0f;
    f32 speed = hal_Rounded(goal * VF(0x380));
    VF(0x78) = speed;

    if (!(c->unk_120 & 0x4000000) && !(c->unk_120 & 0x4000)) {
        CF(0) = hal_Rounded((long double)speed * VF(0xc) + CF(0));
        if (!(c->unk_120 & 8) || (c->unk_120 & 0x8000))
            CF(4) = hal_Rounded((long double)speed * VF(0x10) + CF(4));
        CF(8) = hal_Rounded((long double)speed * VF(0x14) + CF(8));

        long double s;
        if (coasting) {
            long double t = (long double)dt + VF(0x3a8);
            VF(0x3a8) = hal_Rounded(t);
            if (t > 10.0f) {
                s = 1.0f;
                VF(0x3a8) = 10.0f;
            } else {
                s = t * 0.1f;
            }
            if ((long double)CF(0x80) > s)
                s = CF(0x80);
            VU(0x3ac) = 0;
        } else {
            long double s0 = CF(0x84);
            if (VF(0x78) <= CF(0x78)) {
                s0 = 1.0f - (long double)VF(0x78) / CF(0x78);
                if (!(s0 > CF(0x84)))
                    s0 = CF(0x84);
            }
            long double a = __builtin_fabsl((long double)g_Analog[1]);
            if (a >= 1.0f)
                a = 1.0f;
            long double h = (3.0f - (a + a)) * a * a;
            if (!(h >= 0.3f)) {
                long double t = (long double)dt + VF(0x3ac);
                VF(0x3ac) = hal_Rounded(t);
                if (t > 20.0f)
                    VF(0x3ac) = 20.0f;
            } else {
                VU(0x3ac) = 0;
            }
            long double r = 1.0f - (long double)VF(0x3ac) * 0.05f;
            VU(0x3a8) = 0;
            s = r * h * (s0 - 0.5f) + 0.5f;
        }

        // `s` is how fast the velocity follows the speed where the craft slides (0x800).
        u8 slides = (c->unk_120 & 0x800) && !(c->unk_120 & 0x10000);
        if (slides)
            VF(0x24) = hal_Rounded(s * CF(0) * dt * 20.0f + VF(0x24));
        else
            VF(0x24) = CF(0);
        if ((c->unk_120 & 8) && !(c->unk_120 & 0x8000))
            VF(0x28) = hal_Rounded((long double)CF(4) + VF(0x28));
        else
            VF(0x28) = CF(4);
        if (slides)
            VF(0x2c) = hal_Rounded(s * CF(8) * dt * 20.0f + VF(0x2c));
        else
            VF(0x2c) = CF(8);
        // Quirk: flag 0x400 here guards a side push of 0, which never happens.
    }

    u8 landed = 0;
    if (g_HasGround && (c->unk_120 & 8) && !(c->unk_120 & 0x100) && !(c->unk_120 & 0x40000000)) {
        WorldHit hit;
        long double height = Terrain_Height2(&hit, VF(0), VF(8));
        if (hit.unk_00 == 3 && (long double)CF(0xf4) + CF(0xf4) > height - VF(4)) {
            LandingHit msg;
            msg.from = 0xffff;
            msg.to = 0xffff;
            msg.kind = 0x11;
#ifdef RE_ENHANCEMENTS
            msg.damage = (u16)Frame_Count((s32)((long double)CF(0xec) * 0.2f / FRAME_RATE), g_FrameSteps);
#else
            msg.damage = (u16)(s32)((long double)dt * CF(0xec) * 0.2f);
#endif
            msg.push.x = hal_Rounded((long double)VF(0x24) * -20.0f);
            msg.push.y = hal_Rounded((long double)VF(0x28) * -20.0f);
            msg.push.z = hal_Rounded((long double)VF(0x2c) * -20.0f);
            msg.hit = &hit;
            msg.sound = -2;
            msg_SendToList(g_PlayerObjIds[n], 5, &msg);
            if (msg.sound >= 0)
                Sfx_PlayOnCraft(v, msg.sound);
            c->unk_120 |= 0x20000000;
#ifdef RE_ENHANCEMENTS
            const f32 slow = Frame_Factor(0.8f, g_FrameSteps);
            VF(0x24) = hal_Rounded((long double)VF(0x24) * slow);
            VF(0x28) = hal_Rounded((long double)VF(0x28) * slow);
            VF(0x2c) = hal_Rounded((long double)VF(0x2c) * slow);
#else
            VF(0x24) = hal_Rounded((long double)VF(0x24) * 0.8f);
            VF(0x28) = hal_Rounded((long double)VF(0x28) * 0.8f);
            VF(0x2c) = hal_Rounded((long double)VF(0x2c) * 0.8f);
#endif
            landed = 1;
        }
    }
    if (!landed)
        c->unk_120 &= ~0x20000000u;
    V3(0x5c) = RE_AT((u8*)c + 0xc, HalVec3);
}
RE_HOOK(0x00494AF0, Players_Accelerate);
