// 2D bitmaps: a grid of tiles, one material each, compiled to screen rectangles in a display list of their own.
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

#define g_halRenderModeFog RE_GLOBAL(0x006024D0, f32)
#define g_halViewCount     RE_GLOBAL(0x005F52A0, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, HalBitmapNode*)     // [16][0x60]; 0x40.. are the bitmaps
#define g_halBitmapDL      RE_ARRAY(0x0061BD80, u8*)
#define g_halBitmapCount   RE_GLOBAL(0x005FB874, u32)
#define g_halBitmapNodes   RE_ARRAY(0x005F52C0, HalBitmapNode)
#define g_halBitmapNodeCount RE_GLOBAL(0x005F52BC, u32)

static inline u8* EmitRect(u8* dl, f32 x, f32 y, f32 w, f32 h, const f32* uv, u8 r, u8 g, u8 b, u8 a)
{
    dl = DLReserve(dl, 0x28);
    *(f32*)(dl + 4) = x;
    *(f32*)(dl + 8) = y;
    *(f32*)(dl + 0xc) = x + w;
    *(f32*)(dl + 0x10) = y + h;
    *(f32*)(dl + 0x14) = uv[0];
    *(f32*)(dl + 0x18) = uv[1];
    *(f32*)(dl + 0x1c) = uv[2];
    *(f32*)(dl + 0x20) = uv[3];
    dl[0] = 0x40;                               // rectangle
    dl[0x24] = r;
    dl[0x25] = g;
    dl[0x26] = b;
    dl[0x27] = a;
    return dl + 0x28;
}

// Texture coordinates of the tile's corners, swapped on a flipped axis. The far edge is 1 + 1/size.
static inline void TileCoords(f32* uv, u32 flags, f32 w, f32 h)
{
    uv[0] = (flags & HALBM_FLIPX) ? (f32)(1.0f / w + 1.0f) : 0.0f;
    uv[1] = (flags & HALBM_FLIPY) ? (f32)(1.0f / h + 1.0f) : 0.0f;
    uv[2] = (flags & HALBM_FLIPX) ? 0.0f : (f32)(1.0f / w + 1.0f);
    uv[3] = (flags & HALBM_FLIPY) ? 0.0f : (f32)(1.0f / h + 1.0f);
}

