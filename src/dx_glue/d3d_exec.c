// Direct3D 7 back end: runs a finished display list in one scene. Also the viewport, clear and projection helpers of the
// list's opcodes.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include <string.h>
#include "re/hook.h"
#include "hal/hal.h"
#include "dx_glue/d3d.h"

RE_FUNC(0x004DCB40, s32, __cdecl, Random_Next, (void));

#define g_halWidth       RE_GLOBAL(0x005F54C0, s16)
#define g_halModeHeight  RE_GLOBAL(0x005F54C6, s16)
#define g_halMaterials   RE_ARRAY(0x00604D00, HalMaterial)           // [0x800]

RE_VAR(0x0053A4FC, const HalMatrix44*, g_d3dProjection);   // DLOP_PROJECTION
RE_VAR_DEF(0x0053A4FC, 4, const HalMatrix44*, g_d3dProjection);
#define g_d3dClipMatrix     RE_ARRAY(0x0053A888, f32)
RE_VAR(0x0059E840, const s16*, g_d3dRespawnBox);           // DLOP_RESPAWN_BOX: x, y, z masks, then offsets
RE_VAR(0x0059E844, const s16*, g_d3dWrapBox);           // DLOP_WRAP_BOX: x, y, z minima, then sizes
RE_VAR(0x0059E84C, const s16*, g_d3dVelocityA);           // DLOP_VELOCITY_A: 4 s16 per entry
RE_VAR(0x0059E850, const s16*, g_d3dVelocityB);           // DLOP_VELOCITY_B
#define g_d3dForceUnlit  RE_GLOBAL(0x0059E854, u8)
#define g_d3dNoViewLights RE_GLOBAL(0x0059E855, u8)
#define g_d3dEnvMap      RE_GLOBAL(0x0059E856, u8)
#define g_d3dBlendAlways RE_GLOBAL(0x0059E860, u8)                   // DLOP_BLEND_ALWAYS: blend whatever DLOP_BLEND says

#define CLIP_VERTS ((D3DClipVert*)g_d3d.clipVerts)
#define TL_VERTS   ((D3DTLVert*)g_d3d.tlVerts)

enum { MAX_CALL_DEPTH = 8 };

#define U16(o) (*(const u16*)(p + (o)))
#define U32(o) (*(const u32*)(p + (o)))
#define F32(o) (*(const f32*)(p + (o)))
#define PTR    (((const DLCmdPointer*)p)->ptr)

// A projection that only maps z to w for the device's own clipping and fog: the vertices arrive transformed. Returns
// the last HRESULT, or 1 if farV is not above nearV.
s32 __thiscall d3d_SetProjection(IDirect3DDevice7* device, f32 nearV, f32 farV)
{
    D3DMATRIX world = {0}, view = {0}, proj = {0};
    world._11 = world._22 = world._33 = world._44 = 1.0f;
    view._11 = view._22 = view._33 = view._44 = 1.0f;
    proj._11 = proj._22 = proj._33 = proj._44 = 1.0f;
    if (!(farV > nearV))
        return 1;
    HRESULT hr = device->lpVtbl->SetTransform(device, D3DTRANSFORMSTATE_WORLD, &world);
    if (hr != 0)
        return hr;
    hr = device->lpVtbl->SetTransform(device, D3DTRANSFORMSTATE_VIEW, &view);
    if (hr != 0)
        return hr;
    proj._34 = 1.0f;
    proj._44 = nearV;
    proj._33 = (x87)nearV / ((x87)farV - nearV) + (x87)1.0f;
    proj._43 = 0.0f;
    return device->lpVtbl->SetTransform(device, D3DTRANSFORMSTATE_PROJECTION, &proj);
}
RE_HOOK(0x00419B20, d3d_SetProjection);

u8 d3d_IsRenderReady(void)
{
    return 1;
}
RE_HOOK(0x00419E20, d3d_IsRenderReady);

void __fastcall d3d_DrawFrameDL(u8* dl)
{
    d3d_ExecuteDL(dl);
}
RE_HOOK(0x00419E90, d3d_DrawFrameDL);

