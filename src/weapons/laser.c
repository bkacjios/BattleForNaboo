// The laser bolt: it is swept against the level and the objects ahead when it is fired, and again as it flies.
#include "re/hook.h"
#include "craft/players.h"
#include "main/sfx.h"
#include "main/frame.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"
#include "weapons/laser.h"
#include "weapons/shot.h"
#include "weapons/weapons.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_LaserList      RE_GLOBAL(0x005430D4, ObjId)   // types 0, 1 and above 5
#define g_BombList       RE_GLOBAL(0x005430D8, ObjId)   // types 2 to 5, with the bombs
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
RE_VAR(0x0054C558, Players, g_Players);
#define g_PlayerObjIds   g_Players.objId

#define g_PlayerHits     RE_GLOBAL(0x00543814, u32)

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x0045A240, void, __fastcall, StaticActor_DamageFromHit, (DamageMsg* msg));

static inline bool IsPlayerId(u32 id)
{
    return g_PlayerObjIds[0] == id || g_PlayerObjIds[1] == id;
}

static inline void SetVel(LaserVars* v, f32 speed)
{
    v->body.vel.x = hal_Rounded((long double)speed * v->body.frame.fwd.x);
    v->body.vel.y = hal_Rounded((long double)speed * v->body.frame.fwd.y);
    v->body.vel.z = hal_Rounded((long double)speed * v->body.frame.fwd.z);
}

static inline void Grow(LaserVars* v, long double add)
{
    long double length = add + v->length;
    v->length = hal_Rounded(length);
    if (length > v->maxLength)
        v->length = v->maxLength;
}

static s32 Laser_Create(GameObj* obj, LaserVars* v, const ProjectileParams* p)
{
    u32 type = p->type & 0x1f;
    u8 lowType = type == 0 || type == 1;
    __builtin_memset(v, 0, sizeof(*v));
    obj->frame = (ObjFrame*)v;
    v->loopSlot = 0xff;
    v->soundScale = g_LevelHasRooms ? 6.25f : 0.6944444f;
    v->body.frame = *p->frame;      // the original copies 0x30 bytes: past the frame there is the velocity, set next
    f32 speed = p->speed;
    SetVel(v, speed);
    v->life = 1.0f;
    v->speed = p->speed;
    v->targetId = 0xffff;
    v->length = 0.0f;
    v->slot = 0xffff;
    v->ownerId = p->ownerId;
    v->alpha = 0xff;
    v->damage = p->damage;
    v->type = (u8)type;
    if (p->size.x > 2.0f) {
        if (g_LevelHasRooms) {
            v->width = 0.15f;
            v->maxLength = 15.0f;
        } else {
            v->width = 0.4f;
            v->maxLength = 30.0f;
        }
        v->speed = hal_Rounded((long double)v->speed + v->speed);
        SetVel(v, v->speed);
    } else {
        v->width = p->size.x;
        v->maxLength = p->size.z;
    }
    if (g_StartLevel == 0x14) {
        v->width = hal_Rounded((long double)v->width + v->width);
        long double max = (long double)v->maxLength * 4.0f;
        v->maxLength = (f32)max;
        if (max > 127.0f)
            v->maxLength = 127.0f;
        v->speed = hal_Rounded((long double)v->speed * 4.0f);
        SetVel(v, v->speed);
    }

    GameObj* owner = Obj_Get(v->ownerId);
    u32 hitId;
    CollideHit hit;
    if (!g_LevelHasRooms && !(lowType && g_HasGround)) {
        v->room = 0xffff;
    } else {
        // Is something between the craft and the muzzle?
        ObjBody from;
        from.frame.pos = owner->ai != 0 ? *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)owner->inst)
                                            : owner->frame->pos;
        from.vel.x = v->body.frame.pos.x - from.frame.pos.x;
        from.vel.y = v->body.frame.pos.y - from.frame.pos.y;
        from.vel.z = v->body.frame.pos.z - from.frame.pos.z;
        if (Shot_Sweep(((const ModelInst*)owner->inst)->room, &from, 1.0f, obj->id, v->ownerId, g_HitList, &hitId, 0x4ff,
                       &hit)) {
            Laser_Impact(obj, &hit, 1.0f);
            Obj_Delete(obj->id);
            return 1;
        }
        v->room = hit.inRoom;
    }
    if (type == 1 || type == 2 || type == 4)
        v->flags |= LASERF_HOMING;

    f32 life;
    if (!g_HasGround && !g_LevelHasRooms)
        life = v->ownerId != 0xffff && IsPlayerId(v->ownerId) ? 1.5f : 1.85f;
    else
        life = 1.125f;
    v->life = life;
    if (type != 4 && type != 5 &&
        Shot_Sweep(v->room, &v->body, life, obj->id, v->ownerId, g_HitList, &hitId, 0x47f, &hit)) {
        if (hit.type == HITTYPE_STATIC) {
            v->sceneryId = hit.room;
            v->flags |= LASERF_SCENERY;
        } else if (hit.type == 3) {
            v->flags |= LASERF_HIT_3;
        } else {
            v->flags |= LASERF_HIT;
        }
        v->life = hal_Rounded((long double)hit.t * life);
    }
    List_Insert((s32)type >= 2 && (s32)type <= 5 ? g_BombList : g_LaserList, obj);
    return 1;
}

