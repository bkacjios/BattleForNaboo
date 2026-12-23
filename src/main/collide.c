// A moving sphere against polygons: the boxes of a model, and meshes made from models for objects.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/collide.h"

#include <math.h>

#define g_CollideMeshCount  RE_GLOBAL(0x00544660, u32)
#define g_PolyBehind        RE_GLOBAL(0x00544664, u8)               // set when the sphere is behind the polygon
#define g_PolyNumVerts      RE_GLOBAL(0x00544668, s32)              // the polygon that is tested
RE_VAR(0x0054466C, CollideMesh* P32, g_CollideMeshes);
RE_VAR_DEF(0x0054466C, 4, CollideMesh* P32, g_CollideMeshes);
RE_VAR(0x00544670, const HalVec3* P32[4], g_CollidePolyVerts);    // [4]
RE_VAR_DEF(0x00544670, 0x10, const HalVec3* P32[4], g_CollidePolyVerts);
#define g_PolyNormal        RE_GLOBAL(0x00544680, HalVec3)
#define g_PolyHitPos        RE_GLOBAL(0x00544710, HalVec3)
#define g_ProjectionAxes    RE_ARRAY(0x005234B8, s32)               // [3][2] by the largest axis of the normal

RE_FUNC(0x005055F6, void, __cdecl, crt_delete, (void* p));

typedef long double fx;     // values the original keeps in a register

enum { SWEEP_MISS = 0, SWEEP_FACE = 1, SWEEP_EDGE = 2, SWEEP_CORNER = 3 };

static fx Axis(const HalVec3* v, s32 axis)
{
    return axis == 0 ? v->x : axis == 1 ? v->y : v->z;
}

// The matrix of a node in world space, made in the two at scratch if the node has a parent.
const HalMatrix* __fastcall Model_GetNodeMatrixTemp(const ModelInstNode* node, HalMatrix* scratch)
{
    const HalMatrix* m = &node->draw.local;
    u32 n = 0;
    for (const ModelInstNode* p = (const ModelInstNode*)node->node.prev; p != NULL; p = (const ModelInstNode*)p->node.prev) {
        HalMatrix* out = &scratch[++n & 1];
        hal_MtxMul(&p->draw.local, m, out);
        m = out;
    }
    return m;
}
RE_HOOK(0x00436B90, Model_GetNodeMatrixTemp);

// Where the ray enters the bounding sphere, 1 = its end, or -1.
x87_ret __fastcall Model_RaySphereDist(ModelInst* inst, const HalVec3* pos, const HalVec3* delta)
{
    const f32* sphere = Model_GetBoundingSphere(inst);
    fx x = (fx)sphere[0] - pos->x;
    fx y = (fx)sphere[1] - pos->y;
    fx z = (fx)sphere[2] - pos->z;
    fx along = hal_Rounded(z * delta->z + y * delta->y + x * delta->x);
    fx dist2 = z * z + y * y + x * x;
    if (dist2 > sphere[3] && along < 0.0f)
        return -1.0f;
    fx len2 = (fx)delta->x * delta->x + (fx)delta->y * delta->y + (fx)delta->z * delta->z;
    fx disc = along * along / len2 + ((fx)sphere[3] - hal_Rounded(dist2));
    if (!(disc > 0.0f))
        return -1.0f;
    fx len = sqrtl(len2);
    fx dist = along / len - sqrtl(hal_Rounded(disc));
    if (dist > len)
        return -1.0f;
    return dist / len;
}
RE_HOOK(0x00436C10, Model_RaySphereDist);

void __fastcall Model_GetCentre(const ModelInst* inst, HalVec3* out)
{
    hal_MtxTransformPoint(&inst->nodes[0].draw.local, &inst->def->sphereCentre, out);
}
RE_HOOK(0x00436D30, Model_GetCentre);

