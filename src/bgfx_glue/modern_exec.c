// RE_MODERN_RENDERER: runs the display lists. Transform, clipping, lighting, fog and states follow dx_glue/d3d_exec.c and
// d3d_draw.c; instead of drawing, the triangles are collected in runs of equal states, which modern_dev.c gives to bgfx.
// Differences from the Direct3D 7 driver: no limits of old cards (there is always a z buffer, additive blending and an alpha
// test) and no dithering. Polygons at a real depth go to the GPU in clip space: it divides, clips, maps them to the screen and
// works out the fog (vs_game.sc). Those at a fixed depth (2D, sky) are still clipped and projected here, as the original does.
//
// Lighting (g_modernOptions.lighting): light_ShadeVertices here, as the original; or on the GPU per vertex or per pixel. Then
// the polygon carries the colour before lighting, the position and normal that light_ShadeVertices would read, and the row
// of the light texture with the lights of that moment (light_PackForGpu). Fixed depths are still lit here.
//
// Lighting "ray traced" also gives sun shadows (modern_rt.c): the solid polygons go into a hierarchy in view space, and
// their pixels send a ray toward the sun, the first directional light. Views one after the other with the same lens and
// sun share a hierarchy, being one camera.
#ifdef RE_MODERN_RENDERER
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <bgfx/c99/bgfx.h>
#include "bgfx_glue/modern.h"
#include "bgfx_glue/modern_window.h"

#define g_halWidth      RE_GLOBAL(0x005F54C0, s16)
#define g_halViewHeight RE_GLOBAL(0x005F54C2, s16)
#define g_halTopBorder  RE_GLOBAL(0x005F54C4, s16)
#define g_halModeHeight RE_GLOBAL(0x005F54C6, s16)
#define g_halMaterials  RE_ARRAY(0x00604D00, HalMaterial)

// What the display list sets for the whole back end, used by light.c and UpdateParticles too.
#define g_d3dModulate     RE_ARRAY(0x0059E83B, u8)              // R, G, B, A
#define g_d3dRespawnBox   RE_GLOBAL(0x0059E840, const s16*)
#define g_d3dWrapBox      RE_GLOBAL(0x0059E844, const s16*)
#define g_d3dUnk59e848    RE_GLOBAL(0x0059E848, u32)
#define g_d3dVelocityA    RE_GLOBAL(0x0059E84C, const s16*)
#define g_d3dVelocityB    RE_GLOBAL(0x0059E850, const s16*)
#define g_d3dForceUnlit   RE_GLOBAL(0x0059E854, u8)
#define g_d3dNoViewLights RE_GLOBAL(0x0059E855, u8)
#define g_d3dEnvCentre    RE_GLOBAL(0x0059E858, const HalVec3*)
#define g_d3dEnvScale     RE_GLOBAL(0x0059E85C, f32)
#define g_d3dBlendAlways  RE_GLOBAL(0x0059E860, u8)

enum { MAX_CALL_DEPTH = 8 };
enum { MAX_VERTS = 0x2000 };   // as many as d3d.clipVerts holds
enum { CULL_NONE = 1, CULL_CW = 2, CULL_CCW = 3 };
enum { BLEND_OFF, BLEND_ALPHA, BLEND_ADD };
enum { OUT_FAR = 1, OUT_RIGHT = 2, OUT_LEFT = 4, OUT_TOP = 8, OUT_BOTTOM = 0x10, OUT_NEAR = 0x20 };

typedef struct Vert {
    f32 x, y, z, w;           // clip space
    f32 view[3];              // view space, for ray-traced shadows, ambient occlusion and fog by distance (s_needView)
    f32 u, v;
    D3DTLVert tl;
    u8  code;                 // OUT_*
} Vert;

static Vert* s_verts;
static HalMatrix* s_modelView;            // object -> view of the vertices
static HalMatrix44* s_projection;
static HalMatrix44 s_clipMatrix;

static struct {
    u8  fixedDepth, linear, fogOn, lighting;
    u8  zTest, zWrite, blend, cull;
    u8  alphaTest, textured;
    u8  colorSource, alphaSource;   // of the texture stage: 1 texture, 2 multiplied, 0 vertex
    u16 texture;              // index of modern_tex.c
    u32 texFlags;
    ModernTexScale uv;
    f32 fixedZ, fixedRhw;
    f32 zNear, zFar;
    f32 screenX, screenY, halfW, halfH;
    f32 fogStart, fogEnd;     // view z
    f32 fogStartZ, fogEndZ, fogScale;
    u32 fogColor, flatColor;
    u8  envMap;
    u16 viewport[4];          // x, y, width, height in real pixels
} g;

// What this frame draws.
static ModernVert* s_out;
static u32 s_outCount, s_outMax;
static ModernDraw* s_draws;
static u32 s_drawCount, s_drawMax;

// ---- output ----

static ModernVert* Reserve(const ModernDraw* key, u32 count)
{
    if (s_outCount + count > s_outMax) {
        u32 n = s_outMax ? s_outMax * 2 : 0x10000;
        void* p = realloc(s_out, n * sizeof *s_out);
        if (!p)
            return NULL;
        s_out = p;
        s_outMax = n;
    }
    if (!s_drawCount || memcmp(&s_draws[s_drawCount - 1], key, offsetof(ModernDraw, first)) != 0) {
        if (s_drawCount == s_drawMax) {
            u32 n = s_drawMax ? s_drawMax * 2 : 0x800;
            void* p = realloc(s_draws, n * sizeof *s_draws);
            if (!p)
                return NULL;
            s_draws = p;
            s_drawMax = n;
        }
        s_draws[s_drawCount] = *key;
        s_draws[s_drawCount].first = s_outCount;
        s_draws[s_drawCount].count = 0;
        s_drawCount++;
    }
    s_draws[s_drawCount - 1].count += count;
    ModernVert* out = s_out + s_outCount;
    s_outCount += count;
    return out;
}

static void MakeKey(ModernDraw* out)
{
    ModernDraw key;
    memset(&key, 0, sizeof key);
    key.state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
                (g.zTest ? BGFX_STATE_DEPTH_TEST_LEQUAL : BGFX_STATE_DEPTH_TEST_ALWAYS);
    if (g.zWrite)
        key.state |= BGFX_STATE_WRITE_Z;
    if (g.blend == BLEND_ALPHA)
        key.state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    else if (g.blend == BLEND_ADD)
        key.state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
    if (g.cull != CULL_NONE)
        key.state |= g.cull == CULL_CW ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
    key.texture = UINT16_MAX;
    if (g.textured) {
        key.texture = g.texture;
        key.sampler = ((g.texFlags & 0x2000000) ? 0 : BGFX_SAMPLER_U_CLAMP) | ((g.texFlags & 0x1000000) ? 0 : BGFX_SAMPLER_V_CLAMP) |
                      (!g.linear ? BGFX_SAMPLER_POINT
                       : g_modernOptions.filter == MODERN_FILTER_ANISOTROPIC
                           ? BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC : 0);
        key.colorSource = g.colorSource;
        key.alphaSource = g.alphaSource;
    }
    key.dropAlpha0 = g.alphaTest;
    key.fog = g.fogOn;
    key.fogColor = g.fogOn ? g.fogColor : 0;
    memcpy(key.scissor, g.viewport, sizeof key.scissor);
    *out = key;
}

