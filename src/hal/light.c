// Software lighting of the Direct3D back end: a pool of 32 lights in two lists (view lights, and object lights that
// are dropped after the object), transformed into object space, and the per-vertex shading.
#include "re/hook.h"
#include "hal/hal.h"

#define g_lightPool          RE_ARRAY(0x005395C8, HalLight)     // [32]
RE_VAR(0x0053958C, HalLight* P32, g_lightFreeList);
RE_VAR_DEF(0x0053958C, 4, HalLight* P32, g_lightFreeList);
RE_VAR(0x005395C0, HalLight* P32, g_lightViewLights);
RE_VAR_DEF(0x005395C0, 4, HalLight* P32, g_lightViewLights);
RE_VAR(0x00539E50, HalLight* P32, g_lightObjLights);
RE_VAR_DEF(0x00539E50, 4, HalLight* P32, g_lightObjLights);
#define g_lightMatrix        RE_GLOBAL(0x00539590, HalMatrix)   // object -> view
RE_VAR(0x00539584, const u8* P32, g_lightVerts);
RE_VAR_DEF(0x00539584, 4, const u8* P32, g_lightVerts);
RE_VAR(0x00539E4C, void* P32, g_lightVertsExtra);
RE_VAR_DEF(0x00539E4C, 4, void* P32, g_lightVertsExtra);
#define g_lightVertsFloat    RE_GLOBAL(0x00539E48, u8)
RE_VAR(0x00539580, const u8* P32, g_lightNormals);
RE_VAR_DEF(0x00539580, 4, const u8* P32, g_lightNormals);
#define g_lightNormalsFloat  RE_GLOBAL(0x00539588, u8)

#define g_d3dModulateR       RE_GLOBAL(0x0059E83B, u8)
#define g_d3dModulateG       RE_GLOBAL(0x0059E83C, u8)
#define g_d3dModulateB       RE_GLOBAL(0x0059E83D, u8)
#define g_d3dModulateA       RE_GLOBAL(0x0059E83E, u8)
#define g_d3dNoViewLights    RE_GLOBAL(0x0059E855, u8)

enum { LIGHT_AMBIENT = 0, LIGHT_DIRECTIONAL = 1, LIGHT_POINT = 2, LIGHT_RADIAL = 3, LIGHT_RADIAL_UNLIT = 4,
       LIGHT_POOL_SIZE = 32 };

// Vertex and normal arrays for light_ShadeVertices: f32 xyz (12 bytes) when the flag is set, else s16 xyz + pad in
// 8.8 fixed point.
void __fastcall light_SetVertexArrays(const void* verts, void* vertsExtra, u8 vertsFloat, const void* normals,
                                      u8 normalsFloat)
{
    g_lightVerts = verts;
    g_lightVertsExtra = vertsExtra;
    g_lightVertsFloat = vertsFloat;
    g_lightNormals = normals;
    g_lightNormalsFloat = normalsFloat;
}
RE_HOOK(0x00411230, light_SetVertexArrays);

void __fastcall light_SetMatrix(const HalMatrix* m)
{
    g_lightMatrix = *m;
}
RE_HOOK(0x00411270, light_SetMatrix);

void __cdecl light_InitPool(void)
{
    g_lightFreeList = &g_lightPool[0];
    g_lightPool[0].prev = NULL;
    for (int i = 0; i < LIGHT_POOL_SIZE - 1; i++) {
        g_lightPool[i].next = &g_lightPool[i + 1];
        g_lightPool[i + 1].prev = &g_lightPool[i];
    }
    g_lightPool[LIGHT_POOL_SIZE - 1].next = NULL;
    g_lightViewLights = NULL;
    g_lightObjLights = NULL;
}
RE_HOOK(0x004112A0, light_InitPool);

void __cdecl light_FreeObjectLights(void)
{
    HalLight* head = g_lightObjLights;
    if (head == NULL)
        return;
    HalLight* tail = head;
    while (tail->next != NULL)
        tail = tail->next;
    tail->next = g_lightFreeList;
    if (g_lightFreeList != NULL)
        g_lightFreeList->prev = tail;
    g_lightObjLights = NULL;
    g_lightFreeList = head;
}
RE_HOOK(0x004112F0, light_FreeObjectLights);

// Copies src into a pool entry at the head of the view or object list; dropped when the pool is empty.
void __fastcall light_Add(const HalLight* src, u8 viewLight)
{
    HalLight* P32* list = viewLight ? &g_lightViewLights : &g_lightObjLights;
    HalLight* l = g_lightFreeList;
    if (l == NULL)
        return;
    g_lightFreeList = l->next;
    if (g_lightFreeList != NULL)
        g_lightFreeList->prev = NULL;
    *l = *src;
    l->next = *list;
    if (*list != NULL)
        (*list)->prev = l;
    l->prev = NULL;
    *list = l;
}
RE_HOOK(0x00411360, light_Add);

