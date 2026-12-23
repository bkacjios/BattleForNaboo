// Pictures from the folder "backdrop", from JPEG files or raw ones, cut into tiles of which each is a material.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/backdrop.h"
#include "main/hal_helper.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(Backdrop) == 0x34 && offsetof(Backdrop, shadow) == 0x1c, "Backdrop");
_Static_assert(sizeof(BackdropLoader) == 0x68 && offsetof(BackdropLoader, jpeg) == 0x60, "BackdropLoader");

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
x87_ret __stdcall Math_EaseInOut(f32 t);

#define g_ShadowRight       RE_ARRAY(0x005556EC, u16)               // [1] tiles of the strips
RE_VAR(0x005556F0, const u16* P32, g_BackdropHeights);   // of the next raw picture's tiles, NULL = all the same
RE_VAR_DEF(0x005556F0, 4, const u16* P32, g_BackdropHeights);
#define g_ShadowBottom      RE_ARRAY(0x005556F4, u16)               // [1]
#define g_BackdropLetter    RE_GLOBAL(0x005556F6, u8)

void __cdecl Backdrop_ClearHeights(void)
{
    g_BackdropHeights = NULL;
}
RE_HOOK(0x004AD9C0, Backdrop_ClearHeights);

void __fastcall Backdrop_SetHeights(const u16* heights)
{
    g_BackdropHeights = heights;
}
RE_HOOK(0x004AD9E0, Backdrop_SetHeights);

static void SetLayout(HalBitmap* bitmap, const BackdropFile* file, s32 tileW, s32 tileH)
{
    bitmap->cols = file->width / tileW;
    bitmap->rows = file->height / tileH;
    bitmap->scaleX = 1.0f;
    bitmap->scaleY = 1.0f;
    memset(bitmap->rgba[0], 0xff, 4);
}

static void AllocTiles(Backdrop* b)
{
    b->numTiles = (b->file->width + b->tileW - 1) / b->tileW * ((b->file->height + b->tileH - 1) / b->tileH);
    b->tiles = gsys_malloc(b->numTiles * sizeof(u16), 0);
    for (u32 i = 0; i < b->numTiles; i++)
        b->tiles[i] = 0xffff;
}

static HalBitmap* AllocBitmap(void)
{
    HalBitmap* bitmap = gsys_malloc(sizeof(HalBitmap), 0);
    memset(bitmap, 0, sizeof(HalBitmap));
    return bitmap;
}

// The name of tile n is "P", the backdrop's letter and n.
static void StartName(char* name, const Backdrop* b)
{
    strcpy(name, "P____");
    name[1] = 'A' + b->letter;
}

// "backdrop/<name>" is a JPEG file; "flags" are those of the texture and tell how it is decoded.
Backdrop* __fastcall Backdrop_Load(const char* name, u32 flags, u32 tileW, u32 tileH, u32 width, u32 height)
{
    BackdropLoader loader;
    Backdrop* b = Backdrop_Alloc(flags, tileW, tileH);
    if ((u16)width != 0 && (u16)height != 0) {
        b->scaledW = width;
        b->scaledH = height;
    }
    Backdrop_Open(b, &loader, name);
    Backdrop_DecodeTiles(b, &loader, b->numTiles);
    SetLayout(b->bitmap, b->file, (s16)tileW, (s16)tileH);
    Backdrop_Close(&loader);
    return b;
}
RE_HOOK(0x004ADA00, Backdrop_Load);

void __fastcall Backdrop_Open(Backdrop* b, BackdropLoader* loader, const char* name)
{
    BackdropFile* file = b->file;
    JpegConfig cfg = { 0 };
    cfg.tileW = b->tileW;
    cfg.tileH = b->tileH;
    cfg.srcTileW = b->scaledW;
    cfg.srcTileH = b->scaledH;
    cfg.mode = file->flags;
    cfg.flags = JPEG_ANYSIZE;
    if (b->scaledW != 0 && b->scaledH != 0)
        cfg.flags = JPEG_ANYSIZE | JPEG_SCALE;
    memset(loader, 0, sizeof(BackdropLoader));

    char path[0x30];
    u8 err;
    crt_sprintf(path, "backdrop/%s", name);
    loader->jpeg = JpegDec_Create(path, &cfg, &err);
    if (file->width == 0) {
        file->width = cfg.flags & JPEG_SCALE ? b->scaledW : loader->jpeg->width;
        file->height = cfg.flags & JPEG_SCALE ? b->scaledH : loader->jpeg->height;
        switch (file->flags) {
        case 2: b->nibbles = 4; break;
        case 3: b->nibbles = 8; break;
        case 4: b->nibbles = 1; break;
        case 5: b->nibbles = 2; break;
        }
        AllocTiles(b);
        if (b->bitmap == NULL)
            b->bitmap = AllocBitmap();
        b->bitmap->tiles = b->tiles;
        SetLayout(b->bitmap, file, b->tileW, b->tileH);
    }

    StartName(loader->material.name, b);
    loader->texture.name = loader->material.name;
    loader->texture.width = b->tileW;
    loader->texture.height = b->tileH;
    loader->texture.mipCount = 1;
    loader->texture.flags = file->flags;
    loader->texture.mip[0] = gsys_malloc(b->nibbles * b->tileH * b->tileW >> 1, 0);
}
RE_HOOK(0x004ADAF0, Backdrop_Open);

