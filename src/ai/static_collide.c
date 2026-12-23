// Finding the static actors along a segment or a moving sphere, the structures that are built for it, and the test
// against one actor's boxes on the ground levels.
#include "ai/static_local.h"
#include "main/model.h"

RE_VAR_DEF(0x00549960, 4, CollideHit* P32, g_SweepHit);
RE_VAR_DEF(0x00549964, 4, const HalVec3* P32, g_SweepFrom);
RE_VAR_DEF(0x0054996C, 4, const HalVec3* P32, g_SweepStep);
RE_VAR_DEF(0x00549994, 4, u16* P32, g_SweepVisited);
RE_VAR_DEF(0x00549998, 4, u16* P32, g_TreeNodes);
RE_VAR_DEF(0x0054999C, 4, u16* P32, g_RoomLists);

// The actor's model instance, lent now if it has none.
static inline ModelInst* HitInst(u32 index, LevelActor* a)
{
    if (a->unk_49[0] == 0)
        StaticActor_TakeSlot(index);
    return g_StaticPool->slots[a->unk_49[0] - 1].inst;
}

// The start of a tree walk: the t at which the segment crosses the middle of the tree, the half sizes of the nodes in t,
// and the directions.
static inline u32 SweepSetup(const HalVec3* from, const HalVec3* step, f32* tx, f32* tz)
{
    long double a = 1e8f, b = 1e8f;
    if (step->x < 0.0f || step->x > 0.0f)
        a = 1.0f / ((long double)g_TreeInvX * step->x);
    if (step->z < 0.0f || step->z > 0.0f)
        b = 1.0f / ((long double)g_TreeInvZ * step->z);
    *tx = hal_Rounded((0.5f - ((long double)from->x - g_TreeMinX) * g_TreeInvX) * a);
    *tz = hal_Rounded((0.5f - ((long double)from->z - g_TreeMinZ) * g_TreeInvZ) * b);
    for (s32 level = 4; level > 0; level--) {
        a *= 0.5f;
        b *= 0.5f;
        g_SweepHalfX[level] = hal_Rounded(a * g_TreeSizes[level]);
        g_SweepHalfZ[level] = hal_Rounded(b * g_TreeSizes[level]);
    }
    return (a > 0.0f ? 1 : 0) | (b > 0.0f ? 2 : 0);
}

u8 __fastcall StaticActors_HitSegment(const HalVec3* from, const HalVec3* step, CollideHit* hit, f32 maxT)
{
    if (g_NumStaticActors == 0)
        return 0;
    g_SweepStamp++;
    g_SweepHit = hit;
    g_SweepFrom = from;
    g_SweepStep = step;
    g_SweepMaxT = maxT;
    f32 tx, tz;
    u32 dirs = SweepSetup(from, step, &tx, &tz);
    return StaticTree_HitSegment(4, g_TreeNodes, 0, dirs, tx, tz) > 0;
}
RE_HOOK(0x00457090, StaticActors_HitSegment);

