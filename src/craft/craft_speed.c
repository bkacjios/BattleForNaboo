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
#define g_LevelShade       RE_GLOBAL(0x0052BB00, f32)    // the first entry of the table of levels, which no level uses
#define g_SteepNormal    RE_GLOBAL(0x0054CA48, HalVec3)
#define g_OnSteep        RE_GLOBAL(0x0054CA54, u8)
#define g_Analog         RE_ARRAY(0x0055D888, f32)     // [9]

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (void* owner, s32 sound));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_SurfaceHeight, (void* out, f32 x, f32 z));
RE_FUNC(0x0048C2B0, void, __thiscall, Players_Kill, (Players* p, u32 n, u32 kind, const void* hit));
RE_FUNC(0x00493AD0, u8, __fastcall, Craft_ProbeGround, (const CraftObj* v, const HalVec3* dir, HalVec3* out));
RE_FUNC(0x004968B0, u8, __thiscall, Players_ApplyKnocks, (CraftObj* v, f32 dt));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const void* pos, const HalVec3* move, CollideHit* hit, u32 mask));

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
    CraftObj* v = c->obj;
    f32 gravity = p->gravity;
    if (c->statusFlags & CRAFTST_OUT_OF_BOUNDS)
        return;

    f32 grip = v->grip;
    v->grip = 1.0f;
    HalVec3 pos = v->body.frame.pos;
    HalVec3* vel = &v->body.vel;
    HalVec3 step = { hal_Rounded((long double)vel->x * dt), hal_Rounded((long double)vel->y * dt),
                     hal_Rounded((long double)vel->z * dt) };
    pos.y = hal_Rounded((long double)step.y + pos.y);
    CollideHit hit;
    if (g_LevelHasRooms && World_HitRoom(v->inst->room, v, &step, &hit, 0xff))
        pos = hit.pos;

    f32 floor = v->floor;
    HalVec3 normal = Vec_Negated(&v->groundNormal);
    HalVec3 away;
    if ((c->statusFlags & CRAFTST_WATER) && Craft_ProbeGround(v, vel, &away)) {
        g_SteepNormal = Vec_Negated(&away);
        g_OnSteep = 1;
        v->body.vel.y = 0.0f;
        return;
    }

    f32 depth = hal_Rounded((long double)floor - pos.y);
    u32 flags = c->statusFlags;
    if ((flags & CRAFTST_GROUND) && (flags & CRAFTST_FALLING) &&
        (long double)v->body.frame.pos.y - v->fallHeight > 20.0f) {
        if (!(g_LoopFlags & 0x4000)) {
            v->shield = 0.0f;
            Players_Kill(p, n, CRAFTDEATH_FALLS, NULL);
        }
        return;
    }

    if (!g_LevelHasRooms && (flags & CRAFTST_GROUND) && !(flags & CRAFTST_WATER) &&
        !(flags & CRAFTST_OUT_OF_BOUNDS) && !(flags & CRAFTST_HELD_BY_ZONE) &&
        normal.y >= -0.8f && !(flags & CRAFTST_UNDER_BRIDGE) && !(flags & CRAFTST_ON_WATER)) {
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
        if (!(c->statusFlags & CRAFTST_FALLING))
            v->fallHeight = v->body.frame.pos.y;
        c->statusFlags |= CRAFTST_FALLING;
        return;
    }

    if ((long double)c->hoverHeight + c->hoverHeight > depth)
        c->statusFlags = flags & ~(u32)CRAFTST_FALLING;
    if (c->statusFlags & CRAFTST_FALLING)
        v->body.vel.y = hal_Rounded((long double)dt * gravity * 4.0f + v->body.vel.y);
    if (c->statusFlags & CRAFTST_FALLING)
        return;

    normal = Vec_Negated(&v->floorNormal);
    g_OnSteep = 0;
    flags = c->statusFlags;
    if (!(flags & CRAFTST_GROUND) || (flags & CRAFTST_FREE_PITCH))
        return;

    long double phase = ((long double)v->speed / c->maxSpeed + 3.0f) * dt + g_LevelShade;
    g_LevelShade = hal_Rounded(phase);
    if (phase > 100000.0f)
        g_LevelShade = -100000.0f;
    f32 bob = 0.0f;
    if (!(c->statusFlags & CRAFTST_TOUCHING) && c->craftType != CRAFT_AAT) {
        long double wave = g_LevelShade;
        __asm__("fsin" : "=t"(wave) : "0"(wave));
        bob = hal_Rounded(wave * 0.1f);
    }
    flags = c->statusFlags;
    if (flags & CRAFTST_WATER)
        bob = 0.0f;
    if (!(grip >= 0.5f))
        bob = 0.0f;

    HalVec3 flat = *vel;
    flat.y = 0.0f;
    u8 uphill = 0;
    if (!g_LevelHasRooms && !(flags & CRAFTST_OUT_OF_BOUNDS) && !(flags & CRAFTST_HELD_BY_ZONE) && normal.y > -0.8f &&
        (long double)flat.z * normal.z + (long double)flat.x * normal.x >= 0.0f)
        uphill = 1;

    long double lift = 0.0f;
    if (!(flags & CRAFTST_FREE_PITCH))
        lift = -((long double)depth * gravity * 0.1f / c->nearGroundHeight);
    f32 rest = hal_Rounded((long double)bob + c->hoverHeight);
    if (!(depth >= rest) && !uphill) {
        long double diff = (long double)depth - rest;
        f32 difff = hal_Rounded(diff);
        long double sign = !(diff >= 0.0) ? -1.0f : 1.0f;
        long double size = __builtin_fabsl(difff);
        if (size > 0.004999999888241291) {
            long double damp = ((long double)v->body.vel.y - ((long double)floor - v->ground)) * sign * c->hoverDamping;
            lift = lift - (damp + (long double)c->hoverSpring * size) * sign;
        }
    }
    if ((flags & CRAFTST_WATER) && lift > 0.0f && lift > 10.0f)
        lift = 10.0f;
    if (!((long double)gravity >= __builtin_fabsl(lift)))
        lift = !(lift >= 0.0f) ? -(long double)gravity : (long double)gravity;
    if (!(dt > 0.05f))
        lift = lift * dt * 20.0f;
    v->body.vel.y = hal_Rounded((long double)v->body.vel.y - lift);

    // On a ceiling-steep slope the craft that runs into it loses grip.
    if (!g_LevelHasRooms && normal.y > -0.95f &&
        !((long double)flat.z * normal.z + (long double)flat.x * normal.x > 0.0f)) {
        HalVec3 t = flat;
        hal_VecNormalize(&t);
        long double k = (-0.75f - (long double)normal.y) * 5.000000000000001;
        if (!(k >= 0.0f))
            k = 0.0f;
        long double dot = (long double)t.z * normal.z + (long double)t.x * normal.x + (long double)t.y * normal.y;
        v->grip = hal_Rounded(1.0f - (1.0f - k) * -dot);
        return;
    }
    v->grip = 1.0f;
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
        return goal - AtMost(goal - speed, c->coastStep) * dt * 20.0f;
    if (!(goal >= speed))
        return AtMost(speed - goal, c->coastStep) * dt * 20.0f + goal;
    return goal;
}

