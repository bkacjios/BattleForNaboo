// The path of a shot: the level, its scenery, the ground, then the objects.
#include "re/hook.h"
#include "main/model.h"
#include "craft/players.h"
#include "weapons/shot.h"

#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_Unk_54310c      RE_GLOBAL(0x0054310C, u8)
#define g_Unk_543120      RE_GLOBAL(0x00543120, const u16*)   // the map, its second word the size
#define g_Unk_543128      RE_GLOBAL(0x00543128, f32)
#define g_Unk_543130      RE_GLOBAL(0x00543130, f32)
#define g_Unk_543134      RE_GLOBAL(0x00543134, f32)
#define g_Unk_54313c      RE_GLOBAL(0x0054313C, f32)
#define g_BlastList       RE_GLOBAL(0x005430EC, ObjId)
#define g_Obstacles       RE_GLOBAL(0x005499AC, const u8*)    // records of 0x1c bytes: position, +0xc radius squared
#define g_Players         RE_GLOBAL(0x0054C558, Players)

RE_FUNC(0x0043B070, const u8*, __fastcall, Room_GetVisible, (u32 room));
RE_FUNC(0x00439580, u8, __fastcall, Level16_HitModel,
        (const HalVec3* pos, const HalVec3* move, f32 radius, ShotHit* hit, f32 maxT));
RE_FUNC(0x00457090, u8, __fastcall, World_HitActors, (const HalVec3* pos, const HalVec3* move, ShotHit* hit, f32 maxT));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, ShotHit* hit, u32 flags));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const HalVec3* pos, const HalVec3* move, ShotHit* hit, u32 flags));
RE_FUNC(0x0045A4A0, u32, __fastcall, Obstacle_First, (u32* next));
RE_FUNC(0x0045A4F0, u32, __fastcall, Obstacle_Next, (u32* next));
RE_FUNC(0x0045A270, void, __fastcall, Obstacle_Damage, (u32 id, DamageMsg* msg));

static inline void ScaleVec(HalVec3* v, f32 t)
{
    v->x = hal_Rounded((long double)v->x * t);
    v->y = hal_Rounded((long double)v->y * t);
    v->z = hal_Rounded((long double)v->z * t);
}

