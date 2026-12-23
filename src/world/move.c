// Moving a body through the level: it slides along what it runs into.
#include "re/hook.h"
#include "craft/players.h"
#include "main/model.h"
#include "world/move.h"
#include "world/ground.h"
#include "main/frame_step.h"

#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_Unk_54310c      RE_GLOBAL(0x0054310C, u8)
#define g_Obstacles       RE_GLOBAL(0x005499AC, const u8* P32)    // records of 0x1c bytes, position first
#define g_PlayersObj      ((void*)RE_ADDR(0x0054C558))

RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x004A94F0, u8, __fastcall, World_QueryRoom,
        (u32 room, void* self, const HalVec3* from, const HalVec3* step, f32 radius, WorldHit* hit, u32 mask));

RE_FUNC(0x004A8C40, u8, __fastcall, World_SweepRooms,
        (u32 room, const HalVec3* from, const HalVec3* step, f32 radius, WorldHit* hit, u32 mask));

// The room of an instance.
#define InstRoom(inst) RE_AT((u8*)(inst) + 0xe, u16)

u8 __fastcall World_QueryStep(const ModelInst* inst, void* self, const HalVec3* from, const HalVec3* step, f32 radius,
                              WorldHit* hit, u32 mask)
{
    return World_QueryRoom(InstRoom(inst), self, from, step, radius, hit, mask);
}
RE_HOOK(0x00497800, World_QueryStep);

// Takes k times the part along n out of v. Returns 1 for a normal that points down, 2 for an upright wall, else 4.
u32 __thiscall Vec_Deflect(void* unused, HalVec3* v, const HalVec3* n, f32 k)
{
    (void)unused;
    u32 kind = n->y <= -0.8 ? 1 : n->y == 0.0f ? 2 : 4;
    long double d = (((long double)n->z * v->z + (long double)v->x * n->x) + (long double)v->y * n->y) * k;
    f32 tx = hal_Rounded(n->x * d);
    f32 ty = hal_Rounded(n->y * d);
    long double tz = d * n->z;
    f32 x = hal_Rounded((long double)v->x - tx);
    v->x = x;
    f32 y = hal_Rounded((long double)v->y - ty);
    v->y = y;
    long double z = (long double)v->z - tz;
    v->z = (f32)z;
    if (x > -0.001f && x < 0.001f)
        v->x = 0.0f;
    if (y > -0.001f && y < 0.001f)
        v->y = 0.0f;
    if (z > -0.001f && z < 0.001f)
        v->z = 0.0f;
    return kind;
}
RE_HOOK(0x00497660, Vec_Deflect);

static inline long double Dot(const HalVec3* v, const HalVec3* n)
{
    return ((long double)v->z * n->z + (long double)v->x * n->x) + (long double)v->y * n->y;
}

static inline HalVec3 Added(const HalVec3* a, const HalVec3* b)
{
    return (HalVec3){ hal_Rounded((long double)a->x + b->x), hal_Rounded((long double)a->y + b->y),
                      hal_Rounded((long double)a->z + b->z) };
}

static inline HalVec3 Subtracted(const HalVec3* a, const HalVec3* b)
{
    return (HalVec3){ hal_Rounded((long double)a->x - b->x), hal_Rounded((long double)a->y - b->y),
                      hal_Rounded((long double)a->z - b->z) };
}

// Touching an obstacle: its normal becomes the level direction away from it, and the body steps out.
static inline void PushFromObstacle(HalVec3* at, WorldHit* hit)
{
    const HalVec3* from = (const HalVec3*)(g_Obstacles + hit->object * 0x1c);
    HalVec3 d;
    d.x = hal_Rounded((long double)at->x - from->x);
    long double dz = (long double)at->z - from->z;
    long double inv = 1.0f / __builtin_sqrtl(dz * dz + (long double)d.x * d.x);
    hit->normal.x = hal_Rounded(inv * d.x);
    hit->normal.y = 0.0f;
    hit->normal.z = hal_Rounded(dz * inv);
    long double inv2 = 1.0f / __builtin_sqrtl(((long double)hit->normal.z * hit->normal.z +
                                                (long double)hit->normal.x * hit->normal.x) +
                                               (long double)hit->normal.y * hit->normal.y);
    f32 nx = hal_Rounded(inv2 * hit->normal.x);
    f32 ny = hal_Rounded(hit->normal.y * inv2);
    long double nz = inv2 * hit->normal.z;
    nx = hal_Rounded((long double)nx * 0.1f);
    ny = hal_Rounded((long double)ny * 0.1f);
    nz *= 0.1f;
    at->x = hal_Rounded((long double)nx + at->x);
    at->y = hal_Rounded((long double)ny + at->y);
    at->z = hal_Rounded(nz + at->z);
}