void __cdecl light_TransformAll(void)
{
    for (HalLight* l = g_lightViewLights; l != NULL; l = l->next)
        light_Transform(l, &g_lightMatrix);
    for (HalLight* l = g_lightObjLights; l != NULL; l = l->next)
        light_Transform(l, &g_lightMatrix);
}
RE_HOOK(0x004113D0, light_TransformAll);

void __fastcall light_Transform(HalLight* light, const HalMatrix* m)
{
    switch (light->type) {
    case LIGHT_DIRECTIONAL:
        hal_MtxRotateVector(m, &light->dir, &light->xf);
        hal_VecNormalize(&light->xf);
        break;
    case LIGHT_POINT:
        hal_MtxTransformPoint(m, &light->pos, &light->xf);
        if (light->range != 0.0f) {
            HalVec3 in = {light->range, 0.0f, 0.0f};
            HalVec3 out;
            hal_MtxRotateVector(m, &in, &out);
            light->rangeXf = hal_VecLength(&out);
        }
        break;
    case LIGHT_RADIAL:
    case LIGHT_RADIAL_UNLIT: {
        hal_MtxTransformPoint(m, &light->pos, &light->xf);
        // squared radius, scaled by the squared length of the matrix's first column
        x87 r2 = ((x87)m->m[0] * m->m[0] + (x87)m->m[3] * m->m[3] + (x87)m->m[6] * m->m[6])
                 * light->range * light->range;
        light->rangeXf = (f32)r2;
        if (!(r2 >= 0.0001f))
            light->rangeXf = 0.0001f;
        break;
    }
    }
}
RE_HOOK(0x00411420, light_Transform);

static inline void FetchVector(HalVec3* v, const u8* base, u32 index)
{
    const s16* s = (const s16*)(base + index * 8);
    v->x = s[0] * 0.00390625f;
    v->y = s[1] * 0.00390625f;
    v->z = s[2] * 0.00390625f;
}

