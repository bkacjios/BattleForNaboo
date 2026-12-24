// Movement against everything in a level. "t" of a hit is the part of the movement up to it.
#include "re/hook.h"
#include "ai/static_actor.h"
#include "main/hal_helper.h"
#include "sound/sound.h"
#include "weapons/shot.h"
#include "world/ground.h"
#include "world/sweep.h"

#include <math.h>
#include <string.h>

RE_FUNC(0x004A6240, x87_ret, __fastcall, RoomHits_Begin,
        (const RoomDef* room, const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, u32 flags));
RE_FUNC(0x004A6AA0, RoomHit*, __cdecl, RoomHits_Next, (void));
RE_FUNC(0x004A6D90, void, __fastcall, Sphere_FillHit, (const HalVec3* pos, const HalVec3* end, f32 radius, f32 dist, CollideHit* hit));
RE_FUNC(0x004A6F00, u8, __fastcall, Sphere_SweepSphere,
        (const HalVec3* pos, const HalVec3* delta, f32 radius, const HalVec3* centre, f32 centreRadius, CollideHit* hit));

#define g_RoomHitsDepth     RE_GLOBAL(0x0052BD38, s32)      // RoomHits_Begin may be nested
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_ObjLists          RE_ARRAY(0x005430A8, ObjId)
#define g_HitList           RE_GLOBAL(0x005430EC, ObjId)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);

enum { NO_OBJECT = 0xffff, LEVEL_COLLIDEMESH = 16 };

// The room of a model is not visible from "room".
static u8 IsHidden(u16 room, const ModelInst* inst, const u8* visible)
{
    const u16 other = inst->unk_0e;
    return g_LevelHasRooms && room != NO_ROOM && other != NO_ROOM && room != other && !(visible[other >> 3] & 1 << (other & 7));
}

// The nearest object that a moving sphere touches.
u8 __fastcall World_SweepObjects(u16 room, ObjId skip, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out)
{
    if ((long double)delta->x * delta->x + (long double)delta->y * delta->y + (long double)delta->z * delta->z < 0.0001f)
        return 0;
    const f32 radius2 = hal_Rounded((long double)radius * radius);
    const HalVec3 end = { hal_Rounded((long double)pos->x + delta->x), hal_Rounded((long double)pos->y + delta->y),
                          hal_Rounded((long double)pos->z + delta->z) };
    const HalVec3 max = { hal_Rounded((long double)(pos->x < end.x ? end.x : pos->x) + radius),
                          hal_Rounded((long double)(pos->y < end.y ? end.y : pos->y) + radius),
                          hal_Rounded((long double)(pos->z < end.z ? end.z : pos->z) + radius) };
    const HalVec3 min = { hal_Rounded((long double)(pos->x < end.x ? pos->x : end.x) - radius),
                          hal_Rounded((long double)(pos->y < end.y ? pos->y : end.y) - radius),
                          hal_Rounded((long double)(pos->z < end.z ? pos->z : end.z) - radius) };
    const u8* visible = g_LevelHasRooms && room != NO_ROOM ? Room_GetVisible(room) : NULL;

    CollideHit hit, best;
    hit.dist = 9999999.0f;
    f32 bestT = 2.0f;
    u8 found = 0;
    u32 next;
    for (ObjId id = List_First(g_HitList, &next); id != NO_OBJECT; id = List_Next(&next)) {
        const GameObj* obj = Obj_Get(id);
        if (obj == NULL || (skip != NO_OBJECT && skip == obj->id))
            continue;
        ModelInst* inst = obj->inst;
        if (inst == NULL || inst->flags & 0x10 || IsHidden(room, inst, visible))
            continue;

        const f32* sphere = Model_GetBoundingSphere(inst);
        const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
        const f32 size2 = sphere[3];
        if (!(inst->flags & 0x40)) {
            const long double x = (long double)centre.x - pos->x, y = (long double)centre.y - pos->y, z = (long double)centre.z - pos->z;
            if ((long double)size2 + radius2 < x * x + y * y + z * z &&
                (long double)hal_Rounded(x) * delta->x + (long double)hal_Rounded(z) * delta->z + (long double)hal_Rounded(y) * delta->y < 0.0f)
                continue;           // away from it
        }
        const f32 size = hal_Rounded(sqrtl(size2));
        if ((long double)centre.x - size > max.x || (long double)centre.x + size < min.x || (long double)centre.z - size > max.z ||
            (long double)centre.z + size < min.z || (long double)centre.y - size > max.y || (long double)centre.y + size < min.y)
            continue;

        // Quirk: a hit of the sphere itself is copied before its volume is set, and keeps that of Sphere_SweepSphere.
        u8 setVolume = 0;
        const u8 moves = !(fabsl(delta->x) < (double)1e-5f && fabsl(delta->y) < (double)1e-5f && fabsl(delta->z) < (double)1e-5f);
        if (inst->def->shapes != NULL && moves) {
            if (!Model_SweepSphere(inst, pos, delta, radius, (ModelHit*)&hit, 0x3f800000))
                continue;
            setVolume = 1;
        } else {
            if (!Sphere_SweepSphere(pos, delta, radius, &centre, size, &hit))
                continue;
            Sphere_FillHit(pos, &end, radius, hit.dist, &hit);
        }
        if (hit.t < bestT) {
            hit.type = 4;
            if (setVolume)
                hit.volume = size;
            best = hit;
            hit.volume = size;
            best.object = obj->id;
            bestT = hit.t;
            found = 1;
        }
    }
    if (out != NULL && found)
        *out = best;
    return found;
}
RE_HOOK(0x004A81B0, World_SweepObjects);

