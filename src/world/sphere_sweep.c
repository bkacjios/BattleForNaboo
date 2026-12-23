// A moving sphere against another sphere, and against the objects around it.
#include "re/hook.h"
#include "ai/ai.h"
#include "craft/craft_vars.h"
#include "main/collide.h"
#include "main/room.h"
#include "sound/sound.h"
#include "weapons/shot.h"
#include "world/room_sweep.h"

#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_ObjLists          RE_ARRAY(0x005430A8, ObjId)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, CraftVars* P32)

enum { NO_OBJECT = 0xffff, SPHERE_QUERY_BEHIND = 0x400 };

// A sphere of this radius moved along dir against a still one: the distance at which they meet. With length 0, or
// with "behind" set for one that is moved away from, only whether they overlap. Unused.
u8 __fastcall Sphere_CastSphere(const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, const HalVec3* centre,
                                f32 centreRadius, f32* tOut, u8 behind, u32 flags)
{
    const x87 sumX = (x87)radius + centreRadius;
    const f32 sum = hal_Rounded(sumX);
    const f32 sq = hal_Rounded(sumX * sum);
    const f32 rx = hal_Rounded((x87)centre->x - pos->x);
    const f32 ry = hal_Rounded((x87)centre->y - pos->y);
    const f32 rz = hal_Rounded((x87)centre->z - pos->z);
    if (length < 0.0f || length > 0.0f) {
        const x87 sx = (x87)rz * dir->z + (x87)ry * dir->y + (x87)rx * dir->x;
        const f32 s = hal_Rounded(sx);
        if (sx >= 0.0f) {
            if (!((x87)sum + length >= s))
                return 0;
            const x87 px = (x87)s * dir->x + pos->x;
            const x87 py = (x87)dir->y * s + pos->y;
            const x87 pz = (x87)dir->z * s + pos->z;
            const f32 dz = hal_Rounded((x87)centre->z - pz);
            const f32 dy = hal_Rounded((x87)centre->y - py);
            const x87 dx = (x87)centre->x - px;
            const x87 d2 = dx * dx + (x87)dy * dy + (x87)dz * dz;
            if (d2 >= sq)
                return 0;
            const x87 tx = (x87)s - __builtin_sqrtl((x87)sq - d2);
            const f32 t = hal_Rounded(tx);
            if (!(tx >= 0.0f)) {
                *tOut = 0.0f;
                return 1;
            }
            if (t > length)
                return 0;
            *tOut = t;
            return 1;
        }
        if (!behind)
            return 0;
    }
    if ((x87)rz * rz + (x87)ry * ry + (x87)rx * rx >= sq)
        return 0;
    if (!(flags & SPHERE_QUERY_BEHIND))
        *tOut = 0.0f;
    return 1;
}
RE_HOOK(0x004A4EC0, Sphere_CastSphere);

// Fills the position and the time of a hit at "dist" from "end", less the radius, on the way from pos.
void __fastcall Sphere_FillHit(const HalVec3* pos, const HalVec3* end, f32 radius, f32 dist, CollideHit* hit)
{
    const HalVec3 to = *end;
    const f32 dx = hal_Rounded((x87)to.x - pos->x);
    const f32 dy = hal_Rounded((x87)to.y - pos->y);
    const x87 zx = (x87)to.z - pos->z;
    const f32 dz = hal_Rounded(zx);
    const x87 len = __builtin_sqrtl(zx * dz + (x87)dy * dy + (x87)dx * dx);
    const x87 f = (len - ((x87)radius - dist)) / len;
    if (f >= 1.0) {
        hit->t = 1.0f;
        hit->pos = *end;
    } else if (!(f > 0.0)) {
        hit->t = 0.0f;
        hit->pos = *pos;
    } else {
        const x87 mx = (x87)dx * f;
        const f32 my = hal_Rounded((x87)dy * f);
        const f32 mz = hal_Rounded((x87)dz * f);
        hit->pos = *pos;
        hit->pos.x = hal_Rounded(mx + hit->pos.x);
        hit->pos.y = hal_Rounded((x87)my + hit->pos.y);
        hit->pos.z = hal_Rounded((x87)mz + hit->pos.z);
        hit->t = hal_Rounded(f);
    }
}
RE_HOOK(0x004A6D90, Sphere_FillHit);

static inline void Negate(HalVec3* v)
{
    v->x = -v->x;
    v->y = -v->y;
    v->z = -v->z;
}

