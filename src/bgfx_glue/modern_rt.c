// RE_MODERN_RENDERER: ray-traced sun shadows (lighting "ray traced" on the video page). Not original code. Lighting
// "dynamic" takes the same triangles for a shadow map (modern_RtSunMap).
//
// modern_exec.c hands over the solid triangles in view space (modern_RtAddTri), in groups: the views seen through one
// camera (a mission draws the sky, the world, the cockpit ... as views of their own). At the end of the list
// modern_RtBuild makes a bounding volume hierarchy of each group and packs them into RGBA32F texels for the fragment shader
// (raytrace.sh), which sends one ray per pixel toward its group's sun.
//
// The tree is first one of the objects (each run of triangles of one object is kept whole), then one of each object's
// triangles: a ray from an object skips all of the object's own nodes (it casts no shadow on itself) in one test.
//
// Texels: first the nodes, three each: (min x, y, z, first child or first triangle), (max x, y, z, triangles; 0 = inner
// node, whose children are the node named and the one after it) and (the object all its triangles are of, -1 if of
// several). Then the triangles, three each: their corners, the first one's w 1 if the triangle is terrain, the second's
// its front, the third's its object (modern_RtAddTri).
#ifdef RE_MODERN_RENDERER
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "bgfx_glue/modern.h"

enum { LEAF_TRIS = 4, STACK = 64 };

typedef struct Tri { f32 v[3][3]; u8 terrain; s8 front; u32 object; } Tri;
typedef struct Box { f32 lo[3], hi[3]; } Box;
typedef struct Node { Box box; u32 first, count; s32 object; } Node;   // count 0: children first, first + 1
typedef struct Run { u32 start, count, object; f32 center[3]; } Run;    // a run of triangles of one object

static Tri* P32 s_tris;
static u32 s_triCount;
static f32 (* P32 s_center)[3];
static u32* P32 s_index;
static Node* P32 s_nodes;
static u32 s_nodeCount;
static Run* P32 s_runs;
static u32* P32 s_runNode;     // the nodes made of runs: their first run and runs (s_runFirst, s_runCount), in order made
static u32 * P32 s_runFirst, * P32 s_runCount;
static u32 s_runNodeCount;
static f32* P32 s_texels;
static u32 s_groupCount, s_groupFirst[MODERN_RT_GROUPS];
static u8  s_groupSun[MODERN_RT_GROUPS];
static f32 s_sun[MODERN_RT_GROUPS][3];
static f32 s_reach[MODERN_RT_GROUPS], s_dark[MODERN_RT_GROUPS];

void modern_RtBegin(void)
{
    s_triCount = 0;
    s_groupCount = 0;
}

static int Allocate(void)
{
    if (s_tris)
        return 1;
    s_tris = malloc(MODERN_RT_MAX_TRIS * sizeof *s_tris);
    s_center = malloc(MODERN_RT_MAX_TRIS * sizeof *s_center);
    s_index = malloc(MODERN_RT_MAX_TRIS * sizeof *s_index);
    s_nodes = malloc((3 * MODERN_RT_MAX_TRIS + MODERN_RT_GROUPS) * sizeof *s_nodes);   // the runs' and the triangles'
    s_texels = malloc(MODERN_RT_TEXELS * 4 * sizeof *s_texels);
    s_runs = malloc(MODERN_RT_MAX_TRIS * sizeof *s_runs);
    s_runNode = malloc(2 * MODERN_RT_MAX_TRIS * sizeof *s_runNode);
    s_runFirst = malloc(2 * MODERN_RT_MAX_TRIS * sizeof *s_runFirst);
    s_runCount = malloc(2 * MODERN_RT_MAX_TRIS * sizeof *s_runCount);
    if (!s_tris || !s_center || !s_index || !s_nodes || !s_texels || !s_runs || !s_runNode || !s_runFirst || !s_runCount) {
        modern_RtFree();
        return 0;
    }
    return 1;
}

int modern_RtGroup(void)
{
    if (s_groupCount == MODERN_RT_GROUPS || !Allocate())
        return -1;
    s_groupFirst[s_groupCount] = s_triCount;
    s_groupSun[s_groupCount] = 0;
    s_reach[s_groupCount] = 0.0f;
    s_dark[s_groupCount] = 0.0f;
    return (int)s_groupCount++;
}

void modern_RtSetSun(int group, const f32* toSun)
{
    memcpy(s_sun[group], toSun, sizeof s_sun[group]);
    s_groupSun[group] = 1;
}