// Where a sphere moving along dir (a unit vector) for len touches the plane from the front.
u8 __fastcall Plane_SweepSphere(const HalVec3* pos, const HalVec3* dir, f32 len, f32 radius, const HalVec3* normal,
                                const HalVec3* point, f32* out, u32 unused)
{
    fx height = ((fx)pos->y - point->y) * normal->y + ((fx)pos->z - point->z) * normal->z + ((fx)pos->x - point->x) * normal->x;
    if (height < -0.04f) {
        g_PolyBehind = 1;
        return 0;
    }
    height -= radius;
    if (height > len)
        return 0;
    fx gap = hal_Rounded(height);
    if (gap < -0.01f) {
        *out = 0.0f;
        return 1;
    }
    fx speed = -((fx)dir->y * normal->y + (fx)dir->z * normal->z + (fx)dir->x * normal->x);
    if (!(speed > 0.0f))
        return 0;
    speed = hal_Rounded(speed);
    if (speed * len < gap)
        return 0;
    fx t = gap / speed;
    if (0.0f > t)
        t = 0.0f;
    if (len < t)
        t = len;
    *out = hal_Rounded(t);
    return 1;
}
RE_HOOK(0x00436D50, Plane_SweepSphere);

// Whether a point in the plane of the polygon is inside. If not, edges gets a bit for each edge it is outside of, unless
// radius is 0.
u8 __fastcall Poly_ContainsPoint(const HalVec3* pos, u32* edges, f32 radius)
{
    if (edges != NULL)
        *edges = 0;
    f32 ax = fabsf(g_PolyNormal.x), ay = fabsf(g_PolyNormal.y), az = fabsf(g_PolyNormal.z);
    s32 largest;
    if (ax > ay)
        largest = ax > az ? 0 : 2;
    else
        largest = ay > az ? 1 : 2;
    s32 facing = Axis(&g_PolyNormal, largest) > 0.0f;
    s32 u = g_ProjectionAxes[largest * 2 + (facing ? 0 : 1)];
    s32 v = g_ProjectionAxes[largest * 2 + (facing ? 1 : 0)];
    fx pu = Axis(pos, u);
    fx pv = Axis(pos, v);
    s32 next;
    s32 i = 0;
    do {
        next = i == g_PolyNumVerts - 1 ? 0 : i + 1;
        const HalVec3* a = g_CollidePolyVerts[i];
        const HalVec3* b = g_CollidePolyVerts[next];
        fx du = hal_Rounded(pu - Axis(a, u));
        fx dv = pv - Axis(a, v);
        fx eu = Axis(b, u) - Axis(a, u);
        fx ev = Axis(b, v) - Axis(a, v);
        if (ev * du - dv * eu < 0.0f) {
            if (radius == 0.0f)
                return 0;
            *edges |= 1u << i;
        }
        i++;
    } while (next != 0);
    return *edges == 0;
}
RE_HOOK(0x00436EB0, Poly_ContainsPoint);

static fx Dist2(const HalVec3* a, const HalVec3* b)
{
    fx x = (fx)a->x - b->x, y = (fx)a->y - b->y, z = (fx)a->z - b->z;
    return x * x + y * y + z * z;
}

static HalVec3 Along(const HalVec3* pos, const HalVec3* dir, fx t)
{
    HalVec3 out;
    out.x = hal_Rounded(t * dir->x + pos->x);
    out.y = hal_Rounded(t * dir->y + pos->y);
    out.z = hal_Rounded(t * dir->z + pos->z);
    return out;
}

