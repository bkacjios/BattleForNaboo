// The mesh compiler: a mesh object's packed polygon records are sorted into material buckets (translucent ones into
// depth buckets) and emitted as one opaque and one translucent display list.
#include <string.h>
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)        // [0x800]
#define g_halNoColourKeySplit RE_GLOBAL(0x005F54FA, u8)
#define g_halSortStampInit RE_GLOBAL(0x006024C0, u8)
#define g_halSortKeys      RE_ARRAY(0x0061AD28, u8)                 // [0x1002] stamp per opaque bucket
#define g_halSortTable     RE_ARRAY(0x006020C0, u8)                 // [0x400] stamp per translucent bucket
RE_VAR(0x00616D20, HalSortNode* P32[4098], g_halSortKeyHeads);       // [0x1002]
RE_VAR_DEF(0x00616D20, 0x4008, HalSortNode* P32[4098], g_halSortKeyHeads);
RE_VAR(0x006010C0, HalSortNode* P32[1024], g_halSortTableHeads);      // [0x400]
RE_VAR_DEF(0x006010C0, 0x1000, HalSortNode* P32[1024], g_halSortTableHeads);
#define g_halViewCount     RE_GLOBAL(0x005F52A0, u32)
RE_VAR(0x005F52B8, HalMatrix* P32, g_halMatrixPoolCur);
#define g_halSolidList     RE_ARRAY(0x005FB880, HalSolidEntry)
#define g_halSolidCount    RE_GLOBAL(0x006024E4, u32)
#define g_halTransList     RE_ARRAY(0x00602500, HalTransEntry)
#define g_halTransCount    RE_GLOBAL(0x005FB878, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, HalTransEntry* P32)     // [16][0x60]

// Appends one triangle or quad command. The colour mode gives four forms: flat (a normal and a colour), face normal
// with a colour per vertex, normal per vertex with one colour, and both per vertex.
void __fastcall hal_EmitPolygon(u8* P32* dlp, const u32* poly, const u16* verts, const u16* normals, const u32* colours,
                                const s16* uvs, const HalObject* geometry, const HalView* view)
{
    u8* dl = *dlp;
    u32 flags = poly[0];
    int quad = (flags & HALPOLY_QUAD) != 0;
    int textured = (flags & HALPOLY_TEXTURED) != 0;
    u32 shade = flags & HALPOLY_SHADE;
    int form = 0;
    if (shade == 0x10)
        form = 1;
    else if (shade == 0x20)
        form = (flags & HALPOLY_LIT) ? 2 : 0;
    else if (shade == 0x30)
        form = 3;

    int count = quad ? 4 : 3;
    u32 size, uvAt = 0;
    u8 op;
    if (form != 0) {
        op = quad ? (textured ? 0x31 : 0x30) : (textured ? 0x21 : 0x20);
        size = quad ? 0x28 : 0x20;
    } else {
        op = quad ? (textured ? 0x33 : 0x32) : (textured ? 0x23 : 0x22);
        size = 0x14;
    }
    if (textured) {
        uvAt = size;
        size += quad ? 0x20 : 0x18;
    }

    dl = DLReserve(dl, size);
    dl[0] = op;
    *(u32*)(dl + 4) = poly[0];
    for (int i = 0; i < count; i++)
        *(u16*)(dl + 8 + i * 2) = verts[i];
    if (form != 0) {
        u32 normalAt = quad ? 0x10 : 0x0e;
        u32 colourAt = quad ? 0x18 : 0x14;
        for (int i = 0; i < count; i++)
            *(u16*)(dl + normalAt + i * 2) = normals[form == 1 ? 0 : i];
        for (int i = 0; i < count; i++)
            *(u32*)(dl + colourAt + i * 4) = colours[form == 2 ? 0 : i];
    } else {
        *(u16*)(dl + (quad ? 2 : 0x0e)) = normals[0];
        *(u32*)(dl + 0x10) = colours[0];
    }
    if (textured) {
        for (int i = 0; i < count * 2; i++)
            *(f32*)(dl + uvAt + i * 4) = (f32)uvs[i] * 0.000244140625f;
    }
    *dlp = dl + size;
}
RE_HOOK(0x00406C90, hal_EmitPolygon);

