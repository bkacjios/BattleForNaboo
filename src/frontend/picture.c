// Pictures of the menu pages. The names suggest that they were once loaded in the background: the calls to start, stop
// and wait are still there, but empty.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/jpeg.h"
#include "frontend/picture.h"
#include "main/random.h"

#include <string.h>

#define g_PictureNextId     RE_GLOBAL(0x0052BE18, u32)
#define g_PictureKind       RE_GLOBAL(0x00555BBC, u32)              // of the job; nothing reads these three
#define g_PictureId         RE_GLOBAL(0x00555BC0, u32)
RE_VAR(0x00555BC4, const Picture* P32, g_PictureWanted);
RE_VAR_DEF(0x00555BC4, 4, const Picture* P32, g_PictureWanted);
#define g_PictureLoadedId   RE_GLOBAL(0x00555C08, u32)
RE_VAR(0x00555F3C, u8* P32, g_PictureBuffer);   // colours of a tile, at 0x800 its alpha
RE_VAR_DEF(0x00555F3C, 4, u8* P32, g_PictureBuffer);
RE_VAR(0x00556044, u16* P32, g_PictureTiles);   // materials
RE_VAR_DEF(0x00556044, 4, u16* P32, g_PictureTiles);

void __cdecl Picture_NopInit(void)
{
}
RE_HOOK(0x004AFA50, Picture_NopInit);

void __cdecl Picture_NopFree(void)
{
}
RE_HOOK(0x004AFA70, Picture_NopFree);

u8 __fastcall Picture_IsLoaded(u32 id)
{
    return g_PictureLoadedId == id;
}
RE_HOOK(0x004AFA90, Picture_IsLoaded);

void __cdecl Picture_NopWait(void)
{
}
RE_HOOK(0x004AFAB0, Picture_NopWait);

// Returns the id of the picture.
u32 __fastcall Picture_Load(const Picture* picture)
{
    const u32 id = g_PictureNextId;
    g_PictureId = id;
    g_PictureKind = 2;
    g_PictureWanted = picture;

    JpegConfig cfg = { 0 };
    cfg.flags = JPEG_ANYSIZE;
    cfg.mode = picture->flags & 7;
    if (cfg.mode == 0)
        cfg.mode = JPEG_RGB555;
    cfg.tileW = picture->tileW;
    cfg.tileH = picture->tileH;

    HalMaterial material = { .flags = 1 };
    HalTexInfo texture = { 0 };
    texture.name = material.name;
    texture.mipCount = 1;
    texture.width = picture->tileW;
    texture.height = picture->tileH;
    texture.mip[0] = g_PictureBuffer;
    texture.mip[1] = g_PictureBuffer + 0x800;
    texture.flags = cfg.mode | picture->flags;

    char path[0x40];
    u8 err;
    strcpy(path, picture->name);
    JpegDec* colours = JpegDec_Create(path, &cfg, &err);
    JpegDec* alpha = NULL;
    if (picture->alphaName != NULL) {
        cfg.mode = picture->flags & 0x8000000 ? JPEG_GREY4 : JPEG_GREY8;
        alpha = JpegDec_Create(picture->alphaName, &cfg, &err);
    }
    if (colours != NULL) {
        u16 i = 0;
        do {
            JpegDec_DecodeStrip(colours, g_PictureBuffer, 0);
            if (alpha != NULL)
                JpegDec_DecodeStrip(alpha, g_PictureBuffer + 0x800, 0);
            hal_MaterialReload(g_PictureTiles[picture->firstTile + i], &material, &texture, 0);
        } while (++i != picture->numTiles);
        if (alpha != NULL)
            JpegDec_Free(alpha);
        JpegDec_Free(colours);
        g_PictureLoadedId = id;
    } else if (alpha != NULL) {
        JpegDec_Free(alpha);
    }
    g_PictureNextId += (Random_Next() & 0x3f) + 1;
    return id;
}
RE_HOOK(0x004AFAD0, Picture_Load);