static s32 Laser_Update(GameObj* obj, LaserVars* v, const LaserUpdate* u)
{
    f32 dt = u->seconds;
    u32 hitId;
    CollideHit hit;
    Laser_Home(v, dt);

    u8 running = 1;
    if (v->life > 0.0f) {
        long double left = (long double)v->life - dt;
        v->life = hal_Rounded(left);
        if (!(left > 0.0f)) {
            // The time is up: only the part of this step that was left is moved.
            dt = hal_Rounded(left + dt);
            running = 0;
            if (v->flags & (LASERF_HIT | LASERF_HIT_3 | LASERF_SCENERY)) {
                ObjBody was = *(const ObjBody*)obj->frame;
                Laser_Impact(obj, NULL, dt);
                if (v->flags & LASERF_HIT_3) {
                    u32 mask = v->type == 4 || v->type == 5 ? 0x4ff : 0x9f;
                    if (Shot_Sweep(v->room, &was, 0.3f, obj->id, v->ownerId, g_HitList, &hitId, mask, &hit) &&
                        hit.type == HITTYPE_OBJECT)
                        Laser_Impact(obj, &hit, dt);
                }
            }
        }
    }
    if (running && !(v->life > 0.0f)) {
        if (v->flags & (LASERF_HIT | LASERF_HIT_3 | LASERF_SCENERY)) {
            // The end has arrived: the tail catches up.
            long double length = (long double)v->length - (long double)dt * v->speed;
            v->length = hal_Rounded(length);
            if (!(length > 0.0f))
                Obj_Delete(obj->id);
            return 1;
        }
        v->alpha = (s16)(v->alpha + (s16)(s32)((long double)dt * -512.0f));
        if (v->alpha < 0)
            Obj_Delete(obj->id);
#ifdef RE_ENHANCEMENTS
        for (s32 i = 0; i < g_FrameTicks && (s32)v->damage > 1; i++)
            v->damage--;
#else
        if ((s32)v->damage > 1)
            v->damage--;
#endif
    }

    u32 mask = v->type == 4 || v->type == 5 ? 0x4ff : 0x9f;
    if (g_LevelHasRooms)
        mask |= 0x20;
    if (Shot_Sweep(v->room, &v->body, dt, obj->id, v->ownerId, g_HitList, &hitId, mask, &hit) && hit.type != 1 &&
        hit.type != 3) {
        Laser_Impact(obj, &hit, dt);
        long double dx = (long double)v->body.frame.pos.x - hit.pos.x;
        long double dy = (long double)v->body.frame.pos.y - hit.pos.y;
        long double dz = (long double)v->body.frame.pos.z - hit.pos.z;
        v->body.frame.pos = hit.pos;
        v->flags |= LASERF_HIT | LASERF_HIT_3 | LASERF_SCENERY;
        v->life = 0.0f;
        long double len = __builtin_sqrtl((dz * dz + dy * dy) + dx * dx);
        f32 reach = hal_Rounded((long double)dt * v->speed);
        if (len > reach)
            len = reach;
        Grow(v, len);
    } else {
        f32 sx = hal_Rounded((long double)dt * v->body.vel.x);
        f32 sy = hal_Rounded((long double)dt * v->body.vel.y);
        f32 sz = hal_Rounded((long double)dt * v->body.vel.z);
        v->body.frame.pos.x = hal_Rounded((long double)sx + v->body.frame.pos.x);
        v->body.frame.pos.y = hal_Rounded((long double)sy + v->body.frame.pos.y);
        v->body.frame.pos.z = hal_Rounded((long double)sz + v->body.frame.pos.z);
        Grow(v, (long double)dt * v->speed);
    }

    // The hum of a passing bolt; not for the first player's own.
    if (v->ownerId == g_PlayerObjIds[0])
        return 1;
    long double dx = (long double)v->body.frame.pos.x - u->listener->x;
    long double dy = (long double)v->body.frame.pos.y - u->listener->y;
    long double dz = (long double)v->body.frame.pos.z - u->listener->z;
    if (((dz * dz + dy * dy) + dx * dx) * v->soundScale > 81.0f) {
        Explosion_StopLoop(v->loopSlot);
        v->loopSlot = 0xff;
    } else if (v->loopSlot == 0xff) {
        v->loopSlot = Explosion_StartLoop((const SND_FVECTOR*)&v->body.frame.pos);
    } else {
        Explosion_MoveLoop(v->loopSlot, (const SND_FVECTOR*)&v->body.frame.pos);
    }
    return 1;
}

