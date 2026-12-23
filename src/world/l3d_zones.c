// Trigger zones: volumes that act when the position of an object enters or leaves them.
#include "world/l3d_local.h"

#define g_Unk_543040        RE_GLOBAL(0x00543040, f32)
#define g_Players_54C558    RE_ADDR(0x0054C558)

RE_FUNC(0x0043F420, u32, __fastcall, Script_Run_43F420, (const char* name, u8 a, LevelActor* zone, void* obj));

// The pointer at +0x1a8 + 4 * index of a structure, for index 0 and 1.
void* __thiscall Players_Get(void* self, u32 index)
{
    if (index >= 2)
        return NULL;
    return *(void* P32*)((u8*)self + 0x1a8 + index * 4);
}
RE_HOOK(0x00484A50, Players_Get);

// Walks a tree of planes (16 bytes: normal, distance). A node is two indices: the plane and the node to go to when pos
// is in front of it; behind it the next node follows. 0xFFFE ends the walk outside, 0xFFFF inside.
u8 __fastcall Zone_InVolume(const u16* nodes, const f32* planes, const HalVec3* pos)
{
    const u16* node = nodes;
    for (;;) {
        const f32* p = planes + node[0] * 4;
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

// One action set of a zone.
typedef struct ZoneAction {
    u32 flagRef;                // flag to change, 0 none
    u32 flagOp;                 // 0 clear, 1 set, 2 toggle
    u32 counterRef;             // counter to add to
    s32 counterAdd;
    u32 script;                 // offset from the record, 0 none
} ZoneAction;

typedef struct ZoneBlock {
    u32 flagRef;                // only with this flag set
    u32 counterRef;             // and this counter at least count
    s32 count;
    u32 anyHeight;              // spheres and boxes: ignore y
    ZoneAction enter;
    ZoneAction leave;
} ZoneBlock;

enum { ZONE_BOX = 6, ZONE_SPHERE = 7, ZONE_PLANES = 8 };

static u8 Zone_Contains(const u8* zone, u32 anyHeight, const HalVec3* pos, u8 shape)
{
    const f32* center = (const f32*)(zone + 0x10);
    if (shape == ZONE_SPHERE) {
        long double dx = (long double)center[0] - pos->x;
        long double dz = (long double)center[2] - pos->z;
        long double dy = anyHeight ? 0.0f : (long double)center[1] - pos->y;
        long double r = *(const f32*)(zone + 0x1c);
        return !(r * r < dz * dz + dy * dy + dx * dx);
    }
    if (shape == ZONE_BOX) {
        const f32* size = (const f32*)(zone + 0x28);
        long double dx = (long double)pos->x - center[0];
        f32 dz = F32((long double)pos->z - center[2]);
        if (!(dx >= 0.0f) || !(dz >= 0.0f) || dx > size[0] || dz > size[2])
            return 0;
        if (anyHeight)
            return 1;
        long double dy = (long double)pos->y - center[1];
        return dy >= 0.0f && !(dy > size[1]);
    }
    return Zone_InVolume(*(const u16* P32*)(zone + 0x24), *(const f32* P32*)(zone + 0x1c), pos);
}

static void Zone_DoAction(const ZoneAction* a, u8* zone, void* obj)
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
        Script_Run_43F420((const char*)zone + a->script, 1, (LevelActor*)zone, obj);
}

// Zone type 0xf steers the craft along a line: finds the closest point of the zone's polygon and, inside or outside as
// the zone says, hands the point and the direction away from the edge to the player's craft.
static void Zone_ApplyBoundary(const u8* zone, u8 inside)
{
    const HalVec3* cam = *(const HalVec3* P32*)(g_GameConfig + 0x6c);
    HalVec3 p = {cam->x, 0.0f, cam->z};
    f32 best = 999999.0f;
    const u32* data = (const u32*)*(const u32*)(zone + 0x24) + *(const u32*)(zone + 0x28);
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
            cam = *(const HalVec3* P32*)(g_GameConfig + 0x6c);
            closest.y = cam->y;
            closest.z = p.z + v.z;
            normal.x = -dz;
            normal.y = 0.0f;
            normal.z = (f32)dx;
            hal_VecNormalize(&normal);
        }
    }

    u32 outside = *(const u32*)(zone + 0x6c);
    u8 release = outside == 0 ? inside : !inside;
    if (release) {
        f32 limit = g_Unk_543040;
        u8* craft = *(u8* P32*)((u8*)Players_Get((void*)g_Players_54C558, 0) + 0x6c);
        *(HalVec3*)(craft + 0x314) = (HalVec3){0.0f, 0.0f, 0.0f};
        *(u32*)(g_GameConfig + 0x120) &= 0xffbfffff;
        *(u32*)(g_GameConfig + 0x120) &= 0xefffffff;
        *(f32*)(*(u8* P32*)(g_GameConfig + 0x6c) + 0x32c) = limit;
        *(void* P32*)(*(u8* P32*)(g_GameConfig + 0x6c) + 0x330) = NULL;
        return;
    }
    if (outside != 0) {
        normal.x *= -1.0f;
        normal.y *= -1.0f;
        normal.z *= -1.0f;
    }
    LevelActor* target = NULL;
    u32 id = *(const u32*)(zone + 0x74);
    if (id != 0 && (id & 0xffff) != 0xffff)
        target = L3d_GetById((u16)id);
    u32 flag = *(const u32*)(zone + 0x70);
    f32 limit = g_Unk_543040;
