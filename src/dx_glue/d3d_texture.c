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

#define g_d3dTexFormats     RE_ARRAY(0x0059E3E0, D3DTexFormat)      // [D3D_MAX_TEXFORMATS]
#define g_d3dNumTexFormats  RE_GLOBAL(0x0059E6A0, u8)
#define g_d3dTexFormatIndex RE_ARRAY(0x0053AEE0, u32)               // [D3D_FMT_COUNT]
#define g_d3dPaletteScratch RE_ARRAY(0x0053ABE0, u8)                // [0x300] the palette of the texture being made
#define g_d3dUVQuirkMode    RE_GLOBAL(0x0059E83A, u8)
#define g_d3dUVQuirks       RE_ARRAY(0x0051F988, D3DUVQuirk)        // ends with vendor 0

typedef struct D3DUVQuirk {
    u32 vendor;
    u32 device;
    u8  mode;
    u8  pad_09[3];
} D3DUVQuirk;

#define IDENT ((const DDDEVICEIDENTIFIER2*)g_ddraw.ident)
#define DEVCAPS ((D3DDEVICEDESC7*)g_d3d.caps)

// Cards that need other texture coordinate corrections.
void d3dtex_SelectUVQuirkMode(void)
{
    g_d3dUVQuirkMode = 0;
    for (u32 i = 0; g_d3dUVQuirks[i].vendor; i++) {
        if (g_d3dUVQuirks[i].vendor == IDENT->dwVendorId && g_d3dUVQuirks[i].device == IDENT->dwDeviceId) {
            g_d3dUVQuirkMode = g_d3dUVQuirks[i].mode;
            return;
        }
    }
}
RE_HOOK(0x00422240, d3dtex_SelectUVQuirkMode);

// Note the formats the device can texture from, at most 16. Fourcc formats and others are skipped.
s32 __stdcall d3dtex_EnumFormatCallback(struct _DDPIXELFORMAT* pf, void* context)
{
    (void)context;
    if (g_d3dNumTexFormats == D3D_MAX_TEXFORMATS)
        return 0;
    u32 flags = pf->dwFlags;
    D3DTexFormat* e = &g_d3dTexFormats[g_d3dNumTexFormats];
    if (flags & DDPF_LUMINANCE) {
        if (IDENT->dwVendorId == 0x121a && IDENT->dwDeviceId == 9)      // 3dfx
            return 1;
        g_d3dNumTexFormats++;
        e->flags = D3D_TEXKIND_LUMINANCE;
        d3dtex_MaskToShiftBits(&e->gShift, &e->gBits, pf->dwLuminanceBitMask);
        d3dtex_MaskToShiftBits(&e->aShift, &e->aBits, pf->dwLuminanceAlphaBitMask);
    } else if ((flags & DDPF_PALETTEINDEXED4) && !(IDENT->dwVendorId == 0x1163 && IDENT->dwDeviceId == 0x2000)) {
        e->flags = D3D_TEXKIND_P4;
        memcpy(e->pf, pf, sizeof e->pf);
        g_d3dNumTexFormats++;
        return 1;
    } else if (flags & DDPF_PALETTEINDEXED8) {
        e->flags = D3D_TEXKIND_P8;
        memcpy(e->pf, pf, sizeof e->pf);
        g_d3dNumTexFormats++;
        return 1;
    } else if (flags & DDPF_RGB) {
        if (pf->dwRGBBitCount == 32)
            e->flags = D3D_TEXKIND_RGB32;
        else if (pf->dwRGBBitCount == 16)
            e->flags = D3D_TEXKIND_RGB16;
        else
            return 1;
        g_d3dNumTexFormats++;
        d3dtex_MaskToShiftBits(&e->rShift, &e->rBits, pf->dwRBitMask);
        d3dtex_MaskToShiftBits(&e->gShift, &e->gBits, pf->dwGBitMask);
        d3dtex_MaskToShiftBits(&e->bShift, &e->bBits, pf->dwBBitMask);
        d3dtex_MaskToShiftBits(&e->aShift, &e->aBits, pf->dwRGBAlphaBitMask);
    } else {
        return 1;
    }
    if (e->aBits)
        e->flags |= 0x80000000;
    memcpy(e->pf, pf, sizeof e->pf);
    return 1;
}
RE_HOOK(0x004222B0, d3dtex_EnumFormatCallback);

static inline s32 Distance(u8 have, s32 want)
{
    s32 d = have - want;
    return d < 0 ? -d : d;
}