// A sphere moved by delta against a still one. hit may be NULL. In the hit, volume is the square root of the other
// radius.
// Quirk: delta is normalised in place.
u8 __fastcall Sphere_SweepSphere(const HalVec3* pos, HalVec3* delta, f32 radius, const HalVec3* centre,
                                 f32 centreRadius, CollideHit* hit)
{
    const x87 sumX = (x87)radius + centreRadius;
    const f32 sum = hal_Rounded(sumX);
    const f32 sq = hal_Rounded(sumX * sum);
    const HalVec3 move = *delta;
    const x87 lenX = hal_VecNormalize(delta);
    const f32 len = hal_Rounded(lenX);
    HalVec3 rel;
    rel.x = hal_Rounded((x87)centre->x - pos->x);
    rel.y = hal_Rounded((x87)centre->y - pos->y);
    rel.z = hal_Rounded((x87)centre->z - pos->z);
    if (!(lenX < 0.0f || lenX > 0.0f)) {
        if ((x87)rel.z * rel.z + (x87)rel.y * rel.y + (x87)rel.x * rel.x >= sq)
            return 0;
        if (!hit)
            return 1;
        hit->dist = 0.0f;
        if (!(rel.x < 0.0f || rel.x > 0.0f) && !(rel.y < 0.0f || rel.y > 0.0f) &&
            !(rel.z < 0.0f || rel.z > 0.0f)) {
            hit->volume = hal_Rounded(__builtin_sqrtl((x87)centreRadius));
            hit->normal.x = 0.0f;
            hit->normal.y = 0.0f;
            hit->normal.z = 1.0f;
            hit->pos = *centre;
            hit->t = 0.0f;
            return 1;
        }
        // Quirk: the normal keeps the whole distance, and the position is mirrored away from the other sphere.
        hit->normal = rel;
        hal_VecNormalize(&rel);
        hit->pos = hit->normal;
        Negate(&hit->pos);
        hit->pos.x = hal_Rounded((x87)pos->x + hit->pos.x);
        hit->pos.y = hal_Rounded((x87)hit->pos.y + pos->y);
        hit->pos.z = hal_Rounded((x87)hit->pos.z + pos->z);
        hit->t = 0.0f;
        hit->volume = hal_Rounded(__builtin_sqrtl((x87)centreRadius));
        return 1;
    }
    const x87 sx = (x87)hal_VecDot(delta, &rel);
    const f32 s = hal_Rounded(sx);
    if (!(sx >= 0.0f) || !((x87)len + sum >= s))
        return 0;
    HalVec3 p;
    p.x = hal_Rounded((x87)move.x * s + pos->x);
    p.y = hal_Rounded((x87)move.y * s + pos->y);
    p.z = hal_Rounded((x87)move.z * s + pos->z);
    const x87 dx = (x87)centre->x - p.x, dy = (x87)centre->y - p.y, dz = (x87)centre->z - p.z;
    const x87 d2 = dz * dz + dy * dy + dx * dx;
    if (d2 >= sq)
        return 0;
    const x87 tx = (x87)s - __builtin_sqrtl((x87)sq - d2);
    const f32 t = hal_Rounded(tx);
    if (!(tx >= 0.0f)) {
        // overlapping from the start
        if (!hit)
            return 1;
        hit->dist = 0.0f;
        if (rel.x < 0.0f || rel.x > 0.0f || rel.y < 0.0f || rel.y > 0.0f || rel.z < 0.0f || rel.z > 0.0f)
            hit->normal = rel;
        else
            hit->normal = *delta;
        hal_VecNormalize(&hit->normal);
        Negate(&hit->normal);
        hit->t = 0.0f;
        hit->pos = *pos;
        hit->volume = hal_Rounded(__builtin_sqrtl((x87)centreRadius));
        return 1;
    }
    if (t > len)
        return 0;
    if (!hit)
        return 1;
    hit->dist = t;
    hit->normal = rel;
    hal_VecNormalize(&hit->normal);
    Negate(&hit->normal);
    hit->pos = p;
    hit->t = hal_Rounded((x87)t / len);
    hit->volume = hal_Rounded(__builtin_sqrtl((x87)centreRadius));
    return 1;
}
RE_HOOK(0x004A6F00, Sphere_SweepSphere);

// What World_RamObjects moves: an object's variables that start with its body.
typedef struct RamSlot {
    HalVec3 force;              // +00
    f32 time;                   // +0c
    u8 on;                      // +10
    u8 unk_11;
    u8 unk_12[2];
} RamSlot;                      // 0x14

typedef struct RamBody {
    ObjBody body;               // +000
    ModelInst* P32 inst;            // +030
    u8 unk_34[0x2f8 - 0x34];
    u32 id;                     // +2f8 0xffff = none
    u8 unk_2fc[0x3b4 - 0x2fc];
    RamSlot slot[5];            // +3b4 the pushes still to be applied
} RamBody;
_Static_assert(__builtin_offsetof(RamBody, slot) == 0x3b4, "RamBody");