s32 __fastcall StaticTree_HitSegment(s32 level, const u16* nodes, u16 node, u32 dirs, f32 tx, f32 tz)
{
    s32 count = 0;
    if (level == 0) {
        u16 stamp = g_SweepStamp;
        for (const u16* p = nodes + node; *p != 0xffff; p++) {
            u16* seen = &g_SweepVisited[*p];
            if (*seen == stamp)
                continue;
            *seen = stamp;
            if (!StaticActor_HitSegment(*p, g_SweepFrom, g_SweepStep, g_SweepMaxT, g_SweepHit, 0xff))
                continue;
            if (g_SweepHit != NULL) {
                g_SweepHit->room = *p;
                g_SweepHit->type = 2;
                g_SweepMaxT = g_SweepHit->t;
            }
            count++;
        }
        return count;
    }

    u32 mask = 0xf;
    if (dirs & 1) {
        if (!(tx >= 0.0f))
            mask = 0xe;
        else if (tx > 1.0f)
            mask = 0xd;
    } else {
        if (!(tx >= 0.0f))
            mask = 0xd;
        else if (tx > 1.0f)
            mask = 0xe;
    }
    if (dirs & 2) {
        if (!(tz >= 0.0f))
            mask &= ~4u;
        else if (tz > 1.0f)
            mask &= ~8u;
    } else {
        if (!(tz >= 0.0f))
            mask &= ~8u;
        else if (tz > 1.0f)
            mask &= ~4u;
    }
    tx = hal_Rounded((long double)tx * 0.5f);
    tz = hal_Rounded((long double)tz * 0.5f);
    f32 hx = g_SweepHalfX[level], hz = g_SweepHalfZ[level];
    f32 xl = hal_Rounded((long double)tx - hx), xh = hal_Rounded((long double)hx + tx);
    f32 zl = hal_Rounded((long double)tz - hz), zh = hal_Rounded((long double)hz + tz);
    if (mask & 1) {
        if ((mask & 4) && nodes[node] != 0xffff)
            count = StaticTree_HitSegment(level - 1, nodes, nodes[node], dirs, xl, zl);
        if ((mask & 8) && nodes[node + 2] != 0xffff)
            count += StaticTree_HitSegment(level - 1, nodes, nodes[node + 2], dirs, xl, zh);
    }
    if (mask & 2) {
        if ((mask & 4) && nodes[node + 1] != 0xffff)
            count += StaticTree_HitSegment(level - 1, nodes, nodes[node + 1], dirs, xh, zl);
        if ((mask & 8) && nodes[node + 3] != 0xffff)
            count += StaticTree_HitSegment(level - 1, nodes, nodes[node + 3], dirs, xh, zh);
    }
    return count;
}
RE_HOOK(0x00457240, StaticTree_HitSegment);

u8 __fastcall StaticActors_SweepSphere(const HalVec3* from, const HalVec3* step, f32 radius, CollideHit* hit, f32 maxT)
{
    if (g_NumStaticActors == 0)
        return 0;
    g_SweepStamp++;
    g_SweepHit = hit;
    g_SweepRadius = radius;
    g_SweepFrom = from;
    g_SweepStep = step;
    g_SweepMaxT = maxT;
    f32 tx, tz;
    u32 dirs = SweepSetup(from, step, &tx, &tz);
    return StaticTree_SweepSphere(4, g_TreeNodes, 0, dirs, tx, tz) > 0;
}
RE_HOOK(0x004575D0, StaticActors_SweepSphere);

s32 __fastcall StaticTree_SweepSphere(s32 level, const u16* nodes, u16 node, u32 dirs, f32 tx, f32 tz)
{
    s32 count = 0;
    if (level == 0) {
        u16 stamp = g_SweepStamp;
        for (const u16* p = nodes + node; *p != 0xffff; p++) {
            u16* seen = &g_SweepVisited[*p];
            if (*seen == stamp)
                continue;
            *seen = stamp;
            const StaticActor* s = &g_StaticTable[*p];
            if (!(s->flags & STATICF_SOLID) || StaticActor_Gone(s->condition))
                continue;
            const HalVec3* from = g_SweepFrom;
            long double x = (long double)from->x - s->pos.x;
            long double y = (long double)from->y - s->pos.y;
            long double z = (long double)from->z - s->pos.z;
            f32 dist = hal_Rounded(__builtin_sqrtl(x * x + y * y + z * z));
            long double len = hal_VecLength(g_SweepStep);
            if (__builtin_sqrtl(s->radius2) + len + g_SweepRadius < dist)
                continue;
            ModelInst* inst = HitInst(*p, g_StaticActors[*p]);
            if (!Model_SweepSphere(inst, g_SweepFrom, g_SweepStep, g_SweepRadius, (ModelHit*)g_SweepHit,
                                   RE_AT(&g_SweepMaxT, u32)))
                continue;
            if (g_SweepHit != NULL) {
                g_SweepHit->room = *p;
                g_SweepHit->type = 2;
                g_SweepHit->object = 0xffff;
                g_SweepMaxT = g_SweepHit->t;
            }
            count++;
        }
        return count;
    }

    long double low = -(long double)g_SweepRadius;
    long double high = (long double)g_SweepRadius + 1.0f;
    u32 mask = 0xf;
    if (dirs & 1) {
        if (!(tx >= low))
            mask = 0xe;
        else if (!(high >= tx))
            mask = 0xd;
    } else {
        if (!(tx >= low))
            mask = 0xd;
        else if (!(high >= tx))
            mask = 0xe;
    }
    if (dirs & 2) {
        if (!(tz >= low))
            mask &= ~4u;
        else if (!(high >= tz))
            mask &= ~8u;
    } else {
        if (!(tz >= low))
            mask &= ~8u;
        else if (!(high >= tz))
            mask &= ~4u;
    }
    tx = hal_Rounded((long double)tx * 0.5f);
    tz = hal_Rounded((long double)tz * 0.5f);
    f32 hx = g_SweepHalfX[level], hz = g_SweepHalfZ[level];
    f32 xl = hal_Rounded((long double)tx - hx), xh = hal_Rounded((long double)hx + tx);
    f32 zl = hal_Rounded((long double)tz - hz), zh = hal_Rounded((long double)hz + tz);
    if (mask & 1) {
        if ((mask & 4) && nodes[node] != 0xffff)
            count = StaticTree_SweepSphere(level - 1, nodes, nodes[node], dirs, xl, zl);
        if ((mask & 8) && nodes[node + 2] != 0xffff)
            count += StaticTree_SweepSphere(level - 1, nodes, nodes[node + 2], dirs, xl, zh);
    }
    if (mask & 2) {
        if ((mask & 4) && nodes[node + 1] != 0xffff)
            count += StaticTree_SweepSphere(level - 1, nodes, nodes[node + 1], dirs, xh, zl);
        if ((mask & 8) && nodes[node + 3] != 0xffff)
            count += StaticTree_SweepSphere(level - 1, nodes, nodes[node + 3], dirs, xh, zh);
    }
    return count;
}
RE_HOOK(0x00457780, StaticTree_SweepSphere);

