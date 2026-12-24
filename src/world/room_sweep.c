// A line or a sphere moved through a level made of rooms: the surfaces and the portals of a room, the edges and the
// corners of its polygons, and the list of what was met.
#include "re/hook.h"
#include "main/collide.h"
#include "world/room_sweep.h"

RE_VAR(0x00544914, RoomLevel*, g_LevelData);

typedef s16 RoomVert[4];

// The polygon that is being tested.
#define g_PolyFirstPoint        RE_GLOBAL(0x0054CE68, u32)          // the low half is its first vertex
RE_VAR(0x0054CE74, RoomVert*, g_PolyVerts);
RE_VAR_DEF(0x0054CE74, 4, RoomVert*, g_PolyVerts);
RE_VAR(0x0054CE80, const u16*, g_PolyPoints);   // the last one has 0x8000
RE_VAR_DEF(0x0054CE80, 4, const u16*, g_PolyPoints);
#define g_PolyNormal            RE_GLOBAL(0x0054CE84, HalVec3)
#define g_PolyFlip              RE_GLOBAL(0x0054CE90, u8)           // a portal seen from its other side
#define g_PolyScale         RE_GLOBAL(0x0054CE94, f32)
#define g_RoomHitPoint          RE_GLOBAL(0x0054CE98, HalVec3)

enum { MAX_HITS = 0x80, MAX_VISITED = 0x80 };
typedef struct RoomHitList {
    RoomHit hit[MAX_HITS];
} RoomHitList;
typedef struct VisitedList {
    const RoomDef* room[MAX_VISITED];
} VisitedList;

// Queries may be nested: each depth has its own lists. Depth 0 is not used.
#define g_RoomHitsDepth             RE_GLOBAL(0x0052BD38, s32)
#define g_NumRoomHits           RE_ARRAY(0x00553ED4, u32)
RE_VAR(0x0054CEC8, RoomHitList[4], g_RoomHits);
RE_VAR_DEF(0x0054CEC8, 0x6800, RoomHitList[4], g_RoomHits);
#define g_NumVisitedRooms        RE_ARRAY(0x0054CEB8, u32)
RE_VAR(0x005536D4, VisitedList[4], g_VisitedRooms);
RE_VAR_DEF(0x005536D4, 0x800, VisitedList[4], g_VisitedRooms);
#define g_RoomMoveBlocked           RE_GLOBAL(0x0054CEB4, u8)           // RoomHits_Move was stopped

// For each dominant axis of a normal, the two other axes in the order that keeps the winding.
#define g_ProjAxes          RE_ARRAY(0x0052BD1C, s32)

// Query flags.
enum {
    ROOMQ_1       = 1,          // surfaces and portals met are not reported
    ROOMQ_NO_EXIT = 2,
    ROOMQ_NO_FACE = 4,          // no surfaces; with ROOMQ_1: no portals
    ROOMQ_SOLID   = 0x10,
    ROOMQ_FLOOR   = 0x200,      // surfaces that are not floors
    ROOMQ_BEHIND  = 0x400,      // also from behind and beyond the length
    ROOMQ_2000    = 0x2000,     // floors only
    ROOMQ_8000    = 0x8000
};

enum { TOUCH_FACE = 4, TOUCH_EDGE = 8, TOUCH_CORNER = 0x10 };

// What is met, in the flags of a RoomHit.
enum { HIT_PORTAL_PASSED = 0x20, HIT_PORTAL = 0x40 };

static inline void VertPoint(HalVec3* out, u32 index)
{
    out->x = (f32)((x87)g_PolyVerts[index][0] * g_PolyScale);
    out->y = (f32)((x87)g_PolyVerts[index][1] * g_PolyScale);
    out->z = (f32)((x87)g_PolyVerts[index][2] * g_PolyScale);
}