// ---- lighting on the GPU ----

typedef struct LitCorner { f32 pos[3], normal[3]; } LitCorner;

static u8  s_lightMode;                   // MODERN_LIGHT_*, for this frame
static f32* s_lightRows;                  // MODERN_LIGHT_ROWS rows of LIGHT_GPU_TEXELS texels
static u32 s_lightRowCount, s_lightVersion, s_rowVersion;
static s32 s_row;
static LitCorner s_lit[4];                // the corners of the next polygon, if s_polyRow >= 0
static s32 s_polyRow = -1;

// Ray-traced shadows: the view's camera (its matrix, as hal_RenderView noted it, the screen rectangle and the
// projection's x and y scale) and sun, and its group (-1: none yet, -2: none). The pause screen's medallion is drawn
// through a camera of its own, with the world's lens.
enum { RT_CAMERAS = 64, RT_KEY = 12 + 6 };
static HalMatrix s_cameras[RT_CAMERAS];
static u32 s_cameraCount, s_viewOrdinal;
static f32 s_cameraSun[RT_CAMERAS][3];   // modern_RtNoteSun: the way its light goes, in the world
static u8 s_cameraHasSun[RT_CAMERAS];
static f32 s_cameraReach[RT_CAMERAS], s_nextReach, s_viewReach;
static f32 s_cameraDark[RT_CAMERAS], s_nextDark, s_viewDark;
static f32 s_nextSun[3];
// modern_RtNoCast: models that cast no shadows this frame, and the matrices their parts are drawn with (hal_DrawNodeList)
#define RT_NO_CAST 64
#define RT_NO_CAST_MATRICES 256
static const void* s_noCastObjects[RT_NO_CAST];
static const void* s_noCastMatrices[RT_NO_CAST_MATRICES];
static u32 s_noCastObjectCount, s_noCastMatrixCount;
static u8 s_objectNoCast;   // the matrix loaded is one of them
static u8 s_haveNextSun;
static u8  s_viewHasCamera, s_noCast;   // s_noCast: the polygons drawn cast no shadow (terrain's skirts)
static u32 s_object;                    // counts the matrices loaded: the object of the polygons, for the shadows
// The polygons carry their places in view space (ModernVert.view): for ray-traced shadows, ambient occlusion in screen
// space (the distance in the second picture, game_fs.sh) and fog by the distance from the eye. Options of the frame.
static u8  s_rtView, s_needView, s_frameAo, s_frameFog;
static f32 s_groupCamera[MODERN_RT_GROUPS][12];   // world -> view of each group (s_viewLens), and if known
static u8  s_groupHasCamera[MODERN_RT_GROUPS];
static f32 s_lens[4];                     // ModernRt.lens
static u32 s_lensArea;                    // of the view it is of
static s32 s_viewGroup, s_lastGroup;
static f32 s_viewLens[RT_KEY], s_lastLens[RT_KEY];   // camera, screen, x and y scale
static u8  s_viewHasSun, s_lastHasSun;
static f32 s_viewSun[3], s_lastSun[3];

// The group of the view's polygons: the last one if the view looks through the same camera, else a new one.
static s32 RtGroup(void)
{
    if (s_viewGroup != -1)
        return s_viewGroup;
    const int same = s_lastGroup >= 0 && !memcmp(s_viewLens, s_lastLens, sizeof s_viewLens) &&
                     (!s_viewHasSun || !s_lastHasSun ||
                      s_viewSun[0] * s_lastSun[0] + s_viewSun[1] * s_lastSun[1] + s_viewSun[2] * s_lastSun[2] > 0.999f);
    s_viewGroup = same ? s_lastGroup : modern_RtGroup();
    if (s_viewGroup < 0) {
        s_viewGroup = -2;
        return -2;
    }
    if (!same) {
        memcpy(s_groupCamera[s_viewGroup], s_viewLens, sizeof s_groupCamera[0]);
        s_groupHasCamera[s_viewGroup] = s_viewHasCamera;
    }
    s_lastGroup = s_viewGroup;
    memcpy(s_lastLens, s_viewLens, sizeof s_lastLens);
    if (s_viewHasSun && !modern_RtHasSun(s_viewGroup)) {
        modern_RtSetSun(s_viewGroup, s_viewSun);
        modern_RtSetReach(s_viewGroup, s_viewReach, s_viewDark);
    }
    if (s_viewHasSun) {
        memcpy(s_lastSun, s_viewSun, sizeof s_lastSun);
        s_lastHasSun = 1;
    }
    return s_viewGroup;
}

static void LightsChanged(void) { s_lightVersion++; }

// The row with the lights as they are now; -1 if there is no room (the CPU lights then).
static s32 LightRow(void)
{
    if (s_rowVersion == s_lightVersion)
        return s_row;
    s_rowVersion = s_lightVersion;
    s_row = -1;
    if (!s_lightRows)
        s_lightRows = malloc(MODERN_LIGHT_ROWS * LIGHT_GPU_TEXELS * 4 * sizeof *s_lightRows);
    if (s_lightRows && s_lightRowCount < MODERN_LIGHT_ROWS &&
        light_PackForGpu(s_lightRows + s_lightRowCount * LIGHT_GPU_TEXELS * 4))
        s_row = (s32)s_lightRowCount++;
    return s_row;
}

static void ReadVec(f32* out, const void* array, u8 isFloat, u32 i)
{
    if (isFloat) {
        memcpy(out, (const u8*)array + i * 12, 12);
    } else {
        const s16* v = (const s16*)((const u8*)array + i * 8);
        for (int k = 0; k < 3; k++)
            out[k] = (f32)v[k] * (1.0f / 256.0f);
    }
}

// A colour of the command times the current one, as light_ShadeVertices and d3d_SetVertexColors have it.
static void SetColor(u8* c, const u8* rgba, u32 polyFlags)
{
    const u8* m = g_d3dModulate;
    c[2] = (u8)((rgba[0] * m[0]) >> 8);
    c[1] = (u8)((rgba[1] * m[1]) >> 8);
    c[0] = (u8)((rgba[2] * m[2]) >> 8);
    c[3] = (polyFlags & HALPOLY_TRANS) ? (u8)((rgba[3] * m[3]) >> 8) : m[3];
}

static int Lit(u32 polyFlags) { return g.lighting && (polyFlags & HALPOLY_LIT) && !g_d3dForceUnlit; }

