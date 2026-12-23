// A segment against the ground and the obstacles that stand on it: cells along the way, then their squares, then the
// two triangles of a square. Heights grow downwards here: a point is under the ground when its y is the larger one.
#include "re/hook.h"
#include "ai/ai.h"
#include "ai/static_actor.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "world/terrain.h"
#include <math.h>

#define g_SecondPass    RE_GLOBAL(0x005423EC, u8)
#define g_HasGround     RE_GLOBAL(0x0054310C, u8)
#define g_LevelFlags    RE_ARRAY(0x00543110, u32)           // [4]
#define g_Map           RE_GLOBAL(0x00543120, GroundMap* P32)
RE_VAR(0x00543124, const u16* P32, g_CellLists);
#define g_MapScaleX     RE_GLOBAL(0x00543128, f32)
#define g_MapScaleY     RE_GLOBAL(0x0054312C, f32)
#define g_MapScaleZ     RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX    RE_GLOBAL(0x00543134, f32)
#define g_MapOriginY    RE_GLOBAL(0x00543138, f32)
#define g_MapOriginZ    RE_GLOBAL(0x0054313C, f32)
RE_VAR(0x005499AC, const Obstacle* P32, g_StaticTable);
RE_VAR(0x00549F30, const s8* P32, g_QueryHeights);
RE_VAR_DEF(0x00549F30, 4, const s8* P32, g_QueryHeights);
#define g_QueryStride   RE_GLOBAL(0x00549F34, s32)

// Sides of a square or a cell, by the direction in which they are crossed.
enum { SIDE_LEFT, SIDE_RIGHT, SIDE_BACK, SIDE_FRONT };      // -x, +x, -z, +z

static inline s32 FloorToInt(long double v)
{
    return v < 0.0f ? (s32)v - 1 : (s32)v;
}

static inline void Normalise(HalVec3* v)
{
    const f32 x = v->x, y = v->y, z = v->z;
    const long double inv = 1.0f / sqrtl((long double)x * x + (long double)y * y + (long double)z * z);
    v->x = inv * x;
    v->y = inv * y;
    v->z = inv * z;
}

