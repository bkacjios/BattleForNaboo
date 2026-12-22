// Direct3D 7 back end: vertex transform and projection, clipping, vertex colours and the primitive commands of the
// display list. Vertices are transformed and lit here and given to the device as screen vertices.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include <math.h>
#include "re/hook.h"
#include "dx_glue/d3d.h"

#define g_halWidth       RE_GLOBAL(0x005F54C0, s16)
#define g_halViewHeight  RE_GLOBAL(0x005F54C2, s16)
#define g_halTopBorder   RE_GLOBAL(0x005F54C4, s16)

#define g_d3dTriVerts       RE_ARRAY(0x0053A500, D3DTLVert)     // [4] scratch for triangles and quads
#define g_d3dClipMatrix     RE_ARRAY(0x0053A888, f32)           // 4x4, rows give x, y, z, w
#define g_d3dRectVerts      RE_ARRAY(0x0053A8C8, D3DTLVert)     // [4]
#define g_d3dClipListA      RE_ARRAY(0x0053A948, u32)           // [10] vertex indices, ended by -1
#define g_d3dClipListB      RE_ARRAY(0x0053A970, u32)           // [10]
#define g_d3dClipVertsOut   RE_ARRAY(0x0053A998, D3DTLVert)     // the clipped polygon
#define g_d3dClipPlaneBits  RE_ARRAY(0x0051E0C8, u8)            // [6] {0x20, 2, 4, 8, 0x10, 1}

#define g_d3dModulateR   RE_GLOBAL(0x0059E83B, u8)
#define g_d3dModulateG   RE_GLOBAL(0x0059E83C, u8)
#define g_d3dModulateB   RE_GLOBAL(0x0059E83D, u8)
#define g_d3dModulateA   RE_GLOBAL(0x0059E83E, u8)
#define g_d3dForceUnlit  RE_GLOBAL(0x0059E854, u8)           // DL opcode 0x67
#define g_d3dEnvMap      RE_GLOBAL(0x0059E856, u8)           // the texture has flag 6
#define g_d3dEnvCentre   RE_GLOBAL(0x0059E858, const HalVec3*)
#define g_d3dEnvScale    RE_GLOBAL(0x0059E85C, f32)

enum { D3D_FLAG_FIXED_DEPTH = 0x01, D3D_FLAG_FOG = 0x08 };
enum { TLVERT_FVF = D3DFVF_TLVERTEX };

#define CLIP_VERTS ((D3DClipVert*)g_d3d.clipVerts)
#define TL_VERTS   ((D3DTLVert*)g_d3d.tlVerts)

static inline s32 Bits(f32 f)
{
    union { f32 f; s32 i; } c;
    c.f = f;
    return c.i;
}

static inline void DrawVerts(D3DPRIMITIVETYPE type, D3DTLVert* verts, u32 count)
{
    g_d3d.device->lpVtbl->DrawPrimitive(g_d3d.device, type, TLVERT_FVF, verts, count, 0);
}

// Transform and project `count` vertices (f32 xyz, or s16 xyz + pad in 8.8) with the clip matrix. Quirk: a count of 0
// is not handled.
void __cdecl d3d_TransformVertices(const void* verts, u32 count, u8 isFloat)
{
    const f32* m = g_d3dClipMatrix;
    D3DClipVert* clip = CLIP_VERTS;
    D3DTLVert* tl = TL_VERTS;
    const f32* fv = verts;
    const s16* sv = verts;
    u32 left = count;
#ifdef RE_FIXES
    if (left == 0)
        return;
#endif
    do {
        x87 x, y, z;
        if (isFloat) {
            x = fv[0];
            y = fv[1];
            z = fv[2];
            fv += 3;
        } else {
            x = (x87)sv[0] * (1.0f / 256.0f);
            y = (x87)sv[1] * (1.0f / 256.0f);
            z = (x87)sv[2] * (1.0f / 256.0f);
            sv += 4;
        }
        clip->x = (x * m[0] + y * m[1]) + (z * m[2] + m[3]);
        clip->y = (x * m[4] + y * m[5]) + (z * m[6] + m[7]);
        clip->z = (x * m[8] + y * m[9]) + (z * m[10] + m[11]);
        clip->w = (x * m[12] + m[15]) + (z * m[14] + y * m[13]);
        d3d_ProjectVertex(tl, clip);
        clip++;
        tl++;
    } while (--left);
    g_d3d.numVerts = count;
}
RE_HOOK(0x0041B4D0, d3d_TransformVertices);