void modern_RtSetReach(int group, f32 reach, f32 dark)
{
    s_reach[group] = reach;
    s_dark[group] = dark;
}

int modern_RtHasSun(int group)
{
    return s_groupSun[group];
}

void modern_RtAddTri(const f32* a, const f32* b, const f32* c, int terrain, int front, u32 object)
{
    if (s_triCount == MODERN_RT_MAX_TRIS || !s_groupCount || !s_tris)
        return;
    Tri* t = &s_tris[s_triCount];
    memcpy(t->v[0], a, 12);
    memcpy(t->v[1], b, 12);
    memcpy(t->v[2], c, 12);
    t->terrain = (u8)(terrain != 0);
    t->front = (s8)front;
    t->object = object;
    for (int k = 0; k < 3; k++)
        s_center[s_triCount][k] = (a[k] + b[k] + c[k]) * (1.0f / 3.0f);
    s_index[s_triCount] = s_triCount;
    s_triCount++;
}

static void Bounds(Box* b, u32 first, u32 count)
{
    for (int k = 0; k < 3; k++) {
        b->lo[k] = 3.0e38f;
        b->hi[k] = -3.0e38f;
    }
    for (u32 i = first; i < first + count; i++) {
        const Tri* t = &s_tris[s_index[i]];
        for (int c = 0; c < 3; c++)
            for (int k = 0; k < 3; k++) {
                if (t->v[c][k] < b->lo[k])
                    b->lo[k] = t->v[c][k];
                if (t->v[c][k] > b->hi[k])
                    b->hi[k] = t->v[c][k];
            }
    }
}

// Puts the k-th smallest centre on the axis at index k of [lo, hi), the smaller ones before it and the others after it.
static void Select(u32 lo, u32 hi, u32 k, int axis)
{
    while (hi - lo > 1) {
        const f32 pivot = s_center[s_index[lo + (hi - lo - 1) / 2]][axis];   // the lower middle: [lo, j] never all of it
        u32 i = lo, j = hi - 1;
        for (;;) {
            while (s_center[s_index[i]][axis] < pivot)
                i++;
            while (s_center[s_index[j]][axis] > pivot)
                j--;
            if (i >= j)
                break;
            const u32 t = s_index[i];
            s_index[i] = s_index[j];
            s_index[j] = t;
            i++;
            j--;
        }
        if (k <= j)
            hi = j + 1;
        else
            lo = j + 1;
    }
}

// Splits the node's triangles in two halves by their centres on the axis where those spread most, so the tree is
// at most about log2(triangles / LEAF_TRIS) deep: within the shader's stack.
static void Split(u32 node)
{
    u32 todo[STACK], n = 0;
    todo[n++] = node;
    while (n) {
        Node* nd = &s_nodes[todo[--n]];
        Bounds(&nd->box, nd->first, nd->count);
        if (nd->count <= LEAF_TRIS || n + 2 > STACK)
            continue;
        f32 lo[3] = {3.0e38f, 3.0e38f, 3.0e38f}, hi[3] = {-3.0e38f, -3.0e38f, -3.0e38f};
        for (u32 i = nd->first; i < nd->first + nd->count; i++)
            for (int k = 0; k < 3; k++) {
                const f32 c = s_center[s_index[i]][k];
                if (c < lo[k])
                    lo[k] = c;
                if (c > hi[k])
                    hi[k] = c;
            }
        int axis = 0;
        for (int k = 1; k < 3; k++)
            if (hi[k] - lo[k] > hi[axis] - lo[axis])
                axis = k;
        const u32 left = nd->count / 2;
        Select(nd->first, nd->first + nd->count, nd->first + left, axis);
        const u32 child = s_nodeCount;
        s_nodeCount += 2;
        s_nodes[child] = (Node){.first = nd->first, .count = left, .object = nd->object};
        s_nodes[child + 1] = (Node){.first = nd->first + left, .count = nd->count - left, .object = nd->object};
        nd->first = child;
        nd->count = 0;
        todo[n++] = child + 1;
        todo[n++] = child;
    }
}

u32 modern_RtTriCount(void) { return s_triCount; }   // RE_RT_STATS