// In a crease between two surfaces: what is left of the velocity runs along it.
static inline void AlongCrease(HalVec3* cur, const HalVec3* a, const HalVec3* b)
{
    long double cx = (long double)b->z * a->y - (long double)b->y * a->z;
    f32 cy = hal_Rounded((long double)b->x * a->z - (long double)b->z * a->x);
    f32 cz = hal_Rounded((long double)b->y * a->x - (long double)b->x * a->y);
    f32 d = hal_Rounded(((long double)cur->z * cz + (long double)cur->y * cy) + (long double)cur->x * cx);
    cur->x = hal_Rounded(cx * d);
    cur->y = hal_Rounded((long double)cy * d);
    cur->z = hal_Rounded((long double)cz * d);
}

// Moves the body by its velocity for dt seconds. Returns 0 if it got stuck; its velocity is then 0.
u8 __fastcall Body_MoveColliding(void* self, ModelInst* inst, ObjBody* body, f32 dt, f32 bounce)
{
    HalVec3* vel = &body->vel;
    if (((long double)vel->x * vel->x + (long double)vel->y * vel->y) + (long double)vel->z * vel->z < 0.0001f)
        return 1;
    HalVec3 cur = *vel;         // what is left of the velocity
    HalVec3 base = *vel;        // what the next contact deflects
    HalVec3 v = { 0.0f, 0.0f, 0.0f };
    const f32* sphere = Model_GetBoundingSphere(inst);
    f32 radius = sphere[3];
    HalVec3 at = { sphere[0], sphere[1], sphere[2] };
    HalVec3 offset = { hal_Rounded((long double)body->frame.pos.x - at.x),
                       hal_Rounded((long double)body->frame.pos.y - at.y),
                       hal_Rounded((long double)body->frame.pos.z - at.z) };
    f32 left = dt;
    HalVec3 normals[5];
    u32 count = 0;
    u32 stuck = 0;

    for (u32 iter = 0; iter < 4; iter++) {
        HalVec3 step;
        step.x = hal_Rounded((long double)cur.x * left);
        step.y = hal_Rounded((long double)cur.y * left);
        long double sz = (long double)cur.z * left;
        step.z = hal_Rounded(sz);
#ifdef RE_ENHANCEMENTS
        if ((sz * step.z + (long double)step.y * step.y) + (long double)step.x * step.x <
            1e-06f * g_FrameSteps * g_FrameSteps)
#else
        if ((sz * step.z + (long double)step.y * step.y) + (long double)step.x * step.x < 1e-06f)
#endif
            break;
        HalVec3 next = Added(&step, &at);
        if (g_Unk_54310c) {
            HalVec3 lo, hi, half;
            Level_GetBounds(&lo, &hi, &half);
            if (at.x < lo.x || at.z < lo.z || at.x > hi.x || at.z > hi.z) {
                body->frame.pos = Added(&offset, &next);
                break;
            }
        }
        WorldHit hit;
        if (!World_QueryStep(inst, self, &at, &step, radius, &hit, 0xff)) {
            if (g_LevelHasRooms)
                World_TrackRoom(InstRoom(inst), &at, &next, &InstRoom(inst), 0, 0, 1);
            *vel = cur;
            body->frame.pos = Added(&offset, &next);
            break;
        }
        if (hit.t > 0.0f) {
            HalVec3 old = at;
            step.x = hal_Rounded((long double)step.x * hit.t);
            step.y = hal_Rounded((long double)step.y * hit.t);
            step.z = hal_Rounded((long double)step.z * hit.t);
            at = Added(&step, &at);
            HalVec3 moved = at;
            count = 0;
            if (g_LevelHasRooms)
                World_TrackRoom(InstRoom(inst), &old, &moved, &InstRoom(inst), 0, 0, 1);
            base = cur;
        }
        if (!g_LevelHasRooms && g_Unk_54310c && hit.t == 0.0f)
            PushFromObstacle(&at, &hit);
        if (count >= 4)
            goto blocked;
        left = hal_Rounded((long double)left - (long double)hit.t * left);
        normals[count++] = hit.normal;

        u32 i;
        for (i = 0; i < count; i++) {
            v = base;
            if (((long double)base.z * normals[i].z + (long double)base.y * normals[i].y) +
                    (long double)base.x * normals[i].x < 0.0f) {
                Vec_Deflect(g_PlayersObj, &v, &normals[i], bounce);
                v.x = hal_Rounded((long double)v.x * 0.8f);
                v.y = hal_Rounded((long double)v.y * 0.8f);
                v.z = hal_Rounded((long double)v.z * 0.8f);
            }
            u32 j;
            for (j = 0; j < count; j++)
                if (j != i && Dot(&v, &normals[j]) < 0.0f)
                    break;
            if (j == count)
                break;
        }
        if (i != count) {
            cur = v;
            base = v;
        } else {
            if (count != 2)
                goto blocked;
            AlongCrease(&cur, &normals[0], &normals[1]);
        }
        continue;
    blocked:
        stuck = 3;
        body->frame.pos = Added(&offset, &at);
        *vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        break;
    }
    return stuck == 0;
}
RE_HOOK(0x0049A2A0, Body_MoveColliding);

