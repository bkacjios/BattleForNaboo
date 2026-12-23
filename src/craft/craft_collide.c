// The collision of a player craft with the level: up to four steps of sweeping the craft along its velocity, the
// damage and knocks of what it hits, and sliding along one or two surfaces.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/model.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "ai/ai.h"
#include "ai/static_local.h"
#include "world/move.h"
#include "sound/sound.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_OnSteep        RE_GLOBAL(0x0054CA54, u8)
#define g_Analog         RE_ARRAY(0x0055D888, f32)     // [9]
#define g_PlayerObjIds   RE_ARRAY(0x0054C708, u32)

RE_FUNC(0x0045A240, void, __fastcall, Scenery_Damage, (void* msg));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x00493AD0, u8, __fastcall, Craft_ProbeGround, (const u8* v, const HalVec3* dir, HalVec3* out));
RE_FUNC(0x00497840, u8, __fastcall, Craft_Sweep,
        (CraftVars* c, const HalVec3* from, const HalVec3* step, WorldHit* hit, u32 mask));
RE_FUNC(0x004A8830, u8, __fastcall, World_CrushObjects, (u16 room, ObjId id, const HalVec3* pos, f32 radius));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));

typedef struct CollideMsg {
    u32 from, to;
    u16 kind;
    u16 damage;
    HalVec3 push;
    const WorldHit* P32 hit;
    s32 sound;                  // set by the receiver, below 0 for none
} CollideMsg;

u8 __thiscall Players_Collide(Players* p, u32 n, f32 dt);

#define HIT_ID(h)     RE_AT((u8*)&(h) + 0x30, u32)    // the object that was hit, 0xffff = none
#define HIT_HEIGHT(h) RE_AT((u8*)&(h) + 0x24, f32)

static inline HalVec3 Vec_Times(const HalVec3* v, f32 k)
{
    return (HalVec3){ hal_Rounded((long double)v->x * k), hal_Rounded((long double)v->y * k),
                      hal_Rounded((long double)v->z * k) };
}

static inline void Vec_AddTo(HalVec3* v, const HalVec3* add)
{
    v->x = hal_Rounded((long double)v->x + add->x);
    v->y = hal_Rounded((long double)v->y + add->y);
    v->z = hal_Rounded((long double)v->z + add->z);
}

static inline long double Vec_Length(const HalVec3* v)
{
    return __builtin_sqrtl((long double)v->x * v->x + (long double)v->z * v->z + (long double)v->y * v->y);
}

static inline u16* Craft_Room(u8* v)
{
    return (u16*)(RE_AT(v + 0x30, u8* P32) + 0xe);
}

// Sends `msg` and plays the sound the receiver chose.
static inline void Collide_Send(ObjId to, CollideMsg* msg, const void* at)
{
    msg_SendToList(to, 5, msg);
    if (msg->sound >= 0)
        Sfx_PlayAt(at, msg->sound);
}

static inline u8 Craft_IsDying(const CraftVars* c)
{
    return (c->unk_120 & 0x100000) || (c->unk_120 & 0x80000);
}