// Emits a polygon record; a strip is split into quads, with a triangle at the end for an odd count. A change of HALPOLY_ONESIDED since prevFlags emits the culling
// command first. Returns the record's flags.
u32 __fastcall hal_EmitPolygonRecord(u8* P32* dlp, const u32* poly, const HalObject* geometry, u32 prevFlags,
                                     const HalView* view)
{
    u8* P32 dl = *dlp;
    if ((poly[0] ^ prevFlags) & HALPOLY_ONESIDED) {
        dl = DLReserve(dl, 4);
        dl[0] = 0x0D;                                   // culling
        dl[1] = (u8)(~(poly[0] >> 7) & 1);
        dl += 4;
    }

    u32 w1 = poly[1];
    const u16* verts = (const u16*)(poly + ((w1 >> 18) & 0x3f));
    const u16* normals = (const u16*)(poly + ((w1 >> 6) & 0x3f));
    const u32* colours = poly + ((w1 >> 12) & 0x3f);
    const s16* uvs = (const s16*)(poly + (w1 & 0x3f));

    if (!(poly[0] & HALPOLY_STRIP)) {
        hal_EmitPolygon(&dl, poly, verts, normals, colours, uvs, geometry, view);
        *dlp = dl;
        return poly[0];
    }

    u32 word2 = poly[2];
    u32 extra = (word2 >> 8) & 0xff;
    u32 quad[3];
    quad[0] = poly[0] | HALPOLY_QUAD;
    quad[1] = 0;
    quad[2] = word2;
    u16 v[4];
    u16 n[4];
    u32 c[4];
    u32 uv[4];                                          // one s16 pair per corner
    v[0] = verts[0];
    c[0] = colours[0];
    if (poly[0] & HALPOLY_LIT)
        n[0] = normals[0];
    if (poly[0] & HALPOLY_TEXTURED)
        uv[0] = *(const u32*)uvs;

    u32 i = 1;
    for (u32 quads = (extra & 0xfffe) >> 1; quads != 0; quads--, i += 2) {
        v[1] = verts[i];
        v[2] = verts[i + 1];
        v[3] = verts[i + 2];
        if (poly[0] & HALPOLY_DECAL) {
            c[1] = colours[i];
            c[2] = colours[i + 1];
            c[3] = colours[i + 2];
        }
        if ((poly[0] & HALPOLY_LIT) && (poly[0] & 0x20)) {
            n[1] = normals[i];
            n[2] = normals[i + 1];
            n[3] = normals[i + 2];
        }
        if (poly[0] & HALPOLY_TEXTURED) {
            uv[1] = *(const u32*)(uvs + i * 2);
            uv[2] = *(const u32*)(uvs + (i + 1) * 2);
            uv[3] = *(const u32*)(uvs + (i + 2) * 2);
        }
        hal_EmitPolygon(&dl, quad, v, n, c, (const s16*)uv, geometry, view);
    }
    if (extra & 1) {
        v[1] = verts[extra];
        v[2] = verts[extra + 1];
        if (poly[0] & HALPOLY_DECAL) {
            c[1] = colours[extra];
            c[2] = colours[extra + 1];
        }
        if ((poly[0] & HALPOLY_LIT) && (poly[0] & 0x20)) {
            n[1] = normals[extra];
            n[2] = normals[extra + 1];
        }
        if (poly[0] & HALPOLY_TEXTURED) {
            uv[1] = *(const u32*)(uvs + extra * 2);
            uv[2] = *(const u32*)(uvs + (extra + 1) * 2);
        }
        // the record's own flags: a triangle
        hal_EmitPolygon(&dl, poly, v, n, c, (const s16*)uv, geometry, view);
    }
    *dlp = dl;
    return poly[0];
}
RE_HOOK(0x00407FC0, hal_EmitPolygonRecord);