// One square, entered at t (y there) through one side and left through another. dir is the whole move; positions are
// in cells and height steps. Gives t and the slopes of the triangle, not yet a normal.
u8 __fastcall Terrain_HitSquare(const HalVec3* pos, const HalVec3* dir, f32 t, f32 y, s32 ix, s32 iz, u32 enter, u32 leave,
                                WorldHit* hit, u32 flags)
{
    const s32 stride = g_QueryStride;
    const s8* p = &g_QueryHeights[iz * stride + ix];
    const f32 h00 = p[0], h10 = p[1], h01 = p[stride], h11 = p[stride + 1];
    const f32 x0 = hal_Rounded((long double)ix * 0.25f), z0 = hal_Rounded((long double)iz * 0.25f);
    u8 right, leaves = 0;                                   // triangle with the corner (1,0) / the ray is there when it goes
    f32 nx = 0.0f, nz = 0.0f;
    long double at;

    switch (enter) {
    case SIDE_LEFT:                                         // in through the side at x + 1
    case SIDE_FRONT:                                        // and at z
        right = 1;
        leaves = enter == SIDE_LEFT ? leave == SIDE_BACK : leave == SIDE_RIGHT;
        break;
    case SIDE_RIGHT:
    case SIDE_BACK:
        right = 0;
        leaves = enter == SIDE_RIGHT ? leave == SIDE_FRONT : leave == SIDE_LEFT;
        break;
    default:
        // Quirk: not reached; the original goes on with the flags as t.
        at = RE_AT(&flags, f32);
        goto test;
    }

    u8 through = 0;                                         // meets the ground before the diagonal
    if (!leaves && dir->z != dir->x) {
        const long double k = (long double)h11 - h00, up = (long double)pos->y - h00;
        long double e;
        if (fabsl(dir->x) < fabsl(dir->z)) {
            const long double a = (long double)pos->z - z0;
            e = (up - k * a * 4.0f) * ((long double)dir->z - dir->x)
                - ((long double)pos->x - x0 - a) * (k * dir->z * 4.0f - dir->y);
        } else {
            const long double a = (long double)pos->x - x0;
            e = (up - k * a * 4.0f) * ((long double)dir->z - dir->x)
                - (a - ((long double)pos->z - z0)) * (k * dir->x * 4.0f - dir->y);
        }
        through = dir->z > dir->x ? e >= 0.0f : e <= 0.0f;
    }

    u32 out = leave;
    if (!through && !leaves) {                              // on to the other triangle
        right = !right;
        switch (enter) {
        case SIDE_LEFT:  out = leave == SIDE_LEFT ? SIDE_LEFT : SIDE_FRONT; break;
        case SIDE_FRONT: out = leave == SIDE_FRONT ? SIDE_FRONT : SIDE_LEFT; break;
        case SIDE_RIGHT: out = leave == SIDE_RIGHT ? SIDE_RIGHT : SIDE_BACK; break;
        default:         out = leave == SIDE_BACK ? SIDE_BACK : SIDE_RIGHT; break;
        }
    }
    if (!through) {                                         // above the ground on the way out: a miss
        long double edge;
        switch (out) {
        case SIDE_BACK:  edge = ((long double)pos->x - x0 + (long double)t * dir->x) * ((long double)h10 - h00) * 4.0f + h00; break;
        case SIDE_LEFT:  edge = ((long double)pos->z - z0 + (long double)t * dir->z) * ((long double)h01 - h00) * 4.0f + h00; break;
        case SIDE_RIGHT: edge = ((long double)pos->z - z0 + (long double)t * dir->z) * ((long double)h11 - h10) * 4.0f + h10; break;
        default:         edge = ((long double)pos->x - x0 + (long double)t * dir->x) * ((long double)h11 - h01) * 4.0f + h01; break;
        }
        if (edge > y)
            return 0;
    }

    if (right) {
        nx = hal_Rounded(((long double)h00 - h10) * 4.0f);
        nz = hal_Rounded(((long double)h10 - h11) * 4.0f);
    } else {
        nx = hal_Rounded(((long double)h01 - h11) * 4.0f);
        nz = hal_Rounded(((long double)h00 - h01) * 4.0f);
    }
    const long double px = ((long double)x0 - pos->x) * nx, pz = ((long double)z0 - pos->z) * nz,
                      py = (long double)h00 - pos->y;
    long double sum;
    if (through)
        sum = px + pz + py;
    else if (out == SIDE_LEFT || out == SIDE_RIGHT)
        sum = py + px + pz;
    else
        sum = pz + py + px;
    at = sum / ((long double)nz * dir->z + (long double)nx * dir->x + dir->y);

test:
    if (at > 1.0f)
        return 0;
    if (hit) {
        hit->t = at;
        if (flags & HITF_NORMAL) {
            hit->normal.x = nx;
            hit->normal.y = 1.0f;
            hit->normal.z = nz;
        }
    }
    return 1;
}
RE_HOOK(0x00475790, Terrain_HitSquare);

static inline u8 Obstacle_IsGone(const Obstacle* o)
{
    const u32 c = o->condition;
    if (c == 0)
        return 0;
    if (c < 0x80)
        return (g_LevelFlags[c >> 5 & 3] & 1u << (c & 0x1f)) != 0;
    return Ai_IsTwo((s32)c - 0x80);
}