// Lights the vertices of one primitive: 3 (flags 0x10) or 4 (flags 0x18, or 0x28) of them, else one.
// colors: rgba per vertex, modulated by the current colour. Flag 2: alpha from colors, flag 0x10: one colour per
// vertex, flag 0x20: one normal per vertex. out: r, g, b, a as floats 0..255 per vertex.
void __fastcall light_ShadeVertices(f32* out, const u16* vertexIdx, const u8* colors, const u16* normalIdx, u32 flags)
{
    s32 last = 0;
    if (flags & 0x30)
        last = ((flags & 8) | 0x10) >> 3;

    for (s32 i = 0; i <= last; i++, vertexIdx++, out += 4) {
        u32 c = (flags & 0x10) ? i : 0;
        u32 alpha = g_d3dModulateA;
        if (flags & 2)
            alpha = (colors[c * 4 + 3] * alpha) >> 8;
        out[3] = (f32)(s32)alpha;

        f32 red = 0.0f, green = 0.0f, blue = 0.0f;
        f32 matR = (f32)((colors[c * 4 + 0] * g_d3dModulateR) >> 8);
        f32 matG = (f32)((colors[c * 4 + 1] * g_d3dModulateG) >> 8);
        f32 matB = (f32)((colors[c * 4 + 2] * g_d3dModulateB) >> 8);
        u32 n = normalIdx[(flags & 0x20) ? i : 0];

        for (int pass = 0; pass < 2; pass++) {
            const HalLight* l;
            if (pass == 0) {
                if (g_d3dNoViewLights)
                    continue;
                l = g_lightViewLights;
            } else {
                l = g_lightObjLights;
            }

            for (; l != NULL; l = l->next) {
                HalVec3 normalBuf, vertexBuf, delta;
                const HalVec3* normal;
                const HalVec3* vertex;
                switch (l->type) {
                case LIGHT_AMBIENT:
                    red = hal_Rounded((x87)matR * l->color.x + red);
                    green = hal_Rounded((x87)matG * l->color.y + green);
#ifdef RE_FIXES
                    blue = hal_Rounded((x87)matB * l->color.z + blue);
#else
                    blue = hal_Rounded((x87)matG * l->color.z + blue);      // Quirk: the green material colour
#endif
                    break;

                case LIGHT_DIRECTIONAL: {
                    if (g_lightNormalsFloat) {
                        normal = (const HalVec3*)(g_lightNormals + n * 12);
                    } else {
                        FetchVector(&normalBuf, g_lightNormals, n);
                        normal = &normalBuf;
                    }
                    x87 d = (x87)l->xf.z * normal->z + (x87)l->xf.y * normal->y + (x87)l->xf.x * normal->x;
                    if (d > 0.0f) {
                        red = hal_Rounded((x87)d * l->color.x * matR + red);
                        green = hal_Rounded((x87)d * l->color.y * matG + green);
                        blue = hal_Rounded((x87)d * l->color.z * matB + blue);
                    }
                    break;
                }

                case LIGHT_POINT: {
                    if (g_lightNormalsFloat) {
                        normal = (const HalVec3*)(g_lightNormals + n * 12);
                    } else {
                        FetchVector(&normalBuf, g_lightNormals, n);
                        normal = &normalBuf;
                    }
                    if (g_lightVertsFloat) {
                        vertex = (const HalVec3*)(g_lightVerts + *vertexIdx * 12);
                    } else {
                        FetchVector(&vertexBuf, g_lightVerts, *vertexIdx);
                        vertex = &vertexBuf;
                    }
                    delta.x = vertex->x - l->xf.x;
                    delta.y = vertex->y - l->xf.y;
                    delta.z = vertex->z - l->xf.z;
                    f32 dist = hal_Rounded(hal_VecNormalize(&delta));
                    if (l->range != 0.0f && dist >= l->rangeXf)
                        break;
                    x87 d = (x87)delta.z * normal->z + (x87)delta.y * normal->y + (x87)delta.x * normal->x;
                    if (d > 0.0f) {
                        if (l->range != 0.0f)
                            d = d * ((x87)l->rangeXf - dist) / l->rangeXf;
                        red = hal_Rounded((x87)d * l->color.x * matR + red);
                        green = hal_Rounded((x87)d * l->color.y * matG + green);
                        blue = hal_Rounded((x87)d * l->color.z * matB + blue);
                    }
                    break;
                }

                case LIGHT_RADIAL:
                case LIGHT_RADIAL_UNLIT: {
                    if (g_lightVertsFloat) {
                        vertex = (const HalVec3*)(g_lightVerts + *vertexIdx * 12);
                    } else {
                        FetchVector(&vertexBuf, g_lightVerts, *vertexIdx);
                        vertex = &vertexBuf;
                    }
                    f32 dx = hal_Rounded((x87)vertex->x - l->xf.x);
                    f32 dy = hal_Rounded((x87)vertex->y - l->xf.y);
                    x87 dz = (x87)vertex->z - l->xf.z;          // squared as unrounded times rounded
                    x87 d2 = dz * hal_Rounded(dz) + (x87)dy * dy + (x87)dx * dx;
                    if (!(d2 >= l->rangeXf)) {
                        x87 atten = 1.0f - d2 / l->rangeXf;
                        if (l->type == LIGHT_RADIAL) {
                            red = hal_Rounded((x87)atten * l->color.x * matR + red);
                            green = hal_Rounded((x87)atten * l->color.y * matG + green);
                            blue = hal_Rounded((x87)atten * l->color.z * matB + blue);
                        } else {
                            red = hal_Rounded((x87)atten * l->color.x * 255.0f + red);
                            green = hal_Rounded((x87)atten * l->color.y * 255.0f + green);
                            blue = hal_Rounded((x87)atten * l->color.z * 255.0f + blue);
                        }
                    }
                    break;
                }
                }
            }
        }

        out[0] = red > 255.0f ? 255.0f : red;
        out[1] = green > 255.0f ? 255.0f : green;
        out[2] = blue > 255.0f ? 255.0f : blue;
    }
}
RE_HOOK(0x00410A80, light_ShadeVertices);

#ifdef RE_MODERN_RENDERER
#include <string.h>
#include "bgfx_glue/modern.h"

// The lights as light_ShadeVertices would use them now, for shaders/lighting.sh: a row of LIGHT_GPU_TEXELS texels.
int light_PackForGpu(f32* out)
{
    u32 count = 0;
    memset(out, 0, 2 * 4 * sizeof *out);
    for (int pass = g_d3dNoViewLights ? 1 : 0; pass < 2; pass++) {
        for (const HalLight* l = pass ? g_lightObjLights : g_lightViewLights; l != NULL && count < LIGHT_GPU_MAX; l = l->next) {
            f32* t = out + (2 + 4 * count++) * 4;
            memset(t, 0, 4 * 4 * sizeof *t);
            t[0] = (f32)l->type;
            t[1] = l->rangeXf;
            t[3] = l->range != 0.0f ? 1.0f : 0.0f;
            memcpy(t + 4, &l->xf, sizeof l->xf);
            memcpy(t + 12, &l->color, sizeof l->color);
        }
    }
    out[4] = (f32)count;
    return 1;
}

void light_GpuArrays(const void* P32* verts, u8* vertsFloat, const void* P32* normals, u8* normalsFloat)
{
    *verts = g_lightVerts;
    *vertsFloat = g_lightVertsFloat;
    *normals = g_lightNormals;
    *normalsFloat = g_lightNormalsFloat;
}
#endif