// Outcode, and for a vertex inside the screen vertex. The comparisons are made on the bit patterns as integers. A
// vertex behind the near plane gets only that bit.
void __cdecl d3d_ProjectVertex(D3DTLVert* out, D3DClipVert* c)
{
    s32 z = Bits(c->z), w = Bits(c->w);
    u8 code;
    if (z > Bits(1.0f)) {
        code = 1;
    } else if (z < 0) {
        c->code = 0x20;
        return;
    } else {
        code = 0;
    }
    s32 x = Bits(c->x), y = Bits(c->y);
    if (x > w)
        code |= 2;
    else if ((s32)((u32)x ^ 0x80000000u) > w)
        code |= 4;
    if (y > w)
        code |= 8;
    else if ((s32)((u32)y ^ 0x80000000u) > w)
        code |= 0x10;
    c->code = code;
    if (code)
        return;

    x87 inv = (x87)1.0f / c->w;
    x87 px = inv * c->x;
    x87 py = inv * c->y;
    c->ndcX = px;
    c->ndcY = py;
    out->x = px * g_d3d.halfWidth + g_d3d.screenX;
    out->y = py * g_d3d.halfHeight + g_d3d.screenY;
    if (g_d3d.flags & D3D_FLAG_FIXED_DEPTH) {
        out->rhw = g_d3d.fixedRhw;
        out->z = g_d3d.fixedZ;
    } else {
        out->rhw = inv;
        out->z = c->z;
    }
    c->invW = inv;
    if ((g_d3d.flags & D3D_FLAG_FOG) && g_d3d.vertexFog) {
        s32 depth = Bits(out->z);
        u8 fog;
        if (Bits(g_d3d.fogStartZ) > depth)
            fog = 0xff;
        else if (Bits(g_d3d.fogEndZ) < depth)
            fog = 0;
        else
            fog = (u8)lrintl((x87)255.0f - ((x87)out->z - g_d3d.fogStartZ) * g_d3d.fogScale);
        ((u8*)&out->specular)[3] = fog;
    }
}
RE_HOOK(0x0041B780, d3d_ProjectVertex);

// A screen rectangle, clipped to the view with its texture coordinates, moved down by the top border. Depth is that of
// the fixed depth mode unless useDepth is set.
void __fastcall d3d_DrawRect2D(const u8* rgba, u8 useDepth, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1,
                               f32 v1, f32 z, f32 rhw)
{
    if (!(x0 >= 0.0f)) {
        if (!(x1 >= 0.0f))
            return;
        u0 = hal_Rounded(((x87)1.0f - (x87)x1 / ((x87)x1 - x0)) * ((x87)u1 - u0) + u0);
        x0 = 0.0f;
    } else {
        x87 w = g_halWidth;
        if (x1 > w) {
            if (x0 > w)
                return;
            u1 = hal_Rounded((w - x0) * ((x87)u1 - u0) / ((x87)x1 - x0) + u0);
            x1 = hal_Rounded(w);
        }
    }
    if (!(y0 >= 0.0f)) {
        if (!(y1 >= 0.0f))
            return;
        v0 = hal_Rounded(((x87)1.0f - (x87)y1 / ((x87)y1 - y0)) * ((x87)v1 - v0) + v0);
        y0 = 0.0f;
    } else {
        x87 h = g_halViewHeight;
        if (y1 > h) {
            if (y0 > h)
                return;
            v1 = hal_Rounded((h - y0) * ((x87)v1 - v0) / ((x87)y1 - y0) + v0);
            y1 = hal_Rounded(h);
        }
    }

    D3DTLVert* q = g_d3dRectVerts;
    x87 top = g_halTopBorder;
    q[0].x = x0;
    q[1].x = x1;
    q[2].x = x1;
    q[3].x = x0;
    q[0].y = q[1].y = top + y0;
    q[2].y = q[3].y = top + y1;
    f32 left = hal_Rounded(((x87)g_d3d.uOffset + u0) * g_d3d.uScale);
    f32 upper = hal_Rounded(((x87)g_d3d.vOffset + v0) * g_d3d.vScale);
    f32 right = hal_Rounded(((x87)g_d3d.uOffset + u1) * g_d3d.uScale);
    f32 lower = hal_Rounded(((x87)g_d3d.vOffset + v1) * g_d3d.vScale);
    q[0].tu = left;
    q[0].tv = upper;
    q[1].tu = right;
    q[1].tv = upper;
    q[2].tu = right;
    q[2].tv = lower;
    q[3].tu = left;
    q[3].tv = lower;
    for (int i = 0; i < 4; i++) {
        q[i].z = useDepth ? z : g_d3d.fixedZ;
        q[i].rhw = useDepth ? rhw : g_d3d.fixedRhw;
    }
    u8 r = rgba[0], g = rgba[1], b = rgba[2];
    u8 a = g_d3d.invertAlpha ? (u8)(0xff - rgba[3]) : rgba[3];
    for (int i = 0; i < 4; i++) {
        u8* c = (u8*)&q[i].color;
        c[2] = r;
        c[1] = g;
        c[0] = b;
        c[3] = a;
    }
    DrawVerts(D3DPT_TRIANGLEFAN, q, 4);
}
RE_HOOK(0x0041B940, d3d_DrawRect2D);

