// Player craft motion outside the pilot's control, the craft's colour in the level and its sweep against it.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/frame.h"
#include "main/light_set.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_Cheats         RE_GLOBAL(0x00543074, u32)
#define g_LevelShade     RE_ARRAY(0x0052BB00, f32)            // ambient brightness by level

RE_FUNC(0x00496C70, void, __fastcall, RoomRecord_AddColours, (u32 room, u8* rgb));
RE_FUNC(0x004A94F0, u8, __fastcall, World_SweepRoomsSkip,
        (u32 room, u32 skipId, const HalVec3* from, const HalVec3* step, f32 radius, CollideHit* hit, u32 mask));

void __thiscall Players_Follow(Players* p, u32 n, const HalVec3* lead, f32 dt);
u8 __thiscall Players_ApplyKnocks(CraftObj* v, f32 dt);
void __thiscall Players_Tint(Players* p, u32 n, f32 dt);
u8 __fastcall Craft_Sweep(CraftVars* c, const HalVec3* from, const HalVec3* step, CollideHit* hit, u32 mask);

// Flies craft n after a leader: `lead` is its position and its direction. A leader that is far away is aimed at
// ahead of where it is.
void __thiscall Players_Follow(Players* p, u32 n, const HalVec3* lead, f32 dt)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = (n < 2 ? p->craft[n] : NULL)->obj;
    HalVec3 frame[3];    // position, forward, up
    frame[0] = lead[0];
    HalVec3* dir = &frame[1];
    *dir = lead[0];
    dir->x = hal_Rounded((long double)dir->x - v->body.frame.pos.x);
    dir->y = hal_Rounded((long double)dir->y - v->body.frame.pos.y);
    dir->z = hal_Rounded((long double)dir->z - v->body.frame.pos.z);
    long double len = hal_VecNormalize(dir);
    f32 dist = hal_Rounded(len);
    if (len > 50.0f) {
        long double half = (long double)dist * 0.5f;
        frame[0].x = hal_Rounded(half * lead[1].x + frame[0].x);
        frame[0].y = hal_Rounded(half * lead[1].y + frame[0].y);
        frame[0].z = hal_Rounded(half * lead[1].z + frame[0].z);
        *dir = frame[0];
        dir->x = hal_Rounded((long double)dir->x - v->body.frame.pos.x);
        dir->y = hal_Rounded((long double)dir->y - v->body.frame.pos.y);
        dir->z = hal_Rounded((long double)dir->z - v->body.frame.pos.z);
        dist = (f32)hal_VecNormalize(dir);
    }

    HalVec3 right;
    frame[2] = (HalVec3){ 0.0f, 1.0f, 0.0f };
    hal_VecCross(&right, &frame[2], dir);
    hal_VecCross(&frame[2], dir, &right);
    HalMatrix m;
    HalQuat goal, turned;
    Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
    hal_QuatFromMtx(&m, &goal);
    f32* q = &v->quat.w;
    f32 dot = hal_Rounded((long double)goal.z * q[3] + (long double)goal.y * q[2] + (long double)goal.w * q[0] +
                          (long double)goal.x * q[1]);
    long double angle = Math_Acos(dot) * 57.29578f;
    f32 whole = hal_Rounded(angle);
    if (__builtin_fabsl(angle) > 1.0) {
        long double k = (long double)dt * 6.0f;
        if (k > 1.0f)
            k = 1.0f;
        long double step = k * whole;
        f32 t = 1.0f;
        if (__builtin_fabsl(step) > 9.999999747378752e-05) {
            long double part = step / whole;
            t = hal_Rounded(part);
            if (part > 1.0f)
                t = 1.0f;
        }
        hal_QuatSlerp((const HalQuat*)q, &goal, t, &turned);
        *(HalQuat*)q = turned;
        Craft_ApplyQuat(v, &m, (long double)q[1] * q[1] + (long double)q[2] * q[2] + (long double)q[3] * q[3] +
                               (long double)q[0] * q[0]);
    }

    long double speed = (long double)dist / 100.0f;
    if (speed > 1.0f)
        speed = 1.0f;
    speed *= 10.0f;
    if (!(speed >= v->speed)) {
        long double slower = v->speed - (long double)dt * c->unk_90 * 4.0f;
        v->speed = hal_Rounded(slower);
        if (!(slower >= 0.0f))
            v->speed = 0.0f;
    } else if (speed > v->speed) {
        v->speed = hal_Rounded((long double)dt * c->unk_88 * 4.0f + v->speed);
    }
    if (v->speed > 0.0f) {
        long double step = (long double)dt * v->speed;
        v->body.frame.pos.x = hal_Rounded(step * v->body.frame.fwd.x + v->body.frame.pos.x);
        v->body.frame.pos.y = hal_Rounded(step * v->body.frame.fwd.y + v->body.frame.pos.y);
        v->body.frame.pos.z = hal_Rounded(step * v->body.frame.fwd.z + v->body.frame.pos.z);
    }
}
RE_HOOK(0x00492E40, Players_Follow);