// Moves a shot for dt seconds. flags: 0x20 the level, 0x40 the scenery, 0x80 the objects of `list` except the two
// given. Returns whether something is in the way; out gets the nearest, hitId the object.
u8 __fastcall Shot_Sweep(u32 room, const ObjBody* body, f32 dt, u32 ignore1, u32 ignore2, ObjId list, u32* hitId,
                         u32 flags, ShotHit* out)
{
    const u8* visible = NULL;
    if (g_LevelHasRooms && (u16)room != 0xffff)
        visible = Room_GetVisible(room);
    u8 found = 0;
    HalVec3 pos = body->frame.pos;
    HalVec3 move;
    move.x = hal_Rounded((long double)body->vel.x * dt);
    move.y = hal_Rounded((long double)body->vel.y * dt);
    long double mz = (long double)body->vel.z * dt;
    move.z = hal_Rounded(mz);
    if ((mz * move.z + (long double)move.y * move.y) + (long double)move.x * move.x <= 1e-07f) {
        if (out != NULL)
            out->room = (u16)room;
        return 0;
    }
    *hitId = 0xffff;
    ShotHit world = { 0 };
    world.objId = 0xffff;
    u16 endRoom = (u16)room;
    f32 scale = 1.0f;           // how much of the move is left

    if (g_LevelHasRooms) {
        if (flags & 0x20) {
            if (World_HitRoom(room, &pos, &move, &world, flags)) {
                ScaleVec(&move, world.t);
                found = 1;
                scale = world.t;
                if (!(world.t > 0.0f))
                    goto clamp;
            }
            endRoom = world.room;
        }
        if ((flags & 0x40) && World_HitActors(&pos, &move, &world, 1.0f))
            goto scenery;
    } else if (!g_Unk_54310c) {
        if (!(flags & 0x60))
            goto objects;
        if (g_StartLevel == 0x10 && Level16_HitModel(&pos, &move, 0.1f, &world, 1.0f)) {
            ScaleVec(&move, world.t);
            found = 1;
            scale = world.t;
            if (!(world.t > 0.0f))
                goto clamp;
        }
        if (World_HitActors(&pos, &move, &world, 1.0f))
            goto scenery;
    } else {
        if (!(flags & 0x60))
            goto objects;
        f32 edge = hal_Rounded(((long double)(s32)g_Unk_543120[1] - g_Unk_54313c) * 4.0f / g_Unk_543130 - 10.0f);
        long double lowX = -(long double)g_Unk_543134 * 4.0f / g_Unk_543128 + 10.0f;
        f32 lowZ = hal_Rounded(-(long double)g_Unk_54313c * 4.0f / g_Unk_543130 + 10.0f);
        if (pos.x >= lowX && pos.z >= lowZ && pos.x <= edge && pos.z <= edge &&
            Ground_HitSegment(&pos, &move, &world, flags)) {
            ScaleVec(&move, world.t);
            found = 1;
            goto clamp;
        }
        goto objects;
    }
    if (!found)
        goto objects;
    goto clamp;

scenery:
    ScaleVec(&move, world.t);
    world.kind = SHOTHIT_SCENERY;
    found = 1;
    world.t = hal_Rounded((long double)world.t * scale);
    scale = world.t;

clamp:
    if (world.t < 0.0f)
        world.t = 0.0f;
    if (found && world.t == 0.0f)
        goto done;

objects:
    if (((long double)move.z * move.z + (long double)move.y * move.y) + (long double)move.x * move.x <= 1e-07f ||
        !(flags & 0x80))
        goto done;
    {
        HalVec3 lo, hi;
        long double ex = (long double)move.x + pos.x;
        f32 ey = hal_Rounded((long double)move.y + pos.y);
        f32 ez = hal_Rounded((long double)move.z + pos.z);
        if (pos.x < ex) {
            hi.x = hal_Rounded(ex);
            lo.x = pos.x;
        } else {
            lo.x = hal_Rounded(ex);
            hi.x = pos.x;
        }
        if (pos.y < ey) {
            lo.y = pos.y;
            hi.y = ey;
        } else {
            hi.y = pos.y;
            lo.y = ey;
        }
        if (pos.z < ez) {
            hi.z = ez;
            lo.z = pos.z;
        } else {
            lo.z = ez;
            hi.z = pos.z;
        }
        f32 best = 2.0f;
        u32 bestId = 0xffff;
        u8 hitObject = 0;
        ShotHit nearest;

        u32 next;
        for (ObjId id = List_First(list, &next); id != 0xffff; id = List_Next(&next)) {
            GameObj* obj = Obj_Get(id);
            if ((ignore2 != 0xffff && ignore2 == obj->id) || (ignore1 != 0xffff && ignore1 == obj->id))
                continue;
            ModelInst* inst = obj->inst;
            if (inst == NULL)
                continue;
            if (g_LevelHasRooms && (u16)room != 0xffff) {
                u16 r = RE_AT((u8*)inst + 0xe, u16);
                if (r != 0xffff && r != (u16)room && !(visible[r >> 3] & (1 << (r & 7))))
                    continue;
            }
            const f32* sphere = Model_GetBoundingSphere(inst);
            f32 cx = sphere[0], cy = sphere[1], cz = sphere[2], r2 = sphere[3];
            f32 r = hal_Rounded(__builtin_sqrtl(r2) + 0.2f);
            if ((long double)cx - r > hi.x || (long double)cx + r < lo.x || (long double)cz - r > hi.z ||
                (long double)cz + r < lo.z || (long double)cy - r > hi.y || (long double)cy + r < lo.y)
                continue;
            // Quirk: the test for a start inside the sphere subtracts the position twice.
            long double dx = (long double)cx - pos.x, dy = (long double)cy - pos.y, dz = (long double)cz - pos.z;
            long double ix = dx - pos.x, iy = dy - pos.y, iz = dz - pos.z;
            if (!((iy * iy + ix * ix) + iz * iz <= r2) &&
                (move.z * dz + move.y * dy) + move.x * dx < 0.0f)
                continue;
            if (!Model_RayTest(inst, &pos, &move, (ModelHit*)out, 1.0f) || !(out->t < best))
                continue;
            u8 atStart = out->t == 0.0f;
            out->objId = obj->id;
            best = out->t;
            out->kind = SHOTHIT_OBJECT;
            nearest = *out;
            bestId = id;
            hitObject = 1;
            if (atStart)
                break;
        }
        if (hitObject) {
            *out = nearest;
            out->t = hal_Rounded((long double)scale * out->t);
        } else {
            *out = world;
        }
        out->room = endRoom;
        *hitId = bestId;
        return found || hitObject;
    }

done:
    if (out != NULL) {
        *out = world;
        out->room = endRoom;
    }
    return found;
}
RE_HOOK(0x0049C6E0, Shot_Sweep);