static inline void SetScaledUV(D3DTLVert* t, const D3DClipVert* c)
{
    t->tu = ((x87)g_d3d.uOffset + c->u) * g_d3d.uScale;
    t->tv = ((x87)g_d3d.vOffset + c->v) * g_d3d.vScale;
}

// Vertex colours of a triangle or quad (flags & 8): lit, or the command's colours modulated by the current colour.
// Quirk: without HALPOLY_TRANS the alpha is the modulation alpha, not inverted on devices with inverted alpha.
void __fastcall d3d_SetVertexColors(D3DTLVert** verts, const u8* rgba, u32 flags, const u16* vertexIdx,
                                    const u16* normalIdx)
{
    if (g_d3d.lightingOn && (flags & HALPOLY_LIT) && !g_d3dForceUnlit) {
        f32 lit[16];
        light_ShadeVertices(lit, vertexIdx, rgba, normalIdx, flags);
        u8 invert = g_d3d.invertAlpha;
        for (s32 k = (s32)(((flags & 8) | 0x10) >> 3); k >= 0; k--) {
            const f32* src = &lit[k * 4];
            ((u8*)&verts[k]->color)[2] = (u8)(s64)src[0];
            ((u8*)&verts[k]->color)[1] = (u8)(s64)src[1];
            ((u8*)&verts[k]->color)[0] = (u8)(s64)src[2];
            ((u8*)&verts[k]->color)[3] = (u8)(s64)(invert ? (x87)255.0f - src[3] : (x87)src[3]);
        }
        return;
    }
    int n = (flags & 8) ? 4 : 3;
    if (flags & HALPOLY_TRANS) {
        u8 invert = g_d3d.invertAlpha;
        for (int k = 0; k < n; k++) {
            u8 a = (u8)((rgba[k * 4 + 3] * g_d3dModulateA) >> 8);
            ((u8*)&verts[k]->color)[3] = invert ? (u8)(0xff - a) : a;
        }
    } else {
        for (int k = n - 1; k >= 0; k--)
            ((u8*)&verts[k]->color)[3] = g_d3dModulateA;
    }
    for (int k = 0; k < n; k++) {
        ((u8*)&verts[k]->color)[2] = (u8)((rgba[k * 4 + 0] * g_d3dModulateR) >> 8);
        ((u8*)&verts[k]->color)[1] = (u8)((rgba[k * 4 + 1] * g_d3dModulateG) >> 8);
        ((u8*)&verts[k]->color)[0] = (u8)((rgba[k * 4 + 2] * g_d3dModulateB) >> 8);
    }
}
RE_HOOK(0x0041C670, d3d_SetVertexColors);