// Open levels without a ground map: the quadtree over all static actors, 4 levels deep.
void __cdecl StaticTree_Build(void)
{
    const StaticActor* s = g_StaticTable;
    long double r = __builtin_sqrtl(s->radius2);
    f32 minX = hal_Rounded(s->pos.x - r), maxX = hal_Rounded(r + s->pos.x);
    f32 minZ = hal_Rounded(s->pos.z - r), maxZ = hal_Rounded(r + s->pos.z);
    for (u32 i = 1; i < g_NumStaticActors; i++) {
        s = &g_StaticTable[i];
        r = __builtin_sqrtl(s->radius2);
        long double a = s->pos.x - r;
        if (a < minX)
            minX = hal_Rounded(a);
        a = r + s->pos.x;
        if (a > maxX)
            maxX = hal_Rounded(a);
        a = s->pos.z - r;
        if (a < minZ)
            minZ = hal_Rounded(a);
        a = r + s->pos.z;
        if (a > maxZ)
            maxZ = hal_Rounded(a);
    }
    g_TreeSizeX = hal_Rounded((long double)maxX - minX);
    g_TreeSizeZ = hal_Rounded((long double)maxZ - minZ);
    g_TreeMinX = minX;
    g_TreeMinZ = minZ;
    g_TreeInvX = hal_Rounded(1.0f / (long double)g_TreeSizeX);
    g_TreeInvZ = hal_Rounded(1.0f / (long double)g_TreeSizeZ);
    s32 nodes = StaticTree_CountNodes(4, minX, maxX, minZ, maxZ);
    u32 words = nodes + g_NumStaticActors;
    u16* mem = gsys_malloc(words * 2, 0);
    g_SweepVisited = mem;
    g_TreeNodes = mem + g_NumStaticActors;
    memset(mem, 0, words * 2);
    s32 cursor = 0;
    StaticTree_Fill(4, &cursor, minX, maxX, minZ, maxZ);
    g_SweepStamp = 1;
}
RE_HOOK(0x004581C0, StaticTree_Build);

// Whether a solid actor's sphere reaches into the square.
static inline u8 InSquare(const StaticActor* s, f32 minX, f32 maxX, f32 minZ, f32 maxZ)
{
    f32 r = hal_Rounded(__builtin_sqrtl(s->radius2));
    return !((long double)s->pos.x - r > maxX) && (long double)r + s->pos.x >= minX &&
           !((long double)s->pos.z - r > maxZ) && (long double)r + s->pos.z >= minZ;
}

