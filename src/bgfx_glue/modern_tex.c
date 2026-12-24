// RE_MODERN_RENDERER: textures. Every texture is RGBA8; the texels are made by the converters of dx_glue/d3d_blit.c, with the
// sizes, padding and coordinates of dx_glue/d3d_texture.c. A texture with a palette and no transparency keeps its indices, so
// that a changed palette shows (Direct3D 7: a PAL8 surface).
//
// Other code reads the records of g_d3dTextures itself (rooms, height maps, hal_MaterialClearColourKey), so each texture has one
// here too, without a surface. The palettes are those of d3d_texture.c, all of the kind without a DirectDraw palette.
#ifdef RE_MODERN_RENDERER
#include <stdlib.h>
#include <string.h>
#include <bgfx/c99/bgfx.h>
#include "bgfx_glue/modern.h"

enum { MAX_TEXTURES = 0x800, MAX_LEVELS = 12 };

typedef struct ModernTex {
    u8  paletted, dirty;          // paletted: texels are indices
    u8  keyed;
    u8  levels;                   // sizes the game gave, each half the one before
    u16 srcW, srcH, w, h;
    u32 size0;                    // bytes of the first level
    u8* texels;                   // all levels, indices or RGBA8 pixels
    u8  palette[0x300];           // as it was uploaded
    u16 handle;
    u8  mips;                     // the bgfx texture has all smaller levels
} ModernTex;

static ModernTex* s_tex[MAX_TEXTURES];
static u16 s_pending[MAX_TEXTURES * 2];   // handles of freed textures, for the render thread
static u32 s_pendingCount;

#define RGBA8 0, 8, 8, 8, 16, 8, 24, 8

static u32 LevelBytes(const ModernTex* t, u32 level)
{
    const u32 w = t->w >> level ? t->w >> level : 1, h = t->h >> level ? t->h >> level : 1;
    return w * h * (t->paletted ? 1 : 4);
}

// d3dtex_ConvertImage for one level: indices for a paletted texture, else RGBA8.
static void Convert(const ModernTex* t, u32 fl, u32 level, u8* dst, u8** mip, const u8* palette, u8 alphaShift, const u8* key)
{
    const u8* src = mip[level];
    const u16 w = t->w >> level, h = t->h >> level, sw = t->srcW >> level, sh = t->srcH >> level;
    const BlitAlpha plane = {(fl & HALTEXF_ALPHAPLANE) ? mip[level + 1] : NULL, alphaShift};
    const u32 mode = (fl & HALTEXF_ALPHAPLANE4) ? 1 : 2;
    if (!w || !h || !sw || !sh)
        return;

    hal_BlitSetInvertAlpha(0);
    switch (fl & HALTEXF_KIND_MASK) {
    case HALTEX_CI4:
        if (t->paletted)
            hal_BlitP4ToP8Keyed(dst, w, h, src, sw, sh, palette, NULL);
        else
            hal_BlitP4To32(dst, w, h, src, sw, sh, RGBA8, palette, key, (fl & HALTEXF_ALPHA) != 0);
        break;
    case HALTEX_CI8:
        if (t->paletted)
            hal_BlitP8ToP8Keyed(dst, w, h, src, sw, sh, palette, NULL);
        else
            hal_BlitP8To32(dst, w, h, src, sw, sh, RGBA8, palette, key, (fl & HALTEXF_ALPHA) != 0);
        break;
    case HALTEX_RGBA16:
        if (fl & HALTEXF_ALPHAPLANE)
            hal_Blit1555To32(dst, w, h, (const u16*)src, sw, sh, RGBA8, NULL, mode, &plane);
        else
            hal_Blit1555To32(dst, w, h, (const u16*)src, sw, sh, RGBA8, key, 0, NULL);
        break;
    case HALTEX_RGBA32:
        if (fl & HALTEXF_ALPHA)
            hal_BlitRGBA32To32(dst, w, h, src, sw, sh, RGBA8, 0);
        else
            hal_BlitRGB24To32(dst, w, h, src, sw, sh, RGBA8, key);
        break;
    case HALTEX_I4:
        if (fl & HALTEXF_ALPHA)
            hal_BlitIA44To32(dst, w, h, src, sw, sh, RGBA8, NULL);
        else if (fl & HALTEXF_INTENSITY_A)
            hal_BlitI4To32(dst, w, h, src, sw, sh, RGBA8, NULL, 4);
        else if (fl & HALTEXF_ALPHAPLANE)
            hal_BlitI4AlphaPlaneTo32(dst, w, h, src, sw, sh, RGBA8, mode, &plane);
        else
            hal_BlitI4To32(dst, w, h, src, sw, sh, RGBA8, key, 0);
        break;
    case HALTEX_I8:
        if (fl & HALTEXF_ALPHA)
            hal_BlitIA88To32(dst, w, h, src, sw, sh, RGBA8, NULL);
        else if (fl & HALTEXF_INTENSITY_A)
            hal_BlitI8To32(dst, w, h, src, sw, sh, RGBA8, NULL, 4);
        else if (fl & HALTEXF_ALPHAPLANE)
            hal_BlitI8AlphaPlaneTo32(dst, w, h, src, sw, sh, RGBA8, mode, &plane);
        else
            hal_BlitI8To32(dst, w, h, src, sw, sh, RGBA8, key, 0);
        break;
    }
}