// The push back on the craft that hit something, in the first free slot.
static void Recoil(RamBody* self, const GameObj* other, HalVec3 rel, const HalVec3* move)
{
    hal_VecNormalize(&rel);
    const x87 fx = (x87)move->z * rel.z + (x87)move->y * rel.y + (x87)move->x * rel.x;
    const f32 f = hal_Rounded(fx);
    const HalVec3* vel = &self->body.vel;
    if (!other->unk_10 || !(f > 0.0f) ||
        (x87)rel.z * vel->z + (x87)rel.y * vel->y + (x87)rel.x * vel->x >= 0.0f)
        return;
    rel.x = hal_Rounded((x87)rel.x * f);
    rel.y = hal_Rounded((x87)rel.y * f);
    rel.z = hal_Rounded((x87)rel.z * f);
    for (u32 i = 0; i < 5; i++) {
        RamSlot* s = &self->slot[i];
        if (!(s->time > 0.0f) && !s->on) {
            s->on = 1;
            s->force = rel;
            s->time = 0.1f;
            s->unk_11 = 1;
            break;
        }
    }
}

// The force on the object that was hit: its speed reversed, and the craft's added if they meet head on.
static void RamForce(HalVec3* out, const RamBody* self, const HalVec3* otherVel, const HalVec3* rel)
{
    x87 x = -(x87)otherVel->x;
    f32 y = hal_Rounded(-(x87)otherVel->y);
    f32 z = hal_Rounded(-(x87)otherVel->z);
    const HalVec3* vel = &self->body.vel;
    if (!((x87)rel->z * vel->z + (x87)rel->y * vel->y + (x87)rel->x * vel->x >= 0.0f)) {
        x += vel->x;
        y = hal_Rounded((x87)y + vel->y);
        z = hal_Rounded((x87)z + vel->z);
    }
    out->x = hal_Rounded(x * 20.0f);
    out->y = hal_Rounded((x87)y * 20.0f);
    out->z = hal_Rounded((x87)z * 20.0f);
}

// Damage is at least 10 for one kind of craft of the player and nothing otherwise.
static inline u16 RamDamage(u16 damage)
{
    if ((g_PlayerCraft[0]->unk_120 & 4) == 4)
        return damage < 10 ? 10 : damage;
    return 0;
}

