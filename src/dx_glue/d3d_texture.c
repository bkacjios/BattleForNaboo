// Direct3D 7 back end: texture and palette records.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"

// Surfaces of a texture and its mip levels while they are locked.
typedef struct D3DTexLevels {
    DDSURFACEDESC2 desc[16];
    u32 count;
} D3DTexLevels;

u8* __fastcall d3dtex_GetPaletteData(u16 palette)
{
    return g_d3dPalettes[palette].rgb;
}
RE_HOOK(0x0041FCF0, d3dtex_GetPaletteData);

IDirectDrawPalette* __fastcall d3dtex_GetDDPalette(u16 palette)
{
    return g_d3dPalettes[palette].ddpal;
}
RE_HOOK(0x004211D0, d3dtex_GetDDPalette);

void __fastcall d3dtex_FreePalette(u16 palette)
{
    D3DPaletteRec* p = &g_d3dPalettes[palette];
    if (!p->rgb)
        return;
    gsys_free(p->rgb);
    p->rgb = NULL;
    if (p->ddpal)
        p->ddpal->lpVtbl->Release(p->ddpal);
}
RE_HOOK(0x0041FD20, d3dtex_FreePalette);

// Give the first `count` entries of a palette (at most 256) to its DirectDraw palette.
void __fastcall d3dtex_UploadPaletteEntries(u16 palette, u16 count)
{
    D3DPaletteRec* p = &g_d3dPalettes[palette];
    u8 entries[0x400];
    if (!p->rgb)
        return;
    for (u32 i = 0; i < count; i++) {
        entries[i * 4 + 0] = p->rgb[i * 3 + 0];
        entries[i * 4 + 1] = p->rgb[i * 3 + 1];
        entries[i * 4 + 2] = p->rgb[i * 3 + 2];
        entries[i * 4 + 3] = 0;
    }
    if (p->ddpal)
        p->ddpal->lpVtbl->SetEntries(p->ddpal, 0, 0, count, (PALETTEENTRY*)entries);
}
RE_HOOK(0x0041FDA0, d3dtex_UploadPaletteEntries);

void __fastcall d3dtex_UploadPalette(u16 palette)
{
    d3dtex_UploadPaletteEntries(palette, g_d3dPalettes[palette].count);
}
RE_HOOK(0x0041FD70, d3dtex_UploadPalette);

// Copy end - first RGB triplets; only without alpha and in mode 0. Quirk: neither side is offset by `first`.
u8 __fastcall d3dtex_CopyPaletteRange(u8* dst, const u8* src, u8 first, u16 end, u8 hasAlpha, u32 mode)
{
    if (hasAlpha || mode)
        return 0;
    for (u32 i = first; i < end; i++) {
        *dst++ = src[0];
        *dst++ = src[1];
        *dst++ = src[2];
        src += 3;
    }
    return 1;
}
RE_HOOK(0x0041FE30, d3dtex_CopyPaletteRange);

u8 __fastcall d3dtex_SetPaletteColours(u16 palette, const u8* rgb, u8 first, u16 end, u8 hasAlpha, u32 mode)
{
    u8* data = g_d3dPalettes[palette].rgb;
    if (!data || !d3dtex_CopyPaletteRange(data, rgb, first, end, hasAlpha, mode))
        return 0;
    d3dtex_UploadPaletteEntries(palette, end);
    return 1;
}
RE_HOOK(0x0041FEB0, d3dtex_SetPaletteColours);

// First free palette slot, 0x800 if none.
static u16 FindFreePalette(void)
{
    u16 i = 0;
    do {
        if (!g_d3dPalettes[i].rgb)
            break;
        i++;
    } while (i < 0x800);
    return i;
}