// What happens at the end of a bolt. Without a hit given, the path ahead is swept once more.
void __fastcall Laser_Impact(GameObj* obj, const CollideHit* hit, f32 dt)
{
    LaserVars* v = obj->mem;
    CollideHit found;
    if (hit == NULL) {
        u32 hitId;
        if (Shot_Sweep(v->room, &v->body, hal_Rounded((long double)dt + 1.0f), 0xffff, v->ownerId, g_HitList, &hitId,
                       0x45f, &found)) {
            v->room = found.inRoom;
        } else {
            f32 x = hal_Rounded((long double)dt * v->body.vel.x);
            f32 y = hal_Rounded((long double)dt * v->body.vel.y);
            f32 z = hal_Rounded((long double)dt * v->body.vel.z);
            found.pos.x = hal_Rounded((long double)x + v->body.frame.pos.x);
            found.pos.y = hal_Rounded((long double)y + v->body.frame.pos.y);
            found.pos.z = hal_Rounded((long double)z + v->body.frame.pos.z);
            found.normal = v->body.frame.fwd;
            found.type = 1;
        }
        hit = &found;
    }

    DamageMsg msg;
    msg.sourceId = obj->id;
    msg.ownerId = v->ownerId;
    msg.kind = v->type;
    msg.damage = (u16)v->damage;
    msg.force = v->body.vel;
    msg.hit = (void*)hit;
    msg.sound = -1;

    if (hit->type == 1 || hit->type == 3) {
        ObjBody at = v->body;
        at.frame.pos = hit->pos;
        at.vel = (HalVec3){ 0.0f, g_HasGround ? -5.0f : -0.01f, 0.0f };
        const ModelInst* inst = obj->inst;
        u16 room = inst != NULL ? inst->room : 0xffff;
        Sfx_SpawnImpact(&hit->pos, &obj->frame->fwd, v->ownerId, hit->type, room, &at);
        Sfx_PlayAt(&v->body.frame.pos, 0x39);
        return;
    }
    if (hit->type == HITTYPE_STATIC) {
        msg.sound = 0x26;
        StaticActor_DamageFromHit(&msg);
    } else if (hit->type == HITTYPE_OBJECT) {
        msg.sound = 0x26;
        msg_SendToList(hit->object, 5, &msg);
    } else {
        return;
    }
    if (v->ownerId != 0xffff && IsPlayerId(v->ownerId))
        g_PlayerHits++;
    if (msg.sound >= 0)
        Sfx_PlayAt(&v->body.frame.pos, msg.sound);
}
RE_HOOK(0x004A0E40, Laser_Impact);