static inline void Sub(HalVec3* out, const HalVec3* a, const HalVec3* b)
{
    out->x = hal_Rounded((x87)a->x - b->x);
    out->y = hal_Rounded((x87)a->y - b->y);
    out->z = hal_Rounded((x87)a->z - b->z);
}

static inline void Along(HalVec3* out, const HalVec3* pos, const HalVec3* dir, x87 t)
{
    out->x = hal_Rounded(t * dir->x + pos->x);
    out->y = hal_Rounded(t * dir->y + pos->y);
    out->z = hal_Rounded(t * dir->z + pos->z);
}

static inline x87 DotZYX(const HalVec3* a, const HalVec3* b)
{
    return (x87)a->z * b->z + (x87)a->y * b->y + (x87)a->x * b->x;
}

// The distance at which a line from pos along dir reaches the polygon's plane, at radius from it.
u8 __fastcall RoomPlane_Reach(const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, const HalVec3* normal,
                              const HalVec3* point, f32* tOut, u32 flags)
{
    x87 d = ((x87)pos->z - point->z) * normal->z + ((x87)pos->y - point->y) * normal->y +
            ((x87)pos->x - point->x) * normal->x;
    if (!(d >= -0.004f))
        return 0;
    d -= radius;
    f32 gap = hal_Rounded(d);
    if (d > length)
        return 0;
    if (!(gap >= -0.001f)) {
        *tOut = flags & ROOMQ_BEHIND ? radius : 0.0f;
        return 1;
    }
    x87 speedX = -DotZYX(dir, normal);
    f32 speed = hal_Rounded(speedX);
    if (!(speedX > 0.0f))
        return 0;
    if (!((x87)speed * length >= gap))
        return 0;
    x87 t = (x87)gap / speed;
    *tOut = hal_Rounded(t);
    if (0.0f > t)
        t = 0.0f;
    *tOut = hal_Rounded(t);
    if (!(length >= t))
        t = length;
    *tOut = hal_Rounded(t);
    return 1;
}
RE_HOOK(0x004A4CE0, RoomPlane_Reach);

// The edges and corners named by mask against a sphere. Returns TOUCH_EDGE or TOUCH_CORNER for the nearest one
// within radius, and its point.
u32 __fastcall RoomPoly_TouchEdges(const HalVec3* pos, u32 mask, f32 radius, HalVec3* out)
{
    f32 best = hal_Rounded((x87)radius + 1.0f);
    u32 result = 0;
    if (!mask)
        return 0;
    for (u32 i = 0; mask; i++, mask >>= 1) {
        u32 next = i + 1;
        if (!(mask & 1))
            continue;
        u32 a = g_PolyPoints[i];
        if (a & 0x8000) {
            a &= 0x7fff;
            next = 0;
        }
        u32 b = g_PolyPoints[next] & 0x7fff;
        if (g_PolyFlip) {
            const u32 swap = a;
            a = b;
            b = swap;
        }
        HalVec3 pa, pb, rel, edge, c;
        VertPoint(&pa, a);
        VertPoint(&pb, b);
        Sub(&rel, pos, &pa);
        Sub(&edge, &pb, &pa);
        const f32 len = hal_Rounded(hal_VecNormalize(&edge));
        const f32 t = hal_Rounded(DotZYX(&edge, &rel));
        if (-radius > t || (x87)t - radius > len)
            continue;
        u32 kind = TOUCH_CORNER;
        x87 cx;
        if (!(t >= 0.0f)) {
            cx = pa.x;
            c.y = pa.y;
            c.z = pa.z;
        } else if (t > len) {
            cx = pb.x;
            c.y = pb.y;
            c.z = pb.z;
        } else {
            kind = TOUCH_EDGE;
            cx = (x87)t * edge.x + pa.x;
            c.y = hal_Rounded((x87)t * edge.y + pa.y);
            c.z = hal_Rounded((x87)t * edge.z + pa.z);
        }
        const x87 dz = (x87)pos->z - c.z, dy = (x87)pos->y - c.y, dx = (x87)pos->x - cx;
        const x87 dist = __builtin_sqrtl(dz * dz + dy * dy + dx * dx);
        if (!(dist > radius) && !(dist >= best)) {
            result = kind;
            best = hal_Rounded(dist);
            if (out) {
                out->x = (f32)cx;
                out->y = c.y;
                out->z = c.z;
            }
        }
    }
    return result;
}
RE_HOOK(0x004A4990, RoomPoly_TouchEdges);