// The moving sphere against the edges in the mask, each a cylinder with a sphere at both ends. The normal points from
// the edge or corner to the centre of the sphere. Returns SWEEP_EDGE, SWEEP_CORNER or SWEEP_MISS.
s32 __fastcall Poly_SweepSphereEdges(const HalVec3* pos, const HalVec3* dir, f32 len, f32 radius, u32 edges, f32* outDist,
                                     HalVec3* outNormal)
{
    s32 result = SWEEP_MISS;
    f32 best = 0.0f;
    s32 next = 1;
    for (s32 i = 0; edges != 0 && next != 0; i++, edges >>= 1) {
        if ((edges & 1) == 0)
            continue;
        next = i == g_PolyNumVerts - 1 ? 0 : i + 1;
        const HalVec3 a = *g_CollidePolyVerts[i];
        const HalVec3 b = *g_CollidePolyVerts[next];
        HalVec3 edge;
        edge.x = hal_Rounded((fx)b.x - a.x);
        edge.y = hal_Rounded((fx)b.y - a.y);
        edge.z = hal_Rounded((fx)b.z - a.z);
        HalVec3 side;                                       // across both the edge and the movement
        side.x = hal_Rounded((fx)edge.y * dir->z - (fx)edge.z * dir->y);
        side.y = hal_Rounded((fx)edge.z * dir->x - (fx)edge.x * dir->z);
        side.z = hal_Rounded((fx)edge.x * dir->y - (fx)edge.y * dir->x);
        if (hal_VecNormalize(&side) == 0.0f)
            continue;

        fx relZ = (fx)pos->z - a.z;
        HalVec3 rel;
        rel.x = hal_Rounded((fx)pos->x - a.x);
        rel.y = hal_Rounded((fx)pos->y - a.y);
        rel.z = hal_Rounded(relZ);
        fx apart = fabsl(hal_Rounded(relZ * side.z + (fx)rel.y * side.y + (fx)rel.x * side.x));
        if (!(apart < radius))
            continue;
        fx radius2 = hal_Rounded((fx)radius * radius);
        fx edgeLen = hal_Rounded(hal_VecNormalize(&edge));

        // where the sphere touches the endless cylinder
        fx ox = (fx)side.z * edge.y - (fx)side.y * edge.z;
        fx oy = (fx)side.x * edge.z - (fx)side.z * edge.x;
        fx oz = (fx)side.y * edge.x - (fx)side.x * edge.y;
        fx speed = hal_Rounded(-(ox * dir->x + oz * dir->z + oy * dir->y));
        fx middle = (rel.z * oz + rel.y * oy + rel.x * ox) / speed;
        fx t = hal_Rounded(middle - sqrtl(radius2 - apart * apart) / speed);
        if (t < 0.0f && t > -1.0f)
            t = 0.0f;
        if (t > len)
            continue;

        fx qx;
        HalVec3 q;
        if (t < 0.0f) {                                     // inside it already
            fx along = (fx)rel.z * edge.z + (fx)rel.x * edge.x + (fx)rel.y * edge.y;
            q = Along(&a, &edge, along);
            if (Dist2(pos, &q) > radius2)
                continue;
            if ((!(along > edgeLen) && !(along < 0.0f))
                || (!(along < -(fx)radius) && !(along > edgeLen + radius)
                    && (!(Dist2(pos, &a) > radius2) || !(Dist2(pos, &b) > radius2)))) {
                *outDist = 0.0f;
                *outNormal = g_PolyNormal;
                g_PolyHitPos = q;
                return SWEEP_EDGE;
            }
            q = *pos;
            qx = pos->x;
        } else {
            q = Along(pos, dir, t);
            qx = t * dir->x + pos->x;
        }

        fx along = ((fx)q.z - a.z) * edge.z + ((fx)q.y - a.y) * edge.y + (qx - a.x) * edge.x;
        fx alongRounded = hal_Rounded(along);
        if (along < 0.0f || alongRounded > edgeLen) {
            const HalVec3 corner = along < 0.0f ? a : b;
            fx nearest = ((fx)corner.x - pos->x) * dir->x + ((fx)corner.z - pos->z) * dir->z + ((fx)corner.y - pos->y) * dir->y;
            if (nearest < 0.0f)
                continue;
            nearest = hal_Rounded(nearest);
            if (nearest > len)
                continue;
            fx x = nearest * dir->x + pos->x - corner.x;
            fx y = hal_Rounded(nearest * dir->y + pos->y - corner.y);
            fx z = hal_Rounded(nearest * dir->z + pos->z - corner.z);
            fx dist2 = x * x + y * y + z * z;
            if (!(dist2 < radius2))
                continue;
            fx dist = nearest - sqrtl(radius2 - dist2);
            if (dist < 0.0f && dist > -1.0f)
                dist = 0.0f;
            if (result != SWEEP_MISS && !(dist < best))
                continue;
            best = hal_Rounded(dist);
            result = SWEEP_CORNER;
            const HalVec3 hit = Along(pos, dir, dist);
            outNormal->x = hal_Rounded((fx)hit.x - corner.x);
            outNormal->y = hal_Rounded((fx)hit.y - corner.y);
            outNormal->z = hal_Rounded((fx)hit.z - corner.z);
            hal_VecNormalize(outNormal);
            g_PolyHitPos = hit;
        } else {
            if (result != SWEEP_MISS && !(t < best))
                continue;
            best = hal_Rounded(t);
            result = SWEEP_EDGE;
            const HalVec3 hit = Along(pos, dir, t);
            const HalVec3 contact = Along(&a, &edge, alongRounded);
            outNormal->x = hal_Rounded(hit.x - (alongRounded * edge.x + a.x));
            outNormal->y = hal_Rounded((fx)hit.y - contact.y);
            outNormal->z = hal_Rounded((fx)hit.z - contact.z);
            hal_VecNormalize(outNormal);
            g_PolyHitPos = hit;
        }
    }
    if (result != SWEEP_MISS)
        *outDist = best;
    return result;
}
RE_HOOK(0x00437110, Poly_SweepSphereEdges);