// Turns a homing bolt towards its target. The target is given up once it is behind or out of the first cone.
void __thiscall Laser_Home(LaserVars* v, f32 dt)
{
    if (v->targetId == 0xffff)
        return;
    GameObj* target = Obj_Get(v->targetId);
    if (target != NULL) {
        HalVec3 at = target->inst != NULL ? *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)target->inst)
                                          : target->frame->pos;
        HalVec3 d = { at.x - v->body.frame.pos.x, at.y - v->body.frame.pos.y, at.z - v->body.frame.pos.z };
        HalVec3 axis;
        hal_VecCross(&axis, &v->body.frame.fwd, &d);
        long double len2x = ((long double)axis.z * axis.z + (long double)axis.y * axis.y) +
                            (long double)axis.x * axis.x;
        f32 len2 = hal_Rounded(len2x);
        if (len2x <= 1e-05f)
            return;
        long double dotx = hal_VecDot(&d, &v->body.frame.fwd);
        f32 dot = hal_Rounded(dotx);
        if (!(dotx < 0.0f)) {
            long double angle =
                (long double)Math_Acos(hal_Rounded(dot / (long double)hal_VecLength(&d))) * 57.29578f;
            if (angle > v->turnRate)
                angle = v->turnRate;
            long double inv = 1.0f / __builtin_sqrtl(len2);
            axis.x = hal_Rounded(inv * axis.x);
            axis.y = hal_Rounded(inv * axis.y);
            axis.z = hal_Rounded(inv * axis.z);
            HalQuat q;
            hal_QuatFromUnitAxisAngle(&q, &axis, hal_Rounded(angle * v->turnRate * dt));
            Frame_RotateQuat(&v->body.frame, &q, 1);
            if (!(hal_VecDot(&v->body.frame.fwd, &v->firstFwd) < v->homeCos))
                return;
        }
    }
    v->targetId = 0xffff;
}
RE_HOOK(0x004A1160, Laser_Home);

static inline void Vertex_Set(s16* out, long double x, long double y, long double z)
{
    out[0] = (s16)(s32)(x * 256.0f);
    out[1] = (s16)(s32)(y * 256.0f);
    out[2] = (s16)(s32)(z * 256.0f);
}