// Depth bucket of a translucent polygon: view-space z of its first vertex, four per unit.
static inline int PolygonDepth(const HalMatrix* modelView, const HalObject* geometry, const u32* poly)
{
    u32 vi = *(const u16*)(poly + ((poly[1] >> 18) & 0x3f));
    const f32* m = (const f32*)modelView;
    long double z;
    if (geometry->flags & HALOBJ_FLOATVERTS) {
        const f32* p = (const f32*)geometry->verts + vi * 3;
        z = (long double)p[2] * m[8] + (long double)p[1] * m[7];
        z = (long double)m[6] * p[0] + z;
    } else {
        const s16* p = (const s16*)geometry->verts + vi * 4;
        long double x = (long double)p[0] * 0.00390625f;
        long double y = (long double)p[1] * 0.00390625f;
        long double w = (long double)p[2] * 0.00390625f;
        z = w * m[8] + y * m[7];
        z = x * m[6] + z;
    }
    z += m[11];
    int bucket = (int)(z * 256.0f * 0.015625f);
    if (bucket < 0)
        bucket = 0;
    else if (bucket >= 0x200)
        bucket = 0x1ff;
    return bucket;
}

// Decal (or coplanar) polygons are drawn after the others of their bucket.
static inline int IsDecal(u32 flags)
{
    return (flags & HALPOLY_DECAL) || (flags & 0x60) == 0x60;
}

static inline u8* EmitHeader(u8* dl, const HalObject* geometry, const HalView* view)
{
    dl = hal_EmitRenderMode(dl, geometry->flags, view);
    dl = DLReserve(dl, 4);
    dl[0] = 0x52;                                       // lighting
    dl[1] = (u8)(~(geometry->flags >> 20) & 1);
    dl += 4;
    dl = DLReserve(dl, 0x14);
    dl[0] = 0x0B;                                       // vertices
    dl[1] = (u8)(geometry->flags & 1);
    dl[2] = (u8)((geometry->flags >> 1) & 1);
    *(void* P32*)(dl + 4) = geometry->verts;
    *(void* P32*)(dl + 8) = geometry->normals;
    *(u32*)(dl + 0xc) = geometry->numVerts;
    *(u32*)(dl + 0x10) = geometry->numNormals;
    return dl + 0x14;
}

// Pop the lights, lighting off, end of list. Quirk: the end byte is written without a room check.
static inline void EmitTrailer(u8* dl)
{
    dl = DLReserve(dl, 4);
    dl[0] = 0x51;
    dl += 4;
    dl = DLReserve(dl, 4);
    dl[0] = 0x52;
    dl[1] = 0;
    dl += 4;
    dl[0] = 0x00;
}