// Keep format `index` if its channels are closer to r, g, b, a bits in total than the best so far, or as close with no
// larger worst channel. a = 0: the alpha bits do not matter.
void __fastcall d3dtex_ScoreFormat(s32* bestIndex, s32* bestSum, s32* bestMax, s32 index, u8 r, u8 g, u8 b, u8 a)
{
    const D3DTexFormat* e = &g_d3dTexFormats[index];
    s32 dr = Distance(e->rBits, r);
    s32 dg = Distance(e->gBits, g);
    s32 db = Distance(e->bBits, b);
    s32 da = a ? Distance(e->aBits, a) : 0;
    s32 max = dr > dg ? dr : dg;
    max = db > max ? db : max;
    max = da > max ? da : max;
    s32 sum = dr + dg + db + da;
    if (sum < *bestSum || (sum == *bestSum && max <= *bestMax)) {
        *bestIndex = index;
        *bestSum = sum;
        *bestMax = max;
    }
}
RE_HOOK(0x00422500, d3dtex_ScoreFormat);

static inline u32 Kind(const D3DTexFormat* e)
{
    return e->flags & 7;
}

static inline u8 IsRGB(const D3DTexFormat* e)
{
    return Kind(e) == D3D_TEXKIND_RGB16 || Kind(e) == D3D_TEXKIND_RGB32;
}

// The RGB format closest to r, g, b, a bits; 0xffff if there is none.
static inline u32 FindRGB(u8 needAlpha, u8 r, u8 g, u8 b, u8 a)
{
    s32 index = 0xffff, sum = 0x100, max = 0x100;
    for (s32 i = 0; i < g_d3dNumTexFormats; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (IsRGB(e) && (!needAlpha || (e->flags & 0x80000000)))
            d3dtex_ScoreFormat(&index, &sum, &max, i, r, g, b, a);
    }
    return index;
}