// The throttle of a frame: the speed (rawSpeed without the grip), the velocity and the craft's move, and a
// hard landing.
void __thiscall Players_Accelerate(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if (!(c->statusFlags & CRAFTST_OUT_OF_BOUNDS) && Players_ApplyKnocks(v, dt)) {
        c->statusFlags |= CRAFTST_KNOCKED;
        v->speed = 0.0f;
        v->rawSpeed = 0.0f;
    } else {
        c->statusFlags &= ~(u32)CRAFTST_KNOCKED;
    }

    long double step = (long double)dt * c->throttle * 20.0f;
    f32 stepf = hal_Rounded(step);
    long double goal = step + v->speed;
    u8 coasting = !(c->throttle < 0.0f || c->throttle > 0.0f);
    u32 flags = c->statusFlags;
    if (coasting && (goal < c->cruiseSpeed || goal > c->cruiseSpeed) && !(flags & CRAFTST_OUT_OF_BOUNDS) &&
        !(flags & CRAFTST_FALLING))
        goal = Speed_Toward(c, goal, c->cruiseSpeed, dt);
    if (!(flags & CRAFTST_OUT_OF_BOUNDS) && !(flags & CRAFTST_FALLING)) {
        if (goal > c->maxSpeed)
            goal = c->maxSpeed;
        else if (!(goal >= c->minSpeed))
            goal = c->minSpeed;
    }

    f32 base = hal_Rounded((long double)stepf + v->rawSpeed);
    v->rawSpeed = base;
    if (coasting && (base < c->cruiseSpeed || base > c->cruiseSpeed) && !(flags & CRAFTST_OUT_OF_BOUNDS) &&
        !(flags & CRAFTST_FALLING)) {
        if (base > c->cruiseSpeed)
            v->rawSpeed = hal_Rounded(base - AtMost((long double)base - c->cruiseSpeed, c->coastStep) * dt * 20.0f);
        else if (!(base >= c->cruiseSpeed))
            v->rawSpeed = hal_Rounded(AtMost((long double)c->cruiseSpeed - base, c->coastStep) * dt * 20.0f + base);
    }
    if (!(c->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        if (v->rawSpeed > c->maxSpeed)
            v->rawSpeed = c->maxSpeed;
        else if (!(v->rawSpeed >= c->minSpeed))
            v->rawSpeed = c->minSpeed;
    }
    flags = c->statusFlags;
    if (!(flags & CRAFTST_OUT_OF_BOUNDS) && !(flags & CRAFTST_FALLING) && (flags & CRAFTST_GROUND) &&
        !(v->rawSpeed < 0.0f || v->rawSpeed > 0.0f))
        goal = 0.0f;
    f32 speed = hal_Rounded(goal * v->grip);
    v->speed = speed;

    if (!(c->statusFlags & CRAFTST_FALLING) && !(c->statusFlags & CRAFTST_KNOCKED)) {
        c->move.x = hal_Rounded((long double)speed * v->body.frame.fwd.x + c->move.x);
        if (!(c->statusFlags & CRAFTST_GROUND) || (c->statusFlags & CRAFTST_FREE_PITCH))
            c->move.y = hal_Rounded((long double)speed * v->body.frame.fwd.y + c->move.y);
        c->move.z = hal_Rounded((long double)speed * v->body.frame.fwd.z + c->move.z);

        long double s;
        if (coasting) {
            long double t = (long double)dt + v->coastTime;
            v->coastTime = hal_Rounded(t);
            if (t > 10.0f) {
                s = 1.0f;
                v->coastTime = 10.0f;
            } else {
                s = t * 0.1f;
            }
            if ((long double)c->coastGrip > s)
                s = c->coastGrip;
            v->straightTime = 0.0f;
        } else {
            long double s0 = c->throttleGrip;
            if (v->speed <= c->cruiseSpeed) {
                s0 = 1.0f - (long double)v->speed / c->cruiseSpeed;
                if (!(s0 > c->throttleGrip))
                    s0 = c->throttleGrip;
            }
            long double a = __builtin_fabsl((long double)g_Analog[1]);
            if (a >= 1.0f)
                a = 1.0f;
            long double h = (3.0f - (a + a)) * a * a;
            if (!(h >= 0.3f)) {
                long double t = (long double)dt + v->straightTime;
                v->straightTime = hal_Rounded(t);
                if (t > 20.0f)
                    v->straightTime = 20.0f;
            } else {
                v->straightTime = 0.0f;
            }
            long double r = 1.0f - (long double)v->straightTime * 0.05f;
            v->coastTime = 0.0f;
            s = r * h * (s0 - 0.5f) + 0.5f;
        }

        // `s` is how fast the velocity follows the speed where the craft slides (0x800).
        u8 slides = (c->statusFlags & CRAFTST_SLIDES) && !(c->statusFlags & CRAFTST_OUT_OF_BOUNDS);
        if (slides)
            v->body.vel.x = hal_Rounded(s * c->move.x * dt * 20.0f + v->body.vel.x);
        else
            v->body.vel.x = c->move.x;
        if ((c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_FREE_PITCH))
            v->body.vel.y = hal_Rounded((long double)c->move.y + v->body.vel.y);
        else
            v->body.vel.y = c->move.y;
        if (slides)
            v->body.vel.z = hal_Rounded(s * c->move.z * dt * 20.0f + v->body.vel.z);
        else
            v->body.vel.z = c->move.z;
        // Quirk: flag 0x400 here guards a side push of 0, which never happens.
    }

    u8 landed = 0;
    if (g_HasGround && (c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_WATER) &&
        !(c->statusFlags & CRAFTST_UNDER_BRIDGE)) {
        CollideHit hit;
        long double height = Terrain_SurfaceHeight(&hit, v->body.frame.pos.x, v->body.frame.pos.z);
        if (hit.type == HITTYPE_WATER && (long double)c->hoverHeight + c->hoverHeight > height - v->body.frame.pos.y) {
            DamageMsg msg;
            msg.sourceId = 0xffff;
            msg.ownerId = 0xffff;
            msg.kind = DAMAGE_WATER;
#ifdef RE_ENHANCEMENTS
            msg.damage = (u16)Frame_Count((s32)((long double)c->maxShield * 0.2f / FRAME_RATE), g_FrameSteps);
#else
            msg.damage = (u16)(s32)((long double)dt * c->maxShield * 0.2f);
#endif
            msg.force.x = hal_Rounded((long double)v->body.vel.x * -20.0f);
            msg.force.y = hal_Rounded((long double)v->body.vel.y * -20.0f);
            msg.force.z = hal_Rounded((long double)v->body.vel.z * -20.0f);
            msg.hit = &hit;
            msg.sound = -2;
            msg_SendToList(g_PlayerObjIds[n], MSG_HIT, &msg);
            if (msg.sound >= 0)
                Sfx_PlayAt(v, msg.sound);
            c->statusFlags |= CRAFTST_ON_WATER;
#ifdef RE_ENHANCEMENTS
            const f32 slow = Frame_Factor(0.8f, g_FrameSteps);
            v->body.vel.x = hal_Rounded((long double)v->body.vel.x * slow);
            v->body.vel.y = hal_Rounded((long double)v->body.vel.y * slow);
            v->body.vel.z = hal_Rounded((long double)v->body.vel.z * slow);
#else
            v->body.vel.x = hal_Rounded((long double)v->body.vel.x * 0.8f);
            v->body.vel.y = hal_Rounded((long double)v->body.vel.y * 0.8f);
            v->body.vel.z = hal_Rounded((long double)v->body.vel.z * 0.8f);
#endif
            landed = 1;
        }
    }
    if (!landed)
        c->statusFlags &= ~(u32)CRAFTST_ON_WATER;
    v->turnRate = c->turn;
}
RE_HOOK(0x00494AF0, Players_Accelerate);