static void Crush(ObjId to, ObjId from, const HalVec3* vel, CollideHit* hit)
{
    DamageMsg msg = { .sourceId = NO_OBJECT, .ownerId = from, .kind = 14, .damage = 10, .hit = hit, .sound = -2 };
    msg.force.x = hal_Rounded((long double)vel->x * -20.0f);
    msg.force.y = hal_Rounded((long double)vel->y * -20.0f);
    msg.force.z = hal_Rounded((long double)vel->z * -20.0f);
    msg_SendToList(to, 5, &msg);
    if (msg.sound >= 0)
        Sfx_PlayAt(&hit->pos, msg.sound);
}

// Objects that move into the sphere damage "id" and are damaged; only in levels with rooms.
// Quirk: {1, 4} looks like the lists to search, but it is their number that counts: lists 0 and 1.
u8 __fastcall World_CrushObjects(u16 room, ObjId id, const HalVec3* pos, f32 radius)
{
    static const u32 lists[] = { 1, 4, 0xffff };
    if (!g_LevelHasRooms)
        return 0;
    const f32 minX = hal_Rounded((long double)pos->x - radius), maxX = hal_Rounded((long double)pos->x + radius);
    const f32 minZ = hal_Rounded((long double)pos->z - radius), maxZ = hal_Rounded((long double)pos->z + radius);
    const u8* visible = room != NO_ROOM ? Room_GetVisible(room) : NULL;
    HalVec3 still = { 0.0f, 0.0f, 0.0f };
    u8 found = 0;
    u32 i = 0;
    do {
        u32 next;
        for (ObjId other = List_First(g_ObjLists[i], &next); other != NO_OBJECT; other = List_Next(&next)) {
            GameObj* obj = Obj_Get(other);
            if (obj == NULL || (id != NO_OBJECT && id == obj->id))
                continue;
            ModelInst* inst = obj->inst;
            if (inst == NULL || inst->flags & 0x10)
                continue;
            const HalVec3* vel = &((ObjBody*)obj->frame)->vel;
            if (vel->x == 0.0f && vel->y == 0.0f && vel->z == 0.0f)
                continue;
            if (IsHidden(room, inst, visible))
                continue;
            const f32* sphere = Model_GetBoundingSphere(inst);
            const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
            const f32 size = hal_Rounded(sqrtl(sphere[3]));
            if ((long double)centre.x - size > maxX || (long double)centre.x + size < minX ||
                (long double)centre.z - size > maxZ || (long double)centre.z + size < minZ)
                continue;
            CollideHit hit;
            if (!Sphere_SweepSphere(pos, &still, radius, &centre, size, &hit))
                continue;
            hit.object = obj->id;
            const HalVec3 speed = *vel;
            Crush(hit.object, id, &speed, &hit);
            Crush(id, hit.object, &speed, &hit);
            found = 1;
        }
    } while (lists[++i] != 0xffff);
    return found;
}
RE_HOOK(0x004A8830, World_CrushObjects);

static u16 RoomBehind(const RoomHit* hit)
{
    return hit->link >> 16 & 0xfff;
}