// Is pos inside the polygon, seen along the normal's largest axis? mask gets a bit for each edge it is outside of.
// With radius 0 the first such edge ends the test.
u8 __fastcall RoomPoly_Contains(const HalVec3* pos, u32* mask, f32 radius)
{
    if (mask)
        *mask = 0;
    const HalVec3* n = &g_PolyNormal;
    const f32 ax = n->x < 0.0f ? -n->x : n->x;
    const f32 ay = n->y < 0.0f ? -n->y : n->y;
    const f32 az = n->z < 0.0f ? -n->z : n->z;
    const s32 axis = ax > ay ? (ax > az ? 0 : 2) : (ay > az ? 1 : 2);
    s32 iu, iv;
    if ((&n->x)[axis] > 0.0f) {
        iu = g_ProjAxes[axis * 2];
        iv = g_ProjAxes[axis * 2 + 1];
    } else {
        iu = g_ProjAxes[axis * 2 + 1];
        iv = g_ProjAxes[axis * 2];
    }
    const f32 u = (&pos->x)[iu], v = (&pos->x)[iv];
    u32 bit = 1;
    for (u32 i = 0;; i++, bit <<= 1) {
        u32 next = i + 1;
        u32 a = g_PolyPoints[i];
        if (a & 0x8000) {
            a &= 0x7fff;
            next = 0;
        }
        u32 b = g_PolyPoints[next] & 0x7fff;
        if (g_PolyFlip) {
            const u32 swap = a;
            a = b;
            b = swap;
        }
        const x87 nau = (x87)-g_PolyVerts[a][iu] * g_PolyScale;
        const x87 nav = (x87)-g_PolyVerts[a][iv] * g_PolyScale;
        const f32 nauF = hal_Rounded(nau), navF = hal_Rounded(nav);
        const x87 du = nau + u;
        const x87 dv = (x87)navF + v;
        const x87 eu = (x87)g_PolyVerts[b][iu] * g_PolyScale + nauF;
        const x87 ev = (x87)g_PolyVerts[b][iv] * g_PolyScale + navF;
        if (!(ev * du - dv * eu >= 0.0f)) {
            if (!(radius < 0.0f || radius > 0.0f))
                return 0;
            *mask |= bit;
        }
        if (!next)
            break;
    }
    return *mask == 0;
}
RE_HOOK(0x004A50C0, RoomPoly_Contains);

// What a sphere at pos touches of the polygon's face, edges or corners, for a pos that is in its plane.
// Quirk: RoomPoly_Contains returns 0 whenever it names edges, so the edges are never looked at: 4 or 0.
u32 __fastcall RoomPoly_Touch(const HalVec3* pos, HalVec3* out, f32 radius)
{
    u32 mask;
    if (!RoomPoly_Contains(pos, &mask, radius))
        return 0;
    if (!mask)
        return TOUCH_FACE;
    return RoomPoly_TouchEdges(pos, mask, radius, out);
}
RE_HOOK(0x004A4E50, RoomPoly_Touch);