// Moves v along the unit vector n until its height over the plane is 0.
static void ToPlane(HalVec3* v, const HalVec3* n, fx height)
{
    fx h = hal_Rounded(height);
    if (fabsl(height) < (double)1e-4f || h == 0.0f)
        return;
    v->x = hal_Rounded(-h * n->x + v->x);
    v->y = hal_Rounded(-h * n->y + v->y);
    v->z = hal_Rounded(-h * n->z + v->z);
}

// Where a sphere moving along dir (a unit vector) for len touches the polygon. The position goes to g_PolyHitPos.
s32 __fastcall Poly_SweepSphere(const HalVec3* pos, const HalVec3* dir, f32 len, f32 radius, f32* outDist, HalVec3* outNormal,
                                u32 unused)
{
    const HalVec3* n = &g_PolyNormal;
    const HalVec3 v = *g_CollidePolyVerts[0];
    if (((fx)pos->z - v.z) * n->z + ((fx)pos->y - v.y) * n->y + ((fx)pos->x - v.x) * n->x < -0.04f)
        g_PolyBehind = 1;
    if (!((fx)n->x * dir->x + (fx)n->z * dir->z + (fx)n->y * dir->y < 0.0f))
        return SWEEP_MISS;
    fx endX = (fx)len * dir->x + pos->x;
    fx endY = (fx)len * dir->y + pos->y;
    fx endZ = (fx)len * dir->z + pos->z;
    if ((endZ - v.z) * n->z + (endY - v.y) * n->y + (endX - v.x) * n->x > radius)
        return SWEEP_MISS;
    f32 t;
    if (!Plane_SweepSphere(pos, dir, len, radius, n, &v, &t, unused))
        return SWEEP_MISS;
    HalVec3 p = t != 0.0f ? Along(pos, dir, t) : *pos;
    ToPlane(&p, n, ((fx)p.z - v.z) * n->z + ((fx)p.y - v.y) * n->y + ((fx)p.x - v.x) * n->x);
    u32 edges;
    if (Poly_ContainsPoint(&p, &edges, radius)) {
        *outNormal = *n;
        *outDist = t;
        g_PolyHitPos = p;
        return SWEEP_FACE;
    }
    if (edges == 0)
        return SWEEP_MISS;
    s32 result = Poly_SweepSphereEdges(pos, dir, len, radius, edges, outDist, outNormal);
    if (result != SWEEP_EDGE && result != SWEEP_CORNER)
        return SWEEP_MISS;
    if (!((fx)dir->x * outNormal->x + (fx)dir->z * outNormal->z + (fx)dir->y * outNormal->y < 0.0f))
        return SWEEP_MISS;
    HalVec3* hit = &g_PolyHitPos;
    ToPlane(hit, outNormal, ((fx)hit->x - v.x) * outNormal->x + ((fx)hit->z - v.z) * outNormal->z + ((fx)hit->y - v.y) * outNormal->y);
    return result;
}
RE_HOOK(0x00437B50, Poly_SweepSphere);