// DLOP_VIEWPORT: viewport rectangle (inclusive) and depth range. A rectangle outside the screen is replaced by the whole
// screen, in the command itself.
void __fastcall d3d_SetViewport(u8* p)
{
    u16* r = (u16*)(p + 4);                     // x0, y0, x1, y1
    if ((s16)r[0] < 0 || (s16)r[1] < 0 || r[2] >= g_halWidth || r[3] >= g_halModeHeight || r[0] > r[2] || r[1] > r[3]) {
        r[1] = 0;
        r[0] = 0;
        r[2] = (u16)(g_halWidth - 1);
        r[3] = (u16)(g_halModeHeight - 1);
    }
    *(u32*)&g_d3d.zNear = U32(0x0c);
    *(u32*)&g_d3d.zFar = U32(0x10);
    D3DVIEWPORT7 vp;
    vp.dwX = r[0];
    vp.dwY = r[1];
    vp.dwWidth = r[2] - r[0] + 1;
    vp.dwHeight = r[3] - r[1] + 1;
    vp.dvMinZ = 0.0f;
    vp.dvMaxZ = 1.0f;
    g_d3d.device->lpVtbl->SetViewport(g_d3d.device, &vp);
    d3d_SetProjection(g_d3d.device, 1.0f, (x87)g_d3d.zFar / g_d3d.zNear);
}
RE_HOOK(0x0041D840, d3d_SetViewport);

// Clear a screen rectangle (inclusive) to black, outside the current viewport.
void __fastcall d3d_ClearBorders(u16 x0, u16 y0, u16 x1, u16 y1)
{
    D3DVIEWPORT7 old;
    g_d3d.device->lpVtbl->GetViewport(g_d3d.device, &old);
    D3DVIEWPORT7 full = old;
    full.dwX = 0;
    full.dwY = 0;
    full.dwWidth = g_d3d.width;
    full.dwHeight = g_d3d.modeHeight;
    g_d3d.device->lpVtbl->SetViewport(g_d3d.device, &full);
    D3DRECT rect;
    rect.x1 = x0;
    rect.y1 = y0;
    rect.x2 = x1 + 1;
    rect.y2 = y1 + 1;
    g_d3d.device->lpVtbl->Clear(g_d3d.device, 1, &rect, D3DCLEAR_TARGET, 0, 1.0f, 0);
    g_d3d.device->lpVtbl->SetViewport(g_d3d.device, &old);
}
RE_HOOK(0x0041D980, d3d_ClearBorders);

// DLOP_CLEAR: {1: target, 2: depth, 3: -, then R, G, B, A}
void __fastcall d3d_Clear(const u8* p)
{
    D3DRECT rect;
    rect.x1 = 0;
    rect.y1 = 0;
    rect.x2 = g_d3d.width;
    rect.y2 = g_d3d.modeHeight;
    u32 flags = p[1] != 0;
    if (p[2] != 0 && g_d3d.useZBuffer)
        flags |= D3DCLEAR_ZBUFFER;
    u32 colour = ((u32)p[7] << 24) | ((u32)p[4] << 16) | ((u32)p[5] << 8) | p[6];
    g_d3d.device->lpVtbl->Clear(g_d3d.device, 1, &rect, flags, colour, 1.0f, 0);
}
RE_HOOK(0x0041DA70, d3d_Clear);

static inline void SetRS(u32 state, u32 value)
{
    g_d3d.device->lpVtbl->SetRenderState(g_d3d.device, state, value);
}

static inline void SetTSS(u32 type, u32 value)
{
    g_d3d.device->lpVtbl->SetTextureStageState(g_d3d.device, 0, type, value);
}

