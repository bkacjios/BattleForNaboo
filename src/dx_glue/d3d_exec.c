// Direct3D 7 back end: runs a finished display list in one scene. Also the viewport, clear and projection helpers of the
// list's opcodes.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include <string.h>
#include "re/hook.h"
#include "hal/hal.h"
#include "dx_glue/d3d.h"

RE_FUNC(0x004DCB40, s32, __cdecl, game_Rand, (void));

#define g_halWidth       RE_GLOBAL(0x005F54C0, s16)
#define g_halModeHeight  RE_GLOBAL(0x005F54C6, s16)
#define g_halMaterials   RE_ARRAY(0x00604D00, HalMaterial)           // [0x800]

#define g_d3dProjection     RE_GLOBAL(0x0053A4FC, const HalMatrix44*)   // DL opcode 6
#define g_d3dClipMatrix     RE_ARRAY(0x0053A888, f32)
#define g_d3dModulate    RE_GLOBAL(0x0059E83B, u32)                  // R, G, B, A
#define g_d3dRespawnBox  RE_GLOBAL(0x0059E840, const s16*)           // DL opcode 0x63: x, y, z masks, then offsets
#define g_d3dWrapBox     RE_GLOBAL(0x0059E844, const s16*)           // DL opcode 0x69: x, y, z minima, then sizes
#define g_d3dUnk59e848   RE_GLOBAL(0x0059E848, u32)                  // DL opcode 0x66
#define g_d3dVelocityA   RE_GLOBAL(0x0059E84C, const s16*)           // DL opcode 0x64: 4 s16 per entry
#define g_d3dVelocityB   RE_GLOBAL(0x0059E850, const s16*)           // DL opcode 0x65
#define g_d3dForceUnlit  RE_GLOBAL(0x0059E854, u8)
#define g_d3dNoViewLights RE_GLOBAL(0x0059E855, u8)
#define g_d3dEnvMap      RE_GLOBAL(0x0059E856, u8)
#define g_d3dBlendAlways RE_GLOBAL(0x0059E860, u8)                   // DL opcode 0x70: blend whatever opcode 0x0e says

#define CLIP_VERTS ((D3DClipVert*)g_d3d.clipVerts)
#define TL_VERTS   ((D3DTLVert*)g_d3d.tlVerts)

enum { MAX_CALL_DEPTH = 8 };

#define U8(o)  (*(const u8*)(p + (o)))
#define U16(o) (*(const u16*)(p + (o)))
#define S16(o) (*(const s16*)(p + (o)))
#define U32(o) (*(const u32*)(p + (o)))
#define S32(o) (*(const s32*)(p + (o)))
#define F32(o) (*(const f32*)(p + (o)))
#define PTR(o) (*(u8* const*)(p + (o)))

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

// DL opcode 4: viewport rectangle (inclusive) and depth range. A rectangle outside the screen is replaced by the whole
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

// DL opcode 3: {1: target, 2: depth, 3: -, then R, G, B, A}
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

// DL opcode 7: fixed depth, filtering, fog and alpha test.
static inline void RenderMode(const u8* p)
{
    if (p[2] & 2) {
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
        g_d3d.flags |= 1;
    } else {
        g_d3d.flags &= ~1u;
    }
    u8 linear = !(p[2] & 1);
    u32 filter = linear + 1;
    SetTSS(D3DTSS_MAGFILTER, filter);
    SetTSS(D3DTSS_MINFILTER, filter);
    if (linear)
        g_d3d.flags |= 0x40;
    else
        g_d3d.flags &= ~0x40u;
    if (p[2] & 4) {
        g_d3d.flags |= 8;
        SetRS(D3DRENDERSTATE_FOGENABLE, 1);
    } else {
        g_d3d.flags &= ~8u;
        SetRS(D3DRENDERSTATE_FOGENABLE, 0);
    }
    if (p[1] == 0)
        SetRS(D3DRENDERSTATE_DITHERENABLE, 0);
    else if (p[1] <= 3)
        SetRS(D3DRENDERSTATE_DITHERENABLE, 1);
}