void __fastcall Backdrop_DecodeTiles(Backdrop* b, BackdropLoader* loader, u32 count)
{
    for (count &= 0xffff; count != 0; count--) {
        crt_sprintf(loader->material.name + 2, "%03ld", loader->next);
        JpegDec_DecodeStrip(loader->jpeg, loader->texture.mip[0], 0);
        b->tiles[loader->next] = hal_MaterialCreateAuto(&loader->material, &loader->texture, 0);
        loader->next++;
    }
}
RE_HOOK(0x004ADDE0, Backdrop_DecodeTiles);

void __fastcall Backdrop_Close(BackdropLoader* loader)
{
    gsys_free(loader->texture.mip[0]);
    JpegDec_Free(loader->jpeg);
}
RE_HOOK(0x004ADE70, Backdrop_Close);

Backdrop* __fastcall Backdrop_Alloc(u32 flags, u16 tileW, u32 tileH)
{
    Backdrop* b = gsys_malloc(sizeof(Backdrop), 0);
    memset(b, 0, sizeof(Backdrop));
    b->file = gsys_malloc(sizeof(BackdropFile), 0);
    memset(b->file, 0, sizeof(BackdropFile));
    b->file->flags = flags;
    b->tileW = tileW;
    b->tileH = tileH;
    b->letter = g_BackdropLetter++;
    return b;
}
RE_HOOK(0x004ADEA0, Backdrop_Alloc);

// "backdrop/<name>" is a BackdropFile. Backdrop.file still points to it when it has been freed, but nobody reads it then.
Backdrop* __fastcall Backdrop_LoadRaw(const char* name, u16 tileW, u32 tileH, u32 flag29)
{
    Backdrop* b = gsys_malloc(sizeof(Backdrop), 0);
    memset(b, 0, sizeof(Backdrop));
    char path[0x40];
    crt_sprintf(path, "backdrop/%s", name);
    BackdropFile* file = Data_LoadResourceEx(path, 0);
    b->file = file;
    b->tileW = tileW;
    b->tileH = tileH;
    b->letter = g_BackdropLetter++;

    const u32 kind = file->flags & 7;
    u32 colours = 256;
    b->nibbles = 2;
    if (kind == 0 || kind == 4) {
        b->nibbles = 1;
        colours = 16;
    }
    if (kind == 2)
        b->nibbles = 4;
    if (kind == 3)
        b->nibbles = 8;
    AllocTiles(b);
    b->bitmap = AllocBitmap();
    b->bitmap->tiles = b->tiles;

    HalMaterial material;
    HalTexInfo texture;
    memset(&material, 0, sizeof(material));
    memset(&texture, 0, sizeof(texture));
    StartName(material.name, b);
    texture.name = material.name;
    texture.width = b->tileW;
    texture.height = b->tileH;
    texture.mipCount = 1;
    texture.flags = file->flags | ((u8)flag29 ? 0x20000000 : 0);
    texture.palette = file->data;
    texture.mip[0] = gsys_malloc(b->nibbles * (b->tileH * b->tileW) >> 1, 0);
    const u8* pixels = file->data;
    if (kind != 2 && kind != 3 && kind != 4 && kind != 5)
        pixels += colours * (file->flags & 0x80000000 ? 4 : 3);

    for (s32 i = 0; i < (s32)b->numTiles; i++) {
        crt_sprintf(material.name + 2, "%03ld", i);
        const s32 cols = file->width / b->tileW;
        const u32 start = (u32)((i / cols * b->tileH * file->width + i % cols * b->tileW) * b->nibbles) >> 1;
        for (u32 y = 0; y < b->tileH; y++)
            hal_MemCopy(texture.mip[0] + (b->tileW * b->nibbles * y >> 1),
                        pixels + start + (file->width * b->nibbles * y >> 1), b->tileW * b->nibbles / 2);
        if (g_BackdropHeights != NULL)
            texture.height = g_BackdropHeights[i];
        b->tiles[i] = hal_MaterialCreateAuto(&material, &texture, 0);
    }
    gsys_free(texture.mip[0]);
    SetLayout(b->bitmap, file, b->tileW, b->tileH);
    gsys_free(file);
    g_BackdropHeights = NULL;
    return b;
}
RE_HOOK(0x004ADF30, Backdrop_LoadRaw);