// Compiles `geometry` into solidDL and transDL (NULL when empty). With `queue` they are also entered into the view's
// lists for `obj` (the instance when the geometry is shared).
void __fastcall hal_BuildMeshDL(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* geometry, HalObject* obj,
                                const HalView* view, u8 queue)
{
    hal_ObjectBeginDL(geometry);
    u8 hasSolid = 0;
    u8 hasTrans = 0;
    HalSortNode* node = (HalSortNode*)hal_NextSortStamp();

    for (const HalMesh* mesh = geometry->prims; mesh != NULL; mesh = mesh->next) {
        const u32* poly = mesh->polys;
        for (u32 i = 0; i < mesh->numPolys; i++) {
            u32 flags = poly[0];
            if (!(flags & HALPOLY_SKIP)) {
                int toTrans = (flags & HALPOLY_TRANS) != 0;
                u32 bucket = 0;
                if (!toTrans) {
                    const HalMaterial* mat = &g_halMaterials[poly[2] >> 16];
                    hasSolid = 1;
                    if ((mat->flags & 1) && (flags & HALPOLY_TEXTURED)) {
                        // colour-keyed textures are drawn with the translucent ones
                        if (!g_halNoColourKeySplit && hal_MaterialHasFlag30(mat->texture))
                            toTrans = 1;
                        else
                            bucket = mat->texture * 2 + 2;
                    }
                }
                HalSortNode* n = node++;
                n->poly = poly;
                if (toTrans) {
                    hasTrans = 1;
                    bucket = PolygonDepth(modelView, geometry, poly);
                    if (IsDecal(poly[0]))
                        bucket |= 0x200;
                    if (g_halSortTable[bucket] == g_halSortStampInit) {
                        n->next = g_halSortTableHeads[bucket];
                    } else {
                        n->next = NULL;
                        g_halSortTable[bucket] = g_halSortStampInit;
                    }
                    g_halSortTableHeads[bucket] = n;
                } else {
                    if (IsDecal(poly[0]))
                        bucket |= 1;
                    if (g_halSortKeys[bucket] == g_halSortStampInit) {
                        n->next = g_halSortKeyHeads[bucket];
                    } else {
                        n->next = NULL;
                        g_halSortKeys[bucket] = g_halSortStampInit;
                    }
                    g_halSortKeyHeads[bucket] = n;
                }
            }
            poly += (poly[1] >> 24) & 0x3f;
        }
    }

    if (hasSolid) {
        u8* P32 dl = hal_DLAllocBlock()->data;
        g_halDLEnd = dl + 0xfff;
        geometry->solidDL = dl;
        if (queue) {
            HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
            e->dl = dl;
            e->modelView = g_halMatrixPoolCur;
            e->viewToModel = g_halMatrixPoolCur + 1;
            e->object = obj;
            g_halSolidCount++;
        }
        dl = EmitHeader(dl, geometry, view);
        u32 last = 0xffffffff;
        for (u32 bucket = 0; bucket < 0x1002; bucket++) {
            if (g_halSortKeys[bucket] != g_halSortStampInit)
                continue;
            HalSortNode* n = g_halSortKeyHeads[bucket];
            dl = DLReserve(dl, 4);
            dl[0] = 0x08;                               // sort pass
            dl[1] = (u8)(bucket & 1);
            dl += 4;
            u32 mat = n->poly[2] >> 16;
            if (mat != last) {
                // buckets 0 and 1 are untextured
                dl = hal_EmitSurface(dl, (u16)mat, geometry->flags, (bucket & ~1u) ? 0 : 4);
                last = mat;
            }
            u32 state = ~n->poly[0];
            do {
                state = hal_EmitPolygonRecord(&dl, n->poly, geometry, state, view);
                n = n->next;
            } while (n != NULL);
        }
        EmitTrailer(dl);
    } else {
        geometry->solidDL = NULL;
    }

    if (hasTrans) {
        u8* P32 dl = hal_DLAllocBlock()->data;
        g_halDLEnd = dl + 0xfff;
        geometry->transDL = dl;
        if (queue) {
            s32 bucket = (s32)(modelView->t.z * 256.0f * 0.001953125f);
            if (bucket < 0)
                bucket = 0;
            else if (bucket >= 0x40)
                bucket = 0x3F;
            HalTransEntry* P32* head = &g_halTransBuckets[g_halViewCount * 0x60 + bucket];
            HalTransEntry* e = &g_halTransList[g_halTransCount];
            HalTransEntry* prev = *head;
            *head = e;
            e->next = prev;
            e->dl = dl;
            e->modelView = g_halMatrixPoolCur;
            e->viewToModel = g_halMatrixPoolCur + 1;
            e->object = obj;
            g_halTransCount++;
        }
        dl = EmitHeader(dl, geometry, view);
        u32 last = 0xffffffff;
        for (int bucket = 0x3ff; bucket >= 0; bucket--) {       // far to near
            if (g_halSortTable[bucket] != g_halSortStampInit)
                continue;
            HalSortNode* n = g_halSortTableHeads[bucket];
            u32 state = ~n->poly[0];
            do {
                u32 mat = n->poly[2] >> 16;
                if (mat != last) {
                    dl = DLReserve(dl, 4);
                    dl[0] = 0x08;
                    dl[1] = (bucket & 0x200) ? 1 : 0;
                    dl += 4;
                    dl = hal_EmitSurfaceTrans(dl, (u16)mat, geometry->flags, (u8)(~n->poly[0] & 4));
                    last = mat;
                }
                state = hal_EmitPolygonRecord(&dl, n->poly, geometry, state, view);
                n = n->next;
            } while (n != NULL);
        }
        EmitTrailer(dl);
    } else {
        geometry->transDL = NULL;
    }
    hal_ResetFrameDL();
}
RE_HOOK(0x004083E0, hal_BuildMeshDL);