// A sphere moved against the edges and corners named by mask: the first distance at which one is met.
u32 __fastcall RoomPoly_SweepEdges(const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, u32 mask,
                                   f32* tOut, HalVec3* normalOut)
{
    u32 kind = 0;
    f32 best = 0.0f;
    for (u32 i = 0; mask; i++, mask >>= 1) {
        u32 next = i + 1;
        if (!(mask & 1))
            continue;
        u32 a = g_PolyPoints[i];
        if (a & 0x8000) {
            a &= 0x7fff;
            next = 0;
        }
        const u32 b = g_PolyPoints[next] & 0x7fff;
        HalVec3 pa, pb, edge, cross, w;
        VertPoint(&pa, a);
        VertPoint(&pb, b);
        Sub(&edge, &pb, &pa);
        cross.x = hal_Rounded((x87)edge.y * dir->z - (x87)edge.z * dir->y);
        cross.y = hal_Rounded((x87)edge.z * dir->x - (x87)edge.x * dir->z);
        cross.z = hal_Rounded((x87)edge.x * dir->y - (x87)edge.y * dir->x);
        const x87 crossLen = hal_VecNormalize(&cross);
        if (!(crossLen < 0.0f || crossLen > 0.0f))
            goto step;
        Sub(&w, pos, &pa);
        const x87 wz = (x87)pos->z - pa.z;
        const x87 distX = wz * cross.z + (x87)w.y * cross.y + (x87)w.x * cross.x;
        f32 dist = hal_Rounded(distX);
        if (!(distX >= 0.0f))
            dist = -dist;
        if (dist >= radius)
            goto step;
        const f32 r2 = hal_Rounded((x87)radius * radius);
        const f32 edgeLen = hal_Rounded(hal_VecNormalize(&edge));
        const x87 mx = (x87)cross.z * edge.y - (x87)cross.y * edge.z;
        const x87 my = (x87)cross.x * edge.z - (x87)cross.z * edge.x;
        const x87 mz = (x87)cross.y * edge.x - (x87)cross.x * edge.y;
        const f32 den = hal_Rounded(-(mz * dir->z + mx * dir->x + my * dir->y));
        const x87 q = (mz * w.z + my * w.y + mx * w.x) / den;
        const x87 tx = q - __builtin_sqrtl((x87)r2 - (x87)dist * dist) / den;
        f32 t = hal_Rounded(tx);
        if (!(tx >= 0.0f) && t > -0.1f)
            t = 0.0f;
        if (t > length || !(t >= 0.0f))
            goto step;
        const x87 px = (x87)t * dir->x + pos->x;
        HalVec3 p;
        p.x = hal_Rounded(px);
        p.y = hal_Rounded((x87)dir->y * t + pos->y);
        p.z = hal_Rounded((x87)dir->z * t + pos->z);
        const x87 ux = ((x87)p.z - pa.z) * edge.z + ((x87)p.y - pa.y) * edge.y + (px - pa.x) * edge.x;
        const f32 u = hal_Rounded(ux);
        const HalVec3* corner;
        if (!(ux >= 0.0f))
            corner = &pa;
        else if (u > edgeLen)
            corner = &pb;
        else
            corner = NULL;
        if (corner) {
            const x87 sx = ((x87)corner->x - pos->x) * dir->x + ((x87)corner->z - pos->z) * dir->z +
                           ((x87)corner->y - pos->y) * dir->y;
            const f32 s = hal_Rounded(sx);
            if (!(sx >= 0.0f) || s > length)
                goto step;
            const f32 ez = hal_Rounded((x87)dir->z * s + pos->z - corner->z);
            const f32 ey = hal_Rounded((x87)dir->y * s + pos->y - corner->y);
            const x87 ex = (x87)dir->x * s + pos->x - corner->x;
            const x87 d2 = ex * ex + (x87)ey * ey + (x87)ez * ez;
            if (d2 >= r2)
                goto step;
            x87 t2 = (x87)s - __builtin_sqrtl((x87)r2 - d2);
            if (!(t2 >= 0.0f) && t2 > -0.1f)
                t2 = 0.0f;
            if (kind && t2 >= best)
                goto step;
            best = hal_Rounded(t2);
            kind = TOUCH_CORNER;
            if (normalOut) {
                HalVec3 h;
                Along(&h, pos, dir, t2);
                Sub(normalOut, &h, corner);
                hal_VecNormalize(normalOut);
                g_RoomHitPoint = h;
            }
        } else {
            if (kind && t >= best)
                goto step;
            best = t;
            kind = TOUCH_EDGE;
            if (normalOut) {
                const x87 projx = (x87)u * edge.x + pa.x;
                const f32 projy = hal_Rounded((x87)u * edge.y + pa.y);
                const f32 projz = hal_Rounded((x87)u * edge.z + pa.z);
                const HalVec3 h = p;
                normalOut->x = hal_Rounded((x87)h.x - projx);
                normalOut->y = hal_Rounded((x87)h.y - projy);
                normalOut->z = hal_Rounded((x87)h.z - projz);
                hal_VecNormalize(normalOut);
                g_RoomHitPoint = h;
            }
        }
    step:
        if (!next)
            break;
    }
    if (kind)
        *tOut = best;
    return kind;
}
RE_HOOK(0x004A5AA0, RoomPoly_SweepEdges);