// Without free positions the tiles form a grid of the first tile's size; with them every tile has its own size and an
// offset. A tile index's top two bits select one of the four colours. Opaque bitmaps are listed in g_halBitmapDL,
// translucent ones in the view's bitmap buckets by fog depth.
// Quirks: the shadow of HALBM_SHADOW moves the drawing position for all following tiles of a grid; the search for the
// first tile takes 0xFFFF as empty, the drawing 0x3FFF in the low bits; the end byte is written without a room check.
void __fastcall hal_EmitBitmap(HalBitmap* bm, const HalView* view)
{
    u32 flags = bm->flags;
    if (flags & HALBM_SHADOWFADE)
        bm->rgba[3][3] = (u8)(((u32)bm->shadowAlpha * bm->rgba[0][3]) >> 8);

    u8 r = 0xff, g = 0xff, b = 0xff, a = 0xff;
    if (flags & HALBM_COLOUR) {
        r = bm->rgba[0][0];
        g = bm->rgba[0][1];
        b = bm->rgba[0][2];
        a = bm->rgba[0][3];
    }

    u8* start = hal_DLAllocBlock()->data;
    g_halDLEnd = start + 0xfff;

    u32 mode = 0x90000;
    if (!(flags & HALBM_DEPTHTEST))
        mode = 0xb0000;
    if (!(flags & HALBM_DEPTHWRITE))
        mode |= 0x40000;
    if (flags & HALBM_POINT)
        mode |= 0x8000;
    mode |= flags & 0xfc00000;
    if (flags & (HALBM_DEPTHTEST | HALBM_DEPTHWRITE))
        g_halRenderModeFog = bm->depth;
    else
        g_halRenderModeFog = -1.0f;

    u8* dl = hal_EmitRenderMode(start, mode, view);
    dl = DLReserve(dl, 4);
    dl[0] = 0x0D;                               // culling off
    dl[1] = 0;
    dl += 4;
    dl = DLReserve(dl, 4);
    dl[0] = 0x08;                               // sort pass 0
    dl[1] = 0;
    dl += 4;

    f32 x0 = (f32)((f32)view->centerX + bm->x);
    f32 y0 = (f32)((f32)view->centerY + bm->y);
    u32 freePos = flags & HALBM_FREEPOS;
    const s16* positions = NULL;
    f32 uv[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 tileW = 0.0f, tileH = 0.0f;             // Quirk: left as they were if no tile has been sized yet
    u16 w, h;

    if (freePos) {
        positions = bm->positions;
    } else {
        int first = 0;
        while (bm->tiles[first] == 0xffff)
            first++;
        hal_MaterialGetTexSize(bm->tiles[first], &w, &h);
        f32 fw = (f32)(s16)w, fh = (f32)(s16)h;
        TileCoords(uv, flags, fw, fh);
        tileW = fw * bm->scaleX;
        tileH = fh * bm->scaleY;
        if (flags & HALBM_FLIPX)
            x0 = (f32)(bm->cols - 1) * tileW + x0;
        if (flags & HALBM_FLIPY)
            y0 = (f32)(bm->rows - 1) * tileH + y0;
    }

    u16 last = 0xffff;
    if (!(flags & HALBM_TRANS)) {
        g_halBitmapDL[g_halBitmapCount] = start;
        g_halBitmapCount++;

        f32 y = y0;
        int idx = 0;
        for (f32 row = 0.0f; (f32)bm->rows > row; row += 1.0f) {
            f32 x = x0;
            const s16* pos = positions + idx * 2;
            for (f32 col = 0.0f; (f32)bm->cols > col; col += 1.0f) {
                u16 mat = bm->tiles[idx] & 0x3fff;
                if (mat != 0x3fff) {
                    if (last != mat) {
                        dl = hal_EmitSurface(dl, mat, mode, 0);
                        last = mat;
                    }
                    if (freePos) {
                        hal_MaterialGetTexSize(mat, &w, &h);
                        f32 fw = (f32)(s16)w, fh = (f32)(s16)h;
                        TileCoords(uv, flags, fw, fh);
                        tileW = fw * bm->scaleX;
                        tileH = fh * bm->scaleY;
                        x = (f32)pos[0] * bm->scaleX + x0;
                        y = (f32)pos[1] * bm->scaleY + y0;
                    }
                    if (flags & HALBM_TILECOLOUR) {
                        const u8* c = bm->rgba[bm->tiles[idx] >> 14];
                        r = c[0];
                        g = c[1];
                        b = c[2];
                        a = c[3];
                    }
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, r, g, b, a);
                }
                x = ((flags & HALBM_FLIPX) ? -tileW : tileW) + x;
                idx++;
                pos += 2;
            }
            y = ((flags & HALBM_FLIPY) ? -tileH : tileH) + y;
        }
        dl[0] = 0x00;
        return;
    }

    u32 bucket = 0;
    if (flags & (HALBM_DEPTHTEST | HALBM_DEPTHWRITE)) {
        bucket = (u32)(s32)(bm->depth * 256.0f * 0.0009765625f);
        if (bucket >= 0x20)
            bucket = 0x1f;
    }
    if (flags & HALBM_UNSORTED) {
        g_halBitmapDL[g_halBitmapCount] = start;
        g_halBitmapCount++;
    } else {
        HalBitmapNode** head = &g_halTransBuckets[g_halViewCount * 0x60 + 0x40 + bucket];
        HalBitmapNode* node = &g_halBitmapNodes[g_halBitmapNodeCount];
        g_halBitmapNodeCount++;
        node->next = *head;
        *head = node;
        node->dl = start;
    }

    f32 y = y0;
    int idx = 0;
    for (f32 row = 0.0f; (f32)bm->rows > row; row += 1.0f) {
        f32 x = x0;
        const s16* pos = positions + idx * 2;
        for (f32 col = 0.0f; (f32)bm->cols > col; col += 1.0f) {
            u16 mat = bm->tiles[idx] & 0x3fff;
            if (mat != 0x3fff) {
                if (last != mat) {
                    dl = hal_EmitSurfaceTrans(dl, mat, mode, 0);
                    last = mat;
                }
                if (freePos) {
                    hal_MaterialGetTexSize(mat, &w, &h);
                    tileW = (f32)(s16)w * bm->scaleX;
                    if (!(tileW != 0.0f))
                        tileW = 1.0f;
                    tileH = (f32)(s16)h * bm->scaleY;
                    if (!(tileH != 0.0f))
                        tileH = 1.0f;
                    TileCoords(uv, flags, tileW, tileH);    // of the scaled size here
                    x = (f32)pos[0] * bm->scaleX + x0;
                    y = (f32)pos[1] * bm->scaleY + y0;
                }
                if (flags & HALBM_TILECOLOUR) {
                    const u8* c = bm->rgba[bm->tiles[idx] >> 14];
                    r = c[0];
                    g = c[1];
                    b = c[2];
                    a = c[3];
                }
                if (flags & HALBM_SHADOW) {
                    // the tile, then its shadow on top. Quirk: the colour index depends on HALBM_FREEPOS
                    const u8* c = bm->rgba[freePos ? bm->tiles[idx] >> 14 : 0];
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, c[0], c[1], c[2], bm->rgba[0][3]);
                    x = (f32)bm->shadowDx * 0.25f + x;
                    y = (f32)bm->shadowDy * 0.25f + y;
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, bm->rgba[3][0], bm->rgba[3][1], bm->rgba[3][2],
                                  bm->rgba[3][3]);
                } else if (flags & HALBM_DROPSHADOW) {
                    // the shadow, then the tile over it
                    u8 shadowA;
                    if (flags & HALBM_TILEFADE)
                        shadowA = (u8)(((u32)bm->rgba[freePos ? bm->tiles[idx] >> 14 : 0][3] * bm->shadowAlpha) >> 8);
                    else
                        shadowA = bm->rgba[3][3];
                    x = (f32)bm->shadowDx * 0.25f + x;
                    y = (f32)bm->shadowDy * 0.25f + y;
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, bm->rgba[3][0], bm->rgba[3][1], bm->rgba[3][2], shadowA);
                    const u8* c = bm->rgba[freePos ? bm->tiles[idx] >> 14 : 0];
                    x = x - (f32)bm->shadowDx * 0.25f;
                    y = y - (f32)bm->shadowDy * 0.25f;
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, c[0], c[1], c[2],
                                  (flags & HALBM_TILEFADE) ? c[3] : bm->rgba[0][3]);
                } else {
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, r, g, b, a);
                }
            }
            x = ((flags & HALBM_FLIPX) ? -tileW : tileW) + x;
            idx++;
            pos += 2;
        }
        y = ((flags & HALBM_FLIPY) ? -tileH : tileH) + y;
    }
    dl[0] = 0x00;
}
RE_HOOK(0x0040AC80, hal_EmitBitmap);