// The rooms have z up, and a tenth of the game's size.
static HalVec3 ToRooms(const HalVec3* v)
{
    const RoomHeader* header = g_LevelData->header;
    return (HalVec3){ hal_Rounded((long double)v->x * 0.1f + header->origin.x), hal_Rounded((long double)v->z * 0.1f + header->origin.y),
                      hal_Rounded((long double)header->origin.z - (long double)v->y * 0.1f) };
}

static void FromRooms(HalVec3* out, const HalVec3* v)
{
    const RoomHeader* header = g_LevelData->header;
    const HalVec3 in = *v;
    out->x = hal_Rounded((long double)in.x * 10.0f - (long double)header->origin.x * 10.0f);
    out->y = hal_Rounded((long double)header->origin.z * 10.0f - (long double)in.z * 10.0f);
    out->z = hal_Rounded((long double)in.y * 10.0f - (long double)header->origin.y * 10.0f);
}

static void NormalFromRooms(HalVec3* out, const HalVec3* v)
{
    out->x = v->x;
    out->y = -v->z;
    out->z = v->y;
}

// A moving sphere against the rooms. Without a hit only "inRoom" and "object" of "out" are set.
// Quirk: "out" may be NULL only if nothing is hit.
u8 __fastcall World_SweepRooms(u16 room, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 flags)
{
    if (room >= g_LevelData->header->numRooms) {
        if (out != NULL)
            out->inRoom = room;
        return 0;
    }
    const f32 inverse = hal_Rounded(1.0f / sqrtl((long double)delta->z * delta->z + (long double)delta->y * delta->y +
                                                 (long double)delta->x * delta->x));
    const f32 length = hal_Rounded(sqrtl((long double)delta->x * delta->x + (long double)delta->y * delta->y +
                                         (long double)delta->z * delta->z));
    const HalVec3 dir = { hal_Rounded((long double)delta->x * inverse), hal_Rounded((long double)delta->z * inverse),
                          -hal_Rounded((long double)delta->y * inverse) };
    const HalVec3 start = ToRooms(pos);
    const u32 mask = flags & SWEEP_UNK_100 ? 0x202 : (flags & SWEEP_UNK_200) << 4 | 2;
    RoomHits_Begin(&g_LevelData->rooms[room], &start, &dir, length, hal_Rounded((long double)radius * 0.1f), mask);

    u8 found = 0;
    const RoomHit* hit;
    for (hit = RoomHits_Next(); hit != NULL; hit = RoomHits_Next()) {
        if (hit->flags & ROOMHIT_PORTAL)
            room = RoomBehind(hit);
        if (!(hit->flags & (ROOMHIT_UNK_1 | ROOMHIT_PORTAL))) {
            found = !((long double)length * 0.1f < hit->dist);
            break;
        }
    }
    if (out != NULL) {
        out->inRoom = room;
        out->object = NO_OBJECT;
    }
    g_RoomHitsDepth--;
    if (!found)
        return 0;

    NormalFromRooms(&out->normal, &hit->normal);
    const long double dist = (long double)hit->dist * 10.0f;
    out->dist = fabsl(dist) < (double)1e-5f ? 0.0f : hal_Rounded(dist);
    const long double t = (long double)out->dist / length;
    out->t = t < 1.0f ? hal_Rounded(t) : 1.0f;
    FromRooms(&out->pos, &hit->pos);
    out->type = HITTYPE_LEVEL;
    out->object = NO_OBJECT;
    return 1;
}
RE_HOOK(0x004A8C40, World_SweepRooms);

// Which room a movement ends in. When it hits something, "to" becomes the place and the result is 1.
u8 __fastcall World_TrackRoom(u16 room, const HalVec3* from, HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags)
{
    *roomOut = room;
    if (room >= g_LevelData->header->numRooms)
        return 0;
    const RoomDef* def = &g_LevelData->rooms[room];
    const HalVec3 start = ToRooms(from);
    HalVec3 end = ToRooms(to);
    const f32 size = hal_Rounded((long double)radius * 0.1f);
    if (def->flags & ROOMF_BOX) {
        const long double unit = 0.00390625f;
        if (def->min[2] * unit < (long double)end.z - size && def->min[1] * unit < (long double)end.y - size &&
            def->min[0] * unit < (long double)end.x - size && def->max[0] * unit > (long double)end.x + size &&
            def->max[1] * unit > (long double)end.y + size && def->max[2] * unit > (long double)end.z + size)
            return 0;
    }

    HalVec3 dir = { hal_Rounded((long double)end.x - start.x), hal_Rounded((long double)end.y - start.y),
                    hal_Rounded((long double)end.z - start.z) };
    const f32 length = hal_Rounded(hal_VecNormalize(&dir));
    RoomHits_Begin(def, &start, &dir, length, size, flags);
    u8 found = 0;
    for (const RoomHit* hit = RoomHits_Next(); hit != NULL; hit = RoomHits_Next()) {
        if (hit->flags & ROOMHIT_PORTAL) {
            *roomOut = RoomBehind(hit);
            continue;
        }
        end.x = hal_Rounded((long double)hit->dist * dir.x + start.x);
        end.y = hal_Rounded((long double)hit->dist * dir.y + start.y);
        end.z = hal_Rounded((long double)hit->dist * dir.z + start.z);
        if (normal != NULL)
            NormalFromRooms(normal, &hit->normal);
        found = 1;
        break;
    }
    g_RoomHitsDepth--;
    FromRooms(to, &end);
    return found;
}
RE_HOOK(0x004A8F90, World_TrackRoom);