// Create (or fill slot `palette` with) a palette with a DirectDraw palette: 16 entries are 4 bit, anything else is
// 8 bit. Returns the slot or 0xffff.
u16 __fastcall d3dtex_CreatePalette(u16 palette, const u8* rgb, u16 count)
{
    PALETTEENTRY entries[0x100];
    u16 index = palette;
    if (index == 0xffff)
        index = FindFreePalette();
    if (index == 0x800)
        return 0xffff;
    u8* data = gsys_malloc(count * 3u, 0);
    D3DPaletteRec* p = &g_d3dPalettes[index];
    p->rgb = data;
    if (!data)
        return 0xffff;
    memcpy(data, rgb, count * 3u);
    p->count = count;
    u8* e = (u8*)entries;
    for (u32 i = 0; i < count; i++) {
        e[i * 4 + 0] = rgb[i * 3 + 0];
        e[i * 4 + 1] = rgb[i * 3 + 1];
        e[i * 4 + 2] = rgb[i * 3 + 2];
        e[i * 4 + 3] = 0;
    }
    u32 caps = count != 16 ? (DDPCAPS_8BIT | DDPCAPS_ALLOW256) : DDPCAPS_4BIT;
    HRESULT hr = g_ddraw.dd->lpVtbl->CreatePalette(g_ddraw.dd, caps, entries, &p->ddpal, NULL);
    if (hr == 0)
        return index;
    d3d_ReportError((const char*)RE_ADDR(0x0051F9C4), hr);      // "creating palette"
    gsys_free(p->rgb);
    p->rgb = NULL;
    return 0xffff;
}
RE_HOOK(0x0041FF20, d3dtex_CreatePalette);

// A palette for software conversion only.
u16 __fastcall d3dtex_CreateSoftPalette(u16 palette, const u8* rgb, u16 count)
{
    u16 index = palette;
    if (index == 0xffff)
        index = FindFreePalette();
    if (index == 0x800)
        return 0xffff;
    u8* data = gsys_malloc(count * 3u, 0);
    D3DPaletteRec* p = &g_d3dPalettes[index];
    p->rgb = data;
    if (!data)
        return 0xffff;
    memcpy(data, rgb, count * 3u);
    p->count = count;
    p->ddpal = NULL;
    return index;
}
RE_HOOK(0x004200D0, d3dtex_CreateSoftPalette);

// Copy end - first triplets from the start of the palette (quirk: not from `first`) if first + end fits and there is
// no alpha.
u8 __fastcall d3dtex_GetPaletteColours(u16 palette, u8* rgb, u8 first, u16 end, u8 hasAlpha)
{
    D3DPaletteRec* p = &g_d3dPalettes[palette];
    const u8* data = p->rgb;
    if (!data || (s32)first + (s32)end > (s32)p->count || hasAlpha)
        return 0;
    for (u32 i = first; i < end; i++) {
        *rgb++ = *data++;
        *rgb++ = *data++;
        *rgb++ = *data++;
    }
    return 1;
}
RE_HOOK(0x00420210, d3dtex_GetPaletteColours);

// Palette cycling of the entries [first, first + count). dir < 0: they move down one slot and the first goes to the
// end; else they move up one slot and the last one is written to entry 0 (quirk: not to entry `first`).
u8 __fastcall d3dtex_RotatePalette(u16 palette, u8 first, u16 count, s8 dir)
{
    D3DPaletteRec* pal = &g_d3dPalettes[palette];
    u8* rgb = pal->rgb;
    if (!rgb)
        return 0;
    s32 end = (s32)count + first;
    if (end >= (s32)pal->count)
        return 0;
    u8 c0, c1, c2;
    if (dir < 0) {
        const u8* s = rgb + first * 3;
        c0 = s[0];
        c1 = s[1];
        c2 = s[2];
        s32 endOff = end * 3;
        for (s32 off = (first + 1) * 3; (s32)(off & 0xffff) < endOff; off += 3) {
            u32 o = off & 0xffff;
            rgb[o - 3] = rgb[o];
            rgb[o - 2] = rgb[o + 1];
            rgb[o - 1] = rgb[o + 2];
        }
        rgb[endOff - 3] = c0;
        rgb[endOff - 2] = c1;
        rgb[endOff - 1] = c2;
    } else {
        const u8* s = rgb + end * 3;
        c0 = s[-3];
        c1 = s[-2];
        c2 = s[-1];
        for (s32 off = end * 3 - 3; (s32)(off & 0xffff) > first * 3; off -= 3) {
            u32 o = off & 0xffff;
            rgb[o] = rgb[o - 3];
            rgb[o + 1] = rgb[o - 2];
            rgb[o + 2] = rgb[o - 1];
        }
        rgb[0] = c0;
        rgb[2] = c2;
        rgb[1] = c1;
    }
    d3dtex_UploadPaletteEntries(palette, count);
    return 1;
}
RE_HOOK(0x004202D0, d3dtex_RotatePalette);