// A craft moving against the drawn objects of lists 1 and 4: damages them and itself and takes a push back. Returns
// whether something was hit. Unused.
u8 __thiscall World_RamObjects(RamBody* self, f32 radius, f32 dt)
{
    const u32 lists[3] = { 1, 4, 0xffff };
    const HalVec3* pos = &self->body.frame.pos;
    const f32 loX = hal_Rounded((x87)pos->x - radius), hiX = hal_Rounded((x87)radius + pos->x);
    const f32 loY = hal_Rounded((x87)pos->y - radius), hiY = hal_Rounded((x87)radius + pos->y);
    const f32 loZ = hal_Rounded((x87)pos->z - radius), hiZ = hal_Rounded((x87)radius + pos->z);
    const u16 room = self->inst->unk_0e;
    u8 hitAny = 0;
    const u8* visible = NULL;
    if (g_LevelHasRooms && room != NO_ROOM)
        visible = Room_GetVisible(room);
    ModelHit hit;
    DamageMsg msg, sphereMsg;
    // Quirk: the sphere test sends whatever damage is left in its message.
    sphereMsg.damage = 0;

    for (u32 l = 0; lists[l] != 0xffff; l++) {
        u32 next;
        for (ObjId id = List_First(g_ObjLists[lists[l]], &next); id != NO_OBJECT; id = List_Next(&next)) {
            GameObj* o = Obj_Get(id);
            if (!o || (self->id != NO_OBJECT && self->id == o->id))
                continue;
            ModelInst* inst = (ModelInst*)o->inst;
            if (!inst || inst->flags & 0x10)
                continue;
            if (o->unk_10)
                ((AiRec*)(uintptr_t)o->unk_10)->flags &= ~0x40u;
            const ObjBody* body = (const ObjBody*)o->frame;
            if (!(body->vel.x < 0.0f || body->vel.x > 0.0f) && !(body->vel.y < 0.0f || body->vel.y > 0.0f) &&
                !(body->vel.z < 0.0f || body->vel.z > 0.0f))
                continue;
            if (g_LevelHasRooms && room != NO_ROOM) {
                const u16 other = inst->unk_0e;
                if (other != NO_ROOM && room != other && !(visible[other >> 3] & 1 << (other & 7)))
                    continue;
            }
            const f32* sphere = Model_GetBoundingSphere(inst);
            const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
            HalVec3 rel, move, start, end;
            rel.x = hal_Rounded((x87)pos->x - centre.x);
            rel.y = hal_Rounded((x87)pos->y - centre.y);
            rel.z = hal_Rounded((x87)pos->z - centre.z);
            move.x = hal_Rounded((x87)body->vel.x * dt);
            move.y = hal_Rounded((x87)body->vel.y * dt);
            move.z = hal_Rounded((x87)body->vel.z * dt);
            start = centre;
            end.x = hal_Rounded((x87)move.x + centre.x);
            end.y = hal_Rounded((x87)move.y + centre.y);
            end.z = hal_Rounded((x87)move.z + centre.z);
            // only what moves towards the craft, and whose box along the movement reaches the craft's
            if (!((x87)move.z * rel.z + (x87)move.y * rel.y + (x87)move.x * rel.x >= 0.0f))
                continue;
            const f32 r = hal_Rounded(__builtin_sqrtl((x87)sphere[3]));
            f32 lo, hi;
            lo = !(centre.x >= end.x) ? centre.x : end.x;
            hi = !(centre.x >= end.x) ? end.x : centre.x;
            if (!((x87)hi + r >= loX) || (x87)lo - r > hiX)
                continue;
            lo = !(centre.y >= end.y) ? centre.y : end.y;
            hi = !(centre.y >= end.y) ? end.y : centre.y;
            if (!((x87)hi + r >= loY) || (x87)lo - r > hiY)
                continue;
            lo = !(centre.z >= end.z) ? centre.z : end.z;
            hi = !(centre.z >= end.z) ? end.z : centre.z;
            if (!((x87)hi + r >= loZ) || (x87)lo - r > hiZ)
                continue;

            if (inst->def->shapes &&
                (!(__builtin_fabsl(move.x) < (double)1e-05f) || !(__builtin_fabsl(move.y) < (double)1e-05f) ||
                 !(__builtin_fabsl(move.z) < (double)1e-05f))) {
                if (!Model_SweepSphere(self->inst, &start, &move, r, &hit, 0x3f800000))
                    continue;
                const ObjId other = o->id;
                msg.sourceId = 0xffff;
                msg.ownerId = self->id;
                msg.kind = 0xe;
                HalVec3 n = move;
                hal_VecNormalize(&n);
                x87 d = (x87)n.z * hit.normal.z + (x87)n.y * hit.normal.y + (x87)n.x * hit.normal.x;
                d = !(d >= -0.85f) ? d * -1.0f : 0.0f;
                msg.damage = (u16)(s32)d;
                RamForce(&msg.force, self, &body->vel, &rel);
                msg.hit = &hit;
                msg.sound = -2;
                msg_SendToList(other, 5, &msg);
                if (msg.sound >= 0)
                    Sfx_PlayAt(&hit.pos, msg.sound);
                Recoil(self, o, rel, &move);
                msg.damage = RamDamage(msg.damage);
                msg.ownerId = other;
                msg.sound = -2;
                msg_SendToList(self->id, 5, &msg);
                if (msg.sound >= 0)
                    Sfx_PlayAt(&hit.pos, msg.sound);
            } else {
                if (!Sphere_SweepSphere(&start, &move, r, pos, radius, (CollideHit*)&hit))
                    continue;
                sphereMsg.sourceId = 0xffff;
                sphereMsg.ownerId = self->id;
                sphereMsg.kind = 0xe;
                const ObjId other = o->id;
                RamForce(&sphereMsg.force, self, &body->vel, &rel);
                sphereMsg.hit = &hit;
                sphereMsg.sound = -2;
                msg_SendToList(other, 5, &sphereMsg);
                if (sphereMsg.sound >= 0)
                    Sfx_PlayAt(&hit.pos, sphereMsg.sound);
                Recoil(self, o, rel, &move);
                sphereMsg.damage = RamDamage(sphereMsg.damage);
                sphereMsg.ownerId = other;
                sphereMsg.sound = -2;
                msg_SendToList(self->id, 5, &sphereMsg);
                if (sphereMsg.sound >= 0)
                    Sfx_PlayAt(&hit.pos, sphereMsg.sound);
            }
            if (o->unk_10)
                ((AiRec*)(uintptr_t)o->unk_10)->flags |= 0x40;
            hitAny = 1;
        }
    }
    return hitAny;
}
RE_HOOK(0x004A7440, World_RamObjects);