// Forgets all textures, as d3dtex_Init: at a mode change the game has freed the records and the palettes already, with the
// rest of its temporary memory.
void modern_TexInit(void)
{
    memset(g_d3dTextures, 0, MAX_TEXTURES * sizeof g_d3dTextures[0]);
    for (u32 i = 0; i < MAX_TEXTURES; i++)
        g_d3dPalettes[i].rgb = NULL;
    modern_TexFreeAll();                  // what is left: the renderer's own
}

void modern_TexFreeAll(void)
{
    for (u32 i = 0; i < MAX_TEXTURES; i++)
        modern_TexFree((u16)i);
}

void modern_TexFree(u16 tex)
{
    if (tex >= MAX_TEXTURES)
        return;
    D3DTexRecord* rec = g_d3dTextures[tex];
    if (rec) {
        if (rec->palIdx != 0xffff)
            d3dtex_FreePalette(rec->palIdx);
        gsys_free(rec);
        g_d3dTextures[tex] = NULL;
    }
    ModernTex* t = s_tex[tex];
    if (!t)
        return;
    if (t->handle != UINT16_MAX && s_pendingCount < MAX_TEXTURES * 2)
        s_pending[s_pendingCount++] = t->handle;
    free(t->texels);
    free(t);
    s_tex[tex] = NULL;
}

static u16 Pow2(u16 v)   // at least 16, as d3dtex_ChooseFormat
{
    u16 p = 16;
    while (p < v)
        p <<= 1;
    return p;
}

