// Rays against models: the bounding sphere first, then the collision shapes of the model if it has any.
#include "re/hook.h"
#include "main/model.h"

#include <math.h>

typedef f32 HalVec4f[4];

#define g_ModelSpheres       RE_ARRAY(0x00543E40, HalVec4f)     // [129] centre and radius squared, by ModelInst.sphereSlot
#define g_ModelTempSphere    RE_GLOBAL(0x00544650, HalVec4f)
#define g_ModelSphereNumFree RE_GLOBAL(0x00544666, u16)
#define g_ModelSphereFree    RE_ARRAY(0x0054468C, u8)

// The matrix of a node in world space, made in the two at scratch if the node has a parent.
RE_FUNC(0x00436B90, const HalMatrix*, __fastcall, Model_GetNodeMatrixTemp, (const ModelInstNode* node, HalMatrix* scratch));

static long double ColumnLength2(const HalMatrix* m, s32 c)
{
    return (long double)m->m[c] * m->m[c] + (long double)m->m[c + 3] * m->m[c + 3] + (long double)m->m[c + 6] * m->m[c + 6];
}

static long double ColumnLength(const HalMatrix* m, s32 c)
{
    return sqrtl(ColumnLength2(m, c));
}

static long double Length2(const HalVec3* v)
{
    return (long double)v->x * v->x + (long double)v->y * v->y + (long double)v->z * v->z;
}

static long double Dot(const HalVec3* a, const HalVec3* b)
{
    return (long double)a->z * b->z + (long double)a->y * b->y + (long double)a->x * b->x;
}

// Centre and radius squared in world space. Kept until the instance is next drawn; without a free slot the result only
// lasts until the next call.
f32* __fastcall Model_GetBoundingSphere(ModelInst* inst)
{
    if (inst->sphereSlot != 0)
        return g_ModelSpheres[inst->sphereSlot];
    f32* sphere = g_ModelTempSphere;
    if (g_ModelSphereNumFree > 0) {
        inst->sphereSlot = g_ModelSphereFree[g_ModelSphereNumFree];
        g_ModelSphereNumFree--;
        sphere = g_ModelSpheres[inst->sphereSlot];
    }
    const HalMatrix* m = &inst->nodes[0].draw.local;
    hal_MtxTransformPoint(m, &inst->def->sphereCentre, (HalVec3*)sphere);
    long double radius2 = inst->def->sphereRadius2;
    if (inst->flags & INSTF_BIGSPHERE)
        radius2 *= 4.0f;
    sphere[3] = hal_Rounded(ColumnLength2(m, 1) * radius2);
    return sphere;
}
RE_HOOK(0x004356F0, Model_GetBoundingSphere);

// Where the ray enters the sphere, 1 = its end. Returns 0 if it misses the sphere.
// Quirk: t can be below 0, when the ray starts inside.
static s32 RaySphere(const f32* sphere, const HalVec3* origin, const HalVec3* delta, long double* t)
{
    long double rx = (long double)sphere[0] - origin->x;
    long double ry = (long double)sphere[1] - origin->y;
    long double rz = (long double)sphere[2] - origin->z;
    f32 along = hal_Rounded(rx * delta->x + rz * delta->z + ry * delta->y);
    f32 dist2 = hal_Rounded(rz * rz + ry * ry + rx * rx);
    if (dist2 > sphere[3] && along < 0.0f)
        return 0;
    long double len2 = Length2(delta);
    f32 disc = hal_Rounded((long double)along * along / len2 + ((long double)sphere[3] - dist2));
    if (!(disc > 0.0f))
        return 0;
    long double len = sqrtl(len2);
    *t = (along / len - sqrtl(disc)) / hal_Rounded(len);
    return 1;
}

u8 __fastcall Ray_HitsSphere(const f32* sphere, const HalVec3* origin, const HalVec3* delta)
{
    long double t;
    return RaySphere(sphere, origin, delta, &t) && !(t >= 1.0f);
}
RE_HOOK(0x00435830, Ray_HitsSphere);

static void SetHitPos(ModelHit* out, const HalVec3* origin, const HalVec3* delta, f32 t)
{
    out->t = t;
    out->pos.x = hal_Rounded((long double)t * delta->x + origin->x);
    out->pos.y = hal_Rounded((long double)t * delta->y + origin->y);
    out->pos.z = hal_Rounded((long double)t * delta->z + origin->z);
}