// DL opcode 0x0f: the material's texture with its addressing, filtering and transparency.
static inline void SetTexture(const u8* p)
{
    u16 index = U16(2);
    D3DTexRecord* tex = g_d3dTextures[g_halMaterials[index].texture];
    g_d3d.texture = tex;
    g_d3dEnvMap = (tex->flags >> 6) & 1;
    if (g_d3d.device->lpVtbl->SetTexture(g_d3d.device, 0, tex->surface) != 0)
        return;

    u32 flags = g_d3d.texture->flags;
    if (!(g_d3d.caps[0x68] & 0x10)) {
        SetTSS(D3DTSS_ADDRESS, (flags & 0x3000000) ? 1 : 3);
    } else {
        SetTSS(D3DTSS_ADDRESSU, (flags & 0x2000000) ? 1 : 3);
        flags = g_d3d.texture->flags;
        SetTSS(D3DTSS_ADDRESSV, (flags & 0x1000000) ? 1 : 3);
    }
    if (g_d3d.texture->flags & 0x40000000) {
        if (g_d3d.useAlphaTest) {
            SetRS(D3DRENDERSTATE_ALPHAFUNC, D3DCMP_GREATER);
            SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 1);
        } else {
            d3d_AlphaBlendOn();
            g_d3d.flags |= 0x20;
        }
    } else if (g_d3d.useAlphaTest) {
        SetRS(D3DRENDERSTATE_ALPHAFUNC, D3DCMP_ALWAYS);
        SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 0);
    } else {
        d3d_AlphaBlendOff();
        g_d3d.flags &= ~0x20u;
    }
    tex = g_d3d.texture;
    if (tex->mipCount == 1)
        SetTSS(D3DTSS_MIPFILTER, 1);
    else
        SetTSS(D3DTSS_MIPFILTER, (g_d3d.trilinear != 0) + 2);
    tex = g_d3d.texture;
    int v = (g_d3d.flags & 0x40) ? 1 : 0;       // the second set of scales and offsets for linear filtering
    memcpy(&g_d3d.uOffset, &tex->uOffset[v], 4);
    memcpy(&g_d3d.vOffset, &tex->vOffset[v], 4);
    memcpy(&g_d3d.uScale, &tex->uScale[v], 4);
    memcpy(&g_d3d.vScale, &tex->vScale[v], 4);
    g_d3d.material = &g_halMaterials[index];
}

