// Sweeping a sphere along a step against the obstacles that stand on the ground.
#include "re/hook.h"
#include "hal/hal.h"
#include "ai/ai.h"
#include "world/ground.h"

RE_VAR(0x005499AC, const Obstacle* P32, g_StaticTable);
#define g_Map             RE_GLOBAL(0x00543120, const GroundMap* P32)
RE_VAR(0x00543124, const u16* P32, g_CellLists);   // at a cell's index: the count, then the entries
RE_VAR_DEF(0x00543124, 4, const u16* P32, g_CellLists);
#define g_MapScaleX       RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ       RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX      RE_GLOBAL(0x00543134, f32)
#define g_MapOriginZ      RE_GLOBAL(0x0054313C, f32)
#define g_LevelFlags      RE_ARRAY(0x00543110, u32)            // [4]

RE_FUNC(0x0045A570, s32, __fastcall, Obstacle_GetBoxes, (u32 index, const ObstacleBox* P32* out));

// Which way the map walk left a cell; a list entry with that bit was already tested in the cell before.
enum { WALK_XNEG = 0x2000, WALK_ZNEG = 0x4000, WALK_XPOS = 0x8000, WALK_ZPOS = 0x1000 };

// The start of the sweep has been brought into a box grown by the radius; here the box's edges and corners, which are
// rounded, are tested. start and dir are in the box's axes, *t the entry into the grown box. Returns whether *t stays or
// is moved to a later contact; then out gets the point of the box and *face 4.
u8 __fastcall Box_SweepEdges(const f32* start, const f32* dir, f32 radius, const f32* half, f32* out, f32* t, s32* face)
{
    f32 end[3], clamped[3];
    s32 numOutside = 0, inside = -1;
    for (s32 i = 0; i < 3; i++) {
        long double e = (long double)dir[i] * *t + start[i];
        end[i] = hal_Rounded(e);
        if (e > half[i]) {
            clamped[i] = half[i];
            numOutside++;
        } else if (end[i] < -(long double)half[i]) {
            clamped[i] = -half[i];
            numOutside++;
        } else {
            inside = i;
        }
    }
    if (numOutside < 2)
        return 1;
    if (*face == 0) {
        long double sum = 0.0f;
        for (s32 i = 0; i < 3; i++) {
            if (i != inside) {
                long double v = (long double)start[i] - clamped[i];
                sum += v * v;
            }
        }
        if (!(sum > (long double)radius * radius))
            return 1;
    }

    f32 best = 0.0f;
    f32 a = 0.0f;
    long double b = 0, c = 0;
    f32 disc;
    if (numOutside == 3) {
        // The face reached first gives the edges to test.
        for (s32 i = 0; i < 3; i++) {
            if (dir[i] != 0.0f) {
                long double at = ((long double)clamped[i] - end[i]) / dir[i];
                if (!(at < 0.0f) && (inside == -1 || at < best)) {
                    best = hal_Rounded(at);
                    inside = i;
                }
            }
        }
        for (s32 i = 0; i < 3; i++) {
            f32 v = hal_Rounded((long double)start[i] - clamped[i]);
            if (i == 0) {
                a = hal_Rounded((long double)v * v);
                b = (long double)v * dir[0];
                c = (long double)dir[0] * dir[0];
            } else {
                a = hal_Rounded((long double)v * v + a);
                b += (long double)v * dir[i];
                c += (long double)dir[i] * dir[i];
            }
        }
        f32 cs = hal_Rounded(c);
        if (!(b < 0.0f))
            return 0;
        best = hal_Rounded((long double)best + *t);
        long double d = b * b - ((long double)a - (long double)radius * radius) * c;
        disc = hal_Rounded(d);
        if (!(d < 0.0f)) {
            long double q = -(c * best + b);
            if (!(q > 0.0f) || !(disc < q * q)) {
                c = cs;
                inside = -1;
                goto solve;
            }
        }
        if (inside >= 0)
            clamped[inside] = -clamped[inside];
    } else {
        clamped[inside] = dir[inside] > 0.0f ? half[inside] : -half[inside];
    }

    // The edge along the remaining axis.
    s32 free = inside;
    for (s32 i = 0; i < 3; i++) {
        if (i == free)
            continue;
        f32 v = hal_Rounded((long double)start[i] - clamped[i]);
        if (i == 0 || (i == 1 && free == 0)) {
            a = hal_Rounded((long double)v * v);
            b = (long double)v * dir[i];
            c = (long double)dir[i] * dir[i];
        } else {
            a = hal_Rounded((long double)v * v + a);
            b += (long double)v * dir[i];
            c += (long double)dir[i] * dir[i];
        }
    }
    {
        f32 cs = hal_Rounded(c);
        if (!(b < 0.0f))
            return 0;
        f32 r2 = hal_Rounded((long double)radius * radius);
        long double d = b * b - ((long double)a - r2) * c;
        disc = hal_Rounded(d);
        if (d < 0.0f)
            return 0;
        if (free >= 0 && dir[free] != 0.0f) {
            long double q = -((((long double)clamped[free] - end[free]) / dir[free] + *t) * c + b);
            bool corner = q > 0.0f && disc < q * q;
            if (!corner) {
                long double q2 = -(c * best + b);
                if (q2 < 0.0f)
                    return 0;
                if (disc > q2 * q2)
                    return 0;
            } else {
                // Past the end of the edge: the corner.
                long double v = (long double)start[free] - clamped[free];
                b += v * dir[free];
                cs = hal_Rounded((long double)dir[free] * dir[free] + cs);
                disc = hal_Rounded(b * b - ((v * v + a) - r2) * cs);
                if (disc < 0.0f)
                    return 0;
                free = -1;
            }
        }
        inside = free;
        c = cs;
    }

solve:
    {
        long double at = (-b - __builtin_sqrtl(disc)) / c;
        best = hal_Rounded(at);
        if (at > 1.0f)
            return 0;
    }
    *t = best;
    *face = 4;
    for (s32 i = 0; i < 3; i++) {
        if (i != inside)
            out[i] = clamped[i];
        else
            out[i] = hal_Rounded((long double)best * dir[i] + start[i]);
    }
    return 1;
}
RE_HOOK(0x0047D2E0, Box_SweepEdges);