// The faces of a box as corners (bit 0: max x, bit 1: max y, bit 2: max z), the axis of the normal and its sign.
static const struct { u8 corners[4]; u8 axis; s8 sign; } s_BoxFaces[6] = {
    { { 0, 2, 3, 1 }, 2, -1 },
    { { 5, 7, 6, 4 }, 2, 1 },
    { { 1, 3, 7, 5 }, 0, 1 },
    { { 4, 6, 2, 0 }, 0, -1 },
    { { 0, 1, 5, 4 }, 1, -1 },
    { { 2, 6, 7, 3 }, 1, 1 },
};

// The moving sphere against the boxes of a model; other shapes are ignored. A sphere behind all faces of a box hits it at
// once, with the normal pointing away from the node.
s32 __fastcall Model_SweepSphere(ModelInst* inst, const HalVec3* pos, const HalVec3* delta, f32 radius, ModelHit* out, u32 unused)
{
    const f32* sphere = Model_GetBoundingSphere(inst);
    fx size = hal_Rounded(sqrtl(sphere[3]));
    fx minX = pos->x, maxX = pos->x, minZ = pos->z, maxZ = pos->z;
    if (delta->x > 0.0f)
        maxX = hal_Rounded((fx)pos->x + delta->x);
    else
        minX = hal_Rounded((fx)pos->x + delta->x);
    if (delta->z > 0.0f)
        maxZ = hal_Rounded((fx)pos->z + delta->z);
    else
        minZ = (fx)pos->z + delta->z;
    minX = hal_Rounded(minX - radius);
    maxX = hal_Rounded(maxX + radius);
    minZ = minZ - radius;
    maxZ = hal_Rounded(maxZ + radius);
    if (size + sphere[0] < minX || sphere[0] - size > maxX || minZ > size + sphere[2] || sphere[2] - size > maxZ)
        return 0;

    HalVec3 dir = *delta;
    f32 len = hal_Rounded(hal_VecNormalize(&dir));
    const ModelShape* shape = inst->def->shapes;
    if (shape == NULL)
        return 0;
    const HalMatrix* m = &inst->nodes[0].draw.local;
    HalMatrix scratch[2];
    u32 node = 0;
    f32 best = 99999.0f;
    u8 found = 0;
    HalVec3 normal, hit;
    for (; shape->node != 0xff; shape++) {
        if (shape->node != node) {
            node = shape->node;
            m = Model_GetNodeMatrixTemp(&inst->nodes[node], scratch);
        }
        if (shape->type != MODELSHAPE_BOX)
            continue;
        HalVec3 corners[8];
        for (s32 i = 0; i < 8; i++) {
            HalVec3 v;
            v.x = i & 1 ? shape->max.x : shape->min.x;
            v.y = i & 2 ? shape->max.y : shape->min.y;
            v.z = i & 4 ? shape->max.z : shape->min.z;
            hal_MtxTransformPoint(m, &v, &corners[i]);
        }
        HalVec3 axes[3];
        for (s32 i = 0; i < 3; i++) {
            axes[i].x = m->m[i];
            axes[i].y = m->m[i + 3];
            axes[i].z = m->m[i + 6];
            hal_VecNormalize(&axes[i]);
        }
        g_PolyNumVerts = 4;
        s32 behind = 0;
        for (s32 f = 0; f < 6; f++) {
            for (s32 i = 0; i < 4; i++)
                g_CollidePolyVerts[i] = &corners[s_BoxFaces[f].corners[i]];
            g_PolyNormal = axes[s_BoxFaces[f].axis];
            if (s_BoxFaces[f].sign < 0) {
                g_PolyNormal.x *= -1.0f;
                g_PolyNormal.y *= -1.0f;
                g_PolyNormal.z *= -1.0f;
            }
            g_PolyBehind = 0;
            f32 dist;
            HalVec3 n;
            if (Poly_SweepSphere(pos, &dir, len, radius, &dist, &n, 0) && dist < best && !(dist > len)) {
                best = dist;
                normal = n;
                hit = g_PolyHitPos;
                found = 1;
                if (dist == 0.0f)
                    goto done;
            }
            if (g_PolyBehind)
                behind++;
        }
        if (behind >= 6) {
            best = 0.0f;
            hit = *pos;
            normal.x = hal_Rounded((fx)pos->x - m->m[9]);
            normal.y = hal_Rounded((fx)pos->y - m->m[10]);
            normal.z = hal_Rounded((fx)pos->z - m->m[11]);
            if (normal.x != 0.0f || normal.y != 0.0f || normal.z != 0.0f) {
                hal_VecNormalize(&normal);
            } else {
                normal.x = 0.0f;
                normal.y = -1.0f;
                normal.z = 0.0f;
            }
            goto done;
        }
    }
    if (!found)
        return 0;
done:
    if (out != NULL) {
        out->normal = normal;
        out->dist = best;
        out->pos = hit;
        out->volume = hal_Rounded(size);            // Quirk: the radius of the model
        out->t = hal_Rounded((fx)best / len);
    }
    return 1;
}
RE_HOOK(0x00437FB0, Model_SweepSphere);

