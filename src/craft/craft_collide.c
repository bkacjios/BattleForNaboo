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

RE_FUNC(0x0045A240, void, __fastcall, Scenery_Damage, (void* msg));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x00493AD0, u8, __fastcall, Craft_ProbeGround, (const CraftObj* v, const HalVec3* dir, HalVec3* out));
RE_FUNC(0x00497840, u8, __fastcall, Craft_Sweep,
        (CraftVars* c, const HalVec3* from, const HalVec3* step, CollideHit* hit, u32 mask));
RE_FUNC(0x004A8830, u8, __fastcall, World_CrushObjects, (u16 room, ObjId id, const HalVec3* pos, f32 radius));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));

u8 __thiscall Players_Collide(Players* p, u32 n, f32 dt);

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

static inline u16* Craft_Room(CraftObj* v)
{
    return &v->inst->room;
}

// Sends `msg` and plays the sound the receiver chose.
static inline void Collide_Send(ObjId to, DamageMsg* msg, const void* at)
{
    msg_SendToList(to, MSG_HIT, msg);
    if (msg->sound >= 0)
        Sfx_PlayAt(at, msg->sound);
}

static inline u8 Craft_IsDying(const CraftVars* c)
{
    return (c->statusFlags & CRAFTST_DYING) || (c->statusFlags & CRAFTST_EXPLODED);
}