// The same for a point with a radius that is no model, `room` its room. Without the slowing down; it stops instead of
// turning back. Returns 1 if nothing was touched.
u8 __fastcall Point_MoveColliding(ObjBody* body, u16* room, f32 dt, f32 radius, f32 bounce)
{
    HalVec3* vel = &body->vel;
    if (((long double)vel->x * vel->x + (long double)vel->y * vel->y) + (long double)vel->z * vel->z < 0.0001f)
        return 1;
    HalVec3 cur = *vel, base = *vel;
    const HalVec3 first = *vel;
    HalVec3 v = { 0.0f, 0.0f, 0.0f };
    HalVec3 at = body->frame.pos;
    f32 left = dt;
    HalVec3 normals[5];
    u32 count = 0;
    u32 touched = 0;

    for (u32 iter = 0; iter < 4; iter++) {
        HalVec3 step;
        step.x = hal_Rounded((long double)cur.x * left);
        step.y = hal_Rounded((long double)cur.y * left);
        long double sz = (long double)cur.z * left;
        step.z = hal_Rounded(sz);
#ifdef RE_ENHANCEMENTS
        if ((sz * step.z + (long double)step.y * step.y) + (long double)step.x * step.x <
            1e-06f * g_FrameSteps * g_FrameSteps)
#else
        if ((sz * step.z + (long double)step.y * step.y) + (long double)step.x * step.x < 1e-06f)
#endif
            break;
        HalVec3 next = Added(&step, &at);
        if (g_Unk_54310c) {
            HalVec3 lo, hi, half;
            Level_GetBounds(&lo, &hi, &half);
            if (at.x < lo.x || at.z < lo.z || at.x > hi.x || at.z > hi.z) {
                body->frame.pos = next;
                break;
            }
        }
        WorldHit hit;
        u8 found = g_LevelHasRooms ? World_SweepRooms(*room, &at, &step, radius, &hit, 0xff)
                                   : Ground_Sweep(&at, &step, radius, &hit, 0xff);
        if (!found) {
            if (g_LevelHasRooms)
                World_TrackRoom(*room, &at, &next, room, 0, 0, 1);
            body->frame.pos = next;
            *vel = cur;
            break;
        }
        if (hit.t > 0.0f) {
            HalVec3 old = at;
            step.x = hal_Rounded((long double)step.x * hit.t);
            step.y = hal_Rounded((long double)step.y * hit.t);
            step.z = hal_Rounded((long double)step.z * hit.t);
            at = Added(&step, &at);
            HalVec3 moved = at;
            count = 0;
            if (g_LevelHasRooms)
                World_TrackRoom(*room, &old, &moved, room, 0, 0, 1);
            base = cur;
        }
        if (!g_LevelHasRooms && g_Unk_54310c && hit.t == 0.0f)
            PushFromObstacle(&at, &hit);
        if (count >= 4)
            goto blocked;
        left = hal_Rounded((long double)left - (long double)hit.t * left);
        normals[count++] = hit.normal;

        u32 i;
        for (i = 0; i < count; i++) {
            v = base;
            if (((long double)base.z * normals[i].z + (long double)base.y * normals[i].y) +
                    (long double)base.x * normals[i].x < 0.0f)
                touched |= Vec_Deflect(g_PlayersObj, &v, &normals[i], bounce);
            u32 j;
            for (j = 0; j < count; j++)
                if (j != i && Dot(&v, &normals[j]) < 0.0f)
                    break;
            if (j == count)
                break;
        }
        if (i != count) {
            cur = v;
            base = v;
        } else {
            if (count != 2)
                goto blocked;
            AlongCrease(&cur, &normals[0], &normals[1]);
        }
        if (((long double)first.z * cur.z + (long double)first.y * cur.y) + (long double)first.x * cur.x < 0.0f)
            goto blocked;
        continue;
    blocked:
        body->frame.pos = at;
        *vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        touched = 3;
        break;
    }
    return touched == 0;
}
RE_HOOK(0x0049AD80, Point_MoveColliding);