u16 __fastcall d3dtex_GetPaletteIndex(u16 texture)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    return t ? t->palIdx : 0xffff;
}
RE_HOOK(0x00420490, d3dtex_GetPaletteIndex);

// Release a texture: palette, surface and record.
void __fastcall d3dtex_FreeTexture(u16 texture)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    if (!t)
        return;
    if (t->palIdx != 0xffff)
        d3dtex_FreePalette(t->palIdx);
    t = g_d3dTextures[texture];
    t->surface->lpVtbl->Release(t->surface);
    gsys_free(g_d3dTextures[texture]);
    g_d3dTextures[texture] = NULL;
}
RE_HOOK(0x004204C0, d3dtex_FreeTexture);

static HRESULT __stdcall LockLevelCallback(IDirectDrawSurface7* surface, DDSURFACEDESC2* found, void* context);
static HRESULT __stdcall UnlockLevelCallback(IDirectDrawSurface7* surface, DDSURFACEDESC2* found, void* context);

// Lock a texture surface and all its mip levels for writing.
u32 __fastcall d3dtex_LockLevels(D3DTexRecord* t, D3DTexLevels* levels)
{
    memset(&levels->desc[0], 0, sizeof(DDSURFACEDESC2));
    levels->desc[0].dwSize = sizeof(DDSURFACEDESC2);
    HRESULT hr = t->surface->lpVtbl->Lock(t->surface, NULL, &levels->desc[0], DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051F9F8), hr);  // "locking texture surface"
        return 0;
    }
    levels->count = 1;
    hr = t->surface->lpVtbl->EnumAttachedSurfaces(t->surface, levels, LockLevelCallback);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051FA48), hr);  // "enumerating attached surfaces"
        return 0;
    }
    return 1;
}
RE_HOOK(0x00421200, d3dtex_LockLevels);

static HRESULT __stdcall LockLevelCallback(IDirectDrawSurface7* surface, DDSURFACEDESC2* found, void* context)
{
    (void)found;
    D3DTexLevels* levels = context;
    if (levels->count == 16)
        return 0;
    DDSURFACEDESC2* desc = &levels->desc[levels->count];
    memset(desc, 0, sizeof(DDSURFACEDESC2));
    desc->dwSize = sizeof(DDSURFACEDESC2);
    HRESULT hr = surface->lpVtbl->Lock(surface, NULL, desc, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051F9F8), hr);
        return 0;
    }
    levels->count++;
    return surface->lpVtbl->EnumAttachedSurfaces(surface, levels, LockLevelCallback) == 0;
}
RE_HOOK(0x004212A0, LockLevelCallback);

u32 __fastcall d3dtex_UnlockLevels(D3DTexRecord* t)
{
    HRESULT hr = t->surface->lpVtbl->Unlock(t->surface, NULL);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051F9F8), hr);
        return 0;
    }
    hr = t->surface->lpVtbl->EnumAttachedSurfaces(t->surface, NULL, UnlockLevelCallback);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051FA48), hr);
        return 0;
    }
    return 1;
}
RE_HOOK(0x00421370, d3dtex_UnlockLevels);