// The craft has flown into an object with a body (hit type 4): damages both, and throws the object off.
// Returns 0 when the object is destroyed by it.
static u8 Craft_Ram(Players* p, u32 n, CraftVars* c, u8* v, const HalVec3* vel, WorldHit* hit)
{
    u32 id = HIT_ID(*hit);
    VU(0x42c) = id;
    u8* obj = (u8*)Obj_Get(id);
    HalVec3 dir = *vel;
    hal_VecNormalize(&dir);

    CollideMsg msg;
    msg.from = 0xffff;
    msg.to = p->objId[n];
    msg.kind = 0xe;
    long double head = (long double)dir.x * hit->normal.x + (long double)dir.z * hit->normal.z +
                       (long double)dir.y * hit->normal.y;
    msg.damage = (u16)(s32)(!(head >= -0.85f) ? head * -1.0f : 0.0f);
    msg.push = Vec_Times((const HalVec3*)(v + 0x24), 20.0f);
    msg.hit = hit;
    msg.sound = -2;

    const u8* body = RE_AT(obj + 8, const u8* P32);
    const f32* moving = (const f32*)(body + 0x24);
    if (!(moving[0] < 0.0f || moving[0] > 0.0f) && !(moving[1] < 0.0f || moving[1] > 0.0f) &&
        !(moving[2] < 0.0f || moving[2] > 0.0f)) {
        msg.damage = 0;
    } else if (RE_AT(obj + 0x10, void* P32)) {
        const HalVec3* nrm = &hit->normal;
        long double s = (long double)nrm->z * moving[2] + (long double)nrm->y * moving[1] +
                        (long double)nrm->x * moving[0];
        f32 sf = hal_Rounded(s);
        if (s > 0.0f && !((long double)vel->x * nrm->x + (long double)nrm->y * vel->y +
                              (long double)vel->z * nrm->z >=
                          0.0f)) {
            HalVec3 off = Vec_Times(nrm, sf);
            for (s32 i = 0; i < 5; i++) {
                u8* k = v + 0x3b4 + i * 0x14;
                if (RE_AT(k + 0xc, f32) > 0.0f || k[0x10])
                    continue;
                k[0x10] = 1;
                RE_AT(k, HalVec3) = off;
                RE_AT(k + 0xc, f32) = 0.1f;
                k[0x11] = 1;
                break;
            }
        }
    }
    Collide_Send(HIT_ID(*hit), &msg, &hit->pos);

    if (c->unk_120 & 4) {
        if (msg.damage < 10)
            msg.damage = 10;
    } else {
        u16 taken = msg.damage;
        msg.damage = 5;
        if ((s32)taken <= 5)
            msg.damage = taken;
        if (g_LevelHasRooms)
            msg.damage = 0;
    }
    msg.to = HIT_ID(*hit);
    msg.sound = -2;
    Collide_Send(p->objId[n], &msg, &hit->pos);

    void* ai = RE_AT(obj + 0x10, void* P32);
    return !(ai && Ai_GetHealth((AiRec*)ai) <= 0);
}

// The damage of running into a surface of the level.
static void Craft_Scrape(u32 n, CraftVars* c, const HalVec3* vel, WorldHit* hit, u16 damage)
{
    CollideMsg msg;
    msg.from = 0xffff;
    msg.to = hit->object;
    msg.kind = 0x10;
    msg.damage = damage;
    if (hit->unk_00 == 1 && (c->unk_120 & 0x100))
        msg.damage = (u16)(s32)((long double)(s32)damage * 0.05f);
    msg.push = Vec_Times(vel, -20.0f);
    msg.hit = hit;
    msg.sound = -2;
    Collide_Send(g_PlayerObjIds[n], &msg, &hit->pos);
}

// Tells the static object that was hit (once) from the other side.
static void Craft_PushStatic(u8* v, CollideMsg* msg, WorldHit* hit)
{
    msg->push = Vec_Times(&msg->push, -1.0f);
    msg->to = VU(0x2f8);
    VU(0x430) = hit->object;
    msg->kind = 0xe;
    Scenery_Damage(msg);
    msg->sound = -2;
}