// The polygon is lit on the GPU: s_lit and s_polyRow for it, what light_ShadeVertices would read for each corner (the
// colours, the vertex v[i] and the normal n[i], or the first ones where polyFlags has no 0x10, 0x20). A flat one has the first
// corner's everywhere. 0: light it here.
static int GpuLight(const u16* v, const u16* n, const u8* rgba, u32 polyFlags, int flat)
{
    if (!s_lightMode || !Lit(polyFlags) || g.fixedDepth)
        return 0;
    const s32 row = LightRow();
    if (row < 0)
        return 0;
    const void * verts, * normals;
    u8 vertsFloat, normalsFloat;
    light_GpuArrays(&verts, &vertsFloat, &normals, &normalsFloat);
    if (!verts || !normals)
        return 0;
    const int count = (polyFlags & 8) ? 4 : 3;
    for (int k = 0; k < count; k++) {
        const int i = flat || !(polyFlags & 0x30) ? 0 : k;
        const int ci = !flat && (polyFlags & 0x10) ? k : 0, ni = !flat && (polyFlags & 0x20) ? k : 0;
        ReadVec(s_lit[k].pos, verts, vertsFloat, v[i]);
        ReadVec(s_lit[k].normal, normals, normalsFloat, n[ni]);
        u8* c = flat ? (u8*)&g.flatColor : (u8*)&s_verts[v[k] & (MAX_VERTS - 1)].tl.color;
        SetColor(c, rgba + ci * 4, polyFlags);
    }
    s_polyRow = row;
    return 1;
}

static void Fan(const ModernDraw* key, const D3DTLVert* v, u32 count, const LitCorner* lit, s32 row,
                const f32 (*view)[3])
{
    ModernVert* out = Reserve(key, (count - 2) * 3);
    if (!out)
        return;
    for (u32 i = 2; i < count; i++) {
        const u32 corner[3] = {0, i - 1, i};
        for (int k = 0; k < 3; k++, out++) {
            out->tl = v[corner[k]];
            if (lit) {
                memcpy(out->pos, lit[corner[k]].pos, sizeof out->pos);
                memcpy(out->normal, lit[corner[k]].normal, sizeof out->normal);
                out->row = (f32)row;
            } else {
                memset(out->pos, 0, sizeof out->pos);
                memset(out->normal, 0, sizeof out->normal);
                out->row = -1.0f;
            }
            if (view)
                memcpy(out->view, view[corner[k]], 3 * sizeof *out->view);
            else
                memset(out->view, 0, 3 * sizeof *out->view);
            out->view[3] = (f32)s_object;
        }
    }
}

// A convex polygon in the game's coordinates with the current states.
static void DrawFan(D3DTLVert* v, u32 count)
{
    if (count < 3)
        return;
    ModernDraw key;
    MakeKey(&key);
    f32 sx, sy;
    menuScale_Factors(&sx, &sy);
    for (u32 i = 0; i < count; i++) {   // Direct3D 7 has the pixel centres at whole numbers, the new ones at a half
        v[i].x = v[i].x * sx + 0.5f;
        v[i].y = v[i].y * sy + 0.5f;
    }
    Fan(&key, v, count, NULL, -1, NULL);
}

// A rectangle in real pixels, as Clear2 makes it: limited to the viewport, no other states.
static void Fill(s32 x0, s32 y0, s32 x1, s32 y1, u32 argb, u8 color, u8 depth, int wholeScreen)
{
    if (!color && !depth)
        return;
    ModernDraw key;
    memset(&key, 0, sizeof key);
    key.state = BGFX_STATE_DEPTH_TEST_ALWAYS | (color ? BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A : 0) |
                (depth ? BGFX_STATE_WRITE_Z : 0);
    key.texture = UINT16_MAX;
    memcpy(key.scissor, g.viewport, sizeof key.scissor);
    if (wholeScreen) {
        key.scissor[0] = key.scissor[1] = 0;
        key.scissor[2] = (u16)menuScale_Width();
        key.scissor[3] = (u16)menuScale_Height();
    }
    ModernVert* v = Reserve(&key, 6);
    if (!v)
        return;
    static const u8 corner[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof v[i]);
        v[i].tl.x = (f32)((corner[i] & 1) ? x1 : x0);
        v[i].tl.y = (f32)((corner[i] & 2) ? y1 : y0);
        v[i].tl.z = 1.0f;
        v[i].tl.rhw = 1.0f;
        v[i].tl.color = argb;
        v[i].tl.specular = 0xff000000u;
        v[i].row = -1.0f;
    }
}

// ---- transform and clipping (d3d_draw.c) ----

static u8 Classify(const Vert* c)
{
    if (signbit(c->z))
        return OUT_NEAR;
    u8 code = c->z > 1.0f ? OUT_FAR : 0;
    if (c->x > c->w)
        code |= OUT_RIGHT;
    else if (-c->x > c->w)
        code |= OUT_LEFT;
    if (c->y > c->w)
        code |= OUT_TOP;
    else if (-c->y > c->w)
        code |= OUT_BOTTOM;
    return code;
}

// Screen position and fog, for ClipPoly.
static void Project(Vert* c)
{
    c->code = Classify(c);
    if (c->code)
        return;
    f32 inv = 1.0f / c->w;
    c->tl.x = inv * c->x * g.halfW + g.screenX;
    c->tl.y = inv * c->y * g.halfH + g.screenY;
    c->tl.rhw = g.fixedDepth ? g.fixedRhw : inv;
    c->tl.z = g.fixedDepth ? g.fixedZ : c->z;
    if (g.fogOn) {
        u8 a;
        if (g.fogStartZ > c->tl.z)
            a = 0xff;
        else if (g.fogEndZ < c->tl.z)
            a = 0;
        else
            a = (u8)lrint((double)(255.0f - (c->tl.z - g.fogStartZ) * g.fogScale));
        ((u8*)&c->tl.specular)[3] = a;
    }
}

static void Transform(const void* verts, u32 count, u8 isFloat)
{
    const f32* m = s_clipMatrix.m;
    const f32* fv = verts;
    const s16* sv = verts;
    if (count > MAX_VERTS)
        count = MAX_VERTS;
    for (u32 i = 0; i < count; i++) {
        f32 x, y, z;
        if (isFloat) {
            x = fv[0]; y = fv[1]; z = fv[2];
            fv += 3;
        } else {
            x = sv[0] * (1.0f / 256.0f);
            y = sv[1] * (1.0f / 256.0f);
            z = sv[2] * (1.0f / 256.0f);
            sv += 4;
        }
        Vert* c = &s_verts[i];
        c->x = (x * m[0] + y * m[1]) + (z * m[2] + m[3]);
        c->y = (x * m[4] + y * m[5]) + (z * m[6] + m[7]);
        c->z = (x * m[8] + y * m[9]) + (z * m[10] + m[11]);
        c->w = (x * m[12] + y * m[13]) + (z * m[14] + m[15]);
        c->code = Classify(c);   // ClipPoly projects its copies
        if (s_needView && s_modelView) {
            const HalMatrix* mv = s_modelView;
            c->view[0] = x * mv->m[0] + y * mv->m[1] + z * mv->m[2] + mv->t.x;
            c->view[1] = x * mv->m[3] + y * mv->m[4] + z * mv->m[5] + mv->t.y;
            c->view[2] = x * mv->m[6] + y * mv->m[7] + z * mv->m[8] + mv->t.z;
        } else {
            c->view[0] = c->view[1] = c->view[2] = 0.0f;
        }
    }
}

static f32 Inside(const Vert* v, u8 plane)   // distance from the plane, negative outside
{
    switch (plane) {
    case OUT_NEAR:  return v->z;
    case OUT_FAR:   return 1.0f - v->z;
    case OUT_RIGHT: return v->w - v->x;
    case OUT_LEFT:  return v->w + v->x;
    case OUT_TOP:   return v->w - v->y;
    default:        return v->w + v->y;
    }
}