// A moving point against the rooms.
u8 __fastcall World_HitRoom(u16 room, const HalVec3* pos, const HalVec3* delta, CollideHit* out, u32 flags)
{
    HalVec3 end = { hal_Rounded((long double)pos->x + delta->x), hal_Rounded((long double)pos->y + delta->y),
                    hal_Rounded((long double)pos->z + delta->z) };
    HalVec3 normal;
    u16 endRoom;
    if (!World_TrackRoom(room, pos, &end, &endRoom, 0.0f, &normal, ((flags & SWEEP_UNK_200) << 4) + 1)) {
        if (out != NULL)
            out->inRoom = endRoom;
        return 0;
    }
    if (out != NULL) {
        out->pos = end;
        out->normal = normal;
        const long double x = (long double)end.x - pos->x, y = (long double)end.y - pos->y, z = (long double)end.z - pos->z;
        const long double dist = sqrtl(z * z + y * y + x * x);
        const long double length = sqrtl((long double)delta->z * delta->z + (long double)delta->y * delta->y +
                                         (long double)delta->x * delta->x);
        out->dist = hal_Rounded(dist);
        out->inRoom = endRoom;
        out->type = HITTYPE_LEVEL;
        out->object = NO_OBJECT;
        out->t = hal_Rounded(dist / length);
    }
    return 1;
}
RE_HOOK(0x004A9340, World_HitRoom);

// Keeps the hit and shortens the movement to it. Returns 1 when nothing is left of it.
static u8 Shorten(HalVec3* delta, CollideHit* best, const CollideHit* hit)
{
    *best = *hit;
    delta->x = hal_Rounded((long double)delta->x * hit->t);
    delta->y = hal_Rounded((long double)delta->y * hit->t);
    delta->z = hal_Rounded((long double)delta->z * hit->t);
    return hit->t == 0.0f;
}

// A moving sphere against all that "flags" names. Quirk: after a hit the later tests get the shortened movement, and
// "t" of their hits is a part of that.
u8 __fastcall World_Sweep(u16 room, ObjId skip, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 flags)
{
    CollideHit hit, best;
    HalVec3 rest = *delta;
    u8 found = 0, done = 0;
    if (flags & SWEEP_LEVEL) {
        u8 touched = 0;
        if (g_LevelHasRooms)
            touched = World_SweepRooms(room, pos, &rest, radius, &hit, flags);
        else if (g_HasGround)
            touched = Ground_Sweep(pos, &rest, radius, (CollideHit*)&hit, flags);
        if (touched) {
            found = 1;
            done = Shorten(&rest, &best, &hit);
        }
    }
    if (!done && flags & SWEEP_FIXED) {
        if (g_StartLevel == LEVEL_COLLIDEMESH && CollideMesh_SweepSphere(pos, &rest, radius, &hit, 0x3f800000)) {
            found = 1;
            done = Shorten(&rest, &best, &hit);
        }
        if (!done && (g_LevelHasRooms || !g_HasGround) && StaticActors_SweepSphere(pos, &rest, radius, &hit, 1.0f)) {
            found = 1;
            done = Shorten(&rest, &best, &hit);
        }
    }
    if (!done && flags & SWEEP_OBJECTS && World_SweepObjects(room, skip, pos, &rest, radius, &hit)) {
        found = 1;
        best = hit;
    }
    if (out != NULL && found)
        *out = best;
    return found;
}
RE_HOOK(0x004A94F0, World_Sweep);