// The craft has flown into an object with a body (hit type 4): damages both, and throws the object off.
// Returns 0 when the object is destroyed by it.
static u8 Craft_Ram(Players* p, u32 n, CraftVars* c, CraftObj* v, const HalVec3* vel, CollideHit* hit)
{
    u32 id = hit->object;
    v->rammed = id;
    GameObj* obj = Obj_Get(id);
    HalVec3 dir = *vel;
    hal_VecNormalize(&dir);

    DamageMsg msg;
    msg.sourceId = 0xffff;
    msg.ownerId = p->objId[n];
    msg.kind = DAMAGE_RAM;
    long double head = (long double)dir.x * hit->normal.x + (long double)dir.z * hit->normal.z +
                       (long double)dir.y * hit->normal.y;
    msg.damage = (u16)(s32)(!(head >= -0.85f) ? head * -1.0f : 0.0f);
    msg.force = Vec_Times(&v->body.vel, 20.0f);
    msg.hit = hit;
    msg.sound = -2;

    const ObjBody* body = (const ObjBody*)obj->frame;
    const f32* moving = &body->vel.x;
    if (!(moving[0] < 0.0f || moving[0] > 0.0f) && !(moving[1] < 0.0f || moving[1] > 0.0f) &&
        !(moving[2] < 0.0f || moving[2] > 0.0f)) {
        msg.damage = 0;
    } else if (obj->ai) {
        const HalVec3* nrm = &hit->normal;
        long double s = (long double)nrm->z * moving[2] + (long double)nrm->y * moving[1] +
                        (long double)nrm->x * moving[0];
        f32 sf = hal_Rounded(s);
        if (s > 0.0f && !((long double)vel->x * nrm->x + (long double)nrm->y * vel->y +
                              (long double)vel->z * nrm->z >=
                          0.0f)) {
            HalVec3 off = Vec_Times(nrm, sf);
            for (s32 i = 0; i < 5; i++) {
                CraftKnock* k = &v->knocks[i];
                if (k->time > 0.0f || k->once)
                    continue;
                k->once = 1;
                k->push = off;
                k->time = 0.1f;
                k->spins = 1;
                break;
            }
        }
    }
    Collide_Send(hit->object, &msg, &hit->pos);

    if (c->statusFlags & CRAFTST_FLIES) {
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
    msg.ownerId = hit->object;
    msg.sound = -2;
    Collide_Send(p->objId[n], &msg, &hit->pos);

    AiRec* ai = (AiRec*)obj->ai;
    return !(ai && Ai_GetHealth(ai) <= 0);
}

// The damage of running into a surface of the level.
static void Craft_Scrape(u32 n, CraftVars* c, const HalVec3* vel, CollideHit* hit, u16 damage)
{
    DamageMsg msg;
    msg.sourceId = 0xffff;
    msg.ownerId = hit->room;
    msg.kind = DAMAGE_SCRAPE;
    msg.damage = damage;
    if (hit->type == HITTYPE_LEVEL && (c->statusFlags & CRAFTST_WATER))
        msg.damage = (u16)(s32)((long double)(s32)damage * 0.05f);
    msg.force = Vec_Times(vel, -20.0f);
    msg.hit = hit;
    msg.sound = -2;
    Collide_Send(g_PlayerObjIds[n], &msg, &hit->pos);
}

// Tells the static object that was hit (once) from the other side.
static void Craft_PushStatic(CraftObj* v, DamageMsg* msg, CollideHit* hit)
{
    msg->force = Vec_Times(&msg->force, -1.0f);
    msg->ownerId = v->id;
    v->scenery = hit->room;
    msg->kind = 0xe;
    Scenery_Damage(msg);
    msg->sound = -2;
}

u8 __thiscall Players_Collide(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    u32 bits = 0;
    const HalVec3 start = v->body.vel;
    HalVec3 vel = v->body.vel;             // the velocity left to move with
    HalVec3 moved = vel;                // the velocity that the surfaces are tested against
    HalVec3 slid = { 0.0f, 0.0f, 0.0f };
    HalVec3 pos = v->body.frame.pos;
    f32 rest = dt;
    u32 planes = 0;
    HalVec3 plane[4];
    CollideHit hit;
    __builtin_memset(&hit, 0, sizeof hit);
    Model_GetBoundingSphere(v->inst);
    c->statusFlags &= ~(u32)CRAFTST_TOUCHING;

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
            v->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
            World_CrushObjects(*Craft_Room(v), p->objId[n], &v->body.frame.pos, 2.0f);
            goto done;
        }
        HalVec3 end = pos;
        end.x = hal_Rounded((long double)step.x + end.x);
        end.y = hal_Rounded((long double)step.y + end.y);
        end.z = hal_Rounded((long double)step.z + end.z);
        if (!g_LevelHasRooms && (c->statusFlags & CRAFTST_OUT_OF_BOUNDS))
            goto free_move;

        if (g_HasGround) {
            HalVec3 lo, hi, half;
            Level_GetBounds(&lo, &hi, &half);
            if (!(pos.x >= lo.x) || !(pos.z >= lo.z) || pos.x > hi.x || pos.z > hi.z) {
                v->body.frame.pos = end;
                goto done;
            }
        }

        if (!Craft_Sweep(c, &pos, &step, &hit, g_LevelHasRooms && (c->statusFlags & CRAFTST_FLIES) ? 0xff : 0x1ff)) {
            g_OnSteep = 0;
            u8 found = 0;
            if (g_HasGround && (c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_WATER) &&
                !(c->statusFlags & CRAFTST_UNDER_BRIDGE)) {
                CollideHit ground;
                f32 height = hal_Rounded(Terrain_Height2(&ground, end.x, end.z));
                HalVec3 normal = Vec_Times(&ground.normal, -1.0f);
                if (ground.type == 1 && normal.y >= 0.8f &&
                    (long double)c->hoverHeight + c->hoverHeight > (long double)height - pos.y) {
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
                if (!(c->statusFlags & CRAFTST_WATER))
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
                hit.object = 0xffff;
                hit.t = 0.0f;
                hit.pos = v->body.frame.pos;
                hit.dist = 0.0f;
                hit.type = 1;
                g_OnSteep = 1;
                if (!(vel.y >= 0.0f))
                    vel.y = 0.0f;
            } else if (!g_OnSteep) {
                goto free_track;
            }
        }

        if (g_LevelHasRooms && hit.type == HITTYPE_LEVEL && !(__builtin_fabsl((long double)hit.normal.y) >= 0.9) &&
            (hit.t < 0.0f || hit.t > 0.0f)) {
            hit.normal.y = 0.0f;
            hal_VecNormalize(&hit.normal);
        }
        if ((c->statusFlags & CRAFTST_WATER) && hit.normal.y > 0.0f && (hit.t < 0.0f || hit.t > 0.0f) &&
            __builtin_fabsl((long double)hit.normal.x) > 9.999999747378752e-05 &&
            __builtin_fabsl((long double)hit.normal.z) > 9.999999747378752e-05) {
            hit.normal.y = 0.0f;
            hal_VecNormalize(&hit.normal);
            if (!(vel.y >= 0.0f))
                vel.y = 0.0f;
        }
        if (hit.object != 0xffff && hit.type == HITTYPE_OBJECT && hit.object != v->rammed) {
            if (!Craft_Ram(p, n, c, v, &vel, &hit))
                goto next;
        }

        if (!g_LevelHasRooms && !g_HasGround) {
            if (hit.type == HITTYPE_STATIC || (hit.type == HITTYPE_OBJECT &&
                !((long double)c->mountWeight[0] * 10.0f >= hit.volume))) {
                DamageMsg msg;
                msg.sourceId = 0xffff;
                msg.ownerId = hit.room;
                msg.kind = DAMAGE_SCRAPE;
                msg.damage = 0xffff;
                msg.force = Vec_Times(&v->body.vel, -20.0f);
                msg.hit = &hit;
                msg.sound = -2;
                Collide_Send(g_PlayerObjIds[n], &msg, v);
                if (Craft_IsDying(c)) {
                    v->body.frame.pos = pos;
                    v->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
                    goto done;
                }
                if (g_LevelHasRooms)
                    goto rooms_hit;
                if (g_HasGround)
                    goto ground_hit;
            }
        } else if (!g_LevelHasRooms) {
        ground_hit:
            if (!(hit.t < 0.0f || hit.t > 0.0f) && hit.type == HITTYPE_STATIC) {
                const HalVec3* thing = &g_StaticTable[hit.room].pos;
                HalVec3 below = { pos.x, hal_Rounded((long double)pos.y - 0.5f), pos.z };
                CollideHit under;
                if (!World_QueryStep(v->inst, p->objId[n], &below, &step, 2.0f, &under,
                                     0x1ff)) {
                    v->body.frame.pos = below;
                    Vec_AddTo(&v->body.frame.pos, &step);
                    v->body.vel = vel;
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
                vel.x = hal_Rounded((long double)vel.x * v->body.vel.x);
                vel.y = hal_Rounded((long double)vel.y * v->body.vel.y);
                vel.z = hal_Rounded((long double)vel.z * v->body.vel.z);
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
            if ((c->statusFlags & CRAFTST_GROUND) && hit.type == HITTYPE_LEVEL && v->speed >= c->cruiseSpeed)
                Players_Rumble(p, n, 7);
        }

        u8 wall = 0;
        if ((c->statusFlags & CRAFTST_GROUND) && hit.type == HITTYPE_STATIC && !(hit.normal.y > -0.9f))
            wall = 1;
        else
            c->statusFlags |= CRAFTST_TOUCHING;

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
                if (c->statusFlags & CRAFTST_FLIES) {
                    if (angle > 45.0f)
                        angle = 45.0f;
                    long double k = (long double)angle * 0.022222223f;
                    if (k > 1.0f)
                        k = 1.0f;
                    k = 1.0f - k;
                    if (angle > 15.0f)
                        k *= (long double)speed / c->maxSpeed;
                    if (k > 1.0f)
                        k = 1.0f;
                    if (hit.type != 4 && !(k >= 0.2f))
                        k = 0.2f;
                    if ((g_HasGround || g_LevelHasRooms) && angle > 5.0f)
                        k *= 0.2f;
                    damage = (u16)(s32)(k * 512.0f);
                    scraped = 1;
                } else if (!g_LevelHasRooms) {
                    u16 type = hit.type;
                    u8 light = type != 4;
                    if ((c->statusFlags & CRAFTST_GROUND) && type == 2)
                        light = hit.normal.y > -0.9f;       // no damage for flying under it
                    if (light && speed > c->cruiseSpeed && !(angle > 45.0f)) {
                        long double k = (long double)angle * 0.022222223f;
                        if (k > 1.0f)
                            k = 1.0f;
                        k = ((long double)speed / c->maxSpeed) * (1.0f - k);
                        if (k > 1.0f)
                            k = 1.0f;
                        damage = (u16)(s32)(k * 102.4f);
                        scraped = 1;
                    } else if (g_StartLevel == 0xe && type == 4 && hit.object != 0xffff) {
                        GameObj* obj = Obj_Get(hit.object);
                        if (obj && obj->ai && obj->inst && ((ModelInst*)obj->inst)->def->anim &&
                            Model_GetBoundingSphere(obj->inst)[3] > 100.0f) {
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
                    DamageMsg msg;
                    msg.sourceId = 0xffff;
                    msg.ownerId = hit.room;
                    msg.kind = DAMAGE_SCRAPE;
                    msg.damage = damage;
                    if (hit.type == HITTYPE_LEVEL && (c->statusFlags & CRAFTST_WATER))
                        msg.damage = (u16)(s32)((long double)(s32)damage * 0.05f);
                    msg.force = Vec_Times(&vel, -20.0f);
                    msg.hit = &hit;
                    msg.sound = -2;
                    Collide_Send(g_PlayerObjIds[n], &msg, &hit.pos);
                    if (hit.type == HITTYPE_STATIC && (u32)hit.room != v->scenery)
                        Craft_PushStatic(v, &msg, &hit);
                    if (Craft_IsDying(c)) {
                        v->body.frame.pos = pos;
                        v->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
                        break;
                    }
                } else if (g_LevelHasRooms && hit.type == HITTYPE_STATIC && !wall && (u32)hit.room != v->scenery) {
                    // In a level with rooms the static object is damaged by the speed, and the craft only hears it.
                    DamageMsg msg;
                    v->scenery = hit.room;
                    msg.sourceId = 0xffff;
                    msg.ownerId = v->id;
                    msg.kind = DAMAGE_SCRAPE;
                    msg.damage = (u16)(s32)(__builtin_fabsl((long double)v->speed) * 2.0f);
                    msg.force = Vec_Times(&vel, 20.0f);
                    msg.hit = &hit;
                    msg.sound = -2;
                    Scenery_Damage(&msg);
                    if (msg.sound >= 0)
                        Sfx_PlayAt(&hit.pos, msg.sound);
                    msg.ownerId = 0xffff;
                    msg.damage = 0;
                    Collide_Send(g_PlayerObjIds[n], &msg, &hit.pos);
                }
                bits |= Vec_Deflect(p, &slid, at, 1.2f);
#ifdef RE_ENHANCEMENTS
                slid = Vec_Times(&slid, Frame_Factor(0.99f, g_FrameSteps));
#else
                slid = Vec_Times(&slid, 0.99f);
#endif
                if (!g_LevelHasRooms && !(c->statusFlags & CRAFTST_GROUND) &&
                    !(__builtin_fabsl((long double)hit.normal.y) >= 0.800000011920929)) {
                    f32 sign = hit.normal.y > 0.0f ? 1.0f : -1.0f;
                    long double s = v->speed;
                    if ((long double)c->minSpeed > s)
                        s = c->minSpeed;
                    slid.y = (f32)(sign * s);
                    v->levelTime = 0.3f;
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
        if ((c->statusFlags & CRAFTST_GROUND) && !((long double)start.x * vel.x + (long double)start.z * vel.z +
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
        v->body.frame.pos = end;
        v->body.vel = vel;
        goto done;

    blocked:
        v->body.frame.pos = pos;
        bits = 3;
        v->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        goto done;
    }

done:
    if (iter == 4) {
        v->body.frame.pos = pos;
        v->body.vel = vel;
    }
    if (!(c->statusFlags & CRAFTST_TOUCHING)) {
        v->rammed = 0xffff;
        v->scenery = 0xffff;
    } else if (!(c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        // Pressed against something and nearly stopped.
        if (!((long double)v->body.vel.x * v->body.vel.x + (long double)v->body.vel.y * v->body.vel.y +
                  (long double)v->body.vel.z * v->body.vel.z >=
              1.0f)
#ifdef RE_ENHANCEMENTS
            && Frame_TouchHurts(n)
#endif
        ) {
            DamageMsg msg;
            msg.sourceId = 0xffff;
            msg.ownerId = 0xffff;
            msg.kind = 6;
            msg.damage = 0x64;
            msg.force = Vec_Times(&v->body.vel, -20.0f);
            msg.hit = NULL;
            msg.sound = -2;
            msg_SendToList(g_PlayerObjIds[n], MSG_HIT, &msg);
        }
    }
    if (Craft_IsDying(c))
        return bits != 0;

    long double speed = (long double)v->body.vel.x * v->body.vel.x + (long double)v->body.vel.z * v->body.vel.z;
    if (!(g_LevelHasRooms && (c->statusFlags & CRAFTST_GROUND)) && !(c->statusFlags & CRAFTST_WATER))
        speed += (long double)v->body.vel.y * v->body.vel.y;
    v->speed = hal_Rounded(__builtin_sqrtl(speed));

    if ((bits & 7) && v->speed > 1.0f) {
        f32 stick = g_Analog[1];
        if (stick < 0.0f || stick > 0.0f) {
            HalVec3 side;
            hal_VecCross(&side, &v->body.frame.up, &v->body.frame.fwd);
            if ((long double)hal_VecDot(&side, &v->body.vel) > 0.0f) {
                if (stick < 0.0f)
                    return bits == 0;
            } else if (stick > 0.0f) {
                return bits == 0;
            }
        }
        // Turns the craft towards where it is going now.
        ObjFrame frame = v->body.frame;
        HalVec3* fwd = &frame.fwd;
        HalVec3* up = &frame.up;
        *fwd = v->body.vel;
        hal_VecNormalize(fwd);
        if (__builtin_fabsl((long double)fwd->y) > 0.8999999761581421) {
            fwd->x = v->body.frame.fwd.x;
            fwd->z = v->body.frame.fwd.z;
            hal_VecNormalize(fwd);
        }
        HalVec3 side;
        hal_VecCross(&side, &v->body.frame.up, fwd);
        if (g_LevelHasRooms || (c->statusFlags & CRAFTST_GROUND))
            hal_VecCross(fwd, &side, &v->body.frame.up);
        else
            hal_VecCross(up, fwd, &side);
        HalMatrix m;
        HalQuat goal, turned;
        Frame_ToMatrix(&m, &frame, 1.0f);
        hal_QuatFromMtx(&m, &goal);
#ifdef RE_ENHANCEMENTS
        hal_QuatSlerp(&v->quat, &goal, Frame_Blend(0.1f, g_FrameSteps), &turned);
#else
        hal_QuatSlerp(&v->quat, &goal, 0.1f, &turned);
#endif
        v->levelQuat = goal;
        v->quat = turned;
        Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
    }
    return bits == 0;
}
RE_HOOK(0x00497B10, Players_Collide);