u8 __thiscall Players_Collide(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    u32 bits = 0;
    const HalVec3 start = V3(0x24);
    HalVec3 vel = V3(0x24);             // the velocity left to move with
    HalVec3 moved = vel;                // the velocity that the surfaces are tested against
    HalVec3 slid = { 0.0f, 0.0f, 0.0f };
    HalVec3 pos = V3(0);
    f32 rest = dt;
    u32 planes = 0;
    HalVec3 plane[4];
    WorldHit hit;
    __builtin_memset(&hit, 0, sizeof hit);
    Model_GetBoundingSphere(RE_AT(v + 0x30, ModelInst* P32));
    c->unk_120 &= ~0x40000u;

    u32 iter = 0;
    while (iter < 4) {
        HalVec3 step = Vec_Times(&vel, rest);
#ifdef RE_ENHANCEMENTS
        if (!((long double)step.x * step.x + (long double)step.z * step.z + (long double)step.y * step.y >=
              1e-06f * g_FrameSteps * g_FrameSteps)) {
#else
        if (!((long double)step.x * step.x + (long double)step.z * step.z + (long double)step.y * step.y >=
              1e-06f)) {
#endif
            V3(0x24) = (HalVec3){ 0.0f, 0.0f, 0.0f };
            World_CrushObjects(*Craft_Room(v), p->objId[n], (const HalVec3*)v, 2.0f);
            goto done;
        }
        HalVec3 end = pos;
        end.x = hal_Rounded((long double)step.x + end.x);
        end.y = hal_Rounded((long double)step.y + end.y);
        end.z = hal_Rounded((long double)step.z + end.z);
        if (!g_LevelHasRooms && (c->unk_120 & 0x10000))
            goto free_move;

        if (g_HasGround) {
            HalVec3 lo, hi, half;
            Level_GetBounds(&lo, &hi, &half);
            if (!(pos.x >= lo.x) || !(pos.z >= lo.z) || pos.x > hi.x || pos.z > hi.z) {
                V3(0) = end;
                goto done;
            }
        }

        if (!Craft_Sweep(c, &pos, &step, &hit, g_LevelHasRooms && (c->unk_120 & 4) ? 0xff : 0x1ff)) {
            g_OnSteep = 0;
            u8 found = 0;
            if (g_HasGround && (c->unk_120 & 8) && !(c->unk_120 & 0x100) && !(c->unk_120 & 0x40000000)) {
                WorldHit ground;
                f32 height = hal_Rounded(Terrain_Height2(&ground, end.x, end.z));
                HalVec3 normal = Vec_Times(&ground.normal, -1.0f);
                if (ground.unk_00 == 1 && normal.y >= 0.8f &&
                    (long double)c->unk_F4 + c->unk_F4 > (long double)height - pos.y) {
                    normal.y = 0.0f;
                    if (!(__builtin_fabsl((long double)normal.x) < 9.999999747378752e-06 &&
                          __builtin_fabsl((long double)normal.z) < 9.999999747378752e-06)) {
                        hal_VecNormalize(&normal);
                        if (!((long double)vel.x * normal.x + (long double)vel.y * normal.y +
                                  (long double)vel.z * normal.z >=
                              0.0f)) {
                            hit.normal = normal;
                            found = 1;
                        }
                    }
                }
            } else {
                if (!(c->unk_120 & 0x100))
                    goto free_track;
                if (Craft_ProbeGround(v, &vel, &hit.normal) &&
                    (long double)vel.x * hit.normal.x + (long double)hit.normal.y * vel.y +
                            (long double)vel.z * hit.normal.z >
                        0.0f) {
                    hit.normal = Vec_Times(&hit.normal, -1.0f);
                    g_OnSteep = 1;
                    found = 1;
                }
            }
            if (found) {
                // A floor too steep or an edge of the ground, as a wall.
                HIT_ID(hit) = 0xffff;
                hit.t = 0.0f;
                hit.pos = V3(0);
                hit.dist = 0.0f;
                hit.unk_00 = 1;
                g_OnSteep = 1;
                if (!(vel.y >= 0.0f))
                    vel.y = 0.0f;
            } else if (!g_OnSteep) {
                goto free_track;
            }
        }

        if (g_LevelHasRooms && hit.unk_00 == 1 && !(__builtin_fabsl((long double)hit.normal.y) >= 0.9) &&
            (hit.t < 0.0f || hit.t > 0.0f)) {
            hit.normal.y = 0.0f;
            hal_VecNormalize(&hit.normal);
        }
        if ((c->unk_120 & 0x100) && hit.normal.y > 0.0f && (hit.t < 0.0f || hit.t > 0.0f) &&
            __builtin_fabsl((long double)hit.normal.x) > 9.999999747378752e-05 &&
            __builtin_fabsl((long double)hit.normal.z) > 9.999999747378752e-05) {
            hit.normal.y = 0.0f;
            hal_VecNormalize(&hit.normal);
            if (!(vel.y >= 0.0f))
                vel.y = 0.0f;
        }
        if (HIT_ID(hit) != 0xffff && hit.unk_00 == 4 && HIT_ID(hit) != VU(0x42c)) {
            if (!Craft_Ram(p, n, c, v, &vel, &hit))
                goto next;
        }

        if (!g_LevelHasRooms && !g_HasGround) {
            if (hit.unk_00 == 2 || (hit.unk_00 == 4 && !((long double)c->mountWeight[0] * 10.0f >= HIT_HEIGHT(hit)))) {
                CollideMsg msg;
                msg.from = 0xffff;
                msg.to = hit.object;
                msg.kind = 0x10;
                msg.damage = 0xffff;
                msg.push = Vec_Times((const HalVec3*)(v + 0x24), -20.0f);
                msg.hit = &hit;
                msg.sound = -2;
                Collide_Send(g_PlayerObjIds[n], &msg, v);
                if (Craft_IsDying(c)) {
                    V3(0) = pos;
                    V3(0x24) = (HalVec3){ 0.0f, 0.0f, 0.0f };
                    goto done;
                }
                if (g_LevelHasRooms)
                    goto rooms_hit;
                if (g_HasGround)
                    goto ground_hit;
            }
        } else if (!g_LevelHasRooms) {
        ground_hit:
            if (!(hit.t < 0.0f || hit.t > 0.0f) && hit.unk_00 == 2) {
                const HalVec3* thing = (const HalVec3*)((const u8*)g_StaticTable + 0x1c * (u32)hit.object);
                HalVec3 below = { pos.x, hal_Rounded((long double)pos.y - 0.5f), pos.z };
                WorldHit under;
                if (!World_QueryStep(RE_AT(v + 0x30, ModelInst* P32), (void*)p->objId[n], &below, &step, 2.0f, &under,
                                     0x1ff)) {
                    V3(0) = below;
                    Vec_AddTo((HalVec3*)v, &step);
                    V3(0x24) = vel;
                    goto done;
                }
                // Around the object, seen from above.
                hit.normal = pos;
                hit.normal.x = hal_Rounded((long double)hit.normal.x - thing->x);
                long double dz = (long double)hit.normal.z - thing->z;
                hit.normal.y = 0.0f;
                long double inv = 1.0f / __builtin_sqrtl(dz * dz + (long double)hit.normal.x * hit.normal.x);
                hit.normal.x = hal_Rounded(inv * hit.normal.x);
                hit.normal.z = hal_Rounded(inv * dz);
                if ((long double)hal_VecDot(&hit.normal, &vel) > 0.01f) {
                    if (g_LevelHasRooms)
                        goto track_end;
                    goto free_move;
                }
                vel = hit.normal;
                vel.x = hal_Rounded((long double)vel.x * VF(0x24));
                vel.y = hal_Rounded((long double)vel.y * VF(0x28));
                vel.z = hal_Rounded((long double)vel.z * VF(0x2c));
                moved = vel;
            } else {
                HalVec3 dir = step;
                hal_VecNormalize(&dir);    // the result is not used
                long double t = (long double)hit.t - 0.3f / Vec_Length(&step);
                hit.t = hal_Rounded(t);
                if (!(t >= 0.0f))
                    hit.t = 0.0f;
            }
            if (g_LevelHasRooms)
                goto rooms_hit;
        } else {
        rooms_hit:
            if ((c->unk_120 & 8) && hit.unk_00 == 1 && VF(0x78) >= c->unk_78)
                Players_Rumble(p, n, 7);
        }

        u8 wall = 0;
        if ((c->unk_120 & 8) && hit.unk_00 == 2 && !(hit.normal.y > -0.9f))
            wall = 1;
        else
            c->unk_120 |= 0x40000;

        if (hit.t > 0.0f) {
            // Moves up to the surface.
            step = Vec_Times(&step, hit.t);
            HalVec3 from = pos;
            planes = 0;
            Vec_AddTo(&pos, &step);
            HalVec3 to = pos;
            if (g_LevelHasRooms)
                World_TrackRoom(*Craft_Room(v), &from, &to, Craft_Room(v), 0, 0, 1);
            moved = vel;
        } else if (planes >= 4) {
            goto blocked;
        }
        u32 count = planes + 1;
        rest = hal_Rounded((long double)rest - (long double)hit.t * rest);
        plane[planes] = hit.normal;
        planes = count;

        u32 j = 0;
        while (j < planes) {
            if (Craft_IsDying(c))
                break;
            const HalVec3* at = &plane[j];
            long double into = (long double)moved.y * at->y + (long double)moved.x * at->x +
                               (long double)moved.z * at->z;
            slid = moved;
            if (!(into >= 0.0f)) {
                HalVec3 dir = vel;
                f32 speed = hal_Rounded(hal_VecNormalize(&dir));
                long double facing = (long double)dir.x * hit.normal.x + (long double)dir.z * hit.normal.z +
                                     (long double)dir.y * hit.normal.y;
                f32 angle = hal_Rounded(__builtin_fabsl((long double)Math_Acos((f32)-facing) * 57.29578f));
                u16 damage = 0;
                u8 scraped = 0;
                if (c->unk_120 & 4) {
                    if (angle > 45.0f)
                        angle = 45.0f;
                    long double k = (long double)angle * 0.022222223f;
                    if (k > 1.0f)
                        k = 1.0f;
                    k = 1.0f - k;
                    if (angle > 15.0f)
                        k *= (long double)speed / c->unk_74;
                    if (k > 1.0f)
                        k = 1.0f;
                    if (hit.unk_00 != 4 && !(k >= 0.2f))
                        k = 0.2f;
                    if ((g_HasGround || g_LevelHasRooms) && angle > 5.0f)
                        k *= 0.2f;
                    damage = (u16)(s32)(k * 512.0f);
                    scraped = 1;
                } else if (!g_LevelHasRooms) {
                    u16 type = hit.unk_00;
                    u8 light = type != 4;
                    if ((c->unk_120 & 8) && type == 2)
                        light = hit.normal.y > -0.9f;       // no damage for flying under it
                    if (light && speed > c->unk_78 && !(angle > 45.0f)) {
                        long double k = (long double)angle * 0.022222223f;
                        if (k > 1.0f)
                            k = 1.0f;
                        k = ((long double)speed / c->unk_74) * (1.0f - k);
                        if (k > 1.0f)
                            k = 1.0f;
                        damage = (u16)(s32)(k * 102.4f);
                        scraped = 1;
                    } else if (g_StartLevel == 0xe && type == 4 && HIT_ID(hit) != 0xffff) {
                        u8* obj = (u8*)Obj_Get(HIT_ID(hit));
                        if (obj && RE_AT(obj + 0x10, void* P32) && RE_AT(obj + 0xc, u8* P32) &&
                            RE_AT(RE_AT(RE_AT(obj + 0xc, u8* P32), u8* P32) + 0x40, u32) &&
                            Model_GetBoundingSphere(RE_AT(obj + 0xc, ModelInst* P32))[3] > 100.0f) {
                            damage = 5;
                            scraped = 1;
                        }
                    }
                }

#ifdef RE_ENHANCEMENTS
                if (scraped && damage && !wall && !Frame_TouchHurts(n)) {
                    // Not yet again: the original does this once a frame.
                } else if (scraped && damage && !wall) {
#else
                if (scraped && damage && !wall) {
#endif
                    CollideMsg msg;
                    msg.from = 0xffff;
                    msg.to = hit.object;
                    msg.kind = 0x10;
                    msg.damage = damage;
                    if (hit.unk_00 == 1 && (c->unk_120 & 0x100))
                        msg.damage = (u16)(s32)((long double)(s32)damage * 0.05f);
                    msg.push = Vec_Times(&vel, -20.0f);
                    msg.hit = &hit;
                    msg.sound = -2;
                    Collide_Send(g_PlayerObjIds[n], &msg, &hit.pos);
                    if (hit.unk_00 == 2 && (u32)hit.object != VU(0x430))
                        Craft_PushStatic(v, &msg, &hit);
                    if (Craft_IsDying(c)) {
                        V3(0) = pos;
                        V3(0x24) = (HalVec3){ 0.0f, 0.0f, 0.0f };
                        break;
                    }
                } else if (g_LevelHasRooms && hit.unk_00 == 2 && !wall && (u32)hit.object != VU(0x430)) {
                    // In a level with rooms the static object is damaged by the speed, and the craft only hears it.
                    CollideMsg msg;
                    VU(0x430) = hit.object;
                    msg.from = 0xffff;
                    msg.to = VU(0x2f8);
                    msg.kind = 0x10;
                    msg.damage = (u16)(s32)(__builtin_fabsl((long double)VF(0x78)) * 2.0f);
                    msg.push = Vec_Times(&vel, 20.0f);
                    msg.hit = &hit;
                    msg.sound = -2;
                    Scenery_Damage(&msg);
                    if (msg.sound >= 0)
                        Sfx_PlayAt(&hit.pos, msg.sound);
                    msg.to = 0xffff;
                    msg.damage = 0;
                    Collide_Send(g_PlayerObjIds[n], &msg, &hit.pos);
                }
                bits |= Vec_Deflect(p, &slid, at, 1.2f);
#ifdef RE_ENHANCEMENTS
                slid = Vec_Times(&slid, Frame_Factor(0.99f, g_FrameSteps));
#else
                slid = Vec_Times(&slid, 0.99f);
#endif
                if (!g_LevelHasRooms && !(c->unk_120 & 8) &&
                    !(__builtin_fabsl((long double)hit.normal.y) >= 0.800000011920929)) {
                    f32 sign = hit.normal.y > 0.0f ? 1.0f : -1.0f;
                    long double s = VF(0x78);
                    if ((long double)c->unk_70 > s)
                        s = c->unk_70;
                    slid.y = (f32)(sign * s);
                    VF(0x158) = 0.3f;
                }
            }
            u32 k = 0;
            for (; k < planes; k++) {
                if (k == j)
                    continue;
                if (!((long double)slid.x * plane[k].x + (long double)slid.y * plane[k].y +
                          (long double)slid.z * plane[k].z >=
                      0.0f))
                    break;
            }
            if (k == planes)
                break;
            j++;
        }
        if (Craft_IsDying(c))
            goto done;
        if (j != planes) {
            vel = slid;
            moved = slid;
        } else {
            if (planes != 2)
                goto blocked;
            // Along the crease of the two surfaces.
            const HalVec3* a = &plane[0];
            const HalVec3* b = &plane[1];
            long double cx = (long double)b->z * a->y - (long double)b->y * a->z;
            f32 cy = hal_Rounded((long double)b->x * a->z - (long double)b->z * a->x);
            f32 cz = hal_Rounded((long double)b->y * a->x - (long double)b->x * a->y);
            f32 along = hal_Rounded(cx * vel.x + (long double)cz * vel.z + (long double)cy * vel.y);
            vel.x = hal_Rounded(cx * along);
            vel.y = hal_Rounded((long double)cy * along);
            vel.z = hal_Rounded((long double)cz * along);
        }
        if ((c->unk_120 & 8) && !((long double)start.x * vel.x + (long double)start.z * vel.z +
                                      (long double)start.y * vel.y >=
                                  0.0f))
            goto blocked;

    next:
        iter++;
        continue;

    free_track:
        if (g_LevelHasRooms)
            goto track_end;
        goto free_move;

    track_end:
        World_TrackRoom(*Craft_Room(v), &pos, &end, Craft_Room(v), 0, 0, 1);
    free_move:
        V3(0) = end;
        V3(0x24) = vel;
        goto done;

    blocked:
        V3(0) = pos;
        bits = 3;
        V3(0x24) = (HalVec3){ 0.0f, 0.0f, 0.0f };
        goto done;
    }

done:
    if (iter == 4) {
        V3(0) = pos;
        V3(0x24) = vel;
    }
    if (!(c->unk_120 & 0x40000)) {
        VU(0x42c) = 0xffff;
        VU(0x430) = 0xffff;
    } else if (!(c->unk_120 & 8) && !(c->unk_120 & 0x10000)) {
        // Pressed against something and nearly stopped.
        if (!((long double)VF(0x24) * VF(0x24) + (long double)VF(0x28) * VF(0x28) +
                  (long double)VF(0x2c) * VF(0x2c) >=
              1.0f)
#ifdef RE_ENHANCEMENTS
            && Frame_TouchHurts(n)
#endif
        ) {
            CollideMsg msg;
            msg.from = 0xffff;
            msg.to = 0xffff;
            msg.kind = 6;
            msg.damage = 0x64;
            msg.push = Vec_Times((const HalVec3*)(v + 0x24), -20.0f);
            msg.hit = NULL;
            msg.sound = -2;
            msg_SendToList(g_PlayerObjIds[n], 5, &msg);
        }
    }
    if (Craft_IsDying(c))
        return bits != 0;

    long double speed = (long double)VF(0x24) * VF(0x24) + (long double)VF(0x2c) * VF(0x2c);
    if (!(g_LevelHasRooms && (c->unk_120 & 8)) && !(c->unk_120 & 0x100))
        speed += (long double)VF(0x28) * VF(0x28);
    VF(0x78) = hal_Rounded(__builtin_sqrtl(speed));

    if ((bits & 7) && VF(0x78) > 1.0f) {
        f32 stick = g_Analog[1];
        if (stick < 0.0f || stick > 0.0f) {
            HalVec3 side;
            hal_VecCross(&side, (const HalVec3*)(v + 0x18), (const HalVec3*)(v + 0xc));
            if ((long double)hal_VecDot(&side, (const HalVec3*)(v + 0x24)) > 0.0f) {
                if (stick < 0.0f)
                    return bits == 0;
            } else if (stick > 0.0f) {
                return bits == 0;
            }
        }
        // Turns the craft towards where it is going now.
        ObjFrame frame = *(const ObjFrame*)v;
        HalVec3* fwd = (HalVec3*)((u8*)&frame + 0xc);
        HalVec3* up = (HalVec3*)((u8*)&frame + 0x18);
        *fwd = V3(0x24);
        hal_VecNormalize(fwd);
        if (__builtin_fabsl((long double)fwd->y) > 0.8999999761581421) {
            fwd->x = VF(0xc);
            fwd->z = VF(0x14);
            hal_VecNormalize(fwd);
        }
        HalVec3 side;
        hal_VecCross(&side, (const HalVec3*)(v + 0x18), fwd);
        if (g_LevelHasRooms || (c->unk_120 & 8))
            hal_VecCross(fwd, &side, (const HalVec3*)(v + 0x18));
        else
            hal_VecCross(up, fwd, &side);
        HalMatrix m;
        HalQuat goal, turned;
        Frame_ToMatrix(&m, &frame, 1.0f);
        hal_QuatFromMtx(&m, &goal);
#ifdef RE_ENHANCEMENTS
        hal_QuatSlerp((const HalQuat*)(v + 0x68), &goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
        hal_QuatSlerp((const HalQuat*)(v + 0x68), &goal, 0.1f, &turned);
#endif
        RE_AT(v + 0x15c, HalQuat) = goal;
        RE_AT(v + 0x68, HalQuat) = turned;
        Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
    }
    return bits == 0;
}
RE_HOOK(0x00497B10, Players_Collide);
