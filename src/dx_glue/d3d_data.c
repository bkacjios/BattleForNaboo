// The parts of the Direct3D 7 back end without Direct3D: palettes, what the texture records say, and the particles that the
// display list moves. The modern renderer uses them too (bgfx_glue), and with it the native Linux build.
#ifdef _WIN32
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#endif
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"

RE_FUNC(0x004DCB40, s32, __cdecl, game_Rand, (void));
RE_VAR_DEF(0x0059E6C0, 0x180, D3DState, g_d3d);
RE_VAR_DEF(0x005906A0, 0x738, DDrawState, g_ddraw);
RE_VAR_DEF(0x00594920, 0x2000, D3DTexRecord* [0x800], g_d3dTextures);
RE_VAR_DEF(0x005983E0, 0x6000, D3DPaletteRec[0x800], g_d3dPalettes);
RE_VAR_DEF(0x0059E848, 4, const void*, g_d3dUnk59e848);
RE_VAR_DEF(0x0059E858, 4, const HalVec3*, g_d3dEnvCentre);
RE_VAR(0x0059E840, const s16*, g_d3dRespawnBox);           // DL opcode 0x63: x, y, z masks, then offsets
RE_VAR_DEF(0x0059E840, 4, const s16*, g_d3dRespawnBox);
RE_VAR(0x0059E844, const s16*, g_d3dWrapBox);           // DL opcode 0x69: x, y, z minima, then sizes
RE_VAR_DEF(0x0059E844, 4, const s16*, g_d3dWrapBox);
RE_VAR(0x0059E84C, const s16*, g_d3dVelocityA);           // DL opcode 0x64: 4 s16 per entry
RE_VAR_DEF(0x0059E84C, 4, const s16*, g_d3dVelocityA);
RE_VAR(0x0059E850, const s16*, g_d3dVelocityB);           // DL opcode 0x65
RE_VAR_DEF(0x0059E850, 4, const s16*, g_d3dVelocityB);

u8* __fastcall d3dtex_GetPaletteData(u16 palette)
{
    return g_d3dPalettes[palette].rgb;
}
RE_HOOK(0x0041FCF0, d3dtex_GetPaletteData);

#ifdef _WIN32
IDirectDrawPalette* __fastcall d3dtex_GetDDPalette(u16 palette)
{
    return g_d3dPalettes[palette].ddpal;
}
RE_HOOK(0x004211D0, d3dtex_GetDDPalette);
#endif

void __fastcall d3dtex_FreePalette(u16 palette)
{
    D3DPaletteRec* p = &g_d3dPalettes[palette];
    if (!p->rgb)
        return;
    gsys_free(p->rgb);
    p->rgb = NULL;
#ifdef _WIN32
    if (p->ddpal)
        p->ddpal->lpVtbl->Release(p->ddpal);
#endif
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
#ifdef _WIN32
    if (p->ddpal)
        p->ddpal->lpVtbl->SetEntries(p->ddpal, 0, 0, count, (PALETTEENTRY*)entries);
#endif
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

#ifdef _WIN32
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
#endif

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
            rgb[(s32)(o - 3)] = rgb[o];
            rgb[(s32)(o - 2)] = rgb[o + 1];
            rgb[(s32)(o - 1)] = rgb[o + 2];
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
            rgb[o] = rgb[(s32)(o - 3)];
            rgb[o + 1] = rgb[(s32)(o - 2)];
            rgb[o + 2] = rgb[(s32)(o - 1)];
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

// DL opcode 0x61: advance the particles of a heightmap cell. An old particle is moved into the respawn box, or disabled
// (flags 0x4000 clear). flags: 0x2000 no ageing, 0x40 and 0x20 age into the two bytes, 0x380 and 0x1c00 the two
// velocity tables (indexed by state byte, age or vertex), 8 wrap around the box. *age keeps the last computed age, which
// particles without ageing use.
void d3d_UpdateParticles(const DLCmdMovePoints* cmd, u32* age)
{
    HalPoint* pt = cmd->points;
    HalPointState* st = cmd->state;
    s32 dt = cmd->dt;
    u32 mask = cmd->cell->enabled;
    s32 min[3], max[3], size[3];
    if (cmd->flags & 8) {
        for (int k = 0; k < 3; k++) {
            min[k] = g_d3dWrapBox[k];
            size[k] = g_d3dWrapBox[4 + k];
            max[k] = size[k] + min[k];
        }
    }
    for (u32 i = 0; i < 32; i++, pt++, st++) {
        u32 bit = 1u << i;
        if (!(mask & bit))
            continue;
        s16* v = pt->pos;
        if (!(cmd->flags & 0x2000)) {
            st->age += (u16)(((u32)st->rate * (u32)dt) >> 12);
            if (st->age >= 0x1000) {
                do {
                    st->age += 0xf000;
                    if (!(cmd->flags & 0x4000)) {
                        mask &= ~bit;
                        goto next;
                    }
                    for (int k = 0; k < 3; k++) {
                        u16 r = (u16)game_Rand();
                        v[k] = (s16)((r & (u16)g_d3dRespawnBox[k]) + (u16)g_d3dRespawnBox[4 + k]);
                    }
                    st->age += (u16)(((u32)st->rate * (u32)dt) >> 12);
                } while (st->age >= 0x1000);
            }
            *age = st->age >> 4;
            if (cmd->flags & 0x40)
                pt->size = *age & 0xfc;
            if (cmd->flags & 0x20)
                pt->colour = *age & 0xfc;
        }
        s32 at[3];
        for (int k = 0; k < 3; k++)
            at[k] = cmd->velocity[k] * dt + (s32)((u32)(s32)v[k] << 12);
        u32 flags = cmd->flags;
        if (flags & 0x380) {
            u32 n = (flags & 0x100) ? st->velocityA : (flags & 0x80) ? *age >> 3 : i;
            for (int k = 0; k < 3; k++)
                at[k] += g_d3dVelocityA[n * 4 + k] * dt;
        }
        flags = cmd->flags;
        if (flags & 0x1c00) {
            u32 n = (flags & 0x800) ? st->velocityB : (flags & 0x400) ? *age >> 3 : i;
            for (int k = 0; k < 3; k++)
                at[k] += g_d3dVelocityB[n * 4 + k] * dt;
        }
        for (int k = 0; k < 3; k++)
            at[k] >>= 12;
        if (cmd->flags & 8) {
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
    cmd->cell->enabled = mask;
}