// Moves g_RoomHitPoint or another point back onto the plane through point with the normal n.
static inline void OntoPlane(HalVec3* at, const HalVec3* point, const HalVec3* n)
{
    const x87 ex = ((x87)at->z - point->z) * n->z + ((x87)at->y - point->y) * n->y + ((x87)at->x - point->x) * n->x;
    const f32 e = hal_Rounded(ex);
    const x87 size = !(ex >= 0.0f) ? -(x87)e : (x87)e;
    if (size > 1e-05f && (e < 0.0f || e > 0.0f)) {
        const x87 f = -(x87)e;
        at->x = hal_Rounded(f * n->x + at->x);
        at->y = hal_Rounded(f * n->y + at->y);
        at->z = hal_Rounded(f * n->z + at->z);
    }
}

// A sphere moved against one surface, given by g_PolyPoints and g_PolyNormal. Returns what it meets (TOUCH_), with the
// distance, the normal and, in g_RoomHitPoint, where the sphere is then.
u32 __fastcall RoomSurface_Sweep(const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, f32* tOut,
                                 HalVec3* normalOut, u32 flags)
{
    g_PolyFlip = 0;
    if (!(flags & ROOMQ_BEHIND) && DotZYX(&g_PolyNormal, dir) >= 0.0f)
        return 0;
    g_PolyFirstPoint = (g_PolyFirstPoint & 0xffff0000u) | g_PolyPoints[0];
    HalVec3 point, at;
    VertPoint(&point, g_PolyFirstPoint & 0xffff);
    const x87 ex = (x87)length * dir->x + pos->x;
    const x87 ey = (x87)dir->y * length + pos->y;
    const x87 ez = (x87)dir->z * length + pos->z;
    if ((ez - point.z) * g_PolyNormal.z + (ey - point.y) * g_PolyNormal.y + (ex - point.x) * g_PolyNormal.x > radius)
        return 0;
    f32 t;
    if (!RoomPlane_Reach(pos, dir, length, radius, &g_PolyNormal, &point, &t, flags))
        return 0;
    if (t < 0.0f || t > 0.0f)
        Along(&at, pos, dir, t);
    else
        at = *pos;
    OntoPlane(&at, &point, &g_PolyNormal);
    u32 mask;
    if (RoomPoly_Contains(&at, &mask, radius)) {
        if (normalOut)
            *normalOut = g_PolyNormal;
        *tOut = t;
        g_RoomHitPoint = at;
        return TOUCH_FACE;
    }
    if (!mask)
        return 0;
    const u32 kind = RoomPoly_SweepEdges(pos, dir, length, radius, mask, tOut, normalOut);
    if (kind != TOUCH_EDGE && kind != TOUCH_CORNER)
        return 0;
    if ((flags & ROOMQ_FLOOR && g_PolyNormal.z >= 0.98f) || flags & ROOMQ_2000)
        *normalOut = g_PolyNormal;
    OntoPlane(&g_RoomHitPoint, &point, normalOut);
    return kind;
}
RE_HOOK(0x004A5390, RoomSurface_Sweep);