// The gradients of all drop shadows, 64 pixels long and 8 wide.
void __stdcall Shadow_CreateMaterials(f32 darkest)
{
    static const char names[2][6] = { "GRAD1", "GRAD2" };
    u8 white[64 * 8], alphaRight[64 * 8], alphaBottom[64 * 8];
    for (s32 i = 0; i < 64; i++) {
        const f32 t = hal_Rounded((long double)i * 0.015625f);
        for (s32 j = 0; j < 8; j++) {
            white[i * 8 + j] = 0xff;
            long double alpha = Math_EaseInOut(t) * 1746.0f;
            if (alpha > darkest)
                alpha = darkest;
            alphaRight[i * 8 + j] = alphaBottom[j * 64 + i] = (s32)(long long)alpha;
        }
    }
    HalMaterial bottom = { .flags = 1 }, right = { .flags = 1 };
    memcpy(bottom.name, names[0], 6);
    memcpy(right.name, names[1], 6);
    HalTexInfo bottomTex = { .mip = { white, alphaBottom }, .name = "GRAD1A", .width = 64, .height = 8, .mipCount = 1,
                             .flags = 0x4000005 };
    HalTexInfo rightTex = { .mip = { white, alphaRight }, .name = "GRAD2A", .width = 8, .height = 64, .mipCount = 1,
                            .flags = 0x4000005 };
    g_ShadowBottom[0] = hal_MaterialCreateAuto(&bottom, &bottomTex, 0);
    g_ShadowRight[0] = hal_MaterialCreateAuto(&right, &rightTex, 0);
}
RE_HOOK(0x004AE420, Shadow_CreateMaterials);

void __fastcall Backdrop_AddShadow(BitmapList* list, Backdrop* b, f32 size, u32 priority)
{
    DropShadow_Create(list, &b->shadow, b->bitmap, b->file->width, b->file->height, size, priority);
}
RE_HOOK(0x004AE7D0, Backdrop_AddShadow);

void __fastcall DropShadow_Create(BitmapList* list, DropShadow* s, HalBitmap* owner, u32 width, u32 height, f32 size, u32 priority)
{
    s->bottom = gsys_malloc(sizeof(HalBitmap), 0);
    s->right = gsys_malloc(sizeof(HalBitmap), 0);
    memset(s->bottom, 0, sizeof(HalBitmap));
    memset(s->right, 0, sizeof(HalBitmap));
    s->size = size;
    s->height = height;
    s->owner = owner;
    s->width = width;
    s->bottom->tiles = g_ShadowBottom;
    s->right->tiles = g_ShadowRight;
    s->right->cols = s->right->rows = 1;
    s->bottom->cols = s->bottom->rows = 1;
    s->right->flags = 0x23;
    s->bottom->flags = 0x23;
    BitmapList_Add(list, s->bottom, priority);
    BitmapList_Add(list, s->right, priority);
}
RE_HOOK(0x004AE810, DropShadow_Create);

void __fastcall Backdrop_UpdateShadow(BitmapList* ownerList, BitmapList* list, Backdrop* b, f32 offset)
{
    Shadow_Update(ownerList, list, &b->shadow, offset);
}
RE_HOOK(0x004AE8F0, Backdrop_UpdateShadow);

// Follows the owner's place, scale, alpha and visibility.
void __fastcall Shadow_Update(BitmapList* ownerList, BitmapList* list, DropShadow* s, f32 offset)
{
    HalBitmap* bottom = s->bottom;
    HalBitmap* right = s->right;
    HalBitmap* owner = s->owner;
    bottom->scaleX = hal_Rounded(((long double)s->width + s->size) * 0.015625f);
    bottom->scaleY = hal_Rounded((long double)s->size * 0.15625f);
    right->scaleX = hal_Rounded((long double)s->size * 0.125f);
    right->scaleY = hal_Rounded((long double)s->height * 0.015625f);
    bottom->scaleX = hal_Rounded((long double)owner->scaleX * bottom->scaleX);
    right->scaleX = hal_Rounded((long double)owner->scaleX * right->scaleX);
    bottom->scaleY = hal_Rounded((long double)bottom->scaleY * owner->scaleY);
    right->scaleY = hal_Rounded((long double)owner->scaleY * right->scaleY);
    bottom->x = hal_Rounded((long double)offset + owner->x);
    bottom->y = hal_Rounded((long double)s->height * owner->scaleY + owner->y + offset);
    right->x = hal_Rounded((long double)s->width * owner->scaleX + offset + owner->x);
    right->y = hal_Rounded((long double)offset + owner->y);
    const u8 alpha = owner->rgba[0][3];
    right->rgba[0][3] = alpha;
    bottom->rgba[0][3] = alpha;
    const u8 visible = alpha != 0 ? BitmapList_IsVisible(ownerList, owner) : 0;
    BitmapList_SetVisible(list, bottom, visible);
    BitmapList_SetVisible(list, right, visible);
}
RE_HOOK(0x004AE920, Shadow_Update);