// The same as Select over runs by their centres.
static void SelectRun(u32 lo, u32 hi, u32 k, int axis)
{
    while (hi - lo > 1) {
        const f32 pivot = s_runs[lo + (hi - lo - 1) / 2].center[axis];
        u32 i = lo, j = hi - 1;
        for (;;) {
            while (s_runs[i].center[axis] < pivot)
                i++;
            while (s_runs[j].center[axis] > pivot)
                j--;
            if (i >= j)
                break;
            const Run t = s_runs[i];
            s_runs[i] = s_runs[j];
            s_runs[j] = t;
            i++;
            j--;
        }
        if (k <= j)
            hi = j + 1;
        else
            lo = j + 1;
    }
}

// The tree of the group's triangles [first, end), its root at s_nodeCount: of its objects, then of each object's triangles.
static void BuildGroup(u32 first, u32 end)
{
    u32 runs = 0;   // the runs: modern_RtAddTri keeps the triangles in order, s_index[i] = i
    for (u32 i = first; i < end; i++) {
        if (!runs || s_tris[i].object != s_runs[runs - 1].object || s_tris[i].terrain != s_tris[i - 1].terrain)
            s_runs[runs++] = (Run){.start = i, .count = 0, .object = s_tris[i].object};
        s_runs[runs - 1].count++;
    }
    for (u32 r = 0; r < runs; r++) {
        f32 lo[3] = {3.0e38f, 3.0e38f, 3.0e38f}, hi[3] = {-3.0e38f, -3.0e38f, -3.0e38f};
        for (u32 i = s_runs[r].start; i < s_runs[r].start + s_runs[r].count; i++)
            for (int k = 0; k < 3; k++) {
                if (s_center[i][k] < lo[k])
                    lo[k] = s_center[i][k];
                if (s_center[i][k] > hi[k])
                    hi[k] = s_center[i][k];
            }
        for (int k = 0; k < 3; k++)
            s_runs[r].center[k] = (lo[k] + hi[k]) * 0.5f;
    }
    // The nodes of runs, split by the runs' centres as Split does the triangles.
    const u32 root = s_nodeCount++;
    s_runNodeCount = 0;
    s_runNode[s_runNodeCount] = root;
    s_runFirst[s_runNodeCount] = 0;
    s_runCount[s_runNodeCount] = runs;
    s_runNodeCount++;
    for (u32 q = 0; q < s_runNodeCount; q++) {
        const u32 rf = s_runFirst[q], rc = s_runCount[q];
        if (rc < 2)
            continue;
        f32 lo[3] = {3.0e38f, 3.0e38f, 3.0e38f}, hi[3] = {-3.0e38f, -3.0e38f, -3.0e38f};
        for (u32 r = rf; r < rf + rc; r++)
            for (int k = 0; k < 3; k++) {
                if (s_runs[r].center[k] < lo[k])
                    lo[k] = s_runs[r].center[k];
                if (s_runs[r].center[k] > hi[k])
                    hi[k] = s_runs[r].center[k];
            }
        int axis = 0;
        for (int k = 1; k < 3; k++)
            if (hi[k] - lo[k] > hi[axis] - lo[axis])
                axis = k;
        const u32 left = rc / 2;
        SelectRun(rf, rf + rc, rf + left, axis);
        const u32 child = s_nodeCount;
        s_nodeCount += 2;
        s_nodes[s_runNode[q]].first = child;
        s_nodes[s_runNode[q]].count = 0;
        s_runNode[s_runNodeCount] = child;
        s_runFirst[s_runNodeCount] = rf;
        s_runCount[s_runNodeCount] = left;
        s_runNodeCount++;
        s_runNode[s_runNodeCount] = child + 1;
        s_runFirst[s_runNodeCount] = rf + left;
        s_runCount[s_runNodeCount] = rc - left;
        s_runNodeCount++;
    }
    // The triangles in the order of the runs; a node of one run is that run's triangles, split by Split.
    u32 at = first;
    for (u32 r = 0; r < runs; r++) {
        for (u32 i = 0; i < s_runs[r].count; i++)
            s_index[at + i] = s_runs[r].start + i;
        s_runs[r].start = at;   // now where it lies in s_index
        at += s_runs[r].count;
    }
    for (u32 q = 0; q < s_runNodeCount; q++) {
        Node* nd = &s_nodes[s_runNode[q]];
        const u32 rf = s_runFirst[q], rc = s_runCount[q];
        nd->object = rc == 1 && !s_tris[s_index[s_runs[rf].start]].terrain ? (s32)s_runs[rf].object : -1;
        if (rc == 1) {   // its run's triangles
            nd->first = s_runs[rf].start;
            nd->count = s_runs[rf].count;
            Split(s_runNode[q]);
        }
    }
    for (u32 q = s_runNodeCount; q-- > 0;) {   // the boxes of the nodes of several runs: their children's, made after them
        if (s_runCount[q] < 2)
            continue;
        Node* nd = &s_nodes[s_runNode[q]];
        const Box* a = &s_nodes[nd->first].box;
        const Box* b = &s_nodes[nd->first + 1].box;
        for (int k = 0; k < 3; k++) {
            nd->box.lo[k] = a->lo[k] < b->lo[k] ? a->lo[k] : b->lo[k];
            nd->box.hi[k] = a->hi[k] > b->hi[k] ? a->hi[k] : b->hi[k];
        }
    }
}