// DLOP_RENDER_MODE: fixed depth, filtering, fog and alpha test.
static inline void RenderMode(const u8* p)
{
    if (p[2] & DLRM_FIXED_DEPTH) {
        f32 z = F32(4);
        if (!(z >= 0.0f)) {
            g_d3d.fixedZ = 0.0f;
            g_d3d.fixedRhw = 1.0f;
        } else {
            g_d3d.fixedZ = z;
            g_d3d.fixedRhw = (x87)F32(8) / F32(0x0c) * g_d3d.zNear;
            x87 least = (x87)g_d3d.zNear / g_d3d.zFar;
            if (!(g_d3d.fixedRhw >= least))
                g_d3d.fixedRhw = least;
        }
        g_d3d.flags |= D3D_FLAG_FIXED_DEPTH;
    } else {
        g_d3d.flags &= ~(u32)D3D_FLAG_FIXED_DEPTH;
    }
    u8 linear = !(p[2] & DLRM_POINT);
    u32 filter = linear + 1;
    SetTSS(D3DTSS_MAGFILTER, filter);
    SetTSS(D3DTSS_MINFILTER, filter);
    if (linear)
        g_d3d.flags |= D3D_FLAG_LINEAR;
    else
        g_d3d.flags &= ~(u32)D3D_FLAG_LINEAR;
    if (p[2] & DLRM_FOG) {
        g_d3d.flags |= D3D_FLAG_FOG;
        SetRS(D3DRENDERSTATE_FOGENABLE, 1);
    } else {
        g_d3d.flags &= ~(u32)D3D_FLAG_FOG;
        SetRS(D3DRENDERSTATE_FOGENABLE, 0);
    }
    if (p[1] == 0)
        SetRS(D3DRENDERSTATE_DITHERENABLE, 0);
    else if (p[1] <= 3)
        SetRS(D3DRENDERSTATE_DITHERENABLE, 1);
}

// DLOP_TEXTURE: the material's texture with its addressing, filtering and transparency.
static inline void SetTexture(const u8* p)
{
    u16 index = U16(2);
    D3DTexRecord* tex = g_d3dTextures[g_halMaterials[index].texture];
    g_d3d.texture = tex;
    g_d3dEnvMap = (tex->flags >> 6) & 1;        // HALTEXF_ENVMAP
    if (g_d3d.device->lpVtbl->SetTexture(g_d3d.device, 0, tex->surface) != 0)
        return;

    u32 flags = g_d3d.texture->flags;
    if (!(((const D3DDEVICEDESC7*)g_d3d.caps)->dpcTriCaps.dwTextureAddressCaps & D3DPTADDRESSCAPS_INDEPENDENTUV)) {
        SetTSS(D3DTSS_ADDRESS, (flags & (HALTEXF_WRAP_U | HALTEXF_WRAP_V)) ? 1 : 3);
    } else {
        SetTSS(D3DTSS_ADDRESSU, (flags & HALTEXF_WRAP_U) ? 1 : 3);
        flags = g_d3d.texture->flags;
        SetTSS(D3DTSS_ADDRESSV, (flags & HALTEXF_WRAP_V) ? 1 : 3);
    }
    if (g_d3d.texture->flags & HALTEXF_COLOURKEY) {
        if (g_d3d.useAlphaTest) {
            SetRS(D3DRENDERSTATE_ALPHAFUNC, D3DCMP_GREATER);
            SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 1);
        } else {
            d3d_AlphaBlendOn();
            g_d3d.flags |= D3D_FLAG_KEY_BLEND;
        }
    } else if (g_d3d.useAlphaTest) {
        SetRS(D3DRENDERSTATE_ALPHAFUNC, D3DCMP_ALWAYS);
        SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 0);
    } else {
        d3d_AlphaBlendOff();
        g_d3d.flags &= ~(u32)D3D_FLAG_KEY_BLEND;
    }
    tex = g_d3d.texture;
    if (tex->mipCount == 1)
        SetTSS(D3DTSS_MIPFILTER, 1);
    else
        SetTSS(D3DTSS_MIPFILTER, (g_d3d.trilinear != 0) + 2);
    tex = g_d3d.texture;
    int v = (g_d3d.flags & D3D_FLAG_LINEAR) ? 1 : 0;       // the second set of scales and offsets for linear filtering
    memcpy(&g_d3d.uOffset, &tex->uOffset[v], 4);
    memcpy(&g_d3d.vOffset, &tex->vOffset[v], 4);
    memcpy(&g_d3d.uScale, &tex->uScale[v], 4);
    memcpy(&g_d3d.vScale, &tex->vScale[v], 4);
    g_d3d.material = &g_halMaterials[index];
}