static void Cut(Vert* n, const Vert* p, const Vert* q, u8 plane, u8 gouraud)   // p inside, q outside
{
    f32 dp = Inside(p, plane), t = dp / (dp - Inside(q, plane));
    *n = *p;
    n->x = (q->x - p->x) * t + p->x;
    n->y = (q->y - p->y) * t + p->y;
    n->z = (q->z - p->z) * t + p->z;
    n->w = (q->w - p->w) * t + p->w;
    n->u = (q->u - p->u) * t + p->u;
    n->v = (q->v - p->v) * t + p->v;
    switch (plane) {
    case OUT_NEAR:  n->z = 0.0f; break;
    case OUT_FAR:   n->z = 1.0f; break;
    case OUT_RIGHT: n->x = n->w; break;
    case OUT_LEFT:  n->x = -n->w; break;
    case OUT_TOP:   n->y = n->w; break;
    default:        n->y = -n->w; break;
    }
    if (gouraud) {
        const u8 *a = (const u8*)&p->tl.color, *b = (const u8*)&q->tl.color;
        for (int k = 0; k < 4; k++)
            ((u8*)&n->tl.color)[k] = (u8)((int)lrintf((f32)((int)b[k] - a[k]) * t) + a[k]);
    }
    Project(n);
}

static void ClipPoly(const u16* idx, u32 count, u8 textured, u8 gouraud)
{
    static const u8 planes[6] = {OUT_NEAR, OUT_RIGHT, OUT_LEFT, OUT_TOP, OUT_BOTTOM, OUT_FAR};
    Vert buf[2][12];
    Vert* in = buf[0];
    u32 n = count;
    u8 any = 0, all = 0xff;
    for (u32 i = 0; i < count; i++) {
        in[i] = s_verts[idx[i] & (MAX_VERTS - 1)];
        Project(&in[i]);
        any |= in[i].code;
        all &= in[i].code;
    }
    if (all)
        return;
    for (int p = 0; any && p < 6; p++) {
        Vert* out = in == buf[0] ? buf[1] : buf[0];
        u32 m = 0;
        for (u32 i = 0; i < n; i++) {
            const Vert *a = &in[i], *b = &in[(i + 1) % n];
            const u8 aOut = a->code & planes[p], bOut = b->code & planes[p];
            if (!aOut)
                out[m++] = *a;
            if (aOut && !bOut)
                Cut(&out[m++], b, a, planes[p], gouraud);
            else if (bOut && !aOut)
                Cut(&out[m++], a, b, planes[p], gouraud);
        }
        in = out;
        n = m;
        if (!n)
            return;
    }
    D3DTLVert t[12];
    for (u32 i = 0; i < n; i++) {
        t[i] = in[i].tl;
        if (textured) {
            t[i].tu = (g.uv.uBias + in[i].u) * g.uv.uScale;
            t[i].tv = (g.uv.vBias + in[i].v) * g.uv.vScale;
        }
        if (!gouraud)
            t[i].color = g.flatColor;
    }
    DrawFan(t, n);
}

// The polygon in clip space, for the GPU to clip. Wholly outside one plane: dropped here, as by ClipPoly.
static void GpuPoly(const u16* idx, u32 count, u8 textured, u8 gouraud)
{
    // A shadow caster counts off screen too.
    const int solid = g.blend == BLEND_OFF;
    const s32 group = s_rtView && solid ? RtGroup() : -2;
    if (group >= 0 && !g.alphaTest && !s_noCast && !s_objectNoCast)   // see-through texels would need the texture: they cast no shadow
        for (u32 i = 2; i < count; i++)
            modern_RtAddTri(s_verts[idx[0] & (MAX_VERTS - 1)].view, s_verts[idx[i - 1] & (MAX_VERTS - 1)].view,
                            s_verts[idx[i] & (MAX_VERTS - 1)].view, 0, 0, s_object);
    u8 all = 0xff;
    for (u32 i = 0; i < count; i++)
        all &= s_verts[idx[i] & (MAX_VERTS - 1)].code;
    if (all)
        return;
    ModernDraw key;
    MakeKey(&key);
    f32 sx, sy;
    menuScale_Factors(&sx, &sy);
    key.clipSpace = 1;
    key.pixel[0] = g.halfW * sx;                // as Project, the menus' scale and the half pixel of DrawFan
    key.pixel[1] = g.screenX * sx + 0.5f;
    key.pixel[2] = g.halfH * sy;
    key.pixel[3] = g.screenY * sy + 0.5f;
    if (g.fogOn) {
        key.fogZ[0] = g.fogStartZ;
        key.fogZ[1] = g.fogScale;
        if (s_frameFog == MODERN_FOG_DISTANCE && g.fogEnd > g.fogStart && s_modelView) {
            key.fogZ[2] = g.fogStart;
            key.fogZ[3] = 1.0f / (g.fogEnd - g.fogStart);
        }
    }
    // The lens of the largest view, for the ambient occlusion: Mtx44_Perspective's projection (x = m[0] x, w = m[14] z)
    // then pixel = x / w * pixel[0] + pixel[1].
    const u32 area = (u32)g.viewport[2] * g.viewport[3];
    if (s_frameAo && s_projection && area > s_lensArea && s_projection->m[0] != 0.0f && s_projection->m[5] != 0.0f &&
        key.pixel[0] != 0.0f && key.pixel[2] != 0.0f) {
        s_lensArea = area;
        s_lens[0] = s_projection->m[14] / (s_projection->m[0] * key.pixel[0]);
        s_lens[1] = key.pixel[1];
        s_lens[2] = s_projection->m[14] / (s_projection->m[5] * key.pixel[2]);
        s_lens[3] = key.pixel[3];
    }
    key.shadowed = (u8)(group >= 0 ? group + 1 : 0);
    f32 view[4][3];
    D3DTLVert t[4];
    for (u32 i = 0; i < count; i++) {
        const Vert* c = &s_verts[idx[i] & (MAX_VERTS - 1)];
        t[i] = c->tl;
        t[i].x = c->x;
        t[i].y = c->y;
        t[i].z = c->z;
        t[i].rhw = c->w;
        if (textured) {
            t[i].tu = (g.uv.uBias + c->u) * g.uv.uScale;
            t[i].tv = (g.uv.vBias + c->v) * g.uv.vScale;
        }
        if (!gouraud)
            t[i].color = g.flatColor;
        memcpy(view[i], c->view, sizeof view[i]);
    }
    Fan(&key, t, count, s_polyRow >= 0 ? s_lit : NULL, s_polyRow, s_needView ? (const f32 (*)[3])view : NULL);
}

static void DrawPoly(const u16* idx, u32 count, u8 textured, u8 gouraud)
{
    if (g.fixedDepth)
        ClipPoly(idx, count, textured, gouraud);
    else
        GpuPoly(idx, count, textured, gouraud);
}