// Lighting "dynamic": the triangles of the group on the level (or else the largest), as modern_dev.c draws them into the
// shadow map. Its axes and the squares' middles keep to the world and to whole texels: else the shadows' edges crawl as
// the camera moves.
void modern_RtSunMap(ModernRt* rt)
{
    f32 half[MODERN_SUN_TILES] = {1.0f, 4.0f, 16.0f, 64.0f};   // on a level: a craft is about 0.5 wide
    s32 best = -1;
    u32 most = 0;
    rt->sunGroup = -1;
    rt->sunVerts = NULL;
    rt->sunVertCount = 0;
    if (!rt->texels)
        return;
    for (u32 g = 0; g < s_groupCount; g++) {
        const u32 n = (g + 1 < s_groupCount ? s_groupFirst[g + 1] : s_triCount) - s_groupFirst[g];
        if (!s_groupSun[g] || !n)
            continue;
        const u32 score = n + (rt->heightfield[g] ? 0x1000000u : 0);
        if (score > most) {
            most = score;
            best = (s32)g;
        }
    }
    if (best < 0)
        return;
    const f32 *m = rt->toWorld[best], *v = s_sun[best];
    f32 axis[3][3], *s = axis[2];
    for (int k = 0; k < 3; k++)
        s[k] = m[k * 4] * v[0] + m[k * 4 + 1] * v[1] + m[k * 4 + 2] * v[2];
    const f32 len = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (!(len > 0.0f))
        return;
    for (int k = 0; k < 3; k++)
        s[k] /= len;
    if (fabsf(s[1]) < 0.9f) {   // across: (0, 1, 0) x s, or (1, 0, 0) x s
        axis[0][0] = s[2], axis[0][1] = 0.0f, axis[0][2] = -s[0];
    } else {
        axis[0][0] = 0.0f, axis[0][1] = -s[2], axis[0][2] = s[1];
    }
    const f32 al = sqrtf(axis[0][0] * axis[0][0] + axis[0][1] * axis[0][1] + axis[0][2] * axis[0][2]);
    for (int k = 0; k < 3; k++)
        axis[0][k] /= al;
    axis[1][0] = s[1] * axis[0][2] - s[2] * axis[0][1];
    axis[1][1] = s[2] * axis[0][0] - s[0] * axis[0][2];
    axis[1][2] = s[0] * axis[0][1] - s[1] * axis[0][0];
    f32* a = rt->sunAxes;
    for (int k = 0; k < 3; k++)
        for (int j = 0; j < 4; j++)
            a[k * 4 + j] = axis[k][0] * m[j] + axis[k][1] * m[4 + j] + axis[k][2] * m[8 + j];
    f32 lo = 3.0e38f, hi = -3.0e38f, *p = s_texels, far2 = 0.0f;
    const u32 end = (u32)best + 1 < s_groupCount ? s_groupFirst[best + 1] : s_triCount;
    for (u32 i = s_groupFirst[best]; i < end; i++) {
        const Tri* t = &s_tris[i];
        if (t->terrain)
            continue;            // its shadows come from the heights (raytrace.sh)
        if (t->front) {          // only its front casts, as for a ray (rtTri)
            f32 e1[3], e2[3];
            for (int k = 0; k < 3; k++) {
                e1[k] = t->v[1][k] - t->v[0][k];
                e2[k] = t->v[2][k] - t->v[0][k];
            }
            const f32 toward = (e1[1] * e2[2] - e1[2] * e2[1]) * v[0] + (e1[2] * e2[0] - e1[0] * e2[2]) * v[1] +
                               (e1[0] * e2[1] - e1[1] * e2[0]) * v[2];
            if ((f32)t->front * toward > 0.0f)
                continue;
        }
        for (int c = 0; c < 3; c++, p += 4) {
            memcpy(p, t->v[c], 12);
            p[3] = (f32)t->object + 1.0f;   // 0: nothing there
            const f32 z = a[8] * p[0] + a[9] * p[1] + a[10] * p[2] + a[11];
            if (z < lo)
                lo = z;
            if (z > hi)
                hi = z;
            const f32 d2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
            if (d2 > far2)
                far2 = d2;
        }
    }
    if (p == s_texels)
        return;
    if (far2 < 1.0f) {   // a small scene: as far as the models are, in steps
        f32 all = 1.0f;
        while (all * all < far2 * 1.5f && all < 65536.0f)
            all *= 2.0f;
        for (int i = MODERN_SUN_TILES - 1; i >= 0; i--, all /= 3.0f)
            half[i] = all;
    }
    for (int i = 0; i < MODERN_SUN_TILES; i++) {   // more of it before the eye than behind
        f32* t = rt->sunTiles[i];
        t[2] = half[i];
        t[3] = 2.0f * half[i] / (f32)MODERN_SUN_TILE;
        t[0] = floorf((a[3] + a[2] * 0.6f * half[i]) / t[3]) * t[3];
        t[1] = floorf((a[7] + a[6] * 0.6f * half[i]) / t[3]) * t[3];
    }
    rt->sunVerts = s_texels;
    rt->sunVertCount = (u32)(p - s_texels) / 4;
    rt->sunDepth[0] = lo - 0.01f;
    rt->sunDepth[1] = hi + 0.01f;
    rt->sunGroup = best;
}