// Where the segment from `from` to `to` enters the sphere. A start inside counts at once, with t 0.
// Quirk: the length of the way to the point is compared with the squared length of the segment.
u8 __fastcall Segment_HitSphere(const HalVec3* from, const HalVec3* center, f32 radius, const HalVec3* to,
                                SphereHit* out)
{
    HalVec3 d = Subtracted(from, center);
    long double d2 = (((long double)from->z - center->z) * d.z + (long double)d.y * d.y) + (long double)d.x * d.x;
    f32 dist2 = hal_Rounded(d2);
    f32 r2 = hal_Rounded((long double)radius * radius);
    if (d2 <= r2) {
        if (out != NULL) {
            out->point = *from;
            out->unk_20 = 0.0f;
            out->t = 0.0f;
            out->normal = d;
            hal_VecNormalize(&out->normal);
        }
        return 1;
    }
    HalVec3 e = Subtracted(to, from);
    long double e2x = (((long double)to->z - from->z) * e.z + (long double)e.y * e.y) + (long double)e.x * e.x;
    f32 e2 = hal_Rounded(e2x);
    if ((long double)dist2 - r2 > e2x)
        return 0;
    long double fz = (long double)from->z - center->z;
    f32 fy = hal_Rounded((long double)from->y - center->y);
    long double fx = (long double)from->x - center->x;
    f32 fxs = hal_Rounded(fx);
    long double bx = (fx * e.x + (long double)fy * e.y) + fz * e.z;
    f32 b = hal_Rounded(bx + bx);
    long double disc = (long double)b * b -
                       (((long double)fy * fy + (long double)fxs * fxs) + fz * fz - r2) * e2 * 4.0f;
    if (disc < 0.0f)
        return 0;
    long double s = __builtin_sqrtl(disc);
    long double den = (long double)e2 + e2;
    f32 t = hal_Rounded((s - b) / den);
    long double t2 = (-(long double)b - s) / den;
    if (t2 > 0.0f && t2 < t)
        t = hal_Rounded(t2);
    if (t < 0.0f)
        return 0;
    long double vx = (long double)t * e.x, vy = (long double)t * e.y, vz = (long double)t * e.z;
    HalVec3 p = { hal_Rounded(from->x + vx), hal_Rounded(from->y + vy), hal_Rounded(from->z + vz) };
    f32 len = hal_Rounded(__builtin_sqrtl((vz * vz + vy * vy) + vx * vx));
    if (len > e2)
        return 0;
    if (out != NULL) {
        out->point = p;
        out->t = t;
        out->unk_20 = hal_Rounded(__builtin_sqrtl(len));
        out->normal = Subtracted(&p, center);
        hal_VecNormalize(&out->normal);
    }
    return 1;
}
RE_HOOK(0x0049C330, Segment_HitSphere);