// The same against a portal, given by its entry in "plst".
u32 __fastcall RoomPortal_Sweep(const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius, u32 entry, f32* tOut,
                                u32 flags)
{
    const RoomLevel* level = g_LevelData;
    const RoomPortal* portal = (const RoomPortal*)(level->portals + (entry & 0xffff));
    g_PolyVerts = level->verts;
    g_PolyPoints = portal->verts;
    HalVec3 point;
    VertPoint(&point, portal->verts[0]);
    const s16* n = level->normals[portal->normal];
    g_PolyNormal.x = (f32)((x87)n[0] * (1.0f / 16384.0f));
    g_PolyNormal.y = (f32)((x87)n[1] * (1.0f / 16384.0f));
    g_PolyNormal.z = (f32)((x87)n[2] * (1.0f / 16384.0f));
    if (entry & PLST_FLIP) {
        g_PolyNormal.x = -g_PolyNormal.x;
        g_PolyNormal.y = -g_PolyNormal.y;
        g_PolyNormal.z = -g_PolyNormal.z;
        g_PolyFlip = 1;
    } else {
        g_PolyFlip = 0;
    }
    if (!RoomPlane_Reach(pos, dir, length, radius, &g_PolyNormal, &point, tOut, flags)) {
        g_PolyFlip = 0;
        return 0;
    }
    if (radius < 0.0f || radius > 0.0f)
        return TOUCH_FACE;
    HalVec3 at;
    if (*tOut < 0.0f || *tOut > 0.0f)
        Along(&at, pos, dir, *tOut);
    else
        at = *pos;
    return RoomPoly_Touch(&at, NULL, 0.0f);
}
RE_HOOK(0x004A5820, RoomPortal_Sweep);

// Appends a surface to the list of the current depth.
void __fastcall RoomHits_AddSurface(const RoomSurface* surface, u32 flags, f32 dist, const HalVec3* normal,
                                    const RoomDef* room)
{
    const s32 depth = g_RoomHitsDepth;
    const u32 n = g_NumRoomHits[depth];
    if (n == MAX_HITS)
        return;
    g_NumRoomHits[depth] = n + 1;
    RoomHit* h = &g_RoomHits[depth].hit[n];
    h->surface = surface;
    h->room = room;
    h->flags = flags;
    h->unk_04 = 0;
    h->used = 0;
    h->dist = dist;
    if (normal)
        h->normal = *normal;
    h->pos = g_RoomHitPoint;
}
RE_HOOK(0x004A6950, RoomHits_AddSurface);

// Appends a portal.
void __fastcall RoomHits_AddPortal(u32 link, u32 flags, f32 dist, const HalVec3* normal)
{
    const s32 depth = g_RoomHitsDepth;
    const u32 n = g_NumRoomHits[depth];
    if (n == MAX_HITS)
        return;
    g_NumRoomHits[depth] = n + 1;
    RoomHit* h = &g_RoomHits[depth].hit[n];
    h->link = (s32)link;
    h->flags = flags;
    h->unk_04 = 0;
    h->used = 0;
    h->surface = NULL;
    h->dist = dist;
    if (normal)
        h->normal = *normal;
}
RE_HOOK(0x004A6A10, RoomHits_AddPortal);

static inline u8 WasVisited(const RoomDef* room)
{
    const s32 depth = g_RoomHitsDepth;
    const u32 n = g_NumVisitedRooms[depth];
    for (u32 i = 0; i < n; i++)
        if (g_VisitedRooms[depth].room[i] == room)
            return 1;
    return 0;
}

