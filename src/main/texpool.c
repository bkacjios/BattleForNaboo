// The texture pool of a level ("tpoolNN"): materials made from it on demand, and smaller versions of textures.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/texpool.h"

#include <stdio.h>
#include <string.h>

typedef struct PoolTexture {
    u16 id;                 // +00 0 = free
    u16 material;           // +02
    u32 offset;             // +04
    u32 colourKey;          // +08
    u8  hasColourKey;       // +0c
    u8  pad_0d[3];
} PoolTexture;              // 0x10

enum { POOL_SIZE = 0x200, TEXF_COLOURKEY = 0x8000, TEXF_MIPS = 0x100000, TEXF_ALPHA = 0x80000000, TEXF_ANYALPHA = 0xc0000000 };

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_HighColorTextures RE_GLOBAL(0x0054303D, u8)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
RE_VAR(0x005448E4, PoolTexture* P32, g_PoolTextures);   // [POOL_SIZE]
RE_VAR_DEF(0x005448E4, 4, PoolTexture* P32, g_PoolTextures);
#define g_PoolRes           RE_GLOBAL(0x005448E8, s32)
#define g_PoolCount         RE_GLOBAL(0x005448F4, u32)
RE_VAR(0x005448F8, u8* P32, g_CheckerMips);
RE_VAR_DEF(0x005448F8, 4, u8* P32, g_CheckerMips);
#define g_CheckerColours    RE_ARRAY(0x005234D4, u8)                // [3][2][4]

void __cdecl TexPool_Init(void)
{
    g_PoolTextures = gsys_malloc(POOL_SIZE * sizeof(PoolTexture), 0);
    g_PoolCount = 0;
    for (s32 i = 0; i < POOL_SIZE; i++)
        g_PoolTextures[i].id = 0;
    s32 level = g_StartLevel;
    if (level > 0x14)
        level = (level != 0x15) + 15;
    char name[80];
    sprintf(name, "tpool%02d", level);
    g_PoolRes = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
}
RE_HOOK(0x00439AA0, TexPool_Init);

void __cdecl Nop_439B60(void) {}
RE_HOOK(0x00439B60, Nop_439B60);
void __cdecl Nop_439B80(void) {}
RE_HOOK(0x00439B80, Nop_439B80);
void __cdecl Nop_439BA0(void) {}
RE_HOOK(0x00439BA0, Nop_439BA0);
void __cdecl Nop_439BC0(void) {}
RE_HOOK(0x00439BC0, Nop_439BC0);

// Checkerboards in other colours for each size, to see the mip levels. Nothing uses them.
static void MakeCheckerMips(void)
{
    u8* out = g_CheckerMips = gsys_malloc((64 * 64 + 32 * 32 + 16 * 16) * 3, 0);
    const u8* colours = g_CheckerColours;
    for (s32 size = 64; size >= 16; size >>= 1, colours += 8) {
        for (s32 y = 0; y < size; y++) {
            for (s32 x = 0; x < size; x++) {
                const u8* c = &colours[((y < size / 2) == (x >= size / 2)) * 4];
                *out++ = c[0];
                *out++ = c[1];
                *out++ = c[2];
            }
        }
    }
}

// Bytes for two pixels.
static u32 PixelSize2(u32 flags)
{
    switch (flags & 7) {
    case 1: return 2;
    case 2: return 4;
    case 3: return flags & TEXF_ALPHA ? 8 : 6;
    case 4: return flags & TEXF_ANYALPHA ? 2 : 1;
    case 5: return flags & TEXF_ANYALPHA ? 4 : 2;
    }
    return 1;
}