static void DrawQuad(const u16* v, u8 textured, u8 gouraud)
{
    if (!g.fixedDepth) {
        GpuPoly(v, 4, textured, gouraud);
        return;
    }
    // A clipped quad is two triangles, as in the original.
    u8 code = 0;
    for (int i = 0; i < 4; i++)
        code |= s_verts[v[i] & (MAX_VERTS - 1)].code;
    if (!code) {
        ClipPoly(v, 4, textured, gouraud);
        return;
    }
    const u16 second[3] = {v[0], v[2], v[3]};
    ClipPoly(v, 3, textured, gouraud);
    ClipPoly(second, 3, textured, gouraud);
}

// ---- colours ----

static void SetVertexColors(const u16* v, const u16* n, const u32* rgba, u32 polyFlags)
{
    const int count = (polyFlags & 8) ? 4 : 3;
    s_polyRow = -1;
    if (GpuLight(v, n, (const u8*)rgba, polyFlags, 0))
        return;
    if (!Lit(polyFlags)) {
        for (int k = 0; k < count; k++)
            SetColor((u8*)&s_verts[v[k] & (MAX_VERTS - 1)].tl.color, (const u8*)&rgba[k], polyFlags);
        return;
    }
    f32 lit[16];
    light_ShadeVertices(lit, v, (const u8*)rgba, n, polyFlags);
    // Quirk of light_ShadeVertices: without HALPOLY 0x10 and 0x20 it lights only the first corner.
    for (int k = 0; k < count; k++) {
        const f32* from = lit + ((polyFlags & 0x30) ? 4 * k : 0);
        u8* c = (u8*)&s_verts[v[k] & (MAX_VERTS - 1)].tl.color;
        c[2] = (u8)(int)from[0];
        c[1] = (u8)(int)from[1];
        c[0] = (u8)(int)from[2];
        c[3] = (u8)(int)from[3];
    }
}

static void SetFlatColor(const u32* rgba, u32 polyFlags, const u16* v, const u16* n)
{
    u8* c = (u8*)&g.flatColor;
    s_polyRow = -1;
    if (GpuLight(v, n, (const u8*)rgba, polyFlags, 1))
        return;
    if (!Lit(polyFlags)) {
        SetColor(c, (const u8*)rgba, polyFlags);
        return;
    }
    f32 lit[16];
    light_ShadeVertices(lit, v, (const u8*)rgba, n, polyFlags);
    c[2] = (u8)(int)lit[0];
    c[1] = (u8)(int)lit[1];
    c[0] = (u8)(int)lit[2];
    c[3] = (u8)(int)lit[3];
}

// LoadUV of d3d_draw.c: times 8 with flag 0x1000; for an environment mapped texture the direction from its centre.
static void SetUV(const u16* v, const f32 (*uv)[2], int count, u32 polyFlags)
{
    for (int i = 0; i < count; i++) {
        Vert* c = &s_verts[v[i] & (MAX_VERTS - 1)];
        if (polyFlags & 0x1000) {
            c->u = uv[i][0] * 8.0f;
            c->v = uv[i][1] * 8.0f;
        } else if (g.envMap) {
            const HalVec3* centre = g_d3dEnvCentre;
            HalVec3 d = {c->x - centre->x, c->y - centre->y, c->z - centre->z};
            hal_VecNormalize(&d);
            c->u = g_d3dEnvScale * d.x;
            c->v = g_d3dEnvScale * d.y;
        } else {
            c->u = uv[i][0];
            c->v = uv[i][1];
        }
    }
}

// ---- 2D rectangles (d3d_DrawRect2D, including its wrong u0/v0 for rectangles past the left or top edge) ----

static void DrawRect(const u8* rgba, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, f32 z,
                     f32 rhw)
{
    const f32 w = g_halWidth, h = g_halViewHeight, top = g_halTopBorder;
    if (x0 < 0.0f) {
        if (x1 < 0.0f)
            return;
        u0 = (1.0f - x1 / (x1 - x0)) * (u1 - u0) + u0;
        x0 = 0.0f;
    } else if (!(x1 <= w)) {
        if (!(x0 <= w))
            return;
        u1 = (w - x0) * (u1 - u0) / (x1 - x0) + u0;
        x1 = w;
    }
    if (y0 < 0.0f) {
        if (y1 < 0.0f)
            return;
        v0 = (1.0f - y1 / (y1 - y0)) * (v1 - v0) + v0;
        y0 = 0.0f;
    } else if (!(y1 <= h)) {
        if (!(y0 <= h))
            return;
        v1 = (h - y0) * (v1 - v0) / (y1 - y0) + v0;
        y1 = h;
    }
    D3DTLVert q[4];
    memset(q, 0, sizeof q);
    for (int i = 0; i < 4; i++) {
        const int right = i == 1 || i == 2, low = i >= 2;
        q[i].x = right ? x1 : x0;
        q[i].y = top + (low ? y1 : y0);
        q[i].z = z;
        q[i].rhw = rhw;
        q[i].color = (u32)rgba[3] << 24 | (u32)rgba[0] << 16 | (u32)rgba[1] << 8 | rgba[2];
        q[i].tu = (g.uv.uBias + (right ? u1 : u0)) * g.uv.uScale;
        q[i].tv = (g.uv.vBias + (low ? v1 : v0)) * g.uv.vScale;
    }
    DrawFan(q, 4);
}

// A sprite at each vertex of a heightmap (HeightmapSprites of d3d_exec.c), 32 vertices per row.
static void HeightmapSprites(const u8* p)
{
    const f32* f = (const f32*)p;
    const u8* data = *(const u8* const*)(p + 4);
    const u8* hm = *(const u8* const*)(p + 0x2c);
    const f32 v1 = 1.0f / f[5] + 1.0f, u1 = 1.0f / f[4] + 1.0f;
    for (u32 row = 0; row < *(const u32*)(p + 8); row++) {
        Transform(data, 32, 0);
        for (u32 i = 0; i < 32; i++, data += 8) {
            Project(&s_verts[i]);
            if (!(*(const u32*)(p + 0x28) & (1u << i)) || s_verts[i].code)
                continue;
            const D3DTLVert* tl = &s_verts[i].tl;
            const u8* col = *(u8* const*)(hm + 0x14) + (data[7] >> 2) * 4;
            const u16* size = *(const u16* const*)(hm + 0x18) + (data[6] >> 2) * 2;
            u8 rgba[4];
            for (int k = 0; k < 4; k++)
                rgba[k] = (u8)((col[k] * p[0x0c + k]) >> 8);
            f32 sx = f[6] * f[4] * 0.5f * (f32)size[0] * (1.0f / 65536.0f);
            f32 sy = f[7] * f[5] * 0.5f * (f32)size[1] * (1.0f / 65536.0f);
            sx = !(sx >= 1.0f) ? 1.0f : sx > f[8] ? f[8] : sx;
            sy = !(sy >= 1.0f) ? 1.0f : sy > f[9] ? f[9] : sy;
            DrawRect(rgba, tl->x - sx, tl->y - sy, tl->x + sx, tl->y + sy, 0.0f, 0.0f, u1, v1, tl->z, tl->rhw);
        }
    }
}

// ---- states (d3d_exec.c) ----