// Collects what is met in one room.
void __fastcall RoomHits_Scan(const RoomDef* room, const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius,
                              u32 flags)
{
    HalVec3 end, normal;
    Along(&end, pos, dir, length);
    // nothing to hit if the whole movement ends inside the room's box
    if (room->flags & ROOMF_BOX && !((x87)room->min[2] * (1.0f / 256.0f) >= (x87)end.z - radius) &&
        !((x87)room->min[1] * (1.0f / 256.0f) >= (x87)end.y - radius) &&
        !((x87)room->min[0] * (1.0f / 256.0f) >= (x87)end.x - radius) &&
        (x87)room->max[0] * (1.0f / 256.0f) > (x87)end.x + radius &&
        (x87)room->max[1] * (1.0f / 256.0f) > (x87)end.y + radius &&
        (x87)room->max[2] * (1.0f / 256.0f) > (x87)end.z + radius)
        return;
    const RoomLevel* level = g_LevelData;
    g_PolyScale = 1.0f / 256.0f;
    g_PolyVerts = level->verts;
    const RoomSurface* surface = &level->surfaces[room->firstSurface];
    for (s32 i = 0; i < room->numSurfaces; i++, surface++) {
        const u32 bits = *(const u32*)surface;
        if (!(bits & 4) || flags & ROOMQ_NO_FACE || (flags & ROOMQ_SOLID && !(bits & 1)))
            continue;
        g_PolyPoints = RoomSurface_GetPoints(surface);
        const s16* n = g_LevelData->normals[surface->normal & 0x3fff];
        g_PolyNormal.x = (f32)((x87)n[0] * (1.0f / 16384.0f));
        g_PolyNormal.y = (f32)((x87)n[1] * (1.0f / 16384.0f));
        g_PolyNormal.z = (f32)((x87)n[2] * (1.0f / 16384.0f));
        if (flags & ROOMQ_2000 && !(g_PolyNormal.z >= 0.7f))
            continue;
        if (flags & ROOMQ_FLOOR && g_PolyNormal.z >= 0.7f)
            continue;
        f32 t;
        const u32 kind = RoomSurface_Sweep(pos, dir, length, radius, &t, &normal, flags);
        if (!kind)
            continue;
        if (flags & ROOMQ_BEHIND ||
            !((x87)normal.y * dir->y + (x87)normal.x * dir->x + (x87)normal.z * dir->z >= 0.0f))
            RoomHits_AddSurface(surface, kind | 2, t, &normal, room);
    }
    level = g_LevelData;
    if (room->firstPortal == 0xffff)
        return;
    const u32* list = &level->portalList[room->firstPortal];
    u32 entry;
    do {
        entry = *list++;
        if (entry & 0x10000000)
            continue;
        f32 t, t2;
        if (!RoomPortal_Sweep(pos, dir, length, radius, entry, &t, flags))
            continue;
        const u32 noFace = flags & ROOMQ_NO_FACE;
        if (!(noFace && flags & ROOMQ_1) && !WasVisited(&g_LevelData->rooms[(entry >> 16) & 0xfff]))
            RoomHits_AddPortal(entry, HIT_PORTAL, t, NULL);
        if (flags & ROOMQ_NO_EXIT)
            continue;
        if (!RoomPortal_Sweep(pos, dir, length, 0.0f, entry, &t2, flags))
            continue;
        if (noFace && flags & ROOMQ_1 && !WasVisited(&g_LevelData->rooms[(entry >> 16) & 0xfff]))
            RoomHits_AddPortal(entry, HIT_PORTAL, t, NULL);
        RoomHits_AddPortal(entry, HIT_PORTAL_PASSED, t2, NULL);
    } while (!(entry & PLST_LAST));
}
RE_HOOK(0x004A6420, RoomHits_Scan);