// The slot of a texture, loaded if it is new. Quirk: a full pool is not noticed.
u16 __fastcall TexPool_Get(const TexDesc* desc)
{
    if (g_CheckerMips == NULL)
        MakeCheckerMips();
    u16 slot = POOL_SIZE;
    for (s32 i = 0; i < POOL_SIZE; i++) {
        if (g_PoolTextures[i].id == desc->id)
            return i;
        if (g_PoolTextures[i].id == 0 && slot == POOL_SIZE)
            slot = i;
    }
#ifdef RE_FIXES
    if (slot == POOL_SIZE)
        return 0;
#endif
    g_PoolCount++;
    HalMaterial material;
    memset(&material, 0, sizeof material);
    sprintf(material.name, "%04x", desc->id);
    HalTexInfo tex;
    memset(&tex, 0, sizeof tex);
    tex.palette = (u8*)desc->palette;
    tex.name = material.name;
    tex.width = desc->width ? desc->width : 256;
    tex.height = desc->height ? desc->height : 256;
    tex.mipCount = (desc->mips >> 4) & 7;
    tex.alphaPlaneShift = 0;
    tex.flags = desc->flags;
    if (tex.mipCount > 1)
        tex.flags |= TEXF_MIPS;
    if (tex.flags & TEXF_COLOURKEY)
        tex.colourKey = desc->colourKey;
    else
        tex.colourKey = desc->colour[0] | desc->colour[1] << 8 | desc->colour[2] << 16;
    u32 size = (u32)tex.height * tex.width * PixelSize2(tex.flags) >> 1;
    u8* data = gsys_malloc(size, 0);
    gsys_GetData(g_GameThreadId, NULL, g_PoolRes, desc->offset, size, data);
    tex.mip[0] = data;
    if (!g_HighColorTextures)
        Texture_ReduceColours(&tex);
    if (g_LevelHasRooms)
        Texture_HalveSize(&tex);
    if (Texture_MakeMips(&tex)) {
        gsys_free(data);
        data = tex.mip[0];
    }
    u16 id = hal_MaterialCreateAuto(&material, &tex, 0);
    gsys_free(data);
    PoolTexture* entry = &g_PoolTextures[slot];
    entry->id = desc->id;
    entry->material = id;
    entry->offset = desc->offset;
    entry->colourKey = desc->colourKey;
    entry->hasColourKey = (desc->flags >> 15) & 1;
    return slot;
}
RE_HOOK(0x00439BE0, TexPool_Get);

const TexDesc* __fastcall TexDesc_Next(const TexDesc* desc)
{
    u32 colours;
    switch (desc->flags & 7) {
    case 0:  colours = 16; break;
    case 1:  colours = 256; break;
    default: return (const TexDesc*)desc->palette;
    }
    return (const TexDesc*)(desc->palette + colours * (desc->flags & TEXF_ALPHA ? 4 : 3));
}
RE_HOOK(0x00439F50, TexDesc_Next);

u16 __fastcall TexPool_GetMaterial(u16 slot)
{
    return g_PoolTextures[slot].material;
}
RE_HOOK(0x00439FA0, TexPool_GetMaterial);

// Always 0 in the released game.
u8 __fastcall TexPool_IsTransparent(u16 slot)
{
    (void)slot;
    return 0;
}
RE_HOOK(0x00439FD0, TexPool_IsTransparent);

static u8 IsPowerOf2(s32 n)
{
    while ((n & 1) == 0)
        n >>= 1;
    return n <= 1;
}

static u8 IsRgb24(const HalTexInfo* tex)
{
    return (tex->flags & 7) == 3 && (tex->flags & TEXF_ALPHA) == 0;
}

// Replaces the data by a copy with smaller levels, for 24 and 16 bit textures with sizes that are powers of 2. The caller
// frees the old data if this returns 1.
u8 __fastcall Texture_MakeMips(HalTexInfo* tex)
{
    s32 width = (s16)tex->width, height = (s16)tex->height;
    if (!IsPowerOf2(width) || !IsPowerOf2(height))
        return 0;
    u32 pixels = height * width;
    s32 level;
    if (IsRgb24(tex)) {
        u8* data = gsys_malloc(((pixels >> 1) + pixels + (pixels >> 2)) * 3, 0);
        memcpy(data, tex->mip[0], pixels * 3);
        tex->mip[0] = data;
        s32 offset = 0;
        for (level = 1; level < 3; level++) {
            if (width >> level <= 4 || height >> level <= 4)
                break;
            s32 w = width >> (level - 1), h = height >> (level - 1);
            s32 next = offset + h * w * 3;
            tex->mip[level] = data + next;
            Texture_Halve24(tex->mip[level], data + offset, w, h, 255, 255, 255);
            offset = next;
        }
    } else if ((tex->flags & 7) == 2) {
        for (s32 i = 1; i < 4; i++)
            pixels += pixels >> i;
        u8* data = gsys_malloc(pixels * 2, 0);
        memset(data, 0xff, pixels * 2);
        memcpy(data, tex->mip[0], height * width * 2);
        tex->mip[0] = data;
        s32 offset = 0;
        for (level = 1; level < 4; level++) {
            if (width >> level <= 4 || height >> level <= 4)
                break;
            offset += (height >> (level - 1)) * (width >> (level - 1)) * 2;
            tex->mip[level] = data + offset;
            Texture_Downscale16(tex->mip[level], data, width, height, level);
        }
    } else {
        return 0;
    }
    tex->mipCount = level;
    return 1;
}
RE_HOOK(0x00439FF0, Texture_MakeMips);