void __cdecl CollideMesh_Reset(void)
{
    g_CollideMeshCount = 0;
    g_CollideMeshes = NULL;
}
RE_HOOK(0x00438E30, CollideMesh_Reset);

void __cdecl CollideMesh_FreeAll(void)
{
    if (g_CollideMeshCount == 0)
        return;
    for (CollideMesh *mesh = g_CollideMeshes, *next; mesh != NULL; mesh = next) {
        next = mesh->next;
        if (mesh->polys != NULL)
            gsys_free(mesh->polys);
        if (mesh->verts != NULL)
            gsys_free(mesh->verts);
        gsys_free(mesh);
    }
    g_CollideMeshCount = 0;
    g_CollideMeshes = NULL;
}
RE_HOOK(0x00438E50, CollideMesh_FreeAll);

// Quirk: leaves the polygons and vertices allocated, and frees the mesh with delete although gsys_malloc made it.
void __fastcall CollideMesh_Remove(ObjId object)
{
    if (g_CollideMeshCount == 0 || object == 0xffff)
        return;
    CollideMesh* prev = NULL;
    for (CollideMesh* mesh = g_CollideMeshes; mesh != NULL; prev = mesh, mesh = mesh->next) {
        if (mesh->object != object)
            continue;
        if (prev != NULL)
            prev->next = mesh->next;
        else
            g_CollideMeshes = mesh->next;
#ifdef RE_FIXES
        if (mesh->polys != NULL)
            gsys_free(mesh->polys);
        if (mesh->verts != NULL)
            gsys_free(mesh->verts);
        gsys_free(mesh);
#else
        crt_delete(mesh);
#endif
        g_CollideMeshCount--;
        return;
    }
}
RE_HOOK(0x00438ED0, CollideMesh_Remove);

static u8 HasName(const ModelDef* def, const HalObject* object)
{
    const ModelObjectName* name = def->objectNames;
    while (name->object != NULL && name->object != object)
        name++;
    return name->object != NULL;
}