// The words the tree of a square needs.
s32 __thiscall StaticTree_CountNodes(s32 level, f32 minX, f32 maxX, f32 minZ, f32 maxZ)
{
    s32 count = 0;
    for (u32 i = 0; i < g_NumStaticActors; i++)
        if ((g_StaticTable[i].flags & STATICF_SOLID) && InSquare(&g_StaticTable[i], minX, maxX, minZ, maxZ))
            count++;
    if (count == 0)
        return 0;
    if (level <= 0)
        return count + 1;
    f32 midZ = hal_Rounded(((long double)maxZ - minZ) * 0.5f + minZ);
    f32 midX = hal_Rounded(((long double)maxX - minX) * 0.5f + minX);
    s32 total = StaticTree_CountNodes(level - 1, minX, midX, minZ, midZ) + 4;
    total += StaticTree_CountNodes(level - 1, midX, maxX, minZ, midZ);
    total += StaticTree_CountNodes(level - 1, minX, midX, midZ, maxZ);
    total += StaticTree_CountNodes(level - 1, midX, maxX, midZ, maxZ);
    return total;
}
RE_HOOK(0x004583D0, StaticTree_CountNodes);

// Writes the node of a square at *cursor. Returns the number of actors in it; 0 writes nothing.
s32 __fastcall StaticTree_Fill(s32 level, s32* cursor, f32 minX, f32 maxX, f32 minZ, f32 maxZ)
{
    s32 node = *cursor;
    s32 count = 0;
    for (u32 i = 0; i < g_NumStaticActors; i++) {
        const StaticActor* s = &g_StaticTable[i];
        if (!(s->flags & STATICF_SOLID) || !InSquare(s, minX, maxX, minZ, maxZ))
            continue;
        if (level == 0) {
            g_TreeNodes[*cursor] = (u16)i;
            (*cursor)++;
        }
        count++;
    }
    if (count == 0)
        return 0;
    if (level <= 0) {
        g_TreeNodes[*cursor] = 0xffff;
        (*cursor)++;
        return count;
    }
    f32 midZ = hal_Rounded(((long double)maxZ - minZ) * 0.5f + minZ);
    *cursor += 4;
    g_TreeNodes[node] = (u16)*cursor;
    f32 midX = hal_Rounded(((long double)maxX - minX) * 0.5f + minX);
    if (!StaticTree_Fill(level - 1, cursor, minX, midX, minZ, midZ))
        g_TreeNodes[node] = 0xffff;
    g_TreeNodes[node + 1] = (u16)*cursor;
    if (!StaticTree_Fill(level - 1, cursor, midX, maxX, minZ, midZ))
        g_TreeNodes[node + 1] = 0xffff;
    g_TreeNodes[node + 2] = (u16)*cursor;
    if (!StaticTree_Fill(level - 1, cursor, minX, midX, midZ, maxZ))
        g_TreeNodes[node + 2] = 0xffff;
    g_TreeNodes[node + 3] = (u16)*cursor;
    if (!StaticTree_Fill(level - 1, cursor, midX, maxX, midZ, maxZ))
        g_TreeNodes[node + 3] = 0xffff;
    return count;
}
RE_HOOK(0x00458560, StaticTree_Fill);

// An actor's sphere in the room boxes' units.
typedef struct RoomSphere {
    s16 x, z, y;
    s16 pad;
    s32 radius2;
} RoomSphere;

static inline s32 AxisDist2(s32 v, s32 min, s32 max)
{
    s32 d = v - min;
    if (d >= 0) {
        d = v - max;
        if (d <= 0)
            return 0;
    }
    return d * d;
}

// Room bounds: min at +0x2a, max at +0x36, the axes in the order of RoomSphere.
static inline u8 SphereInRoom(const RoomSphere* c, const u8* room)
{
    const s16* min = (const s16*)(room + 0x2a);
    const s16* max = (const s16*)(room + 0x36);
    s32 d = AxisDist2(c->x, min[0], max[0]);
    d += AxisDist2(c->z, min[1], max[1]);
    d += AxisDist2(c->y, min[2], max[2]);
    return d < c->radius2;
}