u16 modern_TexCreate(u16 oldTex, u8** mip, const u8* palette, u16 w, u16 h, u32 flags, u8 mipCount, u8 alphaShift,
                     const u32* key, const char* name)
{
    const u32 kind = flags & HALTEXF_KIND_MASK;
    const u16 palCount = kind == 0 ? 0x10 : kind == 1 ? 0x100 : 0;
    u8 colours[0x300];            // before the old texture goes: they may be its own
    if (palCount)
        memcpy(colours, palette, palCount * 3u);
    if (oldTex != 0xffff)
        modern_TexFree(oldTex);
    u16 i = 0;
    while (i < MAX_TEXTURES && g_d3dTextures[i])
        i++;
    if (i == MAX_TEXTURES || !w || !h)
        return 0xffff;
    D3DTexRecord* rec = gsys_malloc(sizeof *rec, 0);
    ModernTex* t = calloc(1, sizeof *t);
    if (!rec || !t)
        goto fail;
    memset(rec, 0, sizeof *rec);
    t->keyed = (flags & HALTEXF_COLOURKEY) != 0;
    t->paletted = palCount && !(flags & (HALTEXF_COLOURKEY | HALTEXF_ALPHA));
    t->srcW = w;
    t->srcH = h;
    t->w = Pow2(w);
    t->h = Pow2(h);
    t->handle = UINT16_MAX;
    t->levels = (flags & HALTEXF_SINGLELEVEL) || mipCount < 1 ? 1 : mipCount;
    while (t->levels > 1 && (t->levels > MAX_LEVELS || !(w >> (t->levels - 1)) || !(h >> (t->levels - 1))))
        t->levels--;
    u32 size = 0;
    for (u32 m = 0; m < t->levels; m++)
        size += LevelBytes(t, m);
    t->size0 = LevelBytes(t, 0);
    t->texels = calloc(1, size);
    if (!t->texels)
        goto fail;

    strncpy(rec->name, name, sizeof rec->name - 1);
    rec->flags = flags;
    rec->palIdx = 0xffff;
    rec->srcW = w;
    rec->srcH = h;
    rec->width = t->w;
    rec->height = t->h;
    // d3dtex_ChooseFormat: the outermost texel centres are the edges of the picture
    rec->uScale[0] = rec->uScale[1] = (f32)(w - 1) / (f32)t->w;
    rec->vScale[0] = rec->vScale[1] = (f32)(h - 1) / (f32)t->h;
    rec->uOffset[0] = rec->uOffset[1] = w > 1 ? 0.5f / (f32)(w - 1) : 0.0f;
    rec->vOffset[0] = rec->vOffset[1] = h > 1 ? 0.5f / (f32)(h - 1) : 0.0f;
    rec->byteSize = t->size0;
    rec->mipCount = t->levels;
    if (t->keyed)
        rec->colourKey = *key;
    if (palCount)
        rec->palIdx = d3dtex_CreateSoftPalette(0xffff, colours, palCount);

    u8* dst = t->texels;
    for (u32 m = 0; m < t->levels; m++) {
        Convert(t, flags, m, dst, mip, colours, alphaShift, t->keyed ? (const u8*)&rec->colourKey : NULL);
        dst += LevelBytes(t, m);
    }
    t->dirty = 1;
    s_tex[i] = t;
    g_d3dTextures[i] = rec;
    return i;

fail:
    if (rec)
        gsys_free(rec);
    free(t);
    return 0xffff;
}

// ---- textures that change (hal_TexAnim...): the caller fills a buffer with the texels and, after them, the palette

static u32 PaletteBytes(const D3DTexRecord* rec)
{
    return rec->palIdx != 0xffff ? g_d3dPalettes[rec->palIdx].count * 3u : 0;
}

void modern_TexReadBack(u16 tex, u8* dst)
{
    const ModernTex* t = s_tex[tex];
    memcpy(dst, t->texels, t->size0);
    if (PaletteBytes(g_d3dTextures[tex]))
        memcpy(dst + t->size0, d3dtex_GetPaletteData(g_d3dTextures[tex]->palIdx), PaletteBytes(g_d3dTextures[tex]));
}

void modern_TexUnlock(const HalTexLock* lock, const u8* src)
{
    const u16 tex = (u16)lock->texIdx;
    ModernTex* t = s_tex[tex];
    memcpy(t->texels, src, t->size0);
    if (PaletteBytes(g_d3dTextures[tex]))
        memcpy(d3dtex_GetPaletteData(g_d3dTextures[tex]->palIdx), src + t->size0, PaletteBytes(g_d3dTextures[tex]));
    t->levels = 1;                // the smaller ones are of the old picture
    t->dirty = 1;
}