// Makes a mesh of the unnamed objects of a model as it stands now.
// Quirks: only the first mesh of an object is counted, though all are added; and the vertices of all objects go to the
// start of the array, so only models with one unnamed object come out right.
void __fastcall CollideMesh_Add(ObjId object, const ModelInst* inst)
{
    CollideMesh* mesh = gsys_malloc(sizeof(CollideMesh), 0);
    const ModelDef* def = inst->def;
    const ModelLod* lod = def->lods[0];
    u32 numPolys = 0, numVerts = 0;
    mesh->object = object;
    if (lod != NULL) {
        HalObject* P32 const* list = lod->objects;          // a list ending at NULL for each node
        for (u32 left = lod->numNodes; left > 0; left--, list++) {
            for (; *list != NULL; list++) {
                if (!HasName(def, *list)) {
#ifdef RE_FIXES
                    for (const HalMesh* prims = (*list)->prims; prims != NULL; prims = prims->next)
                        if (prims->polys != NULL)
                            numPolys += prims->numPolys;
#else
                    numPolys += ((const HalMesh*)(*list)->prims)->numPolys;
#endif
                    numVerts += (*list)->numVerts;
                }
            }
        }
    }
    mesh->numPolys = numPolys;
    mesh->polys = gsys_malloc(numPolys * sizeof(CollidePoly), 0);
    mesh->numVerts = numVerts;
    mesh->verts = gsys_malloc(numVerts * sizeof(HalVec3), 0);
    const HalMatrix m = inst->nodes[0].draw.local;
    mesh->min.x = mesh->min.y = mesh->min.z = 999999.0f;
    mesh->max.x = mesh->max.y = mesh->max.z = -999999.0f;

    CollidePoly* poly = mesh->polys;
#ifdef RE_FIXES
    HalVec3* verts = mesh->verts;       // of the object
#endif
    if (lod != NULL) {
        HalObject* P32 const* list = lod->objects;
        for (u32 node = 0; node < lod->numNodes; node++, list++) {
            for (; *list != NULL; list++) {
                const HalObject* obj = *list;
                if (HasName(def, obj))
                    continue;
                for (const HalMesh* prims = obj->prims; prims != NULL; prims = prims->next) {
                    const u32* prim = prims->polys;
                    if (prim == NULL)
                        continue;
                    for (u32 n = 0; n < prims->numPolys; n++, poly++) {
                        const u16* indices = (const u16*)((const u8*)prim + ((prim[1] >> 16) & 0xfc));
                        for (s32 i = 0; i < 4; i++) {
                            if (i == 3 && (prim[0] & 8) == 0) {
                                poly->verts[3] = NULL;
                                break;
                            }
                            const s16* src = (const s16*)obj->verts + indices[i] * 4;
                            HalVec3 local, v;
                            local.x = src[0] * 0.00390625f;
                            local.y = src[1] * 0.00390625f;
                            local.z = src[2] * 0.00390625f;
                            hal_MtxTransformPoint(&m, &local, &v);
#ifdef RE_FIXES
                            verts[indices[i]] = v;
                            poly->verts[i] = &verts[indices[i]];
#else
                            mesh->verts[indices[i]] = v;
                            poly->verts[i] = &mesh->verts[indices[i]];
#endif
                            if (v.x < mesh->min.x)
                                mesh->min.x = v.x;
                            else if (v.x > mesh->max.x)
                                mesh->max.x = v.x;
                            if (v.y < mesh->min.y)
                                mesh->min.y = v.y;
                            else if (v.y > mesh->max.y)
                                mesh->max.y = v.y;
                            if (v.z < mesh->min.z)
                                mesh->min.z = v.z;
                            else if (v.z > mesh->max.z)
                                mesh->max.z = v.z;
                        }
                        const HalVec3 *a = poly->verts[0], *b = poly->verts[1], *c = poly->verts[2];
                        fx abx = (fx)b->x - a->x, aby = (fx)b->y - a->y, abz = (fx)b->z - a->z;
                        fx acx = hal_Rounded((fx)c->x - a->x), acy = hal_Rounded((fx)c->y - a->y), acz = (fx)c->z - a->z;
                        poly->normal.x = hal_Rounded(acz * aby - acy * abz);
                        poly->normal.y = hal_Rounded(abz * acx - acz * abx);
                        poly->normal.z = hal_Rounded(acy * abx - aby * acx);
                        hal_VecNormalize(&poly->normal);
                        prim = (const u32*)((const u8*)prim + ((prim[1] >> 22) & 0xfc));
                    }
                }
#ifdef RE_FIXES
                verts += obj->numVerts;
#endif
            }
        }
    }
    mesh->next = g_CollideMeshes;
    g_CollideMeshes = mesh;
    g_CollideMeshCount++;
}
RE_HOOK(0x00438F50, CollideMesh_Add);