// Levels with rooms: the list of static actors of every room, and the light of each actor from its first room.
void __cdecl StaticRooms_Build(void)
{
    const f32* origin = (const f32*)(*(u8* P32*)g_LevelData + 0x40);
    f32 ox = origin[0], oz = origin[1], oy = origin[2];
    RoomSphere* temp = gsys_malloc(g_NumStaticActors * 12, 8);
    for (u32 i = 0; i < g_NumStaticActors; i++) {
        const StaticActor* s = &g_StaticTable[i];
        temp[i].x = (s16)(s32)(((long double)s->pos.x * 0.1f + ox) * 256.0f);
        temp[i].z = (s16)(s32)(((long double)s->pos.z * 0.1f + oz) * 256.0f);
        temp[i].y = (s16)(s32)(((long double)oy - (long double)s->pos.y * 0.1f) * 256.0f);
        s32 r = (s32)(__builtin_sqrtl(s->radius2) * 0.1f * 256.0f);
        temp[i].radius2 = r * r;
    }

    u32 numRooms = *(u16*)(*(u8* P32*)g_LevelData + 0x14);
    const u8* rooms = *(u8* P32*)((u8*)g_LevelData + 0x10);
    u32 words = numRooms;
    for (u32 room = 0; room < *(u16*)(*(u8* P32*)g_LevelData + 0x14); room++) {
        u32 found = 0;
        for (u32 i = 0; i < g_NumStaticActors; i++) {
            if (SphereInRoom(&temp[i], rooms + room * 0x40)) {
                if (g_StaticTable[i].room == 0xffff)
                    g_StaticTable[i].room = (u16)room;
                found++;
            }
        }
        if (found != 0)
            words += found + 1;
    }

    g_RoomLists = gsys_malloc(words * 2, 0);
    rooms = *(u8* P32*)((u8*)g_LevelData + 0x10);
    u32 offset = *(u16*)(*(u8* P32*)g_LevelData + 0x14);
    for (u32 room = 0; room < *(u16*)(*(u8* P32*)g_LevelData + 0x14); room++) {
        u32 found = 0;
        for (u32 i = 0; i < g_NumStaticActors; i++) {
            if (SphereInRoom(&temp[i], rooms + room * 0x40)) {
                g_RoomLists[offset + found] = (u16)i;
                found++;
            }
        }
        if (found != 0) {
            g_RoomLists[room] = (u16)offset;
            offset += found;
            g_RoomLists[offset] = 0xffff;
            offset++;
        } else {
            g_RoomLists[room] = 0xffff;
        }
    }

    for (u32 i = 0; i < g_NumStaticActors; i++)
        StaticActor_Shade((u8*)g_StaticActors[i], &g_StaticTable[i].pos, g_StaticTable[i].room);
    gsys_free(temp);
}
RE_HOOK(0x00458800, StaticRooms_Build);

static inline long double ClampCell(long double v, u32 cells)
{
    if (v < 0.0f)
        return 0.0f;
    long double last = (long double)(s32)(cells - 1);
    return v > last ? last : v;
}

// The ground map cells under an actor's sphere: sets the walk and returns the first cell's index.
s32 __fastcall StaticCells_First(const StaticActor* actor)
{
    const GroundMap* map = (const GroundMap*)g_Map;
    long double u = ((long double)g_MapOriginX + actor->pos.x) * g_MapScaleX * 0.0625f;
    f32 v = hal_Rounded(((long double)g_MapOriginZ + actor->pos.z) * g_MapScaleZ * 0.0625f);
    long double r = __builtin_sqrtl(actor->radius2);
    f32 ru = hal_Rounded(r * g_MapScaleX * 0.0625f);
    f32 rv = hal_Rounded(r * g_MapScaleZ * 0.0625f);
    f32 u0 = hal_Rounded(u - ru);
    f32 v0 = hal_Rounded((long double)v - rv);
    f32 u1 = hal_Rounded(ru + u);
    long double v1 = (long double)rv + v;
    u0 = hal_Rounded(ClampCell(u0, map->width));
    u1 = hal_Rounded(ClampCell(u1, map->width));
    v0 = hal_Rounded(ClampCell(v0, map->height));
    v1 = ClampCell(v1, map->height);
    s32 column = (s32)u0;
    g_CellColumn0 = column;
    s32 row = (s32)v0;
    g_CellRow0 = row;
    g_CellColumn1 = (s32)u1;
    g_CellRow1 = (s32)v1;
    g_CellColumn = column;
    g_CellRow = row;
    return map->width * row + column;
}
RE_HOOK(0x00459410, StaticCells_First);