#define CRAFT (*(u8* P32*)((u8*)Players_Get((void*)g_Players_54C558, 0) + 0x6c))
    if (!(limit > *(f32*)(CRAFT + 0x32c)))
        return;
    *(HalVec3*)(CRAFT + 0x314) = normal;
    *(HalVec3*)(CRAFT + 0x320) = closest;
    *(LevelActor* P32*)(CRAFT + 0x330) = target;
#undef CRAFT
    *(u32*)(g_GameConfig + 0x120) |= 0x400000;
    if (flag != 0)
        *(u32*)(g_GameConfig + 0x120) |= 0x10000000;
    else
        *(u32*)(g_GameConfig + 0x120) &= 0xefffffff;
}

// The zones watching an object: a list at +0x34, ids by L3d_GetById with bit 31 set while inside, ended by -1. Tests
// pos against each and acts on the ones it has entered or left.
void __fastcall Zone_UpdateList(void* obj, const HalVec3* pos)
{
    u32* list = *(u32* P32*)((u8*)obj + 0x34);
    if (list == NULL)
        return;
    for (; *list != 0xffffffff; list++) {
        u32 entry = *list;
        u8* zone = (u8*)g_Level->byId[(entry & 0xffff) - 1];
        ZoneBlock* block;
        switch (*(u16*)zone) {
        case 0xc: block = (ZoneBlock*)(zone + 0x28); break;
        case 0xd: block = (ZoneBlock*)(zone + 0x3c); break;
        case 0xe:
        case 0xf: block = (ZoneBlock*)(zone + 0x34); break;
        default: continue;
        }
        if (!LevelRef_TestFlag(block->flagRef) || !LevelRef_TestCounter(block->counterRef, block->count))
            continue;
        u8 shape = zone[2];
        if (shape != ZONE_SPHERE && shape != ZONE_BOX && shape != ZONE_PLANES)
            continue;
        u8 inside = Zone_Contains(zone, block->anyHeight, pos, shape);
        if (inside == ((entry & 0x80000000) != 0))
            continue;
        *list = entry ^ 0x80000000;
        if (*(u16*)zone == 0xf)
            Zone_ApplyBoundary(zone, inside);
        else
            Zone_DoAction(inside ? &block->enter : &block->leave, zone, obj);
    }
}
RE_HOOK(0x00483FE0, Zone_UpdateList);