// Forget all textures and palettes, list the device's texture formats and choose one for every use. RGB formats count
// 0x20 extra where a paletted or luminance one would do.
void d3dtex_Init(void)
{
    memset(g_d3dTextures, 0, 0x800 * sizeof g_d3dTextures[0]);
    for (int i = 0; i < 0x800; i++)
        g_d3dPalettes[i].rgb = NULL;
    d3dtex_SelectUVQuirkMode();
    g_d3dNumTexFormats = 0;
    g_d3d.device->lpVtbl->EnumTextureFormats(g_d3d.device, (LPD3DENUMPIXELFORMATSCALLBACK)d3dtex_EnumFormatCallback,
                                             NULL);

    g_d3dTexFormatIndex[D3D_FMT_RGB1555] = FindRGB(0, 5, 5, 5, 1);
    g_d3dTexFormatIndex[D3D_FMT_RGB1555_ALPHA] = FindRGB(1, 5, 5, 5, 8);
    g_d3dTexFormatIndex[D3D_FMT_RGB24] = FindRGB(0, 8, 8, 8, 0);
    g_d3dTexFormatIndex[D3D_FMT_RGBA32] = FindRGB(1, 8, 8, 8, 8);

    s32 count = g_d3dNumTexFormats;
    s32 index, best;

    // 4 bit paletted: any paletted format before an RGB one.
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < count; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (IsRGB(e)) {
            s32 score = Distance(e->bBits, 8) + Distance(e->gBits, 8) + Distance(e->rBits, 8) + 0x20;
            if (score < best) {
                index = i;
                best = score;
            }
        } else if (Kind(e) == D3D_TEXKIND_P4 || Kind(e) == D3D_TEXKIND_P8) {
            s32 score = Distance(e->bBits, 8) + Distance(e->gBits, 8) + Distance(e->rBits, 8);
            if (score < best || (score == best && Kind(e) == D3D_TEXKIND_P4)) {
                index = i;
                best = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_P4] = index;

    // Paletted with transparency.
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < count; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (IsRGB(e) && (e->flags & 0x80000000)) {
            s32 score = Distance(e->aBits, 8) + Distance(e->bBits, 8) + Distance(e->gBits, 8) + Distance(e->rBits, 8);
            if (score < best) {
                index = i;
                best = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_P8_KEYED] = index;
    g_d3dTexFormatIndex[D3D_FMT_P8_ALPHA] = index;

    // 8 bit paletted.
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < count; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        s32 score;
        if (IsRGB(e))
            score = Distance(e->bBits, 8) + Distance(e->gBits, 8) + Distance(e->rBits, 8) + 0x20;
        else if (Kind(e) == D3D_TEXKIND_P8)
            score = Distance(e->bBits, 8) + Distance(e->gBits, 8) + Distance(e->rBits, 8);
        else
            continue;
        if (score < best) {
            index = i;
            best = score;
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_P8] = index;

    // 4 bit intensity: 4 bit luminance first.
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < count; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (IsRGB(e)) {
            s32 score = Distance(e->gBits, 4) * 2 + Distance(e->bBits, 4) + 0x20;
            if (score < best) {
                index = i;
                best = score;
            }
        } else if (Kind(e) == D3D_TEXKIND_LUMINANCE) {
            s32 score = Distance(e->gBits, 4);
            if (score <= best) {
                index = i;
                best = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_I4] = index;

    // 4 bit intensity with alpha.
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < count; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (!(e->flags & 0x80000000))
            continue;
        if (Kind(e) == D3D_TEXKIND_LUMINANCE) {
            s32 score = Distance(e->aBits, 4) + Distance(e->gBits, 4);
            if (score <= best) {
                index = i;
                best = score;
            }
        } else if (IsRGB(e)) {
            s32 score = Distance(e->gBits, 4) * 2 + Distance(e->aBits, 4) + 0x20 + Distance(e->bBits, 4);
            if (score < best) {
                index = i;
                best = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_I4_ALPHA] = index;

    // 8 bit intensity.
    s32 max = 0x100;
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < g_d3dNumTexFormats; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (IsRGB(e)) {
            d3dtex_ScoreFormat(&index, &best, &max, i, 8, 8, 8, 0);
        } else if (Kind(e) == D3D_TEXKIND_LUMINANCE) {
            s32 score = Distance(e->gBits, 8);
            if (score <= best) {
                index = i;
                best = max = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_I8] = index;

    // 8 bit intensity with alpha.
    max = 0x100;
    index = 0xffff;
    best = 0x100;
    for (s32 i = 0; i < g_d3dNumTexFormats; i++) {
        const D3DTexFormat* e = &g_d3dTexFormats[i];
        if (!(e->flags & 0x80000000))
            continue;
        if (IsRGB(e)) {
            d3dtex_ScoreFormat(&index, &best, &max, i, 8, 8, 8, 8);
        } else if (Kind(e) == D3D_TEXKIND_LUMINANCE) {
            s32 score = Distance(e->aBits, 8) + Distance(e->gBits, 8);
            if (score <= best) {
                index = i;
                best = max = score;
            }
        }
    }
    g_d3dTexFormatIndex[D3D_FMT_I8_ALPHA] = index;
}
RE_HOOK(0x00421A50, d3dtex_Init);

// Surface size (powers of two within the device's limits), format, byte size and texture coordinate corrections of a
// texture. Returns the format's DDPIXELFORMAT.
// Quirk: only a too wide surface is made to fit the largest aspect ratio, not a too tall one.
struct _DDPIXELFORMAT* __fastcall d3dtex_ChooseFormat(u16* width, u16* height, struct _DDPIXELFORMAT* pfOut,
                                                      f32* uScale, f32* vScale, f32* uOffset, f32* vOffset,
                                                      u32* byteSize, D3DTexRecord* t)
{
    u32 flags = t->flags;
    u32 use;
    // Quirk: kinds 6 and 7 take the record itself for a format.
    const D3DTexFormat* e = (const D3DTexFormat*)t;
    switch (flags & 7) {
    case 0: use = (flags & 0xc0000000) ? D3D_FMT_P8_ALPHA : D3D_FMT_P4; break;
    case 1: use = (flags & 0xc0000000) ? D3D_FMT_P8_KEYED : D3D_FMT_P8; break;
    case 2: use = (flags & 0x0c000000) ? D3D_FMT_RGB1555_ALPHA : D3D_FMT_RGB1555; break;
    case 3: use = (flags & 0x80000000) ? D3D_FMT_RGBA32 : D3D_FMT_RGB24; break;
    case 4: use = (flags & 0xec000000) ? D3D_FMT_I4_ALPHA : D3D_FMT_I4; break;
    case 5: use = (flags & 0xec000000) ? D3D_FMT_I8_ALPHA : D3D_FMT_I8; break;
    default: use = D3D_FMT_COUNT; break;
    }
    if (use != D3D_FMT_COUNT)
        e = &g_d3dTexFormats[g_d3dTexFormatIndex[use]];
    memcpy(pfOut, e->pf, sizeof e->pf);

    u8 wBits = 0, hBits = 0;
    for (u16 n = t->srcW - 1; n; n >>= 1)
        wBits++;
    for (u16 n = t->srcH - 1; n; n >>= 1)
        hBits++;
    *width = 1u << wBits;
    *height = 1u << hBits;
    if (DEVCAPS->dwMinTextureWidth < 16)
        DEVCAPS->dwMinTextureWidth = 16;
    if (DEVCAPS->dwMinTextureHeight < 16)
        DEVCAPS->dwMinTextureHeight = 16;
    if (*width < DEVCAPS->dwMinTextureWidth)
        *width = DEVCAPS->dwMinTextureWidth;
    if (*height < DEVCAPS->dwMinTextureHeight)
        *height = DEVCAPS->dwMinTextureHeight;
    if (DEVCAPS->dpcTriCaps.dwTextureCaps & D3DPTEXTURECAPS_SQUAREONLY) {
        if (*width > *height)
            *height = *width;
        else if (*width < *height)
            *width = *height;
    } else if (DEVCAPS->dwMaxTextureAspectRatio) {
        u32 aspect = DEVCAPS->dwMaxTextureAspectRatio;
        u32 h = *height;
        long double ratio = (long double)(s32)*width / (s32)h;
        if (ratio > (long double)aspect)
            *height = (u16)(s64)(ratio / (long double)aspect * (s32)h);
    }

    const DDPIXELFORMAT* pf = (const DDPIXELFORMAT*)e->pf;
    if (pf->dwFlags & DDPF_PALETTEINDEXED4)
        *byteSize = (s32)(*width * *height) / 2;
    else if (pf->dwFlags & DDPF_PALETTEINDEXED8)
        *byteSize = *width * *height;
    else
        *byteSize = pf->dwRGBBitCount * *width * *height >> 3;

    // Index 0 is for point sampling, 1 for linear.
    s32 w1 = t->srcW - 1, h1 = t->srcH - 1;
    switch (g_d3dUVQuirkMode) {
    case 0:
    case 1:
        uScale[0] = uScale[1] = (f32)((long double)w1 / *width);
        vScale[0] = vScale[1] = (f32)((long double)h1 / *height);
        uOffset[0] = uOffset[1] = (f32)(0.5L / w1);
        vOffset[0] = vOffset[1] = (f32)(0.5L / h1);
        break;
    case 2: {
        uScale[1] = (f32)((long double)w1 / *width);
        vScale[1] = (f32)((long double)h1 / *height);
        uOffset[1] = (f32)(0.5L / w1);
        vOffset[1] = (f32)(0.5L / h1);
        // Drivers from version x.x.10.1 on treat both alike.
        LARGE_INTEGER version = IDENT->liDriverVersion;
        s16 major = (s16)version.HighPart;
        if (major > 10 || (major == 10 && (s16)(version.LowPart >> 16) >= 1)) {
            uScale[0] = uScale[1];
            vScale[0] = vScale[1];
            uOffset[0] = uOffset[1];
            vOffset[0] = vOffset[1];
        } else {
            uScale[0] = (f32)((long double)w1 / *width);
            vScale[0] = (f32)((long double)h1 / *height);
            uOffset[0] = 0;
            vOffset[0] = 0;
        }
        break;
    }
    case 3:
        uScale[0] = (f32)((long double)w1 / *width);
        vScale[0] = (f32)((long double)h1 / *height);
        uOffset[0] = 0;
        vOffset[0] = (f32)(0.5L / h1);
        uScale[1] = (f32)((long double)w1 / *width);
        vScale[1] = (f32)((long double)h1 / *height);
        uOffset[1] = (f32)(0.5L / w1);
        vOffset[1] = (f32)(0.5L / h1);
        break;
    }
    return (struct _DDPIXELFORMAT*)e->pf;
}
RE_HOOK(0x00420AB0, d3dtex_ChooseFormat);

// A texture of the source image `mip` (all levels): a surface in the chosen format and its palette. Replaces
// oldTexture unless that is 0xffff. 0xffff on failure.
// Quirk: a surface that cannot be locked or unlocked is not released, and a palette made for a texture that fails is
// kept.
u16 __fastcall d3dtex_CreateTexture(u16 oldTexture, u8** mip, const u8* palette, u16 width, u16 height, u32 flags,
                                    u8 mipCount, u8 alphaPlaneShift, u32* colourKey, char* name)
{
    if ((flags & 7) == D3D_TEXKIND_P4)
        memcpy(g_d3dPaletteScratch, palette, 0x30);
    if ((flags & 7) == D3D_TEXKIND_P8)
        memcpy(g_d3dPaletteScratch, palette, 0x300);
    if (oldTexture != 0xffff)
        d3dtex_FreeTexture(oldTexture);

    u16 texture = 0;
    while (g_d3dTextures[texture]) {
        if (++texture >= 0x800)
            break;
    }
    if (texture == 0x800)
        return 0xffff;
    D3DTexRecord* t = gsys_malloc(sizeof *t, 0);
    g_d3dTextures[texture] = t;
    if (!t)
        return 0xffff;
    strcpy(t->name, name);
    t->flags = flags;
    t->srcW = width;
    t->srcH = height;
    if (flags & 0x10000000)
        t->mipCount = 1;
    else
        t->mipCount = mipCount;
    u8 hasKey = (flags & 0x40000000) != 0;
    if (hasKey)
        t->colourKey = *colourKey;

    DDSURFACEDESC2 ddsd;
    memset(&ddsd, 0, sizeof ddsd);
    ddsd.dwSize = sizeof ddsd;
    t->pf = d3dtex_ChooseFormat(&t->width, &t->height, &ddsd.ddpfPixelFormat, t->uScale, t->vScale, t->uOffset,
                                t->vOffset, &t->byteSize, t);

    u8 withMips = t->mipCount != 1 && g_d3d.mipFilter;
    ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT;
    ddsd.ddsCaps.dwCaps = DDSCAPS_TEXTURE;
    ddsd.ddsCaps.dwCaps2 = DDSCAPS2_TEXTUREMANAGE;
    if (withMips) {
        ddsd.dwFlags |= DDSD_MIPMAPCOUNT;
        ddsd.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_MIPMAP | DDSCAPS_COMPLEX;
    }
    ddsd.dwWidth = t->width;
    ddsd.dwHeight = t->height;
    if (withMips)
        ddsd.dwMipMapCount = t->mipCount;

    IDirectDrawSurface7** surface = &t->surface;
    HRESULT hr = g_ddraw.dd->lpVtbl->CreateSurface(g_ddraw.dd, &ddsd, surface, NULL);
    if (hr != 0) {
        if (!withMips)
            d3d_ReportError("creating texture surface", hr);
        goto fail;
    }
    (*surface)->lpVtbl->GetSurfaceDesc(*surface, &ddsd);
    u32 pfFlags = ddsd.ddpfPixelFormat.dwFlags;
    if (pfFlags & (DDPF_PALETTEINDEXED4 | DDPF_PALETTEINDEXED8)) {
        t->palIdx = d3dtex_CreatePalette(0xffff, g_d3dPaletteScratch, (pfFlags & DDPF_PALETTEINDEXED4) ? 0x10 : 0x100);
        if (t->palIdx == 0xffff)
            goto release;
        hr = (*surface)->lpVtbl->SetPalette(*surface, d3dtex_GetDDPalette(t->palIdx));
        if (hr != 0) {
            d3d_ReportError("setting palette", hr);
            goto release;
        }
    } else {
        t->palIdx = 0xffff;
    }

    u8 converted;
    if (withMips) {
        D3DTexLevels levels;
        d3dtex_LockLevels(t, &levels);
        if (t->mipCount > levels.count)
            t->mipCount = levels.count;
        converted = d3dtex_ConvertImage(&levels, texture, mip, g_d3dPaletteScratch, alphaPlaneShift,
                                        hasKey ? (const u8*)&t->colourKey : NULL);
        d3dtex_UnlockLevels(t);
    } else {
        hr = (*surface)->lpVtbl->Lock(*surface, NULL, &ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
        if (hr != 0) {
            d3d_ReportError("locking texture surface", hr);
            goto fail;
        }
        converted = d3dtex_ConvertImage(&ddsd, texture, mip, g_d3dPaletteScratch, alphaPlaneShift,
                                        hasKey ? (const u8*)&t->colourKey : NULL);
        hr = (*surface)->lpVtbl->Unlock(*surface, NULL);
        if (hr != 0) {
            d3d_ReportError("unlocking texture surface", hr);
            goto fail;
        }
    }

    // A paletted source kept in another format still has a palette for the game to change.
    u32 kind = t->flags & 7;
    if ((kind == D3D_TEXKIND_P4 || kind == D3D_TEXKIND_P8) && !converted)
        t->palIdx = d3dtex_CreateSoftPalette(0xffff, g_d3dPaletteScratch, kind ? 0x100 : 0x10);
    g_d3d.device->lpVtbl->PreLoad(g_d3d.device, *surface);
    (*surface)->lpVtbl->SetPriority(*surface, 0x7fffffff);
    return texture;

release:
    (*surface)->lpVtbl->Release(*surface);
fail:
    gsys_free(t);
    g_d3dTextures[texture] = NULL;
    return 0xffff;
}
RE_HOOK(0x00420530, d3dtex_CreateTexture);