// The ray origin to origin + delta against an instance. A hit counts up to maxT, 1 = the end. out may be NULL.
s32 __fastcall Model_RayTest(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out, f32 maxT)
{
    if (inst->flags & INSTF_NORAY)
        return 0;
    const f32* sphere = Model_GetBoundingSphere(inst);
    long double t;
    if (!RaySphere(sphere, origin, delta, &t) || t >= maxT)
        return 0;
    if (inst->def->shapes != NULL)
        return Model_RayTestShapes(inst, origin, delta, out, maxT) != 0;
    if (out != NULL) {
        SetHitPos(out, origin, delta, hal_Rounded(t));
        out->normal.x = out->pos.x - sphere[0];
        out->normal.y = out->pos.y - sphere[1];
        out->normal.z = out->pos.z - sphere[2];
        hal_VecNormalize(&out->normal);
        out->dist = hal_Rounded(sqrtl(Length2(delta) * out->t * out->t));
        out->volume = hal_Rounded(sqrtl(sphere[3]) * sphere[3] * 4.1887903f);
        out->part = NULL;
    }
    return 1;
}
RE_HOOK(0x00435950, Model_RayTest);

static long double RayLength(const HalVec3* d)
{
    return sqrtl((long double)d->x * d->x + (long double)d->z * d->z + (long double)d->y * d->y);
}

// A point of a shape in world space, from the start of the ray.
static HalVec3 FromOrigin(const HalVec3* p, const HalVec3* origin)
{
    HalVec3 r = { hal_Rounded((long double)p->x - origin->x), hal_Rounded((long double)p->y - origin->y),
                  hal_Rounded((long double)p->z - origin->z) };
    return r;
}

// Cuts the ray with the slab between lo and hi along an axis. Returns 0 if it misses.
static s32 CutSlab(const HalMatrix* m, s32 axis, const HalVec3* lo, const HalVec3* hi, const HalVec3* delta, f32* enter,
                   long double* leave, s32* face)
{
    long double scale = 1.0f / ColumnLength(m, axis);
    HalVec3 n = { hal_Rounded(scale * m->m[axis]), hal_Rounded(scale * m->m[axis + 3]),
                  hal_Rounded(scale * m->m[axis + 6]) };
    f32 d = hal_Rounded((long double)n.y * delta->y + (long double)n.z * delta->z + (long double)n.x * delta->x);
    long double a = Dot(&n, lo);
    long double b = Dot(&n, hi);
    if (d == 0.0f) {
        // Along the slab: inside if the sides are on different sides of the origin.
        if ((hal_Rounded(a) < 0.0f) == (b < 0.0f))
            return 0;
        if (axis == 0) {
            *leave = 1e4f;
            *enter = -1e4f;
            *face = delta->y == 0.0f ? 2 : 1;
        }
        return 1;
    }
    a /= d;
    b /= d;
    long double in = d < 0.0f ? b : a;
    long double out = d < 0.0f ? a : b;
    if (axis == 0 || in > *enter) {
        *enter = hal_Rounded(in);
        *face = d < 0.0f ? axis + 3 : axis;
    }
    if (axis == 0)
        *leave = out;
    else if (out < *leave)
        *leave = hal_Rounded(out);
    return axis != 1 || !(*leave < *enter);
}

static s32 RayBox(const HalMatrix* m, const ModelShape* s, const HalVec3* origin, const HalVec3* delta, ModelHit* out,
                  f32 maxT)
{
    HalVec3 lo, hi;
    hal_MtxTransformPoint(m, &s->min, &lo);
    lo = FromOrigin(&lo, origin);
    hal_MtxTransformPoint(m, &s->max, &hi);
    hi = FromOrigin(&hi, origin);

    f32 enter = 0.0f;
    long double leave = 0.0f;
    s32 face = 0;
    for (s32 axis = 0; axis < 3; axis++) {
        if (!CutSlab(m, axis, &lo, &hi, delta, &enter, &leave, &face))
            return 0;
    }
    if (!(leave > enter) || enter > maxT || leave < 0.0f)
        return 0;
    if (out == NULL)
        return 1;

    if (enter < 0.0f) {
        // Starts inside.
        enter = 0.0f;
        hal_VecNormalizeTo(&out->normal, delta);
        out->pos = *origin;
        out->dist = 0.0f;
        out->t = 0.0f;
    } else {
        s32 c = face >= 3 ? face - 3 : face;
        long double scale = (face >= 3 ? -1.0f : 1.0f) / ColumnLength(m, c);
        out->normal.x = hal_Rounded(-(scale * m->m[c]));
        out->normal.y = hal_Rounded(-(scale * m->m[c + 3]));
        out->normal.z = hal_Rounded(-(scale * m->m[c + 6]));
        SetHitPos(out, origin, delta, enter);
    }
    out->dist = hal_Rounded(RayLength(delta) * enter);
    f32 sx = hal_Rounded(ColumnLength(m, 0) * ((long double)s->max.x - s->min.x));
    f32 sy = hal_Rounded(ColumnLength(m, 1) * ((long double)s->max.y - s->min.y));
    out->volume = hal_Rounded(ColumnLength(m, 2) * ((long double)s->max.z - s->min.z) * sy * sx);
    return 1;
}