void modern_TexConvertFrame(u16 tex, u8* dst, u8** mip, const u8* palette)
{
    const ModernTex* t = s_tex[tex];
    const D3DTexRecord* rec = g_d3dTextures[tex];
    Convert(t, rec->flags, 0, dst, mip, palette, 1, t->keyed ? (const u8*)&rec->colourKey : NULL);
    if (PaletteBytes(rec))
        memcpy(dst + t->size0, palette, PaletteBytes(rec));
}

void* modern_TexLockSurface(u16 tex)
{
    return s_tex[tex] ? s_tex[tex]->texels : NULL;
}

void modern_TexUnlockSurface(u16 tex)
{
    if (s_tex[tex]) {
        s_tex[tex]->levels = 1;
        s_tex[tex]->dirty = 1;
    }
}

void modern_TexGetPixelFormat(u16 tex, HalPixelFormatDesc* out)
{
    if (s_tex[tex]->paletted) {
        out->type = 2;
        out->bpp = 8;
        return;
    }
    out->type = 4;
    out->bpp = 32;
    out->rShift = 0;
    out->gShift = 8;
    out->bShift = 16;
    out->aShift = 24;
    out->rBits = out->gBits = out->bBits = out->aBits = 8;
}

u8 modern_TexInfo(u16 tex, u32* flags, ModernTexScale* scale)
{
    const D3DTexRecord* rec = tex < MAX_TEXTURES && s_tex[tex] ? g_d3dTextures[tex] : NULL;
    if (!rec)
        return 0;
    *flags = rec->flags;
    scale->uScale = rec->uScale[0];
    scale->vScale = rec->vScale[0];
    scale->uBias = rec->uOffset[0];
    scale->vBias = rec->vOffset[0];
    return 1;
}

// ---- render thread ----

// The next smaller level: the mean of four pixels each, weighted with their alpha so that the colour of transparent ones does
// not show at the edges. Colour keyed textures have no half transparent pixels, in any level.
static void Halve(u8* out, const u8* in, u32 w, u32 h, int keyed)
{
    const u32 nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
    for (u32 y = 0; y < nh; y++)
        for (u32 x = 0; x < nw; x++, out += 4) {
            const u32 x1 = w > 1 ? 1 : 0, y1 = h > 1 ? w : 0, at = (h > 1 ? y * 2 : 0) * w + (w > 1 ? x * 2 : 0);
            const u8* p[4] = {in + at * 4, in + (at + x1) * 4, in + (at + y1) * 4, in + (at + x1 + y1) * 4};
            const u32 a = (u32)p[0][3] + p[1][3] + p[2][3] + p[3][3];
            for (int c = 0; c < 3; c++)
                out[c] = a ? (u8)((p[0][c] * p[0][3] + p[1][c] * p[1][3] + p[2][c] * p[2][3] + p[3][c] * p[3][3] + a / 2) / a)
                           : (u8)((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) / 4);
            out[3] = keyed ? (a >= 2 * 255 ? 255 : 0) : (u8)((a + 2) / 4);
        }
}

// Smoothing mixes a pixel at an edge with the transparent one beside it, whose colour is the colour key: the people in the
// hangar had a red outline. Transparent pixels get the mean colour of their visible neighbours and stay transparent.
static void HideKey(u8* px, u32 w, u32 h)
{
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            u8* p = px + (y * w + x) * 4;
            u32 sum[3] = {0, 0, 0}, n = 0;
            if (p[3])
                continue;
            for (u32 y1 = y ? y - 1 : 0; y1 <= y + 1 && y1 < h; y1++)
                for (u32 x1 = x ? x - 1 : 0; x1 <= x + 1 && x1 < w; x1++) {
                    const u8* q = px + (y1 * w + x1) * 4;
                    if (!q[3])
                        continue;
                    for (int c = 0; c < 3; c++)
                        sum[c] += q[c];
                    n++;
                }
            for (int c = 0; n && c < 3; c++)
                p[c] = (u8)((sum[c] + n / 2) / n);
        }
}