// With link set the bolt goes into the view's list and into the queue; without it its three pairs of corners are
// built, seen from the view's camera.
void __fastcall Debris_Draw(ModelView* view, LaserVars* v, u8 link)
{
    const ModelCamera* camera = view->camera;
    s32 slot = v->slot;
    if (slot == 0xffff) {
        slot = Debris_TakeSlot(v->flags & LASERF_HOMING);
        if (slot < 0)
            return;
        v->slot = (u16)slot;
    }
    BoltRecord* mesh = &g_Debris->bolts[slot];
    if (link) {
        hal_MtxSetTranslation(&mesh->data.local, v->body.frame.pos.x, v->body.frame.pos.y, v->body.frame.pos.z);
        mesh->node.next = view->lists[3];
        view->lists[3] = &mesh->node;
        g_Debris->pending[g_Debris->numPending] = v;
        g_Debris->numPending++;
        return;
    }

    const HalVec3* fwd = &v->body.frame.fwd;
    HalVec3 d = { v->body.frame.pos.x - camera->pos.x, v->body.frame.pos.y - camera->pos.y,
                  v->body.frame.pos.z - camera->pos.z };
    HalVec3 side;
    hal_VecCross(&side, fwd, &d);
    hal_VecNormalize(&side);
    long double width = v->width;
    if (side.x > 0.0f)
        width = -width;
    side.x = hal_Rounded(side.x * width);
    side.y = hal_Rounded(side.y * width);
    side.z = hal_Rounded(side.z * width);
    Vertex_Set(mesh->vertex[0], -(long double)side.x, -(long double)side.y, -(long double)side.z);
    Vertex_Set(mesh->vertex[1], side.x, side.y, side.z);

    // The pair in the middle lies half the full length back, the last one at the tail.
    f32 tail = v->length;
    long double mid = (long double)v->maxLength * 0.5f;
    if (v->life > 0.0f) {
        if (mid > v->length)
            mid = v->length;
    } else {
        mid = (long double)tail - mid;
        if (mid < 0.0f)
            mid = 0.0f;
    }
    long double back = -mid;
    HalVec3 p = { hal_Rounded(back * fwd->x), hal_Rounded(back * fwd->y), hal_Rounded(back * fwd->z) };
    Vertex_Set(mesh->vertex[2], (long double)p.x - side.x, (long double)p.y - side.y, (long double)p.z - side.z);
    Vertex_Set(mesh->vertex[3], (long double)p.x + side.x, (long double)p.y + side.y, (long double)p.z + side.z);
    back = -(long double)tail;
    p = (HalVec3){ hal_Rounded(back * fwd->x), hal_Rounded(back * fwd->y), hal_Rounded(back * fwd->z) };
    Vertex_Set(mesh->vertex[4], (long double)p.x - side.x, (long double)p.y - side.y, (long double)p.z - side.z);
    Vertex_Set(mesh->vertex[5], (long double)p.x + side.x, (long double)p.y + side.y, (long double)p.z + side.z);

    u8* alpha = (u8*)&mesh->object.colour + 3;
    *alpha = (u8)v->alpha;
    if (*alpha < 0xff)
        mesh->object.renderFlags |= 1;
    else
        mesh->object.renderFlags &= ~1u;
}
RE_HOOK(0x004A0910, Debris_Draw);

s32 __fastcall Laser_Handler(GameObj* obj, s32 msg, void* data)
{
    LaserVars* v = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        return Laser_Create(obj, v, data);
    case MSG_DESTROY:
        Explosion_StopLoop(v->loopSlot);
        if (v->slot != 0xffff)
            Debris_FreeSlot(v->slot);
        break;
    case MSG_UPDATE:
        return Laser_Update(obj, v, data);
    case MSG_DRAW: {
        ModelView* view = data;
        f32 half = hal_Rounded((long double)v->length * 0.5f);
        long double back = -(long double)half;
        HalVec3 mid;
        mid.x = hal_Rounded(back * v->body.frame.fwd.x + v->body.frame.pos.x);
        mid.y = hal_Rounded(back * v->body.frame.fwd.y + v->body.frame.pos.y);
        mid.z = hal_Rounded(back * v->body.frame.fwd.z + v->body.frame.pos.z);
        if (Model_SphereVisibleViews(view, &mid, half)) {
            Debris_Draw(view, v, 1);
        } else if (v->slot != 0xffff) {
            Debris_FreeSlot(v->slot);
            v->slot = 0xffff;
        }
        break;
    }
    case 8: {
        const LaserModifyMsg* m = data;
        if (m->kind == WMOD_HOME) {
            v->targetId = m->targetId;
            v->firstFwd = v->body.frame.fwd;
            v->homeCos = (f32)__builtin_cosl((long double)m->coneDeg * 0.01745329238474369);
            v->turnRate = m->turnRate;
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0049FDF0, Laser_Handler);