// The one colour of a flat polygon, into D3DState.flatColor. Unlike the vertex colours, the alpha is inverted on
// devices with inverted alpha also without HALPOLY_TRANS.
void __fastcall d3d_SetFlatColor(const u8* rgba, u32 flags, const u16* vertexIdx, const u16* normalIdx)
{
    u8* c = (u8*)&g_d3d.flatColor;
    if (g_d3d.lightingOn && (flags & HALPOLY_LIT) && !g_d3dForceUnlit) {
        f32 lit[4];
        light_ShadeVertices(lit, vertexIdx, rgba, normalIdx, flags);
        c[2] = (u8)(s64)lit[0];
        c[1] = (u8)(s64)lit[1];
        c[0] = (u8)(s64)lit[2];
        c[3] = (u8)(s64)(g_d3d.invertAlpha ? (x87)255.0f - lit[3] : (x87)lit[3]);
        return;
    }
    c[2] = (u8)((rgba[0] * g_d3dModulateR) >> 8);
    c[1] = (u8)((rgba[1] * g_d3dModulateG) >> 8);
    c[0] = (u8)((rgba[2] * g_d3dModulateB) >> 8);
    u8 a = (flags & HALPOLY_TRANS) ? (u8)((rgba[3] * g_d3dModulateA) >> 8) : g_d3dModulateA;
    c[3] = g_d3d.invertAlpha ? (u8)(0xff - a) : a;
}
RE_HOOK(0x0041CFB0, d3d_SetFlatColor);

// Draw the triangle of the loaded vertices i0, i1, i2: nothing if all are outside one plane, clipped if any is
// outside. Without gouraud the flat colour is used.
void __fastcall d3d_DrawTriangle(u32 i0, u32 i1, u32 i2, u8 textured, u8 gouraud)
{
    i0 &= 0xffff;
    i1 &= 0xffff;
    i2 &= 0xffff;
    const D3DClipVert* a = &CLIP_VERTS[i0];
    const D3DClipVert* b = &CLIP_VERTS[i1];
    const D3DClipVert* c = &CLIP_VERTS[i2];
    u8 ca = a->code, cb = b->code, cc = c->code;
    if (ca | cb | cc) {
        if (ca & cb & cc)
            return;
        g_d3dClipListA[0] = i0;
        g_d3dClipListA[1] = i1;
        g_d3dClipListA[2] = i2;
        d3d_ClipTriangle(textured, gouraud);
        return;
    }
    D3DTLVert* t = g_d3dTriVerts;
    t[0] = TL_VERTS[i0];
    t[1] = TL_VERTS[i1];
    t[2] = TL_VERTS[i2];
    if (textured) {
        SetScaledUV(&t[0], a);
        SetScaledUV(&t[1], b);
        SetScaledUV(&t[2], c);
    }
    if (!gouraud)
        t[0].color = t[1].color = t[2].color = g_d3d.flatColor;
    DrawVerts(D3DPT_TRIANGLELIST, t, 3);
}
RE_HOOK(0x0041BD80, d3d_DrawTriangle);

// The same for a quad (fan i0 i1 i2 i3); it is clipped as two triangles.
void __fastcall d3d_DrawQuad(u32 i0, u32 i1, u32 i2, u32 i3, u8 textured, u8 gouraud)
{
    i0 &= 0xffff;
    i1 &= 0xffff;
    i2 &= 0xffff;
    i3 &= 0xffff;
    const D3DClipVert* a = &CLIP_VERTS[i0];
    const D3DClipVert* b = &CLIP_VERTS[i1];
    const D3DClipVert* c = &CLIP_VERTS[i2];
    const D3DClipVert* d = &CLIP_VERTS[i3];
    u8 ca = a->code, cb = b->code, cc = c->code, cd = d->code;
    if (ca | cb | cc | cd) {
        if (ca & cb & cc & cd)
            return;
        g_d3dClipListA[0] = i0;
        g_d3dClipListA[1] = i1;
        g_d3dClipListA[2] = i2;
        d3d_ClipTriangle(textured, gouraud);
        g_d3dClipListA[0] = i0;
        g_d3dClipListA[1] = i2;
        g_d3dClipListA[2] = i3;
        d3d_ClipTriangle(textured, gouraud);
        return;
    }
    D3DTLVert* t = g_d3dTriVerts;
    t[0] = TL_VERTS[i0];
    t[1] = TL_VERTS[i1];
    t[2] = TL_VERTS[i2];
    t[3] = TL_VERTS[i3];
    if (textured) {
        SetScaledUV(&t[0], a);
        SetScaledUV(&t[1], b);
        SetScaledUV(&t[2], c);
        SetScaledUV(&t[3], d);
    }
    if (!gouraud)
        t[0].color = t[1].color = t[2].color = t[3].color = g_d3d.flatColor;
    DrawVerts(D3DPT_TRIANGLEFAN, t, 4);
}
RE_HOOK(0x0041D230, d3d_DrawQuad);