// The obstacles of the cells a segment passes, up to where it hit the ground; then fills in the rest of the hit.
u8 __fastcall Ground_HitObstacles(const HalVec3* pos, const HalVec3* move, s32 count, const u16* lists, const u16* dirs,
                                  u8 hitGround, WorldHit* hit, u32 flags)
{
    f32 tMax = hitGround ? hit->t : 1.0f;
    u16 came = 0;                                           // an entry with this bit was listed in the cell before, too
    u8 found = 0;
    s32 bestSide = 0, bestBox = 0;
    u32 bestIndex = 0;
    const ObstacleBox* P32 boxes;

    for (s32 i = 0; i < count; i++) {
        const u32 list = lists[i];
        if (list == 0)
            continue;                                       // Quirk: the direction stays the one before
        for (s32 k = 1; k <= g_CellLists[list]; k++) {
            const u16 entry = g_CellLists[list + k];
            const u32 index = entry & 0xfff;
            const Obstacle* o = &g_StaticTable[index];
            if (entry & came || !(o->flags & 1) || Obstacle_IsGone(o))
                continue;
            if (!Ray_HitsSphere(&o->pos.x, pos, move))
                continue;
            const s32 numBoxes = StaticActor_GetBoxes(index, &boxes);
            for (s32 b = 0; b < numBoxes; b++) {
                const ObstacleBox* box = &boxes[b];
                const f32 rx = hal_Rounded((long double)pos->x - box->center.x);
                const f32 ry = hal_Rounded((long double)pos->y - box->center.y);
                const f32 rz = hal_Rounded((long double)pos->z - box->center.z);
                f32 enter = 0.0f, leave = tMax;
                s32 side = 0, a;
                for (a = 0; a < 3; a++) {
                    const HalVec3* n = &box->axis[a];
                    const f32 from = hal_Rounded((long double)rx * n->x + (long double)rz * n->z + (long double)ry * n->y);
                    const f32 half = (&box->half.x)[a];
                    const f32 step = hal_Rounded((long double)move->x * n->x + (long double)move->z * n->z
                                                 + (long double)n->y * move->y);
                    if (step == 0.0f) {
                        if (from > half || -half > from)
                            break;
                        continue;
                    }
                    const f32 t1 = hal_Rounded(((long double)half - from) / step);
                    const long double t2 = (-(long double)half - from) / step;
                    if (step < 0.0f) {
                        if (t1 > leave)
                            break;
                        if (t1 > enter) {
                            enter = t1;
                            side = a + 1;
                        }
                        if (t2 < enter)
                            break;
                        if (!(t2 >= leave))                 // also when the ground gave 0 / 0
                            leave = hal_Rounded(t2);
                    } else {
                        if (t1 < enter)
                            break;
                        if (!(t1 >= leave))
                            leave = t1;
                        if (t2 > leave)
                            break;
                        if (t2 > enter) {
                            enter = hal_Rounded(t2);
                            side = -1 - a;
                        }
                    }
                }
                if (a == 3) {
                    tMax = enter;
                    bestIndex = index;
                    bestBox = b;
                    bestSide = side;
                    found = 1;
                }
            }
        }
        came = dirs[i];
    }

    if (!hitGround && !found) {
        hit->unk_00 = 0;
        return 0;
    }
    hit->t = tMax;
    if (flags & HITF_POS) {
        hit->pos.x = (long double)tMax * move->x + pos->x;
        hit->pos.y = (long double)tMax * move->y + pos->y;
        hit->pos.z = (long double)tMax * move->z + pos->z;
    }

    if (found) {
        hit->object = bestIndex;
        hit->unk_00 = 2;
        StaticActor_GetBoxes(bestIndex & 0xffff, &boxes);
        const ObstacleBox* box = &boxes[bestBox];
        if (flags & HITF_NORMAL) {
            if (bestSide == 0) {                            // starts inside the box
                hit->normal = *move;
                if (flags & HITF_UNIT)
                    Normalise(&hit->normal);
            } else if (bestSide > 0) {
                hit->normal = box->axis[bestSide - 1];
            } else {
                const HalVec3* n = &box->axis[-bestSide - 1];
                hit->normal.x = -n->x;
                hit->normal.y = -n->y;
                hit->normal.z = -n->z;
            }
        }
        if (flags & HITF_VOLUME)
            RE_AT(hit->unk_24, f32) = (long double)box->half.z * box->half.y * box->half.x * 8.0f;
    } else {
        const GroundMap* map = g_Map;
        hit->unk_00 = TERRAIN_GROUND;
        if (flags & HITF_WATER && g_SecondPass) {
            const s32 ix = FloorToInt(((long double)g_MapOriginX + hit->pos.x) * g_MapScaleX * 0.25f);
            const s32 iz = FloorToInt(((long double)g_MapOriginZ + hit->pos.z) * g_MapScaleZ * 0.25f);
            const WaterDef* w = map->water;
            const s32 first = w->rows[iz], n = w->rows[iz + 1] - first;
            s32 k = 0;
            while (k < n && ix > w->spans[first + k].last)
                k++;
            if (k != n && ix >= w->spans[first + k].first && move->y != 0.0f) {
                const long double at = ((long double)map->scale.y * w->height - pos->y) / move->y;
                const f32 t = hal_Rounded(at);
                if (at > 0.0f && t < hit->t) {
                    hit->t = t;
                    hit->normal.z = 0.0f;
                    hit->normal.x = 0.0f;                   // y stays what the ground had there
                    hit->pos.x = (long double)t * move->x + pos->x;
                    hit->pos.y = (long double)t * move->y + pos->y;
                    hit->pos.z = (long double)t * move->z + pos->z;
                    hit->unk_00 = TERRAIN_WATER;
                }
            }
        }
        if (flags & HITF_NORMAL) {                          // slopes in map units to a normal
            hit->normal.x = (long double)map->scale.z * map->scale.y * hit->normal.x;
            hit->normal.y = (long double)map->scale.z * map->scale.x * 16.0f;
            hit->normal.z = (long double)map->scale.y * map->scale.x * hit->normal.z;
            if (flags & HITF_UNIT)
                Normalise(&hit->normal);
        }
        if (!(hit->t >= 0.0f))                              // also 0 / 0, from a move along the ground
            hit->t = 0.0f;
    }

    if (flags & HITF_DIST) {
        const long double x = (long double)hit->pos.x - pos->x, y = (long double)hit->pos.y - pos->y,
                          z = (long double)hit->pos.z - pos->z;
        hit->dist = sqrtl(z * z + y * y + x * x);
    }
    return 1;
}
RE_HOOK(0x00474E40, Ground_HitObstacles);