static void SetRenderMode(const u8* cmd)
{
    const u16 flags = *(const u16*)(cmd + 2);
    const f32* f = (const f32*)(cmd + 4);
    g.fixedDepth = (flags & 2) != 0;
    if (g.fixedDepth) {
        if (f[0] < 0.0f) {
            g.fixedZ = 0.0f;
            g.fixedRhw = 1.0f;
        } else {
            g.fixedZ = f[0];
            g.fixedRhw = f[1] / f[2] * g.zNear;
            if (g.fixedRhw < g.zNear / g.zFar)
                g.fixedRhw = g.zNear / g.zFar;
        }
    }
    g.linear = !(flags & 1);
    g.fogOn = (flags & 4) != 0;
}

static void SetTexture(u16 idx)
{
    g.texture = g_halMaterials[idx].texture;
    g.textured = modern_TexInfo(g.texture, &g.texFlags, &g.uv);
    g.envMap = g.texFlags >> 6 & 1;
    g.alphaTest = g.textured && (g.texFlags & 0x40000000);
}

// 0 texture only, 1 colours multiplied, 2 alpha too
static void SetTexEnv(const u8* cmd)
{
    const int keyed = (g.texFlags & 0x40000000) != 0;
    switch (cmd[1]) {
    case 0:
        g.colorSource = 1;
        if (keyed || cmd[2])
            g.alphaSource = 1;
        break;
    case 1:
        g.colorSource = 2;
        if (keyed)
            g.alphaSource = 1;
        else if (cmd[2])
            g.alphaSource = (g.texFlags & 0xac000000) ? 2 : 0;
        break;
    case 2:
        g.colorSource = g.alphaSource = 2;
        break;
    }
}

typedef struct DLViewport { u32 op; s16 x0, y0, x1, y1; f32 zNear, zFar; } DLViewport;

static void SetViewport(DLViewport* cmd)
{
    if (cmd->x0 < 0 || cmd->y0 < 0 || (u16)cmd->x1 >= g_halWidth || (u16)cmd->y1 >= g_halModeHeight ||
        (u16)cmd->x0 > (u16)cmd->x1 || (u16)cmd->y0 > (u16)cmd->y1) {
        cmd->x0 = cmd->y0 = 0;
        cmd->x1 = (s16)(g_halWidth - 1);
        cmd->y1 = (s16)(g_halModeHeight - 1);
    }
    g.zNear = cmd->zNear;
    g.zFar = cmd->zFar;
    const s32 x = menuScale_X(cmd->x0), y = menuScale_Y(cmd->y0);
    g.viewport[0] = (u16)x;
    g.viewport[1] = (u16)y;
    g.viewport[2] = (u16)(menuScale_X(cmd->x1 + 1) - x);
    g.viewport[3] = (u16)(menuScale_Y(cmd->y1 + 1) - y);
    g.fogStartZ = (g.fogStart - g.zNear) / (g.zFar - g.zNear);
    g.fogEndZ = (g.fogEnd - g.zNear) / (g.zFar - g.zNear);
    g.fogScale = 255.0f / (g.fogEndZ - g.fogStartZ);
}

static void BeginView(void)
{
    light_InitPool();
    LightsChanged();
    s_rtView = s_lightMode >= MODERN_LIGHT_RAYTRACED;
    s_needView = s_rtView || s_frameAo || s_frameFog;
    s_viewGroup = -1;
    s_viewHasSun = 0;
    s_viewReach = s_viewDark = 0.0f;
    memset(s_viewLens, 0, sizeof s_viewLens);
    s_viewHasCamera = s_viewOrdinal < s_cameraCount && s_viewOrdinal < RT_CAMERAS;
    if (s_viewHasCamera)
        memcpy(s_viewLens, &s_cameras[s_viewOrdinal], sizeof(HalMatrix));
    if (s_viewHasCamera && s_cameraHasSun[s_viewOrdinal]) {   // a sun of our own (modern_RtNoteSun), in view space
        const f32* w = s_cameraSun[s_viewOrdinal];
        f32 d[3];
        for (int k = 0; k < 3; k++)
            d[k] = s_viewLens[k * 3] * w[0] + s_viewLens[k * 3 + 1] * w[1] + s_viewLens[k * 3 + 2] * w[2];
        const f32 len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 0.0f) {
            for (int k = 0; k < 3; k++)
                s_viewSun[k] = -d[k] / len;
            s_viewHasSun = 1;
            s_viewReach = s_cameraReach[s_viewOrdinal];
            s_viewDark = s_cameraDark[s_viewOrdinal];
        }
    }
    s_viewOrdinal++;
    g.lighting = 0;
    const s32 top = g_halTopBorder, bottom = g_halModeHeight - g_halViewHeight - top;
    if (top)
        Fill(0, 0, menuScale_X(g_halWidth), menuScale_Y(top + 1), 0, 1, 0, 1);
    if (bottom)
        Fill(0, menuScale_Y(g_halModeHeight - bottom - 1), menuScale_X(g_halWidth), menuScale_Y(g_halModeHeight), 0, 1, 0, 1);
    g.zTest = g.zWrite = 1;
}

void modern_SetFogColor(u8 r, u8 gr, u8 b)
{
    g.fogColor = r | (u32)gr << 8 | (u32)b << 16;
}

void modern_SetFogRange(f32 start, f32 density)
{
    g.fogStart = start;
    g.fogEnd = 32.0f / density + start;
}

void modern_ResetState(void)
{
    const u32 color = g.fogColor;
    const f32 start = g.fogStart, end = g.fogEnd;
    memset(&g, 0, sizeof g);
    g.fogColor = color;
    g.fogStart = start;
    g.fogEnd = end;
    g.zTest = g.zWrite = 1;
    g.cull = CULL_CCW;
    g.colorSource = 2;
    g.alphaSource = 1;
    g.texture = UINT16_MAX;
    g.fixedRhw = 1.0f;
    g.zNear = 1.0f;
    g.zFar = 2.0f;
    g.viewport[2] = (u16)menuScale_Width();
    g.viewport[3] = (u16)menuScale_Height();
}

void modern_ScaleView(s32 oldW, s32 oldH)
{
    const s32 now[2] = {menuScale_Width(), menuScale_Height()}, old[2] = {oldW, oldH};
    for (int i = 0; i < 4; i++)
        if (old[i & 1] > 0)
            g.viewport[i] = (u16)((s32)g.viewport[i] * now[i & 1] / old[i & 1]);
}

int modern_AllocVerts(void)
{
    s_verts = calloc(MAX_VERTS, sizeof *s_verts);
    return s_verts != NULL;
}

void modern_RtNoteCamera(const HalMatrix* camera)
{
    if (!camera) {   // the frame list is done with, drawn or not
        s_cameraCount = 0;
        s_noCastObjectCount = s_noCastMatrixCount = 0;
        return;
    }
    if (s_cameraCount < RT_CAMERAS) {
        s_cameras[s_cameraCount] = *camera;
        s_cameraHasSun[s_cameraCount] = s_haveNextSun;
        memcpy(s_cameraSun[s_cameraCount], s_nextSun, sizeof s_nextSun);
        s_cameraReach[s_cameraCount] = s_haveNextSun ? s_nextReach : 0.0f;
        s_cameraDark[s_cameraCount] = s_haveNextSun ? s_nextDark : 0.0f;
    }
    s_haveNextSun = 0;
    s_cameraCount++;
}