// Sutherland-Hodgman clip of the triangle in g_d3dClipListA against the six planes, going back and forth between the two
// index lists. New vertices are taken behind the loaded ones (numVerts is not advanced) and computed from the inside
// end p of the edge towards the outside end q. The result is drawn as a fan.
void __fastcall d3d_ClipTriangle(u8 textured, u8 gouraud)
{
    u32 next = g_d3d.numVerts;
    u32 count = 0;
    u32* dst = g_d3dClipListA;

    g_d3dClipListA[3] = 0xffffffff;
    for (int plane = 0; plane < 6; plane++) {
        u8 bit = g_d3dClipPlaneBits[plane];
        u32* src = (plane & 1) ? g_d3dClipListB : g_d3dClipListA;
        dst = (plane & 1) ? g_d3dClipListA : g_d3dClipListB;
        if (src[0] == 0xffffffff)
            return;
        count = 0;
        const u32* p = src;
        D3DClipVert* cc = &CLIP_VERTS[src[0]];
        D3DTLVert* ct = &TL_VERTS[src[0]];
        do {
            if (!(cc->code & bit))
                dst[count++] = *p;
            u32 index = *++p;
            if (index == 0xffffffff)
                index = src[0];
            D3DClipVert* nc = &CLIP_VERTS[index];
            D3DTLVert* nt = &TL_VERTS[index];
            if ((nc->code ^ cc->code) & bit) {
                dst[count++] = next;
                D3DClipVert* nv = &CLIP_VERTS[next];
                D3DTLVert* nvt = &TL_VERTS[next];
                next++;
                const D3DClipVert *in, *out;
                const D3DTLVert *inT, *outT;
                if (cc->code & bit) {
                    in = nc;
                    inT = nt;
                    out = cc;
                    outT = ct;
                } else {
                    in = cc;
                    inT = ct;
                    out = nc;
                    outT = nt;
                }
                f32 t = 0.0f;
                switch (bit) {
                case 0x20:          // z = 0
                    t = hal_Rounded(-(x87)in->z / ((x87)out->z - in->z));
                    nv->x = ((x87)out->x - in->x) * t + in->x;
                    nv->y = ((x87)out->y - in->y) * t + in->y;
                    nv->z = 0.0f;
                    nv->w = ((x87)out->w - in->w) * t + in->w;
                    break;
                case 0x01:          // z = 1
                    t = hal_Rounded(((x87)1.0f - in->z) / ((x87)out->z - in->z));
                    nv->x = ((x87)out->x - in->x) * t + in->x;
                    nv->y = ((x87)out->y - in->y) * t + in->y;
                    nv->z = 1.0f;
                    nv->w = ((x87)out->w - in->w) * t + in->w;
                    break;
                case 0x02: {        // x = w
                    x87 dw = (x87)out->w - in->w;
                    t = hal_Rounded(((x87)in->w - in->x) / (((x87)out->x - in->x) - dw));
                    x87 w = dw * t + in->w;
                    nv->w = w;
                    nv->x = w;
                    nv->y = ((x87)out->y - in->y) * t + in->y;
                    nv->z = ((x87)out->z - in->z) * t + in->z;
                    break;
                }
                case 0x04: {        // x = -w
                    x87 dw = (x87)out->w - in->w;
                    t = hal_Rounded(((x87)in->w + in->x) / (((x87)in->x - out->x) - dw));
                    x87 w = dw * t + in->w;
                    nv->w = w;
                    nv->x = -w;
                    nv->y = ((x87)out->y - in->y) * t + in->y;
                    nv->z = ((x87)out->z - in->z) * t + in->z;
                    break;
                }
                case 0x08: {        // y = w
                    x87 dw = (x87)out->w - in->w;
                    t = hal_Rounded(((x87)in->w - in->y) / (((x87)out->y - in->y) - dw));
                    x87 w = dw * t + in->w;
                    nv->x = ((x87)out->x - in->x) * t + in->x;
                    nv->w = w;
                    nv->y = w;
                    nv->z = ((x87)out->z - in->z) * t + in->z;
                    break;
                }
                case 0x10: {        // y = -w
                    x87 dw = (x87)out->w - in->w;
                    t = hal_Rounded(((x87)in->w + in->y) / (((x87)in->y - out->y) - dw));
                    x87 w = dw * t + in->w;
                    nv->x = ((x87)out->x - in->x) * t + in->x;
                    nv->w = w;
                    nv->y = -w;
                    nv->z = ((x87)out->z - in->z) * t + in->z;
                    break;
                }
                }
                if (gouraud) {
                    const u8* from = (const u8*)&inT->color;
                    const u8* to = (const u8*)&outT->color;
                    u8* c = (u8*)&nvt->color;
                    u8 r = (u8)(lrintl((x87)(to[2] - from[2]) * t) + from[2]);
                    u8 g = (u8)(lrintl((x87)(to[1] - from[1]) * t) + from[1]);
                    c[2] = r;
                    c[1] = g;
                    u8 b = (u8)(lrintl((x87)(to[0] - from[0]) * t) + from[0]);
                    u8 a = (u8)(lrintl((x87)(to[3] - from[3]) * t) + from[3]);
                    c[0] = b;
                    c[3] = a;
                }
                if (textured) {
                    nv->u = ((x87)out->u - in->u) * t + in->u;
                    nv->v = ((x87)out->v - in->v) * t + in->v;
                }
                d3d_ProjectVertex(nvt, nv);
            }
            cc = nc;
            ct = nt;
        } while (*p != 0xffffffff);
        dst[count] = 0xffffffff;
    }
    if (count == 0)
        return;

    if (textured) {
        for (u32 i = 0; i < count; i++) {
            SetScaledUV(&TL_VERTS[dst[i]], &CLIP_VERTS[dst[i]]);
            if (!gouraud)
                TL_VERTS[dst[i]].color = g_d3d.flatColor;
        }
    } else if (!gouraud) {
        for (u32 i = 0; i < count; i++)
            TL_VERTS[dst[i]].color = g_d3d.flatColor;
    }
    for (u32 i = 0; i < count; i++)
        g_d3dClipVertsOut[i] = TL_VERTS[dst[i]];
    DrawVerts(D3DPT_TRIANGLEFAN, g_d3dClipVertsOut, count);
}
RE_HOOK(0x0041BFB0, d3d_ClipTriangle);