static HRESULT __stdcall UnlockLevelCallback(IDirectDrawSurface7* surface, DDSURFACEDESC2* found, void* context)
{
    (void)found;
    (void)context;
    HRESULT hr = surface->lpVtbl->Unlock(surface, NULL);
    if (hr != 0) {
        d3d_ReportError((const char*)RE_ADDR(0x0051F9F8), hr);
        return 0;
    }
    return surface->lpVtbl->EnumAttachedSurfaces(surface, NULL, UnlockLevelCallback) == 0;
}
RE_HOOK(0x004213E0, UnlockLevelCallback);

// Source size (not the surface size); 0 x 0 for a free slot.
void __fastcall d3dtex_GetSize(u16 texture, u16* width, u16* height)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    if (!t) {
        *height = 0;
        *width = 0;
        return;
    }
    *width = t->srcW;
    *height = t->srcH;
}
RE_HOOK(0x00421430, d3dtex_GetSize);

// Quirk: all 32 flag bits are compared with the 16 bits given.
u8 __fastcall d3dtex_FlagsEqual(u16 texture, u16 flags)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    return t && t->flags == flags;
}
RE_HOOK(0x00421480, d3dtex_FlagsEqual);

// Describe a texture for rewriting it: the buffer holds the surface bytes and then the palette. No lock yet.
void __fastcall d3dtex_TexAnimBeginLock(u16 texture, HalTexLock* lock)
{
    lock->texIdx = texture;
    lock->bufferSize = g_d3dTextures[texture]->byteSize;
    memcpy(lock->colourKey, &g_d3dTextures[texture]->colourKey, 4);
    lock->texFlags = (u16)g_d3dTextures[texture]->flags;
    if (g_d3dTextures[texture]->palIdx != 0xffff)
        lock->bufferSize += g_d3dPalettes[g_d3dTextures[texture]->palIdx].count * 3u;
    lock->ownsBuffer = 0;
}
RE_HOOK(0x004214C0, d3dtex_TexAnimBeginLock);

// Copy the surface and the palette of a texture to `dst`.
void __fastcall d3dtex_TexAnimReadBack(u8* dst, HalTexLock* lock)
{
    D3DTexRecord** slot = &g_d3dTextures[(u16)lock->texIdx];
    D3DTexRecord* t = *slot;
    u32 size = lock->bufferSize;
    if (t->palIdx != 0xffff)
        size -= g_d3dPalettes[t->palIdx].count * 3u;
    DDSURFACEDESC2 desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    if (t->surface->lpVtbl->Lock(t->surface, NULL, &desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL) == 0) {
        memcpy(dst, desc.lpSurface, size);
        (*slot)->surface->lpVtbl->Unlock((*slot)->surface, NULL);
    }
    u16 palette = (*slot)->palIdx;
    if (palette != 0xffff) {
        u32 n = g_d3dPalettes[palette].count * 3u;
        memcpy(dst + size, d3dtex_GetPaletteData(palette), n);
    }
}
RE_HOOK(0x00421550, d3dtex_TexAnimReadBack);

// Write a buffer back to the surface (assumes pitch == width * bytes per pixel) and the palette.
void __fastcall d3dtex_TexAnimUnlock(HalTexLock* lock, u8* src)
{
    D3DTexRecord** slot = &g_d3dTextures[(u16)lock->texIdx];
    D3DTexRecord* t = *slot;
    u32 size = lock->bufferSize;
    if (t->palIdx != 0xffff)
        size -= g_d3dPalettes[t->palIdx].count * 3u;
    DDSURFACEDESC2 desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    HRESULT hr = t->surface->lpVtbl->Lock(t->surface, NULL, &desc, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
    if (hr == 0) {
        memcpy(desc.lpSurface, src, size);
        hr = (*slot)->surface->lpVtbl->Unlock((*slot)->surface, NULL);
        if (hr != 0)
            d3d_ReportError((const char*)RE_ADDR(0x0051FA7C), hr);  // "texanim-unlock"
    } else {
        d3d_ReportError((const char*)RE_ADDR(0x0051FA6C), hr);      // "texanim-lock"
    }
    u16 palette = (*slot)->palIdx;
    if (palette != 0xffff) {
        memcpy(d3dtex_GetPaletteData(palette), src + size, g_d3dPalettes[palette].count * 3u);
        d3dtex_UploadPaletteEntries(palette, g_d3dPalettes[palette].count);
    }
}
RE_HOOK(0x00421670, d3dtex_TexAnimUnlock);

void* __fastcall d3dtex_LockSurface(u16 texture)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    if (!t)
        return NULL;
    DDSURFACEDESC2 desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    if (t->surface->lpVtbl->Lock(t->surface, NULL, &desc, DDLOCK_WAIT, NULL) != 0)
        return NULL;
    return desc.lpSurface;
}
RE_HOOK(0x00421830, d3dtex_LockSurface);