// Turns and moves a craft by the five knocks: a vector, the time it still runs, a flag for one that
// acts once and a flag for one that also spins the craft. Returns 1 when any did something.
u8 __thiscall Players_ApplyKnocks(CraftObj* v, f32 dt)
{
    u8 any = 0;
    for (s32 i = 0; i < 5; i++) {
        CraftKnock* k = &v->knocks[i];
        HalVec3* push = &k->push;
        if (!(k->time > 0.0f) && !k->once)
            continue;
        any = 1;
        if (!k->once) {
            v->body.vel.x = hal_Rounded((long double)dt * push->x + v->body.vel.x);
            v->body.vel.y = hal_Rounded((long double)dt * push->y + v->body.vel.y);
            v->body.vel.z = hal_Rounded((long double)dt * push->z + v->body.vel.z);
            continue;
        }
        v->body.vel.x = hal_Rounded((long double)v->body.vel.x + push->x);
        v->body.vel.y = hal_Rounded((long double)push->y + v->body.vel.y);
        v->body.vel.z = hal_Rounded((long double)v->body.vel.z + push->z);
        if (k->spins) {
            long double strength = __builtin_sqrtl((long double)push->x * push->x + (long double)push->y * push->y +
                                                   (long double)push->z * push->z) *
                                   0.033333335f;
            if (strength > 1.0f)
                strength = 1.0f;
            long double side = (long double)v->right.z * push->z + (long double)v->right.y * push->y +
                               (long double)v->right.x * push->x;
            f32 angle = hal_Rounded(strength * (!(side >= 0.0f) ? -30.0f : 30.0f));
#ifdef RE_ENHANCEMENTS
            angle = hal_Rounded((long double)angle * 20.0f / FRAME_RATE);      // once, not in every frame
#else
            if (!(dt >= 20.0f))
                angle = hal_Rounded((long double)angle * dt * 20.0f);
#endif
            HalQuat about, turned;
            HalMatrix m;
            HalQuat* q = &v->quat;
            hal_QuatFromAxisAngle(&about, &v->body.frame.fwd, angle);
            hal_QuatMul(&about, q, &turned);
            *q = turned;
            Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
        }
        k->once = 0;
        *push = (HalVec3){ 0.0f, 0.0f, 0.0f };
    }
    return any;
}
RE_HOOK(0x004968B0, Players_ApplyKnocks);

// One channel of the craft's colour on its way from *cur to `goal`.
static inline u8 Tint_Step(f32* cur, f32 goal, long double k)
{
    if (!(goal < *cur || goal > *cur))
        return 0;
    long double diff = (long double)goal - *cur;
    long double size = __builtin_fabsl(diff);
    if (!(size > 0.009999999776482582)) {
        *cur = goal;
        return 0;
    }
    if (size > 1.5)
        diff = (diff < 0.0f ? -1.0f : 1.0f) * 1.5f;
    *cur = hal_Rounded(diff * k + *cur);
    return 1;
}

static inline long double AtMostOne(long double x)
{
    return x > 1.0f ? 1.0f : x;
}