// The slabs of a box in its own axes. Returns whether the step passes them; *t is the entry (0 for a start inside),
// *face the face entered: axis + 1, negated for the far face.
static inline u8 Box_EnterSlabs(const ObstacleBox* box, const HalVec3* from, const HalVec3* step, f32 radius, f32 best,
                                f32* o, f32* d, f32* half, f32* t, s32* face)
{
    f32 rx = hal_Rounded((long double)from->x - box->center.x);
    f32 ry = hal_Rounded((long double)from->y - box->center.y);
    f32 rz = hal_Rounded((long double)from->z - box->center.z);
    const f32* sizes = &box->half.x;
    for (s32 a = 0; a < 3; a++) {
        const HalVec3* axis = &box->axis[a];
        o[a] = hal_Rounded(((long double)rz * axis->z + (long double)ry * axis->y) + (long double)rx * axis->x);
        d[a] = hal_Rounded(((long double)axis->z * step->z + (long double)step->x * axis->x) +
                           (long double)axis->y * step->y);
        half[a] = sizes[a];
        long double r = (long double)sizes[a] + radius;
        if (d[a] == 0.0f) {
            if (o[a] > r || o[a] < -r)
                return 0;
            continue;
        }
        long double at = (r - o[a]) / d[a];
        if (d[a] < 0.0f) {
            if (at > best)
                return 0;
            if (at > *t) {
                *t = hal_Rounded(at);
                *face = a + 1;
            }
            long double leave = (-r - o[a]) / d[a];
            if (leave < *t)
                return 0;
            if (leave < best)
                best = hal_Rounded(leave);
        } else {
            if (at < *t)
                return 0;
            if (at < best)
                best = hal_Rounded(at);
            long double enter = (-r - o[a]) / d[a];
            if (enter > best)
                return 0;
            if (enter > *t) {
                *t = hal_Rounded(enter);
                *face = -(a + 1);
            }
        }
    }
    return 1;
}

// Sweeps one box; best is the nearest contact so far and out the point of a contact with an edge.
static inline u8 Box_Sweep(const ObstacleBox* box, const HalVec3* from, const HalVec3* step, f32 radius, f32* best,
                           f32* out, s32* face)
{
    f32 o[3], d[3], half[3];
    f32 t = 0.0f;
    *face = 0;
    if (!Box_EnterSlabs(box, from, step, radius, *best, o, d, half, &t, face))
        return 0;
    if (!Box_SweepEdges(o, d, radius, half, out, &t, face))
        return 0;
    *best = t;
    return 1;
}

static inline bool Obstacle_Present(const Obstacle* ob)
{
    if (!(ob->flags & 1))
        return false;
    s32 c = ob->condition;
    if (c == 0)
        return true;
    u8 gone = c > 0 && c < 0x80 ? (g_LevelFlags[(c >> 5) & 3] & (1u << (c & 0x1F))) != 0 : Ai_IsTwo(c - 0x80);
    return !gone;
}