static s32 Average5(s32 sum, s32 count)
{
    s32 v = (count / 2 + sum) / count;
    return v > 31 ? 31 : v;
}

// Averages blocks of 1 << shift pixels in both directions, for 5:5:5 pixels.
void __fastcall Texture_Downscale16(u8* out, const u8* in, s32 width, s32 height, s32 shift)
{
    s32 block = 1 << shift;
    for (s32 y = 0; y < height; y += block) {
        for (s32 x = 0; x < width; x += block) {
            s32 r = 0, g = 0, b = 0;
            for (s32 v = 0; v < block; v++) {
                const u16* p = (const u16*)in + (y + v) * width + x;
                for (s32 u = 0; u < block; u++, p++) {
                    r += (*p >> 10) & 0x1f;
                    g += (*p >> 5) & 0x1f;
                    b += *p & 0x1f;
                }
            }
            s32 count = block * block;
            *(u16*)out = Average5(r, count) << 10 | Average5(g, count) << 5 | Average5(b, count);
            out += 2;
        }
    }
}
RE_HOOK(0x0043A310, Texture_Downscale16);

// Takes every other pixel of every other line, tinted by r, g and b (255 = as it is).
void __fastcall Texture_Halve24(u8* out, const u8* in, s32 width, s32 height, s32 r, s32 g, s32 b)
{
    for (s32 y = 0; y < height; y += 2) {
        for (s32 x = 0; x < width; x += 2) {
            out[0] = in[0] * r / 255;
            out[1] = in[1] * g / 255;
            out[2] = in[2] * b / 255;
            out += 3;
            in += 6;
        }
        in += width * 3;
    }
}
RE_HOOK(0x0043A4F0, Texture_Halve24);

// Turns 24 bit pixels into 5:5:5 in place. Returns 0 always.
u8 __fastcall Texture_ReduceColours(HalTexInfo* tex)
{
    if (!IsRgb24(tex))
        return 0;
    for (s32 level = 0; level < 8; level++) {
        if (tex->mip[level] == NULL)
            continue;
        const u8* in = tex->mip[level];
        u8* out = tex->mip[level];
        for (s32 y = (s16)tex->height >> level; y > 0; y--) {
            for (s32 x = (s16)tex->width >> level; x > 0; x--) {
                *(u16*)out = (in[0] & 0xf8) << 7 | (in[1] & 0xf8) << 2 | in[2] >> 3;
                in += 3;
                out += 2;
            }
        }
    }
    tex->flags = (tex->flags & ~5) | 2;
    return 0;
}
RE_HOOK(0x0043A5E0, Texture_ReduceColours);

u8 __fastcall Texture_HalveSize(HalTexInfo* tex)
{
    s32 width = (s16)tex->width, height = (s16)tex->height;
    if (!IsPowerOf2(width) || !IsPowerOf2(height))
        return 0;
    if (IsRgb24(tex))
        Texture_Halve24(tex->mip[0], tex->mip[0], width, height, 255, 255, 255);
    else if ((tex->flags & 7) == 2)
        Texture_Halve16(tex->mip[0], tex->mip[0], width, height);
    else
        return 0;
    tex->width = (s16)tex->width >> 1;
    tex->height = (s16)tex->height >> 1;
    tex->mipCount = 1;
    return 1;
}
RE_HOOK(0x0043A700, Texture_HalveSize);

// Averages 2 x 2 pixels, for 5:5:5 pixels. Works in place.
void __fastcall Texture_Halve16(u8* out, const u8* in, s32 width, s32 height)
{
    const u16* p = (const u16*)in;
    for (s32 y = 0; y < height; y += 2) {
        for (s32 x = 0; x < width; x += 2) {
            u32 a = p[0], b = p[1], c = p[width], d = p[width + 1];
            u32 red = ((a >> 10) & 0x1f) + ((b >> 10) & 0x1f) + ((c >> 10) & 0x1f) + ((d >> 10) & 0x1f);
            u32 green = ((a >> 5) & 0x1f) + ((b >> 5) & 0x1f) + ((c >> 5) & 0x1f) + ((d >> 5) & 0x1f);
            u32 blue = (a & 0x1f) + (b & 0x1f) + (c & 0x1f) + (d & 0x1f);
            *(u16*)out = ((red + 2) >> 2) << 10 | ((green + 2) >> 2) << 5 | (blue + 2) >> 2;
            out += 2;
            p += 2;
        }
        p += width;
    }
}
RE_HOOK(0x0043A7D0, Texture_Halve16);