// Texture coordinates of the command into the clip vertices: times 8 with flag 0x1000; for an environment mapped
// texture the direction from the environment centre instead.
static void LoadUV(const u32* flags, const u16* idx, const f32 (*uv)[2], int count)
{
    for (int i = 0; i < count; i++) {
        D3DClipVert* c = &CLIP_VERTS[idx[i]];
        if (*flags & 0x1000) {
            c->u = (x87)uv[i][0] * 8.0f;
            c->v = (x87)uv[i][1] * 8.0f;
        } else if (g_d3dEnvMap) {
            const HalVec3* centre = g_d3dEnvCentre;
            HalVec3 d;
            d.x = (x87)c->x - centre->x;
            d.y = (x87)c->y - centre->y;
            d.z = (x87)c->z - centre->z;
            hal_VecNormalize(&d);
            c->u = (x87)g_d3dEnvScale * d.x;
            c->v = (x87)g_d3dEnvScale * d.y;
        } else {
            *(u32*)&c->u = *(const u32*)&uv[i][0];
            *(u32*)&c->v = *(const u32*)&uv[i][1];
        }
    }
}

static inline void TriVerts(D3DTLVert** p, const u16* v)
{
    for (int i = 0; i < 3; i++)
        p[i] = &TL_VERTS[v[i]];
}