// Damages everything within radius of pos, less with distance. skipId and skipId2 are left out, and so is the owner
// unless it is a player, who is hurt from four times less far.
void __fastcall Weapon_Blast(const HalVec3* pos, u32 damage, f32 radius, u32 skipId, u32 ownerId, u32 skipId2)
{
    f32 radius2 = hal_Rounded((long double)radius * radius);
    DamageMsg msg;
    msg.sourceId = 0xffff;
    msg.ownerId = ownerId;
    msg.kind = 8;
    msg.hit = NULL;
    msg.sound = -3;

    u32 next;
    for (ObjId id = List_First(g_BlastList, &next); id != 0xffff; id = List_Next(&next)) {
        GameObj* obj = Obj_Get(id);
        if (skipId == obj->id)
            continue;
        if (ownerId != 0xffff && ownerId == obj->id && g_Players.objId[0] != ownerId && g_Players.objId[1] != ownerId)
            continue;
        if (skipId2 == obj->id || obj->inst == NULL)
            continue;
        const f32* sphere = Model_GetBoundingSphere((ModelInst*)obj->inst);
        HalVec3 d;
        d.x = hal_Rounded((long double)sphere[0] - pos->x);
        d.y = hal_Rounded((long double)sphere[1] - pos->y);
        long double dz = (long double)sphere[2] - pos->z;
        d.z = hal_Rounded(dz);
        f32 r2 = sphere[3];
        long double d2 = (dz * d.z + (long double)d.y * d.y) + (long double)d.x * d.x;
        if (obj->id == ownerId)
            d2 *= 4.0f;
        if (d2 > (long double)r2 + radius2)
            continue;
        f32 reach = hal_Rounded(__builtin_sqrtl(r2) + radius);
        long double f = (reach - __builtin_sqrtl(d2)) / reach;
        if (!(f > 0.2f))
            f = 0.2f;
        msg.damage = (u16)(s32)((long double)(s32)(u16)damage * f);
        hal_VecNormalizeTo(&msg.force, &d);
        msg.force.x = hal_Rounded((long double)msg.force.x * 300.0f);
        msg.force.y = hal_Rounded((long double)msg.force.y * 300.0f);
        msg.force.z = hal_Rounded((long double)msg.force.z * 300.0f);
        msg_SendToList(obj->id, 5, &msg);
    }

    for (u32 id = Obstacle_First(&next); id != 0xffff; id = Obstacle_Next(&next)) {
        const u8* rec = g_Obstacles + (id & 0xffff) * 0x1c;
        const HalVec3* at = (const HalVec3*)rec;
        long double dx = (long double)pos->x - at->x;
        long double dy = (long double)pos->y - at->y;
        long double dz = (long double)pos->z - at->z;
        long double len = __builtin_sqrtl((dx * dx + dy * dy) + dz * dz);
        long double gap = len - __builtin_sqrtl(RE_AT(rec + 0xc, f32));
        f32 dist = hal_Rounded(gap);
        if (!(gap < radius))
            continue;
        f32 f = dist < 0.0f ? 1.0f : hal_Rounded(1.0f - (long double)dist * dist / radius2);
        msg.damage = (u16)(s32)((long double)(s32)(u16)damage * f);
        msg.force.x = pos->x - at->x;
        msg.force.y = pos->y - at->y;
        msg.force.z = pos->z - at->z;
        hal_VecNormalize(&msg.force);
        long double k = (long double)f * 20.0f;
        msg.force.x = hal_Rounded(k * msg.force.x);
        msg.force.y = hal_Rounded(k * msg.force.y);
        msg.force.z = hal_Rounded(k * msg.force.z);
        Obstacle_Damage(id, &msg);
    }
}
RE_HOOK(0x0049D1B0, Weapon_Blast);