// Smallest of the corner heights of a square: its highest point.
static inline s32 Square_Top(s32 ix, s32 iz, s32 stride)
{
    const s8 *a = &g_QueryHeights[iz * stride + ix], *b = a + stride;
    const s8 m = a[0] < a[1] ? a[0] : a[1], n = b[0] < b[1] ? b[0] : b[1];
    return m < n ? m : n;
}

u8 __fastcall Ground_HitSegment(const HalVec3* pos, const HalVec3* move, WorldHit* hit, u32 flags)
{
    if (!g_HasGround) {
        if (!(flags & HITF_NO_GROUND))
            return 0;
        return StaticActors_HitSegment(pos, move, (CollideHit*)hit, 1.0f);
    }

    const GroundMap* map = g_Map;
    HalVec3 p, d;                                           // in cells and height steps
    p.y = hal_Rounded((long double)g_MapOriginY + pos->y);
    p.z = hal_Rounded((long double)g_MapOriginZ + pos->z);
    p.x = hal_Rounded(((long double)g_MapOriginX + pos->x) * g_MapScaleX * 0.0625f);
    p.y = hal_Rounded((long double)p.y * g_MapScaleY);
    p.z = hal_Rounded((long double)g_MapScaleZ * p.z);
    p.z = hal_Rounded((long double)p.z * 0.0625f);
    if (p.x < 0.0f || !((f32)map->width > p.x) || p.z < 0.0f || !((f32)map->height > p.z))
        return 0;
    d.x = hal_Rounded((long double)move->x * g_MapScaleX * 0.0625f);
    d.y = hal_Rounded((long double)g_MapScaleY * move->y);
    d.z = hal_Rounded((long double)g_MapScaleZ * move->z);
    d.z = hal_Rounded((long double)d.z * 0.0625f);

    const u8 plusX = !(d.x < 0.0f), plusZ = !(d.z < 0.0f);
    const u32 sideX = plusX, sideZ = plusZ + 2;
    const f32 perX = d.x != 0.0f ? hal_Rounded(1.0L / d.x) : 1e12f;     // t from one cell to the next
    const f32 perZ = d.z != 0.0f ? hal_Rounded(1.0L / d.z) : 1e12f;
    const f32 perSquareX = hal_Rounded((long double)perX * 0.25f), perSquareZ = hal_Rounded((long double)perZ * 0.25f);
    const f32 climbX = hal_Rounded((long double)d.y * perX), climbZ = hal_Rounded((long double)d.y * perZ);
    const f32 climbSquareX = hal_Rounded((long double)d.y * perSquareX);
    const f32 climbSquareZ = hal_Rounded((long double)d.y * perSquareZ);

    s32 cx = (s32)p.x, cz = (s32)p.z;
    const s32 stride = map->cols + 1;
    g_QueryHeights = map->heights;
    g_QueryStride = stride;
    f32 tx = hal_Rounded(((long double)(cx + plusX) - p.x) * perX);     // where the cell is left, for either side
    f32 tz = hal_Rounded(((long double)(cz + plusZ) - p.z) * perZ);
    f32 yx = hal_Rounded((long double)tx * d.y + p.y), yz = hal_Rounded((long double)tz * d.y + p.y);
    f32 lastT = 0.0f, lastY = p.y;
    u32 lastSide = 0;
    u8 first = 1, inside = 0;                               // inside: walking the squares already

    u16 lists[100], dirs[100];                              // Quirk: nothing checks for more cells than that
    s32 numCells = 0;
    s32 ix = 0, iz = 0;
    u32 enter = 0;
    f32 stx = 0.0f, stz = 0.0f, syx = 0.0f, syz = 0.0f;     // as tx.. for the square
    f32 y = 0.0f;                                           // lowest place of the ray in the square
    u8 hitGround = 0;

    u8 byX = 1;
    for (;;) {
        byX = byX ? tx <= tz : tx < tz;                     // which way out of the cell comes first; a tie: as before
#ifdef RE_FIXES
        if (numCells == 100 || cx < 0 || cx >= map->width || cz < 0 || cz >= map->height)
            goto done;
#endif
        const MapCell* cell = &map->cells[map->width * cz + cx];
        const f32 yOut = byX ? yx : yz;
        lists[numCells] = cell->list;
        dirs[numCells] = byX ? (plusX ? 0x8000 : 0x2000) : (plusZ ? 0x1000 : 0x4000);
        numCells++;
        if ((yOut > lastY ? yOut : lastY) < cell->top) {    // passes above
            first = 0;
            inside = 0;
        } else {
            if (!inside) {
                if (first) {
                    const long double qx = (long double)p.x * 4.0f, qz = (long double)p.z * 4.0f;
                    ix = (s32)qx;
                    iz = (s32)qz;
                    stx = hal_Rounded((plusX + ix - qx) * perSquareX);
                    stz = hal_Rounded(((long double)(plusZ + iz) - hal_Rounded(qz)) * perSquareZ);
                    const u8 plus = stx > stz ? plusZ : plusX;
                    if ((long double)(ix - iz) * 0.25f > (long double)p.x - p.z)
                        enter = plus ? SIDE_RIGHT : SIDE_BACK;
                    else
                        enter = plus ? SIDE_FRONT : SIDE_LEFT;
                    first = 0;
                } else {
                    if (lastSide < 2) {
                        ix = plusX ? cx * 4 : cx * 4 + 3;
                        iz = (s32)(((long double)lastT * d.z + p.z) * 4.0f);
                    } else {
                        ix = (s32)(((long double)lastT * d.x + p.x) * 4.0f);
                        iz = plusZ ? cz * 4 : cz * 4 + 3;
                    }
                    stx = hal_Rounded((plusX + ix - (long double)p.x * 4.0f) * perSquareX);
                    stz = hal_Rounded((plusZ + iz - (long double)p.z * 4.0f) * perSquareZ);
                    enter = lastSide;
                }
                inside = 1;
                syx = hal_Rounded((long double)stx * d.y + p.y);
                syz = hal_Rounded((long double)stz * d.y + p.y);
                y = lastY;
            }
            u8 stepX = 1;
            for (;;) {
                stepX = stepX ? stx <= stz : stx < stz;
                if (stepX) {
                    if (syx > y)
                        y = syx;
                    if (!(y < Square_Top(ix, iz, g_QueryStride))
                        && Terrain_HitSquare(&p, &d, stx, syx, ix, iz, enter, sideX, hit, flags)) {
                        hitGround = 1;
                        goto done;
                    }
                    if (stx > 1.0f)
                        goto done;
                    y = syx;
                    enter = sideX;
                    if (plusX) {
                        stx = hal_Rounded((long double)stx + perSquareX);
                        syx = hal_Rounded((long double)syx + climbSquareX);
                        ix++;
                    } else {
                        stx = hal_Rounded((long double)stx - perSquareX);
                        syx = hal_Rounded((long double)syx - climbSquareX);
                        ix--;
                    }
                    if (byX && ix == (plusX ? cx * 4 + 4 : cx * 4 - 1))
                        break;
                } else {
                    if (syz > y)
                        y = syz;
                    if (!(y < Square_Top(ix, iz, g_QueryStride))
                        && Terrain_HitSquare(&p, &d, stz, syz, ix, iz, enter, sideZ, hit, flags)) {
                        hitGround = 1;
                        goto done;
                    }
                    if (stz > 1.0f)
                        goto done;
                    y = syz;
                    enter = sideZ;
                    if (plusZ) {
                        stz = hal_Rounded((long double)stz + perSquareZ);
                        syz = hal_Rounded((long double)syz + climbSquareZ);
                        iz++;
                    } else {
                        stz = hal_Rounded((long double)stz - perSquareZ);
                        syz = hal_Rounded((long double)syz - climbSquareZ);
                        iz--;
                    }
                    if (!byX && iz == (plusZ ? cz * 4 + 4 : cz * 4 - 1))
                        break;
                }
            }
        }

        if (byX) {
            if (tx > 1.0f)
                goto done;
            lastSide = sideX;
            lastY = yx;
            lastT = tx;
            if (plusX) {
                cx++;
                tx = hal_Rounded((long double)tx + perX);
                yx = hal_Rounded((long double)yx + climbX);
            } else {
                cx--;
                tx = hal_Rounded((long double)tx - perX);
                yx = hal_Rounded((long double)yx - climbX);
            }
            if (cx < 0 || cx >= map->width)
                goto done;
        } else {
            if (tz > 1.0f)
                goto done;
            lastSide = sideZ;
            lastY = yz;
            lastT = tz;
            if (plusZ) {
                cz++;
                tz = hal_Rounded((long double)tz + perZ);
                yz = hal_Rounded((long double)yz + climbZ);
            } else {
                cz--;
                tz = hal_Rounded((long double)tz - perZ);
                yz = hal_Rounded((long double)yz - climbZ);
            }
            if (cz < 0 || cz >= map->height)
                goto done;
        }
    }

done:
    return Ground_HitObstacles(pos, move, numCells, lists, dirs, hitGround, hit, flags);
}
RE_HOOK(0x004739C0, Ground_HitSegment);
