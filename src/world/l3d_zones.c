// Trigger zones: volumes that act when the position of an object enters or leaves them.
#include "world/l3d_local.h"

#define g_Time        RE_GLOBAL(0x00543040, f32)

RE_FUNC(0x0043F420, u32, __fastcall, Script_Run_43F420, (const char* name, u8 a, LevelZone* zone, void* obj));

// The craft of a player, 0 or 1.
CraftVars* __thiscall Players_Get(Players* self, u32 index)
{
    if (index >= 2)
        return NULL;
    return self->craft[index];
}
RE_HOOK(0x00484A50, Players_Get);

// Walks a tree of planes (16 bytes: normal, distance). A node is two indices: the plane and the node to go to when pos
// is in front of it; behind it the next node follows. 0xFFFE ends the walk outside, 0xFFFF inside.
u8 __fastcall Zone_InVolume(const u16* nodes, const f32 (*planes)[4], const HalVec3* pos)
{
    const u16* node = nodes;
    for (;;) {
        const f32* p = planes[node[0]];
        long double d = (long double)pos->z * p[2] + (long double)pos->y * p[1] + (long double)pos->x * p[0] + p[3];
        u16 next;
        if (d > 0.0f) {
            next = node[1];
            if (next != 0xfffe && next != 0xffff)
                node = nodes + next * 2;
        } else {
            node += 2;
            next = node[0];
        }
        if (next == 0xfffe)
            return 0;
        if (next == 0xffff)
            return 1;
    }
}
RE_HOOK(0x00484980, Zone_InVolume);

enum { ZONE_BOX = 6, ZONE_SPHERE = 7, ZONE_PLANES = 8 };

static u8 Zone_Contains(const LevelZone* zone, u32 anyHeight, const HalVec3* pos, u8 shape)
{
    const f32* center = &zone->pos.x;
    if (shape == ZONE_SPHERE) {
        long double dx = (long double)center[0] - pos->x;
        long double dz = (long double)center[2] - pos->z;
        long double dy = anyHeight ? 0.0f : (long double)center[1] - pos->y;
        long double r = zone->radius;
        return !(r * r < dz * dz + dy * dy + dx * dx);
    }
    if (shape == ZONE_BOX) {
        const f32* size = &zone->e.size.x;
        long double dx = (long double)pos->x - center[0];
        f32 dz = F32((long double)pos->z - center[2]);
        if (!(dx >= 0.0f) || !(dz >= 0.0f) || dx > size[0] || dz > size[2])
            return 0;
        if (anyHeight)
            return 1;
        long double dy = (long double)pos->y - center[1];
        return dy >= 0.0f && !(dy > size[1]);
    }
    return Zone_InVolume(Zone_Nodes(zone), Zone_Planes(zone), pos);
}

static void Zone_DoAction(const ZoneAction* a, LevelZone* zone, void* obj)
{
    u32 ref = a->flagRef;
    if (ref != 0 && (ref & 0xffff) != 0xffff) {
        u32 bit = (ref & 0xffff0000) == 0x20000 ? ref & 0x7f : (ref & 0x7f) + 0x80;
        if (bit != 0) {
            u32* word = &g_LevelFlags[bit >> 5 & 3];
            u32 mask = 1u << (bit & 0x1f);
            if (a->flagOp == 0)
                *word &= ~mask;
            else if (a->flagOp == 1)
                *word |= mask;
            else if (a->flagOp == 2)
                *word ^= mask;
        }
    }
    ref = a->counterRef;
    if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0)
        g_LevelCounters[ref & 0x7f] += a->counterAdd;
    if (a->script != 0)
        Script_Run_43F420((const char*)zone + a->script, 1, zone, obj);
}