void modern_RtNoCast(const void* object)
{
    if (s_noCastObjectCount < RT_NO_CAST)
        s_noCastObjects[s_noCastObjectCount++] = object;
}

int modern_RtIsNoCast(const void* object)
{
    for (u32 i = 0; i < s_noCastObjectCount; i++)
        if (s_noCastObjects[i] == object)
            return 1;
    return 0;
}

void modern_RtNoCastMatrix(const void* modelView)
{
    if (s_noCastMatrixCount < RT_NO_CAST_MATRICES)
        s_noCastMatrices[s_noCastMatrixCount++] = modelView;
}

void modern_RtNoteSun(const f32 along[3], f32 reach, f32 dark)
{
    memcpy(s_nextSun, along, sizeof s_nextSun);
    s_nextReach = reach;
    s_nextDark = dark;
    s_haveNextSun = 1;
}

int modern_RtShadows(void)
{
    return s_verts && g_modernOptions.lighting >= MODERN_LIGHT_RAYTRACED;   // s_verts: the modern renderer is in use
}

void modern_FreeVerts(void)
{
    modern_RtFree();
    free(s_lightRows);
    s_lightRows = NULL;
    free(s_verts);
    free(s_out);
    free(s_draws);
    s_verts = NULL;
    s_out = NULL;
    s_draws = NULL;
    s_outMax = s_drawMax = 0;
}

// The list. Commands and sizes: hal/hal.h. Runs on the game thread; modern_Submit hands the result to the render thread.
// RE_RT_STATS=1: once a second, what the ray-traced shadows cost (the frames' means): triangles and nodes, the game
// thread's time gathering the frame and making the hierarchy, the texels sent, and the GPU's time (modern_dev.c).
volatile f32 modern_gpuMs, modern_frameMs;   // modern_dev.c, the last frame's
u32 modern_RtTriCount(void);   // modern_rt.c
void re_Log(const char* fmt, ...);
static int RtStatsOn(void)
{
    static int on = -1;
    if (on < 0)
        on = getenv("RE_RT_STATS") != NULL;
    return on;
}
static double StatsNow(void)
{
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}
static struct { double gather, build, submit, gpu, frame, tris, texels; u32 frames; double since; } s_stats;
static void RtStatsFrame(double gather, double build, double submit, u32 tris, u32 texels)
{
    s_stats.gather += gather;
    s_stats.build += build;
    s_stats.submit += submit;
    s_stats.tris += tris;
    s_stats.texels += texels;
    s_stats.gpu += modern_gpuMs;
    s_stats.frame += modern_frameMs;
    s_stats.frames++;
    const double now = StatsNow();
    if (s_stats.since == 0.0)
        s_stats.since = now;
    if (now - s_stats.since < 1000.0)
        return;
    const double n = s_stats.frames;
    re_Log("rt stats: %.0f fps, tris %.0f, upload %.1f MB | ms: gather %.2f, build %.2f, submit %.2f, gpu %.2f, "
           "render thread frame %.2f\n", n * 1000.0 / (now - s_stats.since), s_stats.tris / n,
           s_stats.texels / n * 16.0 / 1048576.0, s_stats.gather / n, s_stats.build / n, s_stats.submit / n,
           s_stats.gpu / n, s_stats.frame / n);
    memset(&s_stats, 0, sizeof s_stats);
    s_stats.since = now;
}

// A directional light of the view or, if that has none, of an object is the sun of the view's shadows.
static void NoteSun(const HalLight* l, u8 viewLight)
{
    const f32 d[3] = {l->dir.x, l->dir.y, l->dir.z};
    const f32 len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len <= 0.0f)
        return;
    const f32 toSun[3] = {d[0] / len, d[1] / len, d[2] / len};
    if (viewLight && !s_viewHasSun && s_viewGroup == -1) {   // before the view's polygons
        memcpy(s_viewSun, toSun, sizeof s_viewSun);
        s_viewHasSun = 1;
        return;
    }
    if (s_viewGroup == -1 && !s_viewHasSun)
        RtGroup();
    if (s_viewGroup >= 0 && !modern_RtHasSun(s_viewGroup))
        modern_RtSetSun(s_viewGroup, toSun);
}

#define U16(o) (*(const u16*)(p + (o)))
#define U32(o) (*(const u32*)(p + (o)))
#define PTR(o) (*(void**)(p + (o)))