// DL opcode 0x10: how texture and vertex colour combine. 0 texture only, 1 modulate colour, 2 modulate both.
static inline void TextureEnv(const u8* p)
{
    switch (p[1]) {
    case 0:
        SetTSS(D3DTSS_COLORARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        if ((g_d3d.texture->flags & 0x40000000) || p[2]) {
            SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            SetTSS(D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        }
        break;
    case 1: {
        SetTSS(D3DTSS_COLORARG1, D3DTA_TEXTURE);
        SetTSS(D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        SetTSS(D3DTSS_COLOROP, D3DTOP_MODULATE);
        u32 flags = g_d3d.texture->flags;
        if (flags & 0x40000000) {
            SetTSS(D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            SetTSS(D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        } else if (p[2]) {
            if (flags & 0xac000000) {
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

// DL opcode 0x11: state at the start of a view.
static inline void BeginView(void)
{
    light_InitPool();
    g_d3d.lightingOn = 0;
    if (g_d3d.borderTop)
        d3d_ClearBorders(0, 0, g_halWidth, g_d3d.borderTop);
    if (g_d3d.borderBottom)
        d3d_ClearBorders(0, (u16)(g_halModeHeight - g_d3d.borderBottom - 1), g_halWidth, g_halModeHeight);
    if (g_d3d.useZBuffer)
        SetRS(D3DRENDERSTATE_ZENABLE, (*(const u32*)(g_d3d.caps + 0x44) & 0x40000) ? 2 : 1);
    d3d_SetDepthState(1, 1);
    SetRS(D3DRENDERSTATE_TEXTUREPERSPECTIVE, 1);
    SetRS(D3DRENDERSTATE_SHADEMODE, D3DSHADE_GOURAUD);
}

// DL opcode 0x60: a sprite at each vertex of a heightmap, 32 vertices per row. The sprite's colour and size come from
// the tables of the heightmap, indexed by the vertex's two last bytes.
static inline void HeightmapSprites(const u8* p)
{
    const u8* data = PTR(4);
    const u8* hm = PTR(0x2c);
    for (u32 row = 0; row < U32(8); row++) {
        d3d_TransformVertices(data, 32, 0);
        const D3DTLVert* tl = TL_VERTS;
        const D3DClipVert* clip = CLIP_VERTS;
        for (u32 i = 0; i < 32; i++, tl++, clip++, data += 8) {
            if (!(U32(0x28) & (1u << i)) || clip->code != 0)
                continue;
            u32 sizeIndex = data[6] >> 2;
            const u8* col = *(u8* const*)(hm + 0x14) + (data[7] >> 2) * 4;
            u8 rgba[4];
            for (int k = 0; k < 4; k++)
                rgba[k] = (u8)((col[k] * U8(0x0c + k)) >> 8);
            const u16* size = *(const u16* const*)(hm + 0x18) + sizeIndex * 2;
            f32 sx = (x87)F32(0x18) * F32(0x10) * (x87)0.5f * (s32)size[0] * (x87)(1.0f / 65536.0f);
            x87 sy = (x87)F32(0x1c) * F32(0x14) * (x87)0.5f * (s32)size[1] * (x87)(1.0f / 65536.0f);
            if (!(sx >= 1.0f))
                sx = 1.0f;
            else if (sx > F32(0x20))
                sx = F32(0x20);
            if (!(sy >= 1.0f))
                sy = 1.0f;
            else if (sy > F32(0x24))
                sy = F32(0x24);
            f32 v1 = (x87)1.0f / F32(0x14) + (x87)1.0f;
            f32 u1 = (x87)1.0f / F32(0x10) + (x87)1.0f;
            f32 y1 = sy + tl->y;
            f32 x1 = (x87)sx + tl->x;
            f32 y0 = (x87)tl->y - sy;
            f32 x0 = (x87)tl->x - sx;
            d3d_DrawRect2D(rgba, 1, x0, y0, x1, y1, 0.0f, 0.0f, u1, v1, tl->z, tl->rhw);
        }
    }
}

// DL opcode 0x61: advance the particles of a heightmap cell. Each has a position (s16 x, y, z and two bytes) and a
// state: u16 age, u16 speed, two velocity table indices. An old particle is moved into the respawn box, or disabled
// (flags 0x4000 clear). flags: 0x2000 no ageing, 0x40 and 0x20 age into the two bytes, 0x380 and 0x1c00 the two
// velocity tables (indexed by state byte, age or vertex), 8 wrap around the box. *age keeps the last computed age, which
// particles without ageing use.
#ifdef RE_MODERN_RENDERER
#define UpdateParticles d3d_UpdateParticles     // bgfx_glue/modern_exec.c calls it, too
void UpdateParticles(const u8* p, u32* age)
#else
static void UpdateParticles(const u8* p, u32* age)
#endif
{
    u8* pos = PTR(4);
    u8* state = PTR(8);
    s32 dt = S32(0x14);
    u32 mask = **(u32* const*)(p + 0x1c);
    s32 min[3], max[3], size[3];
    if (U8(0x18) & 8) {
        for (int k = 0; k < 3; k++) {
            min[k] = g_d3dWrapBox[k];
            size[k] = g_d3dWrapBox[4 + k];
            max[k] = size[k] + min[k];
        }
    }
    for (u32 i = 0; i < 32; i++, pos += 8, state += 8) {
        u32 bit = 1u << i;
        if (!(mask & bit))
            continue;
        u16* st = (u16*)state;
        s16* v = (s16*)pos;
        if (!(U32(0x18) & 0x2000)) {
            st[0] += (u16)(((u32)st[1] * (u32)dt) >> 12);
            if (st[0] >= 0x1000) {
                do {
                    st[0] += 0xf000;
                    if (!(U32(0x18) & 0x4000)) {
                        mask &= ~bit;
                        goto next;
                    }
                    for (int k = 0; k < 3; k++) {
                        u16 r = (u16)game_Rand();
                        v[k] = (s16)((r & (u16)g_d3dRespawnBox[k]) + (u16)g_d3dRespawnBox[4 + k]);
                    }
                    st[0] += (u16)(((u32)st[1] * (u32)dt) >> 12);
                } while (st[0] >= 0x1000);
            }
            *age = st[0] >> 4;
            if (U8(0x18) & 0x40)
                pos[6] = *age & 0xfc;
            if (U8(0x18) & 0x20)
                pos[7] = *age & 0xfc;
        }
        s32 at[3];
        for (int k = 0; k < 3; k++)
            at[k] = S16(0x0c + 2 * k) * dt + (s32)((u32)(s32)v[k] << 12);
        u32 flags = U32(0x18);
        if (flags & 0x380) {
            u32 n = (flags & 0x100) ? state[4] : (flags & 0x80) ? *age >> 3 : i;
            for (int k = 0; k < 3; k++)
                at[k] += g_d3dVelocityA[n * 4 + k] * dt;
        }
        flags = U32(0x18);
        if (flags & 0x1c00) {
            u32 n = (flags & 0x800) ? state[5] : (flags & 0x400) ? *age >> 3 : i;
            for (int k = 0; k < 3; k++)
                at[k] += g_d3dVelocityB[n * 4 + k] * dt;
        }
        for (int k = 0; k < 3; k++)
            at[k] >>= 12;
        if (U8(0x18) & 8) {
            for (int k = 0; k < 3; k++) {
                if (at[k] < min[k])
                    at[k] += size[k];
                else if (at[k] > max[k])
                    at[k] -= size[k];
            }
        }
        for (int k = 0; k < 3; k++)
            v[k] = (s16)at[k];
    next:;
    }
    **(u32* const*)(p + 0x1c) = mask;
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
        case 0x00:                              // return
            if (depth == 0) {
                g_d3d.device->lpVtbl->EndScene(g_d3d.device);
                hal_TimerStopRender();
                return 1;
            }
            depth--;
            block = stack[depth].block;
            p = stack[depth].ret;
            break;
        case 0x02:                              // call
            stack[depth].block = block;
            stack[depth].ret = p + 8;
            depth++;
            // fall through
        case 0x01:                              // jump
            p = PTR(4);
            block = hal_DLBlockFromData(p);
            break;
        case 0x03:
            d3d_Clear(p);
            p += 8;
            break;
        case 0x04:
            d3d_SetViewport(p);
            d3d_ApplyFog();
            p += 0x14;
            break;
        case 0x05:                              // clip matrix = projection * modelview
            hal_Mtx44MulMtx(g_d3dProjection, *(const HalMatrix* const*)(p + 4), (HalMatrix44*)g_d3dClipMatrix);
            p += 8;
            break;
        case 0x06:
            g_d3dProjection = *(const HalMatrix44* const*)(p + 4);
            p += 8;
            break;
        case 0x07:
            RenderMode(p);
            p += 0x14;
            break;
        case 0x08:                              // sort pass
            if (p[1])
                g_d3d.flags |= 0x10;
            else
                g_d3d.flags &= ~0x10u;
            p += 4;
            break;
        case 0x09:
            d3d_SetDepthState(p[2], p[1]);
            p += 4;
            break;
        case 0x0a:                              // no texture
            g_d3d.device->lpVtbl->SetTexture(g_d3d.device, 0, NULL);
            if (g_d3d.useAlphaTest) {
                SetRS(D3DRENDERSTATE_ALPHATESTENABLE, 0);
            } else {
                d3d_AlphaBlendOff();
                g_d3d.flags &= ~0x20u;
            }
            g_d3d.material = &g_halMaterials[U16(2)];
            p += 4;
            break;
        case 0x0b:                              // load vertices
            d3d_TransformVertices(PTR(4), U32(0x0c), p[1]);
            if (g_d3d.lightingOn)
                light_SetVertexArrays(PTR(4), PTR(0x0c), p[1], PTR(8), p[2]);
            p += 0x14;
            break;
        case 0x0c:                              // screen transform
            *(u32*)&g_d3d.screenX = U32(4);
            *(u32*)&g_d3d.screenY = U32(8);
            g_d3d.halfWidth = (x87)F32(0x0c) * (x87)0.5f;
            g_d3d.halfHeight = (x87)F32(0x10) * (x87)0.5f;
            p += 0x14;
            break;
        case 0x0d:                              // culling
            if (p[1]) {
                SetRS(D3DRENDERSTATE_CULLMODE, D3DCULL_CW);
                g_d3d.flags |= 4;
            } else {
                SetRS(D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
                g_d3d.flags &= ~4u;
            }
            p += 4;
            break;
        case 0x0e: {                            // blending
            u32 mode = g_d3dBlendAlways ? 1 : p[1];
            if (mode == 0) {
                if (!(g_d3d.flags & 0x20))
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
        case 0x0f:
            SetTexture(p);
            p += 4;
            break;
        case 0x10:
            TextureEnv(p);
            p += 4;
            break;
        case 0x11:
            BeginView();
            p += 4;
            break;
        case 0x20:
            d3d_OpTriG((const D3DCmdTriG*)p);
            p += 0x20;
            break;
        case 0x21:
            d3d_OpTriGT((const D3DCmdTriGT*)p);
            p += 0x38;
            break;
        case 0x22:                              // Quirk: shorter than the command d3d_OpTriG reads
            d3d_OpTriG((const D3DCmdTriG*)p);
            p += 0x14;
            break;
        case 0x23:
            d3d_OpTriFT((const D3DCmdTriFT*)p);
            p += 0x2c;
            break;
        case 0x30:
            d3d_OpQuadG((const D3DCmdQuadG*)p);
            p += 0x28;
            break;
        case 0x31:
            d3d_OpQuadGT((const D3DCmdQuadGT*)p);
            p += 0x48;
            break;
        case 0x32:
            d3d_OpQuadF((const D3DCmdQuadF*)p);
            p += 0x14;
            break;
        case 0x33:
            d3d_OpQuadFT((const D3DCmdQuadFT*)p);
            p += 0x34;
            break;
        case 0x40:                              // 2D rectangle
            d3d_DrawRect2D(p + 0x24, 0, F32(4), F32(8), F32(0x0c), F32(0x10), F32(0x14), F32(0x18), F32(0x1c),
                           F32(0x20), 0.0f, 0.0f);
            p += 0x28;
            break;
        case 0x50:
            light_Add((const HalLight*)(p + 4), p[1]);
            p += 0x48;
            break;
        case 0x51:
            light_FreeObjectLights();
            p += 4;
            break;
        case 0x52:
            g_d3d.lightingOn = p[1];
            if (p[1])
                light_TransformAll();
            p += 4;
            break;
        case 0x53:
            light_SetMatrix(*(const HalMatrix* const*)(p + 4));
            p += 8;
            break;
        case 0x60:
            HeightmapSprites(p);
            p += 0x30;
            break;
        case 0x61:
            UpdateParticles(p, &age);
            p += 0x20;
            break;
        case 0x62:
            g_d3dModulate = U32(4);
            p += 8;
            break;
        case 0x63:
            g_d3dRespawnBox = (const s16*)PTR(4);
            p += 8;
            break;
        case 0x64:
            g_d3dVelocityA = (const s16*)PTR(4);
            p += 8;
            break;
        case 0x65:
            g_d3dVelocityB = (const s16*)PTR(4);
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
            p += 4;
            break;
        case 0x69:
            g_d3dWrapBox = (const s16*)PTR(4);
            p += 8;
            break;
        case 0x70:
            g_d3dBlendAlways = p[4];
            p += 8;
            break;
        case 0xff:                              // continue in the next block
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