// Extends one side of the box around a movement.
static void Extend(f32* min, f32* max, f32 delta)
{
    if (delta < 0.0f)
        *min = hal_Rounded((fx)delta - 0.1f + *min);
    else
        *max = hal_Rounded((fx)*max + delta + 0.1f);
}

// The moving sphere against all meshes. The box around the movement leaves out the radius.
u8 __fastcall CollideMesh_SweepSphere(const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 unused)
{
    if (g_CollideMeshCount == 0)
        return 0;
    const double tiny = 1e-5f;
    if (fabsf(delta->x) < tiny && fabsf(delta->y) < tiny && fabsf(delta->z) < tiny)
        return 0;
    HalVec3 dir = *delta;
    f32 len = hal_Rounded(hal_VecNormalize(&dir));
    HalVec3 min = *pos, max = *pos;
    Extend(&min.x, &max.x, delta->x);
    Extend(&min.y, &max.y, delta->y);
    Extend(&min.z, &max.z, delta->z);

    const CollideMesh* found = NULL;
    f32 best = 99999.0f;
    HalVec3 normal;
    const CollideMesh* mesh = g_CollideMeshes;
    for (u32 i = 0; i < g_CollideMeshCount; i++, mesh = mesh->next) {
        if (max.x < mesh->min.x || min.x > mesh->max.x || max.y < mesh->min.y || min.y > mesh->max.y
            || max.z < mesh->min.z || min.z > mesh->max.z)
            continue;
        for (u32 p = 0; p < mesh->numPolys; p++) {
            const CollidePoly* poly = &mesh->polys[p];
            for (s32 v = 0; v < 4; v++)
                g_CollidePolyVerts[v] = poly->verts[v];
            g_PolyNumVerts = poly->verts[3] != NULL ? 4 : 3;
            g_PolyNormal = poly->normal;
            g_PolyBehind = 0;
            f32 dist;
            HalVec3 n;
            if (Poly_SweepSphere(pos, &dir, len, radius, &dist, &n, 0) && dist < best && !(dist > len)) {
                best = dist;
                normal = n;
                found = mesh;
                if (dist == 0.0f)
                    goto done;
            }
        }
    }
    if (found == NULL)
        return 0;
done:
    if (out != NULL) {
        fx t = (fx)best / len;
        out->type = 4;
        out->room = 0xffff;
        out->normal = normal;
        out->dist = best;
        out->object = found->object;
        out->t = hal_Rounded(t);
        out->volume = hal_Rounded(fabsl((fx)found->max.z - found->min.z) * fabsl((fx)found->max.y - found->min.y)
                                  * fabsl((fx)found->max.x - found->min.x));
        out->pos.x = hal_Rounded((fx)hal_Rounded(t * delta->x) + pos->x);
        out->pos.y = hal_Rounded((fx)hal_Rounded(t * delta->y) + pos->y);
        out->pos.z = hal_Rounded((fx)hal_Rounded(t * delta->z) + pos->z);
    }
    return 1;
}
RE_HOOK(0x00439580, CollideMesh_SweepSphere);