u8 modern_RenderFrame(u8* dl)
{
    const double statsStart = RtStatsOn() ? StatsNow() : 0.0;
    struct { u8* ret; HalDLBlock* block; } stack[MAX_CALL_DEPTH];
    u32 depth = 0;
    HalDLBlock* block = hal_DLBlockFromData(dl);
    u8* p = dl;

    hal_TimerStartRender();
    s_outCount = s_drawCount = 0;
    s_lightMode = g_modernOptions.lighting;
    s_lightRowCount = 0;
    s_rowVersion = s_lightVersion - 1;
    s_polyRow = -1;
    s_rtView = 0;
    s_frameAo = g_modernOptions.ao < MODERN_AOS ? g_modernOptions.ao : 0;
    s_frameFog = g_modernOptions.fog;
    g_d3dForceUnlit = 0;
    g_d3dNoViewLights = 0;
    u32 age = 0;
    s_needView = s_frameAo || s_frameFog;
    s_lensArea = 0;
    memset(s_lens, 0, sizeof s_lens);
    s_viewOrdinal = 0;
    s_lastGroup = -1;
    s_lastHasSun = 0;
    s_modelView = NULL;
    modern_RtBegin();
    for (;;) {
        switch (p[0]) {
        case 0xff:                              // continue in the next block
            block = block->next;
            p = block->data;
            break;
        case 0x00:                              // return
            if (depth == 0)
                goto done;
            depth--;
            p = stack[depth].ret;
            block = stack[depth].block;
            break;
        case 0x02:                              // call
            if (depth == MAX_CALL_DEPTH)
                goto done;
            stack[depth].ret = p + 8;
            stack[depth++].block = block;
            [[fallthrough]];
        case 0x01:                              // jump
            p = PTR(4);
            block = hal_DLBlockFromData(p);
            break;
        case 0x03:                              // clear {target, depth, -, R, G, B, A}
            Fill(0, 0, menuScale_Width(), menuScale_Height(),
                 (u32)p[7] << 24 | (u32)p[4] << 16 | (u32)p[5] << 8 | p[6], p[1] != 0, p[2] != 0, 0);
            p += 8;
            break;
        case 0x04:
            SetViewport((DLViewport*)p);
            p += 0x14;
            break;
        case 0x05:                              // model view matrix
            s_modelView = PTR(4);
            s_object = (s_object + 1) & 0xffffff;   // exact in a float
            s_objectNoCast = 0;
            for (u32 i = 0; i < s_noCastMatrixCount; i++)
                if (s_noCastMatrices[i] == s_modelView)
                    s_objectNoCast = 1;
            hal_Mtx44MulMtx(s_projection, s_modelView, &s_clipMatrix);
            p += 8;
            break;
        case 0x06:
            s_projection = PTR(4);
            s_viewLens[12] = s_projection->m[0];
            s_viewLens[13] = s_projection->m[5];
            p += 8;
            break;
        case 0x07:
            SetRenderMode(p);
            p += 0x14;
            break;
        case 0x08:                              // sort pass: only sets a flag nothing reads
            p += 4;
            break;
        case 0x09:
            g.zTest = p[2] != 0;
            g.zWrite = p[1] != 0;
            p += 4;
            break;
        case 0x0a:                              // no texture
            g.textured = g.alphaTest = 0;
            p += 4;
            break;
        case 0x0b:                              // vertices
            Transform(PTR(4), U32(0x0c), p[1]);
            if (g.lighting)
                light_SetVertexArrays(PTR(4), PTR(0x0c), p[1], PTR(8), p[2]);
            s_polyRow = -1;
            p += 0x14;
            break;
        case 0x0c: {                            // screen transform
            const f32* f = (const f32*)(p + 4);
            g.screenX = f[0];
            g.screenY = f[1];
            g.halfW = f[2] * 0.5f;
            g.halfH = f[3] * 0.5f;
            memcpy(s_viewLens + 12 + 2, f, 4 * sizeof *f);
            p += 0x14;
            break;
        }
        case 0x0d:
            g.cull = p[1] ? CULL_CW : CULL_NONE;
            p += 4;
            break;
        case 0x0e: {
            const u32 mode = g_d3dBlendAlways ? BLEND_ALPHA : p[1];
            if (mode <= BLEND_ADD)
                g.blend = (u8)mode;
            p += 4;
            break;
        }
        case 0x0f:
            SetTexture(U16(2));
            p += 4;
            break;
        case 0x10:
            SetTexEnv(p);
            p += 4;
            break;
        case 0x11:
            BeginView();
            p += 4;
            break;
        case 0x20:
        case 0x22: {                            // the original reads the shorter command as the long one, too
            const D3DCmdTriG* t = (const D3DCmdTriG*)p;
            SetVertexColors(t->v, t->n, t->rgba, t->flags);
            DrawPoly(t->v, 3, 0, 1);
            p += p[0] == 0x20 ? 0x20 : 0x14;
            break;
        }
        case 0x21: {
            const D3DCmdTriGT* t = (const D3DCmdTriGT*)p;
            SetVertexColors(t->tri.v, t->tri.n, t->tri.rgba, t->tri.flags);
            SetUV(t->tri.v, t->uv, 3, t->tri.flags);
            DrawPoly(t->tri.v, 3, 1, 1);
            p += 0x38;
            break;
        }
        case 0x23: {
            const D3DCmdTriFT* t = (const D3DCmdTriFT*)p;
            SetFlatColor(&t->rgba, t->flags, t->v, &t->n);
            SetUV(t->v, t->uv, 3, t->flags);
            DrawPoly(t->v, 3, 1, 0);
            p += 0x2c;
            break;
        }
        case 0x30: {
            const D3DCmdQuadG* q = (const D3DCmdQuadG*)p;
            SetVertexColors(q->v, q->n, q->rgba, q->flags);
            DrawQuad(q->v, 0, 1);
            p += 0x28;
            break;
        }
        case 0x31: {
            const D3DCmdQuadGT* q = (const D3DCmdQuadGT*)p;
            SetVertexColors(q->quad.v, q->quad.n, q->quad.rgba, q->quad.flags);
            SetUV(q->quad.v, q->uv, 4, q->quad.flags);
            DrawQuad(q->quad.v, 1, 1);
            p += 0x48;
            break;
        }
        case 0x32: {
            const D3DCmdQuadF* q = (const D3DCmdQuadF*)p;
            SetFlatColor(&q->rgba, q->flags, q->v, &q->n);
            DrawQuad(q->v, 0, 0);
            p += 0x14;
            break;
        }
        case 0x33: {
            const D3DCmdQuadFT* q = (const D3DCmdQuadFT*)p;
            SetFlatColor(&q->quad.rgba, q->quad.flags, q->quad.v, &q->quad.n);
            SetUV(q->quad.v, q->uv, 4, q->quad.flags);
            DrawQuad(q->quad.v, 1, 0);
            p += 0x34;
            break;
        }
        case 0x40: {
            const f32* f = (const f32*)(p + 4);
            DrawRect(p + 0x24, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], g.fixedZ, g.fixedRhw);
            p += 0x28;
            break;
        }
        case 0x50:
            light_Add((const HalLight*)(p + 4), p[1]);
            LightsChanged();
            if (s_rtView && ((const HalLight*)(p + 4))->type == 1)
                NoteSun((const HalLight*)(p + 4), p[1]);
            p += 0x48;
            break;
        case 0x51:
            light_FreeObjectLights();
            LightsChanged();
            p += 4;
            break;
        case 0x52:
            g.lighting = p[1];
            if (p[1])
                light_TransformAll();
            LightsChanged();
            p += 4;
            break;
        case 0x53:
            light_SetMatrix((const HalMatrix*)PTR(4));
            p += 8;
            break;
        case 0x60:
            HeightmapSprites(p);
            p += 0x30;
            break;
        case 0x61:
            d3d_UpdateParticles(p, &age);
            p += 0x20;
            break;
        case 0x62:
            memcpy(g_d3dModulate, p + 4, 4);
            p += 8;
            break;
        case 0x63:
            g_d3dRespawnBox = PTR(4);
            p += 8;
            break;
        case 0x64:
            g_d3dVelocityA = PTR(4);
            p += 8;
            break;
        case 0x65:
            g_d3dVelocityB = PTR(4);
            p += 8;
            break;
        case 0x66:
            g_d3dUnk59e848 = U32(4);
            p += 8;
            break;
        case 0x67:
            g_d3dForceUnlit = p[1];
            p += 4;
            break;
        case 0x68:
            g_d3dNoViewLights = p[1];
            LightsChanged();
            p += 4;
            break;
        case 0x69:
            g_d3dWrapBox = PTR(4);
            p += 8;
            break;
        case 0x70:
            g_d3dBlendAlways = p[4];
            p += 8;
            break;
        default:                                // the original hangs
            re_Log("modern: unknown display list command %02x\n", p[0]);
            goto done;
        }
    }
done:;
    const double statsGathered = RtStatsOn() ? StatsNow() : 0.0;
    ModernRt rt = {0};
    if (!s_rtView || !modern_RtBuild(&rt, s_lightMode == MODERN_LIGHT_DYNAMIC))
        rt.texels = NULL;
    const double statsBuilt = RtStatsOn() ? StatsNow() : 0.0;
    rt.sunGroup = -1;
    if (rt.texels && s_lightMode == MODERN_LIGHT_DYNAMIC)
        modern_RtSunMap(&rt);
    rt.ao = s_lens[0] != 0.0f ? s_frameAo : MODERN_AO_OFF;
    memcpy(rt.lens, s_lens, sizeof rt.lens);
    modern_Submit(s_out, s_outCount, s_draws, s_drawCount, s_lightRows, s_lightRowCount, s_lightMode, &rt);
    if (RtStatsOn())
        RtStatsFrame(statsGathered - statsStart, statsBuilt - statsGathered, StatsNow() - statsBuilt,
                     modern_RtTriCount(), rt.texels ? rt.texelCount : 0);
    hal_TimerStopRender();
    return 1;
}
#endif