// Fills the hit for a contact at fraction t with the box.
static inline void SetHit(const ObstacleBox* box, const HalVec3* from, const HalVec3* step, u32 index, f32 t,
                          const f32* out, s32 face, WorldHit* hit, u32 mask)
{
    hit->t = t;
    if (mask & 1) {
        hit->pos.x = hal_Rounded((long double)t * step->x + from->x);
        hit->pos.y = hal_Rounded((long double)t * step->y + from->y);
        hit->pos.z = hal_Rounded((long double)t * step->z + from->z);
    }
    if (mask & 8) {
        long double x = (long double)hit->pos.x - from->x;
        long double y = (long double)hit->pos.y - from->y;
        long double z = (long double)hit->pos.z - from->z;
        hit->dist = hal_Rounded(__builtin_sqrtl((z * z + y * y) + x * x));
    }
    hit->unk_00 = 2;
    hit->object = (u16)index;
}

static inline void SetNormal(const ObstacleBox* box, const HalVec3* step, const f32* out, s32 face, WorldHit* hit,
                             u32 mask)
{
    if (face == 0) {
        hit->normal = *step;
    } else if (face == 4) {
        const HalVec3* a = &box->axis[0];
        const HalVec3* b = &box->axis[1];
        const HalVec3* c = &box->axis[2];
        f32 x = hal_Rounded(((long double)out[2] * c->x + (long double)out[1] * b->x) + (long double)out[0] * a->x);
        f32 y = hal_Rounded(((long double)out[2] * c->y + (long double)out[1] * b->y) + (long double)out[0] * a->y);
        f32 z = hal_Rounded(((long double)out[2] * c->z + (long double)out[1] * b->z) + (long double)out[0] * a->z);
        x = hal_Rounded((long double)x + box->center.x);
        y = hal_Rounded((long double)y + box->center.y);
        long double zw = (long double)z + box->center.z;
        hit->normal.x = hal_Rounded((long double)hit->pos.x - x);
        hit->normal.y = hal_Rounded((long double)hit->pos.y - y);
        hit->normal.z = hal_Rounded((long double)hit->pos.z - zw);
    } else if (face > 0) {
        hit->normal = box->axis[face - 1];
        return;
    } else {
        const HalVec3* a = &box->axis[-face - 1];
        hit->normal = (HalVec3){ -a->x, -a->y, -a->z };
        return;
    }
    if (mask & 4) {
        long double x = hit->normal.x, y = hit->normal.y, z = hit->normal.z;
        long double inv = 1.0f / __builtin_sqrtl((z * z + y * y) + x * x);
        hit->normal.x = hal_Rounded(inv * hit->normal.x);
        hit->normal.y = hal_Rounded(inv * hit->normal.y);
        hit->normal.z = hal_Rounded(inv * hit->normal.z);
    }
}

// The sweep against one obstacle, no further than maxT of the step. mask: 1 position, 2 normal, 4 unit normal,
// 8 distance. The hit is written only when there is one.
u8 __fastcall Obstacle_Sweep(u32 index, const HalVec3* from, const HalVec3* step, f32 radius, f32 maxT,
                             WorldHit* hit, u32 mask)
{
    const Obstacle* ob = &g_StaticTable[index];
    if (!Obstacle_Present(ob))
        return 0;
    long double dx = (long double)from->x - ob->pos.x;
    long double dy = (long double)from->y - ob->pos.y;
    long double dz = (long double)from->z - ob->pos.z;
    f32 dist = hal_Rounded(__builtin_sqrtl((dx * dx + dy * dy) + dz * dz));
    long double len = hal_VecLength(step);
    if ((__builtin_sqrtl(ob->radius2) + len) + radius < dist)
        return 0;

    f32 best = maxT;
    u8 found = 0;
    const ObstacleBox* P32 boxes;
    s32 count = Obstacle_GetBoxes(index, &boxes);
    s32 bestBox = 0, bestFace = 0;
    f32 out[3];
    for (s32 k = 0; k < count; k++) {
        s32 face;
        if (Box_Sweep(&boxes[k], from, step, radius, &best, out, &face)) {
            bestBox = k;
            bestFace = face;
            found = 1;
        }
    }
    if (!found)
        return 0;
    SetHit(&boxes[bestBox], from, step, index, best, out, bestFace, hit, mask);
    if (mask & 2)
        SetNormal(&boxes[bestBox], step, out, bestFace, hit, mask);
    return 1;
}
RE_HOOK(0x0047CC20, Obstacle_Sweep);