// Zone type 0xf steers the craft along a line: finds the closest point of the zone's polygon and, inside or outside as
// the zone says, hands the point and the direction away from the edge to the player's craft.
static void Zone_ApplyBoundary(const LevelZone* zone, u8 inside)
{
    const HalVec3* cam = &g_PlayerCraft->obj->body.frame.pos;
    HalVec3 p = {cam->x, 0.0f, cam->z};
    f32 best = 999999.0f;
    const u32* data = (const u32*)Zone_Nodes(zone) + zone->e.outline;
    u32 count = data[0];
    const HalVec3* points = (const HalVec3*)(data + 1);
    HalVec3 normal = {0.0f, 0.0f, 0.0f};    // undefined in the original when there is no edge
    HalVec3 closest = {0.0f, 0.0f, 0.0f};

    for (u32 i = 0; i < count; i++) {
        HalVec3 a = points[i];
        HalVec3 b = i == count - 1 ? points[0] : points[i + 1];
        long double dx = (long double)b.x - a.x;
        long double dy = 0.0f;
        f32 dz = F32((long double)b.z - a.z);
        HalVec3 v;
        v.x = F32((long double)p.x - a.x);
        v.y = p.y;
        v.z = F32((long double)p.z - a.z);
        long double dot = (long double)v.y * dy + (long double)v.z * dz + (long double)v.x * dx;
        f32 t = F32(dot);
        if (dot > 0.0f) {
            long double len = dy * dy + (long double)dz * dz + dx * dx;
            if (t >= len) {
                v.x = F32(v.x - dx);
                v.y = F32(v.y - dy);
                v.z = F32((long double)v.z - dz);
            } else {
                long double s = t / len;
                v.x = F32(v.x - dx * s);
                v.y = F32(v.y - dy * s);
                v.z = F32(v.z - dz * s);
            }
        }
        long double d = __builtin_sqrtl((long double)v.z * v.z + (long double)v.y * v.y + (long double)v.x * v.x);
        if (d < best) {
            best = F32(d);
            closest.x = p.x + v.x;
            cam = &g_PlayerCraft->obj->body.frame.pos;
            closest.y = cam->y;
            closest.z = p.z + v.z;
            normal.x = -dz;
            normal.y = 0.0f;
            normal.z = (f32)dx;
            hal_VecNormalize(&normal);
        }
    }

    u32 outside = zone->e.outside;
    u8 release = outside == 0 ? inside : !inside;
    if (release) {
        f32 limit = g_Time;
        CraftObj* craft = Players_Get(&g_Players, 0)->obj;
        craft->zoneNormal = (HalVec3){0.0f, 0.0f, 0.0f};
        g_PlayerCraft->statusFlags &= 0xffbfffff;
        g_PlayerCraft->statusFlags &= 0xefffffff;
        g_PlayerCraft->obj->zoneLimit = limit;
        g_PlayerCraft->obj->zoneActor = NULL;
        return;
    }
    if (outside != 0) {
        normal.x *= -1.0f;
        normal.y *= -1.0f;
        normal.z *= -1.0f;
    }
    LevelActor* target = NULL;
    u32 id = zone->e.target;
    if (id != 0 && (id & 0xffff) != 0xffff)
        target = L3d_GetById((u16)id);
    u32 flag = zone->e.flag;
    f32 limit = g_Time;
#define CRAFT (Players_Get(&g_Players, 0)->obj)
    if (!(limit > CRAFT->zoneLimit))
        return;
    CRAFT->zoneNormal = normal;
    CRAFT->zonePoint = closest;
    CRAFT->zoneActor = target;
#undef CRAFT
    g_PlayerCraft->statusFlags |= 0x400000;
    if (flag != 0)
        g_PlayerCraft->statusFlags |= 0x10000000;
    else
        g_PlayerCraft->statusFlags &= 0xefffffff;
}

// The zones watching an actor: ids by L3d_GetById with bit 31 set while inside, ended by -1. Tests
// pos against each and acts on the ones it has entered or left.
void __fastcall Zone_UpdateList(void* actor, const HalVec3* pos)
{
    u32* list = Actor_Watchers(actor);
    if (list == NULL)
        return;
    for (; *list != 0xffffffff; list++) {
        u32 entry = *list;
        LevelZone* zone = (LevelZone*)g_Level->byId[(entry & 0xffff) - 1];
        ZoneBlock* block;
        switch (zone->type) {
        case ACTORTYPE_ZONE: block = &zone->blockC; break;
        case ACTORTYPE_ZONE_D: block = &zone->d.block; break;
        case ACTORTYPE_ZONE_E:
        case ACTORTYPE_BOUNDARY: block = &zone->e.block; break;
        default: continue;
        }
        if (!LevelRef_TestFlag(block->flagRef) || !LevelRef_TestCounter(block->counterRef, block->count))
            continue;
        u8 shape = zone->shape;
        if (shape != ZONE_SPHERE && shape != ZONE_BOX && shape != ZONE_PLANES)
            continue;
        u8 inside = Zone_Contains(zone, block->anyHeight, pos, shape);
        if (inside == ((entry & 0x80000000) != 0))
            continue;
        *list = entry ^ 0x80000000;
        if (zone->type == ACTORTYPE_BOUNDARY)
            Zone_ApplyBoundary(zone, inside);
        else
            Zone_DoAction(inside ? &block->enter : &block->leave, zone, actor);
    }
}
RE_HOOK(0x00483FE0, Zone_UpdateList);