// Lights the craft with the colour of where it is (roomColor follows it), and draws the levels without rooms with
// that colour scaled up.
void __thiscall Players_Tint(Players* p, u32 n, f32 dt)
{
    CraftObj* v = p->craft[n]->obj;
    u8 rgb[4];
    if (g_LevelHasRooms) {
        RoomRecord_AddColours(v->inst->unk_0e, rgb);
    } else {
        u8 shade = 0x40;
        if (g_HasGround)
            shade = (u8)(s32)((long double)g_LevelShade[g_StartLevel] * 255.0f);
        rgb[0] = rgb[1] = rgb[2] = shade;
    }
    if (g_Cheats & 0x1000) {
        long double red = (s32)rgb[0];
        long double x = red * 0.50612247f;
        if (x > 255.0f)
            x = 255.0f;
        rgb[1] = (u8)(s32)x;
        x = red * 1.0040816f;
        if (x > 255.0f)
            x = 255.0f;
        rgb[2] = (u8)(s32)x;
    }

    f32 goal[3];
    f32 scale = g_LevelHasRooms ? 0.003921569f : 0.002745098f;
    for (s32 i = 0; i < 3; i++)
        goal[i] = hal_Rounded((long double)(s32)rgb[i] * scale);

    long double k = AtMostOne((long double)dt * 4.0f);
    f32* cur = &v->roomColor.x;
    u8 changed = 0;
    for (s32 i = 0; i < 3; i++)
        changed |= Tint_Step(&cur[i], goal[i], k);

    Craft_UpdateLighting(dt);
    if (g_LevelHasRooms || !changed)
        return;

    HalVec3 kept = v->roomColor;
    v->lights[1].color = v->roomColor;
    if (!g_LevelHasRooms) {
        if (!g_HasGround) {
            v->lights[0].color = (HalVec3){ 1.0f, 1.0f, 1.0f };
            if (g_Cheats & 0x1000) {
                v->lights[0].color.y = 0.50612247f;
                v->lights[0].color.z = (f32)AtMostOne(1.0040816f);
            }
        } else {
            long double red = AtMostOne((long double)v->roomColor.x * 4.0f);
            v->lights[0].color.x = hal_Rounded(red);
            v->lights[0].color.y = (f32)AtMostOne((long double)v->roomColor.y * 4.0f);
            v->lights[0].color.z = (f32)AtMostOne((long double)v->roomColor.z * 4.0f);
            if (g_Cheats & 0x1000) {
                v->lights[0].color.y = (f32)AtMostOne(red * 0.50612247f);
                v->lights[0].color.z = (f32)AtMostOne(red * 1.0040816f);
            }
        }
    }
    v->roomColor = kept;
}
RE_HOOK(0x00497090, Players_Tint);

// Sweeps a craft along `step`. A craft with several contact spheres takes the nearest hit of them, and one with a
// single sphere sweeps from `from`. Returns 1 on a hit.
u8 __fastcall Craft_Sweep(CraftVars* c, const HalVec3* from, const HalVec3* step, CollideHit* hit, u32 mask)
{
    CraftObj* v = c->obj;
    if (c->numMounts == 1) {
        if (g_LevelHasRooms && (c->unk_120 & CRAFTST_GROUND)) {
            if (World_SweepRoomsSkip(v->inst->unk_0e, v->id, from, step,
                                     c->mountWeight[0], hit, mask))
                return 1;
            return World_SweepRoomsSkip(v->inst->unk_0e, v->id, from, step, 0.2f, hit,
                                        0x23f);
        }
        return World_SweepRoomsSkip(v->inst->unk_0e, v->id, from, step,
                                    c->mountWeight[0], hit, mask);
    }

    f32 best = 1000.0f;
    HalMatrix m;
    Frame_ToMatrix(&m, &v->body.frame, 1.0f);
    CollideHit one, nearest;
    for (u32 i = 0; i < (u32)c->numMounts; i++) {
        HalVec3 at;
        hal_MtxTransformPoint(&m, &c->mount[i], &at);
        if (!World_SweepRoomsSkip(v->inst->unk_0e, v->id, &at, step, c->mountWeight[i],
                                  &one, mask))
            continue;
        if (!(one.t < 0.0f || one.t > 0.0f)) {
            *hit = one;
            return 1;
        }
        if (!(one.t >= best)) {
            best = one.t;
            nearest = one;
        }
    }
    if (best < 1000.0f || best > 1000.0f) {
        *hit = nearest;
        return 1;
    }
    return 0;
}
RE_HOOK(0x00497840, Craft_Sweep);