// The sweep against the obstacles of the cells a map walk went through.
u8 __fastcall Ground_SweepCells(const HalVec3* from, const HalVec3* step, f32 radius, s32 count, const u16* lists,
                                const u16* dirs, WorldHit* hit, u32 mask)
{
    f32 best = 1.0f;
    u16 walked = 0;
    u8 found = 0;
    s32 bestBox = 0, bestFace = 0;
    u32 bestIndex = 0;
    f32 out[3];
    for (s32 i = 0; i < count; i++) {
        u32 list = lists[i];
        if (list == 0)
            continue;
        for (s32 n = 1; n <= g_CellLists[list]; n++) {
            u16 entry = g_CellLists[list + n];
            u32 index = entry & 0xFFF;
            const Obstacle* ob = &g_StaticTable[index];
            if (entry & walked)
                continue;
            if (!Obstacle_Present(ob))
                continue;
            const ObstacleBox* P32 boxes;
            s32 numBoxes = Obstacle_GetBoxes(index, &boxes);
            for (s32 k = 0; k < numBoxes; k++) {
                s32 face;
                if (Box_Sweep(&boxes[k], from, step, radius, &best, out, &face)) {
                    bestBox = k;
                    bestFace = face;
                    bestIndex = index;
                    found = 1;
                }
            }
        }
        walked = dirs[i];
    }
    if (!found) {
        hit->unk_00 = 0;
        return 0;
    }
    const ObstacleBox* P32 boxes;
    Obstacle_GetBoxes(bestIndex & 0xFFFF, &boxes);
    SetHit(&boxes[bestBox], from, step, bestIndex, best, out, bestFace, hit, mask);
    if (mask & 2)
        SetNormal(&boxes[bestBox], step, out, bestFace, hit, mask);
    return 1;
}
RE_HOOK(0x0047DC30, Ground_SweepCells);

// Walks the map cells under the step and sweeps their obstacles.
u8 __fastcall Ground_Sweep(const HalVec3* from, const HalVec3* step, f32 radius, WorldHit* hit, u32 mask)
{
    long double x = (long double)g_MapOriginX + from->x;
    long double z = (long double)g_MapOriginZ + from->z;
    f32 zw = hal_Rounded(z);
    long double sx = x * g_MapScaleX;
    f32 sz = hal_Rounded((long double)g_MapScaleZ * zw);
    long double gx = sx * 0.0625f;
    f32 gz = hal_Rounded((long double)sz * 0.0625f);

    long double stx = (long double)step->x * g_MapScaleX;
    f32 stz = hal_Rounded((long double)g_MapScaleZ * step->z);
    long double dx = stx * 0.0625f;
    f32 dz = hal_Rounded((long double)stz * 0.0625f);
    u8 xPos = !(dx < 0.0f);
    u8 zPos = !(dz < 0.0f);
    f32 invDx = dx != 0.0f ? hal_Rounded(1.0f / dx) : 1e12f;
    f32 invDz = dz != 0.0f ? hal_Rounded(1.0f / (long double)dz) : 1e12f;

    s32 ix = (s32)gx;
    s32 iz = (s32)gz;
    // How far along the step the next cell border is, in x and in z.
    long double tx = ((xPos + ix) - gx) * invDx;
    long double tz = ((long double)(s32)(zPos + iz) - gz) * invDz;

    // Quirk: a step through more than 100 cells overruns these, and the first cell is not checked against the map.
    u16 dirs[100], lists[100];
    s32 count = 0;
#ifdef RE_FIXES
    if (ix < 0 || ix >= g_Map->width || iz < 0 || iz >= g_Map->height)
        return 0;
#endif
    for (;;) {
        u16 walk;
        if (tx <= tz) {
            walk = xPos ? WALK_XPOS : WALK_XNEG;
            bool out = false;
            do {
                const GroundMap* map = g_Map;
                u16 list = map->cells[iz * map->width + ix].list;
                dirs[count] = walk;
                lists[count] = list;
                count++;
#ifdef RE_FIXES
                if (tx > 1.0f || count == 100) {
#else
                if (tx > 1.0f) {
#endif
                    out = true;
                    break;
                }
                if (xPos) {
                    tx += invDx;
                    ix++;
                } else {
                    tx -= invDx;
                    ix--;
                }
                if (ix < 0 || ix >= map->width) {
                    out = true;
                    break;
                }
            } while (tx <= tz);
            if (out)
                break;
        }
        if (tz > tx)
            continue;
        walk = zPos ? WALK_ZPOS : WALK_ZNEG;
        bool out = false;
        do {
            const GroundMap* map = g_Map;
            u16 list = map->cells[iz * map->width + ix].list;
            dirs[count] = walk;
            lists[count] = list;
            count++;
#ifdef RE_FIXES
            if (tz > 1.0f || count == 100) {
#else
            if (tz > 1.0f) {
#endif
                out = true;
                break;
            }
            if (zPos) {
                tz += invDz;
                iz++;
            } else {
                tz -= invDz;
                iz--;
            }
            if (iz < 0 || iz >= map->height) {
                out = true;
                break;
            }
        } while (tz <= tx);
        if (out)
            break;
    }
    return Ground_SweepCells(from, step, radius, count, lists, dirs, hit, mask);
}
RE_HOOK(0x0047D8D0, Ground_Sweep);