// One of the game's levels as RGBA8.
static void Expand(const ModernTex* t, const u8* texels, u32* out, u32 w, u32 h)
{
    if (t->paletted) {
        u32 rgba[0x100];
        for (u32 i = 0; i < 0x100; i++) {
            const u8* e = t->palette + i * 3;
            rgba[i] = e[0] | (u32)e[1] << 8 | (u32)e[2] << 16 | 0xff000000u;
        }
        for (u32 i = 0; i < w * h; i++)
            out[i] = rgba[texels[i]];
    } else {
        memcpy(out, texels, w * h * 4);
        if (t->keyed)
            HideKey((u8*)out, w, h);
    }
}

// What is beyond the picture would get into it in the smaller levels: the edge is repeated there.
static void Pad(u32* px, u32 w, u32 h, u32 srcW, u32 srcH)
{
    for (u32 y = 0; y < h; y++)
        for (u32 x = y < srcH ? srcW : 0; x < w; x++)
            px[y * w + x] = px[(y < srcH ? y : srcH - 1) * w + (x < srcW ? x : srcW - 1)];
}

static void Upload(const ModernTex* t)
{
    const bgfx_texture_handle_t handle = {t->handle};
    const u8* texels = t->texels;
    u32 w = t->w, h = t->h;
    u32* level = malloc(w * h * 4);
    if (!level)
        return;
    for (u8 m = 0;; m++) {
        const bgfx_memory_t* mem = bgfx_alloc(w * h * 4);
        if (m < t->levels) {
            Expand(t, texels, (u32*)mem->data, w, h);
            texels += LevelBytes(t, m);
            if (t->mips)
                Pad((u32*)mem->data, w, h, t->srcW >> m, t->srcH >> m);
        } else {
            Halve(mem->data, (const u8*)level, w * (t->w >> m ? 2 : 1), h * (t->h >> m ? 2 : 1), t->keyed);
            if (t->keyed)
                HideKey(mem->data, w, h);
        }
        memcpy(level, mem->data, w * h * 4);
        bgfx_update_texture_2d(handle, 0, m, 0, 0, (u16)w, (u16)h, mem, UINT16_MAX);
        if (!t->mips || (w == 1 && h == 1))
            break;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    free(level);
}

u16 modern_TexBind(u16 tex)
{
    ModernTex* t = tex < MAX_TEXTURES ? s_tex[tex] : NULL;
    if (!t)
        return UINT16_MAX;
    const D3DTexRecord* rec = g_d3dTextures[tex];
    if (t->paletted && rec && rec->palIdx != 0xffff) {   // the game changes palettes in several ways, and by the pointer
        const u8* now = d3dtex_GetPaletteData(rec->palIdx);
        const u32 size = PaletteBytes(rec);
        if (now && memcmp(t->palette, now, size) != 0) {
            memcpy(t->palette, now, size);
            t->dirty = 1;
        }
    }
    const u8 mips = g_modernOptions.filter != MODERN_FILTER_ORIGINAL || t->levels > 1;
    if (t->handle != UINT16_MAX && t->mips != mips) {
        bgfx_destroy_texture((bgfx_texture_handle_t){t->handle});
        t->handle = UINT16_MAX;
    }
    if (t->handle == UINT16_MAX) {
        t->handle = bgfx_create_texture_2d(t->w, t->h, mips, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, NULL, 0).idx;
        t->mips = mips;
        t->dirty = 1;
    }
    if (t->dirty && t->handle != UINT16_MAX) {
        Upload(t);
        t->dirty = 0;
    }
    return t->handle;
}

void modern_TexDestroyPending(void)   // bgfx keeps them alive for what is already submitted
{
    while (s_pendingCount)
        bgfx_destroy_texture((bgfx_texture_handle_t){s_pending[--s_pendingCount]});
}
#endif