static inline void QuadVerts(D3DTLVert** p, const u16* v)
{
    for (int i = 0; i < 4; i++)
        p[i] = &TL_VERTS[v[i]];
}

// DL opcodes 0x20 and 0x22 (0x22 commands are shorter, but drawn the same).
void __fastcall d3d_OpTriG(const D3DCmdTriG* cmd)
{
    D3DTLVert* p[3];
    TriVerts(p, cmd->v);
    d3d_SetVertexColors(p, (const u8*)cmd->rgba, cmd->flags, cmd->v, cmd->n);
    d3d_DrawTriangle(cmd->v[0], cmd->v[1], cmd->v[2], 0, 1);
}
RE_HOOK(0x0041BCF0, d3d_OpTriG);

// DL opcode 0x21
void __fastcall d3d_OpTriGT(const D3DCmdTriGT* cmd)
{
    D3DTLVert* p[3];
    TriVerts(p, cmd->tri.v);
    d3d_SetVertexColors(p, (const u8*)cmd->tri.rgba, cmd->tri.flags, cmd->tri.v, cmd->tri.n);
    LoadUV(&cmd->tri.flags, cmd->tri.v, cmd->uv, 3);
    d3d_DrawTriangle(cmd->tri.v[0], cmd->tri.v[1], cmd->tri.v[2], 1, 1);
}
RE_HOOK(0x0041CD00, d3d_OpTriGT);

// DL opcode 0x23
void __fastcall d3d_OpTriFT(const D3DCmdTriFT* cmd)
{
    d3d_SetFlatColor((const u8*)&cmd->rgba, cmd->flags, cmd->v, &cmd->n);
    LoadUV(&cmd->flags, cmd->v, cmd->uv, 3);
    d3d_DrawTriangle(cmd->v[0], cmd->v[1], cmd->v[2], 1, 0);
}
RE_HOOK(0x0041CE80, d3d_OpTriFT);

// DL opcode 0x30
void __fastcall d3d_OpQuadG(const D3DCmdQuadG* cmd)
{
    D3DTLVert* p[4];
    QuadVerts(p, cmd->v);
    d3d_SetVertexColors(p, (const u8*)cmd->rgba, cmd->flags, cmd->v, cmd->n);
    d3d_DrawQuad(cmd->v[0], cmd->v[1], cmd->v[2], cmd->v[3], 0, 1);
}
RE_HOOK(0x0041D170, d3d_OpQuadG);

// DL opcode 0x32
void __fastcall d3d_OpQuadF(const D3DCmdQuadF* cmd)
{
    d3d_SetFlatColor((const u8*)&cmd->rgba, cmd->flags, cmd->v, &cmd->n);
    d3d_DrawQuad(cmd->v[0], cmd->v[1], cmd->v[2], cmd->v[3], 0, 0);
}
RE_HOOK(0x0041D520, d3d_OpQuadF);

// DL opcode 0x31
void __fastcall d3d_OpQuadGT(const D3DCmdQuadGT* cmd)
{
    D3DTLVert* p[4];
    QuadVerts(p, cmd->quad.v);
    d3d_SetVertexColors(p, (const u8*)cmd->quad.rgba, cmd->quad.flags, cmd->quad.v, cmd->quad.n);
    LoadUV(&cmd->quad.flags, cmd->quad.v, cmd->uv, 4);
    d3d_DrawQuad(cmd->quad.v[0], cmd->quad.v[1], cmd->quad.v[2], cmd->quad.v[3], 1, 1);
}
RE_HOOK(0x0041D570, d3d_OpQuadGT);

// DL opcode 0x33
void __fastcall d3d_OpQuadFT(const D3DCmdQuadFT* cmd)
{
    d3d_SetFlatColor((const u8*)&cmd->quad.rgba, cmd->quad.flags, cmd->quad.v, &cmd->quad.n);
    LoadUV(&cmd->quad.flags, cmd->quad.v, cmd->uv, 4);
    d3d_DrawQuad(cmd->quad.v[0], cmd->quad.v[1], cmd->quad.v[2], cmd->quad.v[3], 1, 0);
}
RE_HOOK(0x0041D700, d3d_OpQuadFT);