// DLOP_TEXENV: how texture and vertex colour combine. 0 texture only, 1 modulate colour, 2 modulate both.
static inline void TextureEnv(const u8* p)
{
    switch (p[1]) {
    case 0:
        SetTSS(D3DTSS_COLORARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        if ((g_d3d.texture->flags & HALTEXF_COLOURKEY) || p[2]) {
            SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            SetTSS(D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        }
        break;
    case 1: {
        SetTSS(D3DTSS_COLORARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        SetTSS(D3DTSS_COLOROP, D3DTOP_MODULATE);
        u32 flags = g_d3d.texture->flags;
        if (flags & HALTEXF_COLOURKEY) {
            SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            SetTSS(D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        } else if (p[2]) {
            if (flags & HALTEXF_TRANSLUCENT) {
                SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
                SetTSS(D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
                SetTSS(D3DTSS_ALPHAOP, D3DTOP_MODULATE);
            } else {
                SetTSS(D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
                SetTSS(D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            }
        }
        break;
    }
    case 2:
        SetTSS(D3DTSS_COLORARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        SetTSS(D3DTSS_COLOROP, D3DTOP_MODULATE);
        SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
        SetTSS(D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        break;
    }
}

// DLOP_BEGIN_VIEW: state at the start of a view.
static inline void BeginView(void)
{
    light_InitPool();
    g_d3d.lightingOn = 0;
    if (g_d3d.borderTop)
        d3d_ClearBorders(0, 0, g_halWidth, g_d3d.borderTop);
    if (g_d3d.borderBottom)
        d3d_ClearBorders(0, (u16)(g_halModeHeight - g_d3d.borderBottom - 1), g_halWidth, g_halModeHeight);
    if (g_d3d.useZBuffer)
        SetRS(D3DRENDERSTATE_ZENABLE,
              (((const D3DDEVICEDESC7*)g_d3d.caps)->dpcTriCaps.dwRasterCaps & D3DPRASTERCAPS_WBUFFER) ? 2 : 1);
    d3d_SetDepthState(1, 1);
    SetRS(D3DRENDERSTATE_TEXTUREPERSPECTIVE, 1);
    SetRS(D3DRENDERSTATE_SHADEMODE, D3DSHADE_GOURAUD);
}

// DLOP_POINTS: a sprite at each vertex of a heightmap, 32 vertices per row. The sprite's colour and size come from
// the tables of the heightmap, indexed by the vertex's two last bytes.
static inline void HeightmapSprites(const DLCmdPoints* c)
{
    const HalPoint* pt = c->points;
    const HalHeightmap* hm = c->map;
    for (u32 row = 0; row < c->rows; row++) {
        d3d_TransformVertices(pt, 32, 0);
        const D3DTLVert* tl = TL_VERTS;
        const D3DClipVert* clip = CLIP_VERTS;
        for (u32 i = 0; i < 32; i++, tl++, clip++, pt++) {
            if (!(c->enabled & (1u << i)) || clip->code != 0)
                continue;
            u32 sizeIndex = pt->size >> 2;
            const u8* col = hm->colours[pt->colour >> 2];
            u8 rgba[4];
            for (int k = 0; k < 4; k++)
                rgba[k] = (u8)((col[k] * c->rgba[k]) >> 8);
            const u16* size = hm->sizes[sizeIndex];
            f32 sx = (x87)c->width * c->texWidth * (x87)0.5f * (s32)size[0] * (x87)(1.0f / 65536.0f);
            x87 sy = (x87)c->height * c->texHeight * (x87)0.5f * (s32)size[1] * (x87)(1.0f / 65536.0f);
            if (!(sx >= 1.0f))
                sx = 1.0f;
            else if (sx > c->maxWidth)
                sx = c->maxWidth;
            if (!(sy >= 1.0f))
                sy = 1.0f;
            else if (sy > c->maxHeight)
                sy = c->maxHeight;
            f32 v1 = (x87)1.0f / c->texHeight + (x87)1.0f;
            f32 u1 = (x87)1.0f / c->texWidth + (x87)1.0f;
            f32 y1 = sy + tl->y;
            f32 x1 = (x87)sx + tl->x;
            f32 y0 = (x87)tl->y - sy;
            f32 x0 = (x87)tl->x - sx;
            d3d_DrawRect2D(rgba, 1, x0, y0, x1, y1, 0.0f, 0.0f, u1, v1, tl->z, tl->rhw);
        }
    }
}

// Draw a display list: commands {u8 opcode, ...} of fixed sizes in chained blocks, with calls up to 8 deep. Returns 0 if
// no scene could be begun. Quirk: an unknown opcode is never passed, so it hangs.
u8 __fastcall d3d_ExecuteDL(u8* dl)
{
    hal_TimerStartRender();
    if (g_d3d.device->lpVtbl->BeginScene(g_d3d.device) != 0) {
        g_d3d.device->lpVtbl->EndScene(g_d3d.device);
        return 0;
    }
    struct {
        u8* ret;
        HalDLBlock* block;
    } stack[MAX_CALL_DEPTH];
    HalDLBlock* block = hal_DLBlockFromData(dl);
    g_d3dForceUnlit = 0;
    g_d3dNoViewLights = 0;
    u8 depth = 0;
    u32 age = 0;            // the original leaves it uninitialised
    u8* p = dl;

    for (;;) {
        switch (p[0]) {
        case DLOP_END:                          // return
            if (depth == 0) {
                g_d3d.device->lpVtbl->EndScene(g_d3d.device);
                hal_TimerStopRender();
                return 1;
            }
            depth--;
            block = stack[depth].block;
            p = stack[depth].ret;
            break;
        case DLOP_CALL:
            stack[depth].block = block;
            stack[depth].ret = p + sizeof(DLCmdPointer);
            depth++;
            // fall through
        case DLOP_JUMP:
            p = (u8*)PTR;
            block = hal_DLBlockFromData(p);
            break;
        case DLOP_CLEAR:
            d3d_Clear(p);
            p += 8;
            break;
        case DLOP_VIEWPORT:
            d3d_SetViewport(p);
            d3d_ApplyFog();
            p += 0x14;
            break;
        case DLOP_LOAD_MATRIX:                  // clip matrix = projection * modelview
            hal_Mtx44MulMtx(g_d3dProjection, PTR, (HalMatrix44*)g_d3dClipMatrix);
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_PROJECTION:
            g_d3dProjection = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_RENDER_MODE:
            RenderMode(p);
            p += 0x14;
            break;
        case DLOP_SORT_PASS:
            if (p[1])
                g_d3d.flags |= D3D_FLAG_SORT_PASS;
            else
                g_d3d.flags &= ~(u32)D3D_FLAG_SORT_PASS;
            p += 4;
            break;
        case DLOP_DEPTH:
            d3d_SetDepthState(p[2], p[1]);
            p += 4;
            break;
        case DLOP_MATERIAL:
            g_d3d.device->lpVtbl->SetTexture(g_d3d.device, 0, NULL);
            if (g_d3d.useAlphaTest) {
                SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 0);
            } else {
                d3d_AlphaBlendOff();
                g_d3d.flags &= ~(u32)D3D_FLAG_KEY_BLEND;
            }
            g_d3d.material = &g_halMaterials[U16(2)];
            p += 4;
            break;
        case DLOP_VERTICES: {                   // load vertices
            const DLCmdVertices* c = (const DLCmdVertices*)p;
            d3d_TransformVertices(c->verts, c->numVerts, c->floatVerts);
            if (g_d3d.lightingOn)
                light_SetVertexArrays(c->verts, c->numVerts, c->floatVerts, c->normals, c->floatNormals);
            p += sizeof(DLCmdVertices);
            break;
        }
        case DLOP_SCREEN:
            *(u32*)&g_d3d.screenX = U32(4);
            *(u32*)&g_d3d.screenY = U32(8);
            g_d3d.halfWidth = (x87)F32(0x0c) * (x87)0.5f;
            g_d3d.halfHeight = (x87)F32(0x10) * (x87)0.5f;
            p += 0x14;
            break;
        case DLOP_CULL:
            if (p[1]) {
                SetRS(D3DRENDERSTATE_CULLMODE, D3DCULL_CW);
                g_d3d.flags |= D3D_FLAG_CULL;
            } else {
                SetRS(D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
                g_d3d.flags &= ~(u32)D3D_FLAG_CULL;
            }
            p += 4;
            break;
        case DLOP_BLEND: {                      // blending
            u32 mode = g_d3dBlendAlways ? 1 : p[1];
            if (mode == 0) {
                if (!(g_d3d.flags & D3D_FLAG_KEY_BLEND))
                    d3d_AlphaBlendOff();
            } else if (mode == 1) {
                d3d_AlphaBlendOn();
            } else if (mode == 2) {
                if (!g_d3d.noAdditive) {
                    SetRS(D3DRENDERSTATE_SRCBLEND, D3DBLEND_ONE);
                    SetRS(D3DRENDERSTATE_DESTBLEND, D3DBLEND_ONE);
                    SetRS(D3DRENDERSTATE_ALPHABLENDENABLE, 1);
                }
            }
            p += 4;
            break;
        }
        case DLOP_TEXTURE:
            SetTexture(p);
            p += 4;
            break;
        case DLOP_TEXENV:
            TextureEnv(p);
            p += 4;
            break;
        case DLOP_BEGIN_VIEW:
            BeginView();
            p += 4;
            break;
        case DLOP_TRI_G:
            d3d_OpTriG((const D3DCmdTriG*)p);
            p += 0x20;
            break;
        case DLOP_TRI_GT:
            d3d_OpTriGT((const D3DCmdTriGT*)p);
            p += 0x38;
            break;
        case DLOP_TRI_F:                        // Quirk: shorter than the command d3d_OpTriG reads
            d3d_OpTriG((const D3DCmdTriG*)p);
            p += 0x14;
            break;
        case DLOP_TRI_FT:
            d3d_OpTriFT((const D3DCmdTriFT*)p);
            p += 0x2c;
            break;
        case DLOP_QUAD_G:
            d3d_OpQuadG((const D3DCmdQuadG*)p);
            p += 0x28;
            break;
        case DLOP_QUAD_GT:
            d3d_OpQuadGT((const D3DCmdQuadGT*)p);
            p += 0x48;
            break;
        case DLOP_QUAD_F:
            d3d_OpQuadF((const D3DCmdQuadF*)p);
            p += 0x14;
            break;
        case DLOP_QUAD_FT:
            d3d_OpQuadFT((const D3DCmdQuadFT*)p);
            p += 0x34;
            break;
        case DLOP_RECT2D:
            d3d_DrawRect2D(p + 0x24, 0, F32(4), F32(8), F32(0x0c), F32(0x10), F32(0x14), F32(0x18), F32(0x1c),
                           F32(0x20), 0.0f, 0.0f);
            p += 0x28;
            break;
        case DLOP_LIGHT:
            light_Add(&((const DLCmdLight*)p)->light, ((const DLCmdLight*)p)->viewLight);
            p += sizeof(DLCmdLight);
            break;
        case DLOP_POP_LIGHTS:
            light_FreeObjectLights();
            p += 4;
            break;
        case DLOP_LIGHTING:
            g_d3d.lightingOn = p[1];
            if (p[1])
                light_TransformAll();
            p += 4;
            break;
        case DLOP_LIGHT_MATRIX:
            light_SetMatrix(PTR);
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_POINTS:
            HeightmapSprites((const DLCmdPoints*)p);
            p += sizeof(DLCmdPoints);
            break;
        case DLOP_MOVE_POINTS:
            d3d_UpdateParticles((const DLCmdMovePoints*)p, &age);
            p += sizeof(DLCmdMovePoints);
            break;
        case DLOP_MODULATE:
            *(u32*)g_d3dModulate = U32(4);
            p += 8;
            break;
        case DLOP_RESPAWN_BOX:
            g_d3dRespawnBox = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_VELOCITY_A:
            g_d3dVelocityA = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_VELOCITY_B:
            g_d3dVelocityB = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_POINT_STATE:
            g_d3dPointState = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_FORCE_UNLIT:
            g_d3dForceUnlit = p[1];
            p += 4;
            break;
        case DLOP_NO_VIEW_LIGHTS:
            g_d3dNoViewLights = p[1];
            p += 4;
            break;
        case DLOP_WRAP_BOX:
            g_d3dWrapBox = PTR;
            p += sizeof(DLCmdPointer);
            break;
        case DLOP_BLEND_ALWAYS:
            g_d3dBlendAlways = p[4];
            p += 8;
            break;
        case DLOP_NEXT_BLOCK:
            block = block->next;
            p = block->data;
            break;
#ifdef RE_FIXES
        default:                                // damaged list
            g_d3d.device->lpVtbl->EndScene(g_d3d.device);
            hal_TimerStopRender();
            return 1;
#else
        default:
            break;
#endif
        }
    }
}
RE_HOOK(0x00419EB0, d3d_ExecuteDL);