void __fastcall d3dtex_UnlockSurface(u16 texture)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    if (t)
        t->surface->lpVtbl->Unlock(t->surface, NULL);
}
RE_HOOK(0x004218B0, d3dtex_UnlockSurface);

// 0xffff for a free slot is not handled: the slot must be in use.
void __fastcall d3dtex_GetPixelFormatDesc(u16 texture, HalPixelFormatDesc* out)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    const DDPIXELFORMAT* pf = t->pf;
    u32 flags = pf->dwFlags;
    if (flags & DDPF_PALETTEINDEXED4) {
        out->bpp = 4;
        out->type = 1;
        return;
    }
    if (flags & DDPF_PALETTEINDEXED8) {
        out->bpp = 8;
        out->type = 2;
        return;
    }
    if (!(flags & DDPF_LUMINANCE)) {
        out->type = 4;
        out->bpp = (u8)pf->dwRGBBitCount;
        d3dtex_MaskToShiftBits(&out->rShift, &out->rBits, t->pf->dwRBitMask);
        d3dtex_MaskToShiftBits(&out->gShift, &out->gBits, t->pf->dwGBitMask);
        d3dtex_MaskToShiftBits(&out->bShift, &out->bBits, t->pf->dwBBitMask);
        d3dtex_MaskToShiftBits(&out->aShift, &out->aBits, t->pf->dwRGBAlphaBitMask);
        return;
    }
    out->type = 8;
    out->bpp = (u8)pf->dwRGBBitCount;
    d3dtex_MaskToShiftBits(&out->gShift, &out->gBits, t->pf->dwRBitMask);
    d3dtex_MaskToShiftBits(&out->aShift, &out->aBits, t->pf->dwRGBAlphaBitMask);
    out->rBits = out->bBits = out->gBits;
    out->rShift = out->bShift = out->gShift;
}
RE_HOOK(0x004218E0, d3dtex_GetPixelFormatDesc);

u32 __fastcall d3dtex_GetFlags(u16 texture)
{
    return g_d3dTextures[texture]->flags;
}
RE_HOOK(0x00421A10, d3dtex_GetFlags);

u8 d3d_IsAlphaTestSupported(void)
{
    return g_d3d.useAlphaTest;
}
RE_HOOK(0x00421A30, d3d_IsAlphaTestSupported);

// Index of the lowest set bit and the length of the run of set bits there. A zero mask gives 0 / 0.
void __fastcall d3dtex_MaskToShiftBits(u8* outShift, u8* outBits, u32 mask)
{
    u32 bit = 1;
    *outShift = 0;
    if (!(mask & 1)) {
        while (*outShift < 0x20) {
            bit <<= 1;
            (*outShift)++;
            if (mask & bit)
                break;
        }
    }
    u8 shift = *outShift;
    if (shift == 0x20) {
        *outShift = 0;
        *outBits = 0;
        return;
    }
    u8 n = shift;
    while ((mask & bit) && n < 0x20) {
        bit <<= 1;
        n++;
    }
    *outBits = n - shift;
}
RE_HOOK(0x004217B0, d3dtex_MaskToShiftBits);

void d3dtex_FreeAll(void)
{
    for (int i = 0; i < 0x800; i++)
        d3dtex_FreeTexture((u16)i);
    for (int i = 0; i < 0x800; i++)
        d3dtex_FreePalette((u16)i);
}
RE_HOOK(0x00422630, d3dtex_FreeAll);