// A cylinder that stands on min, max.x high, with the radius squared max.y. Always upright in the world.
static s32 RayCylinder(const HalMatrix* m, const ModelShape* s, const HalVec3* origin, const HalVec3* delta,
                       ModelHit* out, f32 maxT)
{
    const f32 pi = 3.1415927f;
    HalVec3 base;
    hal_MtxTransformPoint(m, &s->min, &base);
    HalVec3 r = FromOrigin(&base, origin);
    f32 top = hal_Rounded(ColumnLength(m, 1) * s->max.x + r.y);
    f32 radius2 = hal_Rounded(ColumnLength2(m, 0) * s->max.y);

    // Between the planes of the bottom and the top.
    f32 enter, leave;
    if (delta->y != 0.0f) {
        long double t0 = (long double)r.y / delta->y;
        f32 t1 = hal_Rounded((long double)top / delta->y);
        if (t0 < t1) {
            enter = hal_Rounded(t0);
            leave = t1;
        } else {
            leave = hal_Rounded(t0);
            enter = t1;
        }
        if (enter > 0.0f && enter < maxT) {
            long double x = r.x - (long double)enter * delta->x;
            long double z = r.z - (long double)enter * delta->z;
            // Quirk: the original reuses the variable of the top, which is read again below.
            top = hal_Rounded(z);
            if (x * x + z * top < radius2) {
                if (out == NULL)
                    return 1;
                SetHitPos(out, origin, delta, enter);
                out->normal.x = 0.0f;
                out->normal.y = delta->y < 0.0f ? 1.0f : -1.0f;
                out->normal.z = 0.0f;
                out->dist = hal_Rounded(RayLength(delta) * enter);
                out->volume = hal_Rounded(ColumnLength(m, 1) * s->max.x * radius2 * pi);
                return 1;
            }
        }
    } else {
        if (r.y > 0.0f || top < 0.0f)
            return 0;
        enter = -1000.0f;
        leave = 1000.0f;
    }

    f32 along = hal_Rounded((long double)r.z * delta->z + (long double)r.x * delta->x);
    f32 dist2 = hal_Rounded((long double)r.z * r.z + (long double)r.x * r.x);
    if (dist2 < radius2 && r.y < 0.0f && !(top < 0.0f)) {
        // Starts inside.
        if (out == NULL)
            return 1;
        out->dist = 0.0f;
        out->t = 0.0f;
        out->pos = *origin;
        out->normal.x = -r.x;
        out->normal.y = 0.0f;
        out->normal.z = -r.z;
        hal_VecNormalize(&out->normal);
        out->volume = hal_Rounded(((long double)top - r.y) * radius2 * pi);
        return 1;
    }
    if (dist2 > radius2 && along < 0.0f)
        return 0;
    f32 len = hal_Rounded((long double)delta->x * delta->x + (long double)delta->z * delta->z);
    if (len == 0.0f)
        return 0;
    long double disc = (long double)along * along / len + ((long double)radius2 - dist2);
    if (!(disc > 0.0f))
        return 0;
    len = hal_Rounded(sqrtl(len));
    long double tx = ((long double)along / len - sqrtl(disc)) / len;
    f32 t = hal_Rounded(tx);
    if (tx < 0.0f || !(t < maxT) || !(t > enter) || !(t < leave))
        return 0;
    if (out == NULL)
        return 1;
    SetHitPos(out, origin, delta, t);
    out->normal.x = out->pos.x - base.x;
    out->normal.y = 0.0f;
    out->normal.z = out->pos.z - base.z;
    hal_VecNormalize(&out->normal);
    out->dist = hal_Rounded(RayLength(delta) * t);
    out->volume = hal_Rounded(ColumnLength(m, 1) * s->max.x * radius2 * pi);
    return 1;
}

// Stops at the first shape that is hit, which need not be the nearest. out->part is the name of the shape's node.
s32 __fastcall Model_RayTestShapes(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out,
                                   f32 maxT)
{
    HalMatrix scratch[2];
    const HalMatrix* m = &inst->nodes[0].draw.local;
    u32 node = 0;
    for (const ModelShape* s = inst->def->shapes; s->node != 0xff; s++) {
        if (s->node != node) {
            node = s->node;
            m = Model_GetNodeMatrixTemp(&inst->nodes[node], scratch);
        }
        s32 hit;
        if (s->type == MODELSHAPE_BOX)
            hit = RayBox(m, s, origin, delta, out, maxT);
        else if (s->type == MODELSHAPE_CYLINDER)
            hit = RayCylinder(m, s, origin, delta, out, maxT);
        else
            return 0;
        if (!hit)
            continue;
        if (out != NULL) {
            out->part = NULL;
            ModelNodeName* n = inst->def->nodeNames;
            if (n != NULL) {
                for (; n->name[0] != 0; n++) {
                    if (n->node == node) {
                        out->part = n;
                        break;
                    }
                }
            }
        }
        return 1;
    }
    return 0;
}
RE_HOOK(0x00435BC0, Model_RayTestShapes);