// The next cell of the walk, -1 at its end.
static inline s32 NextCell(void)
{
    s32 column = g_CellColumn + 1;
    s32 last = g_CellColumn1;
    g_CellColumn = column;
    if (column > last) {
        s32 row = g_CellRow + 1;
        s32 lastRow = g_CellRow1;
        g_CellRow = row;
        if (row > lastRow)
            return -1;
        column = g_CellColumn0;
        g_CellColumn = column;
    }
    return (s32)((const GroundMap*)g_Map)->width * g_CellRow + column;
}

// Levels with a ground map: each cell gets the list of the solid actors on it. An entry's upper bits say in which
// neighbouring cells the actor is too.
void __cdecl StaticCells_Build(void)
{
    s32 entries = 0, used = 0;
    for (u32 i = 0; i < g_NumStaticActors; i++) {
        if (!(g_StaticTable[i].flags & STATICF_SOLID))
            continue;
        for (s32 c = StaticCells_First(&g_StaticTable[i]); c != -1; c = NextCell()) {
            MapCell* cell = &((const GroundMap*)g_Map)->cells[c];
            if (cell->list++ == 0)
                used++;
            entries++;
        }
    }
    g_CellLists = gsys_malloc((entries + used) * 2 + 2, 0);

    const GroundMap* map = (const GroundMap*)g_Map;
    u32 offset = 1;
    for (u32 row = 0; row < map->height; row++) {
        for (s32 column = 0; column < map->width; column++) {
            MapCell* cell = &map->cells[map->width * row + column];
            u16 n = cell->list;
            if (n != 0) {
                cell->list = (u16)offset;
                g_CellLists[offset & 0xffff] = 0;
                offset += n + 1;
            }
        }
    }

    for (u32 i = 0; i < g_NumStaticActors; i++) {
        if (!(g_StaticTable[i].flags & STATICF_SOLID))
            continue;
        for (s32 c = StaticCells_First(&g_StaticTable[i]); c != -1; c = NextCell()) {
            u16 list = ((const GroundMap*)g_Map)->cells[c].list;
            g_CellLists[list]++;
            g_CellLists[list + g_CellLists[list]] = (u16)i;
        }
    }

    map = (const GroundMap*)g_Map;
    for (s32 row = 0; row < map->height; row++) {
        for (s32 column = 0; column < map->width; column++) {
            u16 list = map->cells[map->width * row + column].list;
            if (list == 0 || g_CellLists[list] < 1)
                continue;
            s32 k = 1;
            do {
                u16* entry = &g_CellLists[list + k];
                u16 index = *entry;
                if (StaticCells_Has(index, column - 1, row))
                    *entry |= 0x8000;
                if (StaticCells_Has(index, column, row + 1))
                    *entry |= 0x4000;
                if (StaticCells_Has(index, column + 1, row))
                    *entry |= 0x2000;
                if (StaticCells_Has(index, column, row - 1))
                    *entry |= 0x1000;
                k++;
            } while (k <= g_CellLists[list]);
        }
    }
}
RE_HOOK(0x00458FE0, StaticCells_Build);

// Quirk: column == width and row == height pass, and read the neighbouring row or behind the cells.
u8 __fastcall StaticCells_Has(u16 index, s32 column, s32 row)
{
    const GroundMap* map = (const GroundMap*)g_Map;
#ifdef RE_FIXES
    if (column < 0 || column >= map->width || row < 0 || row >= map->height)
#else
    if (column < 0 || column > map->width || row < 0 || row > map->height)
#endif
        return 0;
    u16 list = map->cells[map->width * row + column].list;
    if (list == 0)
        return 0;
    for (s32 k = 1; k <= g_CellLists[list]; k++)
        if ((g_CellLists[list + k] & 0xfff) == index)
            return 1;
    return 0;
}
RE_HOOK(0x00459670, StaticCells_Has);