// Collects what is met from a room, and from the rooms behind the portals in reach.
x87_ret __fastcall RoomHits_Begin(const RoomDef* room, const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius,
                                  u32 flags)
{
    s32 depth = g_RoomHitsDepth + 1;
    g_VisitedRooms[depth].room[0] = room;
    g_RoomHitsDepth = depth;
    g_NumRoomHits[depth] = 0;
    g_NumVisitedRooms[depth] = 1;
    RoomHits_Scan(room, pos, dir, length, radius, flags);
    depth = g_RoomHitsDepth;
    // the list grows while it is walked
    for (u32 i = 0; i < g_NumRoomHits[depth]; i++) {
        RoomHit* h = &g_RoomHits[g_RoomHitsDepth].hit[i];
        if (h->flags == HIT_PORTAL) {
            if (flags & ROOMQ_BEHIND || !(h->dist > length)) {
                const RoomDef* behind = &g_LevelData->rooms[(h->link >> 16) & 0xfff];
                if (!WasVisited(behind)) {
                    const u32 n = g_NumVisitedRooms[g_RoomHitsDepth];
                    if (n != MAX_VISITED) {
                        g_NumVisitedRooms[g_RoomHitsDepth] = n + 1;
                        g_VisitedRooms[g_RoomHitsDepth].room[n] = behind;
                        RoomHits_Scan(behind, pos, dir, length, radius, flags);
                    }
                }
            }
            h->used = 1;
        }
        depth = g_RoomHitsDepth;
    }
    return (x87_ret)length;
}
RE_HOOK(0x004A6240, RoomHits_Begin);

// The nearest hit not yet taken. At equal distance a face goes before an edge or a corner. NULL ends the query.
RoomHit* __cdecl RoomHits_Next(void)
{
    const s32 depth = g_RoomHitsDepth;
    f32 bestDist = 1e30f;
    RoomHit* best = NULL;
    const u32 n = g_NumRoomHits[depth];
    RoomHit* h = g_RoomHits[depth].hit;
    for (u32 i = 0; i < n; i++, h++) {
        if (h->used)
            continue;
        if (bestDist > h->dist) {
            bestDist = h->dist;
            best = h;
        } else if (!(bestDist < h->dist) && best->flags & (TOUCH_EDGE | TOUCH_CORNER) && h->flags & TOUCH_FACE) {
            best = h;
        }
    }
    if (best) {
        best->used = 1;
        return best;
    }
    g_NumRoomHits[depth] = 0;
    g_NumVisitedRooms[depth] = 0;
    return NULL;
}
RE_HOOK(0x004A6AA0, RoomHits_Next);

// Moves a point from "from" to "to" through the rooms, stopping "to" at the first surface. Returns the room it is
// in then. Sets g_RoomMoveBlocked if it was stopped. Unused.
const RoomDef* __fastcall RoomHits_Move(const RoomDef* room, const HalVec3* from, HalVec3* to, f32 radius)
{
    g_RoomMoveBlocked = 0;
    if (room->flags & ROOMF_BOX) {
        const f32 r = hal_Rounded((x87)radius + 0.001f);
        if (!((x87)room->min[2] * (1.0f / 256.0f) >= (x87)to->z - r) &&
            !((x87)room->min[1] * (1.0f / 256.0f) >= (x87)to->y - r) &&
            !((x87)room->min[0] * (1.0f / 256.0f) >= (x87)to->x - r) &&
            (x87)room->max[0] * (1.0f / 256.0f) > (x87)r + to->x &&
            (x87)room->max[1] * (1.0f / 256.0f) > (x87)r + to->y &&
            (x87)room->max[2] * (1.0f / 256.0f) > (x87)r + to->z)
            return room;
    }
    HalVec3 dir;
    Sub(&dir, to, from);
    const f32 len = hal_Rounded(hal_VecNormalize(&dir));
    RoomHits_Begin(room, from, &dir, len, radius, 1);
    for (RoomHit* h = RoomHits_Next(); h; h = RoomHits_Next()) {
        if (!(h->flags & HIT_PORTAL_PASSED)) {
            Along(to, from, &dir, h->dist);
            g_RoomMoveBlocked = 1;
            break;
        }
        room = &g_LevelData->rooms[(h->link >> 16) & 0xfff];
    }
    g_RoomHitsDepth--;
    return room;
}
RE_HOOK(0x004A6B60, RoomHits_Move);