int modern_RtBuild(ModernRt* out, int dynamic)
{
    out->texels = NULL;
    out->texelCount = 0;
    out->triBase = 0;
    int any = 0;
    s_nodeCount = 0;
    for (u32 g = 0; g < MODERN_RT_GROUPS; g++) {
        out->root[g] = -1;
        out->lit[g] = 0;
        out->reach[g] = 0.0f;
        out->dark[g] = 0.0f;
        if (g >= s_groupCount || !s_groupSun[g])
            continue;
        out->lit[g] = 1;   // the level's heights may shadow it, if no triangle does
        memcpy(out->toSun[g], s_sun[g], sizeof out->toSun[g]);
        out->reach[g] = s_reach[g];
        out->dark[g] = s_dark[g];
        any = 1;
        const u32 first = s_groupFirst[g], end = g + 1 < s_groupCount ? s_groupFirst[g + 1] : s_triCount;
        if (end == first || dynamic)
            continue;
        out->root[g] = (s32)s_nodeCount;
        BuildGroup(first, end);
    }
    if (!any)
        return 0;
    if (dynamic) {   // nothing to send, but there are shadows
        out->texels = s_texels;
        return 1;
    }
    const u32 texels = s_nodeCount * 3 + s_triCount * 3;
    if (texels > MODERN_RT_TEXELS)
        return 0;
    f32* p = s_texels;
    for (u32 i = 0; i < s_nodeCount; i++, p += 12) {
        const Node* nd = &s_nodes[i];
        memcpy(p, nd->box.lo, 12);
        p[3] = (f32)nd->first;
        memcpy(p + 4, nd->box.hi, 12);
        p[7] = (f32)nd->count;
        p[8] = (f32)nd->object;
        p[9] = p[10] = p[11] = 0.0f;
    }
    out->triBase = s_nodeCount * 3;
    for (u32 i = 0; i < s_triCount; i++, p += 12) {
        const Tri* t = &s_tris[s_index[i]];
        for (int c = 0; c < 3; c++) {
            memcpy(p + c * 4, t->v[c], 12);
            p[c * 4 + 3] = c == 0 ? (t->terrain ? 1.0f : 0.0f) : c == 1 ? (f32)t->front : (f32)t->object;
        }
    }
    out->texels = s_texels;
    out->texelCount = texels;
    return 1;
}

void modern_RtFree(void)
{
    free(s_tris);
    free(s_center);
    free(s_index);
    free(s_nodes);
    free(s_texels);
    free(s_runs);
    free(s_runNode);
    free(s_runFirst);
    free(s_runCount);
    s_runs = NULL;
    s_runNode = s_runFirst = s_runCount = NULL;
    s_tris = NULL;
    s_center = NULL;
    s_index = NULL;
    s_nodes = NULL;
    s_texels = NULL;
    s_triCount = 0;
}
#endif