// The segment from `from` along step against the actor's boxes, up to maxT. mask: 1 position, 2 normal, 4 unit length
// for the normal of a start inside, 8 distance, 0x10 volume. Returns whether a box is entered first.
u8 __fastcall StaticActor_HitSegment(u32 index, const HalVec3* from, const HalVec3* step, f32 maxT, CollideHit* hit,
                                     u32 mask)
{
    const StaticActor* s = &g_StaticTable[index];
    if (!(s->flags & STATICF_SOLID) || StaticActor_Gone(s->condition))
        return 0;
    if (!Ray_HitsSphere(&s->pos.x, from, step))
        return 0;
    const ObstacleBox* P32 boxes;
    s32 n = StaticActor_GetBoxes(index, &boxes);
    u8 found = 0;
    f32 best = maxT;
    s32 face = 0, hitBox = 0;
    for (s32 i = 0; i < n; i++) {
        const ObstacleBox* box = &boxes[i];
        f32 rx = hal_Rounded((long double)from->x - box->center.x);
        f32 ry = hal_Rounded((long double)from->y - box->center.y);
        f32 rz = hal_Rounded((long double)from->z - box->center.z);
        const f32* halves = &box->half.x;
        f32 t = 0.0f;
        f32 saved = best;
        s32 entered = 0, a;
        for (a = 0; a < 3; a++) {
            const HalVec3* axis = &box->axis[a];
            f32 o = hal_Rounded((long double)rz * axis->z + (long double)ry * axis->y + (long double)rx * axis->x);
            f32 d = hal_Rounded((long double)axis->y * step->y + (long double)axis->x * step->x +
                                (long double)axis->z * step->z);
            f32 half = halves[a];
            if (!(d < 0.0f || d > 0.0f)) {
                if (!(o <= half) || !(-(long double)half <= o))
                    break;
                continue;
            }
            f32 at = hal_Rounded(((long double)half - o) / d);
            if (d < 0.0f) {
                if (!(at <= best))
                    break;
                if (at > t) {
                    t = at;
                    entered = a + 1;
                }
                long double leave = (-(long double)half - o) / d;
                if (!(leave >= t))
                    break;
                if (leave < best)
                    best = hal_Rounded(leave);
            } else {
                if (!(at >= t))
                    break;
                if (at < best)
                    best = at;
                long double enter = (-(long double)half - o) / d;
                if (!(enter <= best))
                    break;
                if (enter > t) {
                    t = hal_Rounded(enter);
                    entered = -(a + 1);
                }
            }
        }
        if (a == 3) {
            face = entered;
            hitBox = i;
            best = t;
            found = 1;
        } else {
            best = saved;
        }
    }
    if (!found)
        return 0;

    hit->t = best;
    if (mask & 1) {
        hit->pos.x = hal_Rounded((long double)best * step->x + from->x);
        hit->pos.y = hal_Rounded((long double)best * step->y + from->y);
        hit->pos.z = hal_Rounded((long double)best * step->z + from->z);
    }
    if (mask & 8) {
        long double x = (long double)hit->pos.x - from->x;
        long double y = (long double)hit->pos.y - from->y;
        long double z = (long double)hit->pos.z - from->z;
        hit->dist = hal_Rounded(__builtin_sqrtl(z * z + y * y + x * x));
    }
    hit->type = 2;
    hit->room = (u16)index;
    const ObstacleBox* box = &boxes[hitBox];
    if (mask & 2) {
        if (face == 0) {
            hit->normal = *step;
            if (mask & 4) {
                long double x = hit->normal.x, y = hit->normal.y, z = hit->normal.z;
                long double inv = 1.0f / __builtin_sqrtl(x * x + y * y + z * z);
                hit->normal.x = hal_Rounded(inv * hit->normal.x);
                hit->normal.y = hal_Rounded(inv * hit->normal.y);
                hit->normal.z = hal_Rounded(inv * hit->normal.z);
            }
        } else if (face > 0) {
            hit->normal = box->axis[face - 1];
        } else {
            const HalVec3* a = &box->axis[-face - 1];
            hit->normal = (HalVec3){ -a->x, -a->y, -a->z };
        }
    }
    if (mask & 0x10)
        hit->volume = hal_Rounded((long double)box->half.z * box->half.y * box->half.x * 8.0f);
    return found;
}
RE_HOOK(0x004761C0, StaticActor_HitSegment);
