// Sprites: camera-facing quads in view space (the 3D objects with HALOBJ_SPRITES), and 2D bitmaps: a grid of tiles, one
// material each, compiled to screen rectangles in a display list of their own.
#include <math.h>
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

RE_VAR_DEF(0x00616D04, 4, u8* P32, g_halDLEnd);

#define g_halRenderModeFog RE_GLOBAL(0x006024D0, f32)
#define g_halViewCount     RE_GLOBAL(0x005F52A0, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, void* P32)              // [16][0x60]; 0x40.. are the bitmaps
RE_VAR(0x0061BD80, u8* P32[64], g_halBitmapDL);
RE_VAR_DEF(0x0061BD80, 0x100, u8* P32[64], g_halBitmapDL);
#define g_halBitmapCount   RE_GLOBAL(0x005FB874, u32)
#define g_halBitmapNodes   RE_ARRAY(0x005F52C0, HalBitmapNode)
#define g_halBitmapNodeCount RE_GLOBAL(0x005F52BC, u32)

#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)
#define g_halSortStampInit RE_GLOBAL(0x006024C0, u8)
#define g_halSortKeys      RE_ARRAY(0x0061AD28, u8)
#define g_halSortTable     RE_ARRAY(0x006020C0, u8)
RE_VAR(0x00616D20, HalSortNode* P32[4098], g_halSortKeyHeads);
RE_VAR(0x006010C0, HalSortNode* P32[1024], g_halSortTableHeads);
#define g_halSolidList     RE_ARRAY(0x005FB880, HalSolidEntry)
#define g_halSolidCount    RE_GLOBAL(0x006024E4, u32)
#define g_halTransList     RE_ARRAY(0x00602500, HalTransEntry)
#define g_halTransCount    RE_GLOBAL(0x005FB878, u32)
#define g_halFrameParity   RE_GLOBAL(0x005F54F8, u8)
RE_VAR(0x005F52B0, f32* P32[2], g_halSpritePool);               // [2] vertex pools by frame parity
RE_VAR_DEF(0x005F52B0, 0x8, f32* P32[2], g_halSpritePool);
#define g_halSpriteVertCount RE_GLOBAL(0x006024C8, u32)
#define g_halDefaultSpriteColour RE_GLOBAL(0x0051DF68, u32)

static inline int SpriteDepth(const HalMatrix* modelView, const HalSprite* spr)
{
    const f32* m = (const f32*)modelView;
    long double x = (long double)spr->pos[0] * 0.00390625f;
    long double y = (long double)spr->pos[1] * 0.00390625f;
    long double z = (long double)spr->pos[2] * 0.00390625f;
    long double d = z * m[8] + y * m[7];
    d = x * m[6] + d;
    d += m[11];
    int bucket = (int)(d * 256.0f * 0.015625f);
    if (bucket < 0)
        bucket = 0;
    else if (bucket >= 0x200)
        bucket = 0x1ff;
    return bucket;
}

static inline void SortInsert(u8* stamps, HalSortNode* P32* heads, int bucket, HalSortNode* n)
{
    if (stamps[bucket] == g_halSortStampInit) {
        n->next = heads[bucket];
    } else {
        n->next = NULL;
        stamps[bucket] = g_halSortStampInit;
    }
    heads[bucket] = n;
}

static inline u8* EmitSpriteHeader(u8* dl, const HalObject* obj, const HalView* view)
{
    dl = hal_EmitRenderMode(dl, obj->flags, view);
    dl = DLReserve(dl, 4);
    dl[0] = 0x08;                               // sort pass 0
    dl[1] = 0;
    dl += 4;
    dl = DLReserve(dl, 4);
    dl[0] = 0x0D;                               // culling off
    dl[1] = 0;
    return dl + 4;
}

// Compiles a sprite object. Opaque sprites are sorted by texture, translucent ones by depth; both lists are always
// queued.
// Quirk: of the opaque sprites that share a texture only one is drawn, the last of the object's list.
void __fastcall hal_BuildSpriteDL(const HalMatrix* modelView, HalObject* obj, const HalView* view)
{
    int first = 0x7fffffff;                     // range of the opaque buckets
    int lastBucket = (int)0x80000000;
    u8 hasSolid = 0;
    u8 hasTrans = 0;
    HalSortNode* node = (HalSortNode*)hal_NextSortStamp();

    for (const HalSprite* spr = obj->prims; spr != NULL; spr = spr->next) {
        if (spr->flags & HALSPR_TRANS) {
            hasTrans = 1;
            int bucket = SpriteDepth(modelView, spr);
            HalSortNode* n = node++;
            n->poly = (const u32*)spr;
            SortInsert(g_halSortTable, g_halSortTableHeads, bucket, n);
        } else {
            hasSolid = 1;
            int bucket = g_halMaterials[spr->material].texture * 2 + 2;
            if (first > bucket)
                first = bucket;
            if (lastBucket < bucket)
                lastBucket = bucket;
            HalSortNode* n = node++;
            n->poly = (const u32*)spr;
            SortInsert(g_halSortKeys, g_halSortKeyHeads, bucket, n);
        }
    }

    if (hasSolid) {
        u8* dl = hal_DLAllocBlock()->data;
        g_halDLEnd = dl + 0xfff;
        obj->solidDL = dl;
        HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
        g_halSolidCount++;
        e->dl = dl;
        e->modelView = NULL;
        e->viewToModel = NULL;
        e->object = obj;
        dl = EmitSpriteHeader(dl, obj, view);
        for (int bucket = first; bucket <= lastBucket; bucket++) {
            if (g_halSortKeys[bucket] == g_halSortStampInit) {
#ifdef RE_FIXES
                for (const HalSortNode* n = g_halSortKeyHeads[bucket]; n != NULL; n = n->next) {
                    const HalSprite* spr = (const HalSprite*)n->poly;
                    dl = hal_EmitSurface(dl, spr->material, obj->flags, 0);
                    dl = hal_EmitSprite(dl, spr, modelView);
                }
#else
                const HalSprite* spr = (const HalSprite*)g_halSortKeyHeads[bucket]->poly;
                dl = hal_EmitSurface(dl, spr->material, obj->flags, 0);
                dl = hal_EmitSprite(dl, spr, modelView);
#endif
            }
        }
        dl[0] = 0x00;
    } else {
        obj->solidDL = NULL;
    }

    if (hasTrans) {
        u8* dl = hal_DLAllocBlock()->data;
        g_halDLEnd = dl + 0xfff;
        obj->transDL = dl;
        s32 depth = (s32)(modelView->t.z * 256.0f * 0.001953125f);
        if (depth < 0)
            depth = 0;
        else if (depth >= 0x40)
            depth = 0x3F;
        HalTransEntry* P32* head = (HalTransEntry* P32*)&g_halTransBuckets[g_halViewCount * 0x60 + depth];
        HalTransEntry* e = &g_halTransList[g_halTransCount];
        HalTransEntry* prev = *head;
        *head = e;
        g_halTransCount++;
        e->next = prev;
        e->dl = dl;
        e->modelView = NULL;
        e->viewToModel = NULL;
        e->object = obj;
        dl = EmitSpriteHeader(dl, obj, view);
        u32 last = 0xffffffff;
        for (int bucket = 0x3ff; bucket >= 0; bucket--) {
            if (g_halSortTable[bucket] != g_halSortStampInit)
                continue;
            const HalSortNode* n = g_halSortTableHeads[bucket];
            do {
                const HalSprite* spr = (const HalSprite*)n->poly;
                if (spr->material != last) {
                    dl = hal_EmitSurfaceTrans(dl, spr->material, obj->flags, 0);
                    last = spr->material;
                }
                dl = hal_EmitSprite(dl, spr, modelView);
                n = n->next;
            } while (n != NULL);
        }
        dl[0] = 0x00;
    } else {
        obj->transDL = NULL;
    }
}
RE_HOOK(0x00409940, hal_BuildSpriteDL);

// Puts the sprite's four corners, in view space, into the frame's sprite vertex pool and appends the vertex and quad
// commands. A sprite aligned to a direction that projects to nothing is skipped (its vertices stay allocated).
u8* __fastcall hal_EmitSprite(u8* dl, const HalSprite* spr, const HalMatrix* modelView)
{
    HalVec3 local, p;
    local.x = (f32)spr->pos[0] * 0.00390625f;
    local.y = (f32)spr->pos[1] * 0.00390625f;
    local.z = (f32)spr->pos[2] * 0.00390625f;
    hal_MtxTransformPoint(modelView, &local, &p);

    u32 used = g_halSpriteVertCount;
    g_halSpriteVertCount = used + 4;
    f32* v = g_halSpritePool[g_halFrameParity] + used * 3;
    v[2] = p.z;
    v[5] = p.z;
    v[8] = p.z;
    v[11] = p.z;

    f32 w = spr->width;
    f32 h = spr->height;
    u16 flags = spr->flags;
    if (flags & (HALSPR_ROTATE | HALSPR_ALIGN)) {
        f32 pivotX = hal_Rounded((long double)spr->pivotX * 0.00390625f);
        f32 pivotY = hal_Rounded((long double)spr->pivotY * 0.00390625f);
        f32 sine, cosine;
        if (flags & HALSPR_ALIGN) {
            HalVec3 dir, r;
            dir.x = (f32)spr->dir[0] * 0.00390625f;
            dir.y = (f32)spr->dir[1] * 0.00390625f;
            dir.z = (f32)spr->dir[2] * 0.00390625f;
            hal_MtxRotateVector(modelView, &dir, &r);
            r.z = 0.0f;
            if (r.x == 0.0f && r.y == 0.0f)
                return dl;
            hal_VecNormalize(&r);
            HalVec3 up = {0.0f, -1.0f, 0.0f};
            long double c = hal_VecDot(&up, &r);
            cosine = hal_Rounded(c);
            sine = hal_Rounded(sqrtl(1.0L - c * (long double)cosine));
            if (hal_VecCross2D(&up.x, &r.x) > 0.0f)
                sine = -sine;
        } else {
            long double angle = (flags & HALSPR_ROTATE) ? (long double)spr->angle * 0.017453292f : 0.0L;
            if (flags & HALSPR_ROT90)
                angle += 1.5707964f;
            sine = hal_Rounded(sinl(angle));
            cosine = hal_Rounded(cosl(angle));
        }

        // corners relative to the pivot: left = w/2 + pivot, top = h/2 + pivot
        long double left = (long double)w * 0.5f + pivotX;
        f32 top = hal_Rounded((long double)h * 0.5f + pivotY);
        f32 a = hal_Rounded((long double)cosine * left);
        f32 b = hal_Rounded((long double)sine * top);
        v[0] = (f32)((long double)p.x - a - b);
        f32 c = hal_Rounded((long double)sine * left);
        f32 d = hal_Rounded((long double)cosine * top);
        v[1] = (f32)((long double)c + p.y - d);
        long double right = w - left;
        long double e = right * cosine;
        f32 eStored = hal_Rounded(e);
        v[3] = (f32)(e + p.x - b);
        long double f = right * sine;
        v[4] = (f32)((long double)p.y - f - d);
        long double bottom = (long double)h - top;
        f32 g = hal_Rounded(bottom * sine);
        v[6] = (f32)((long double)p.x - a + g);
        long double i = bottom * cosine;
        v[7] = (f32)(i + c + p.y);
        v[9] = (f32)((long double)g + eStored + p.x);
        v[10] = (f32)((long double)p.y - f + i);
    } else {
        long double x = (long double)p.x - (long double)w * 0.5f;
        f32 xStored = hal_Rounded(x);
        f32 y = hal_Rounded((long double)p.y - (long double)h * 0.5f);
        v[0] = (f32)x;
        v[1] = y;
        v[3] = xStored + w;
        v[4] = y;
        v[6] = xStored;
        v[7] = y + h;
        v[9] = xStored + w;
        v[10] = y + h;
    }

    flags = spr->flags;
    f32 u0, u1, v0, v1;
    if (flags & HALSPR_FLIPU) {
        u0 = 1.0f;
        u1 = 0.0f;
    } else {
        u0 = 0.0f;
        u1 = 1.0f;
    }
    if (flags & HALSPR_FLIPV) {
        v0 = 1.0f;
        v1 = 0.0f;
    } else {
        v0 = 0.0f;
        v1 = 1.0f;
    }

    dl = DLReserve(dl, 0x14);
    DLCmdVertices* verts = (DLCmdVertices*)dl;
    verts->op = 0x0B;                           // four of floats, no normals
    verts->floatVerts = 1;
    verts->floatNormals = 1;
    verts->verts = v;
    verts->normals = NULL;
    verts->numVerts = 4;
    verts->numNormals = 0;
    dl += 0x14;

    int rotated = (spr->flags & HALSPR_ROT90) != 0;
    dl = DLReserve(dl, 0x34);
    dl[0] = 0x33;                               // textured quad
    *(u32*)(dl + 4) = ((spr->flags & HALSPR_TRANS) | 0x4600u) >> 7;   // the polygon flags
    *(u16*)(dl + 8) = 0;
    *(u16*)(dl + 0xa) = 1;
    *(u16*)(dl + 0xc) = 3;
    *(u16*)(dl + 0xe) = 2;
    *(u16*)(dl + 2) = 0;
    *(u32*)(dl + 0x10) = (spr->flags & HALSPR_OWNCOLOUR) ? spr->rgba : g_halDefaultSpriteColour;
    f32* uv = (f32*)(dl + 0x14);
    if (rotated) {
        uv[0] = u0; uv[1] = v1;
        uv[2] = u0; uv[3] = v0;
        uv[4] = u1; uv[5] = v0;
        uv[6] = u1; uv[7] = v1;
    } else {
        uv[0] = u0; uv[1] = v0;
        uv[2] = u1; uv[3] = v0;
        uv[4] = u1; uv[5] = v1;
        uv[6] = u0; uv[7] = v1;
    }
    return dl + 0x34;
}
RE_HOOK(0x00409EC0, hal_EmitSprite);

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
    uv[0] = (flags & HALBM_FLIPX) ? hal_Rounded(1.0f / (long double)w + 1.0f) : 0.0f;
    uv[1] = (flags & HALBM_FLIPY) ? hal_Rounded(1.0f / (long double)h + 1.0f) : 0.0f;
    uv[2] = (flags & HALBM_FLIPX) ? 0.0f : hal_Rounded(1.0f / (long double)w + 1.0f);
    uv[3] = (flags & HALBM_FLIPY) ? 0.0f : hal_Rounded(1.0f / (long double)h + 1.0f);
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

    f32 x0 = hal_Rounded((long double)view->centerX + bm->x);
    f32 y0 = hal_Rounded((long double)view->centerY + bm->y);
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
        tileW = hal_Rounded((long double)fw * bm->scaleX);
        tileH = hal_Rounded((long double)fh * bm->scaleY);
        if (flags & HALBM_FLIPX)
            x0 = hal_Rounded((long double)(bm->cols - 1) * tileW + x0);
        if (flags & HALBM_FLIPY)
            y0 = hal_Rounded((long double)(bm->rows - 1) * tileH + y0);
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
                        tileW = hal_Rounded((long double)fw * bm->scaleX);
                        tileH = hal_Rounded((long double)fh * bm->scaleY);
                        x = hal_Rounded((long double)pos[0] * bm->scaleX + x0);
                        y = hal_Rounded((long double)pos[1] * bm->scaleY + y0);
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
                x = hal_Rounded((long double)((flags & HALBM_FLIPX) ? -tileW : tileW) + x);
                idx++;
                pos += 2;
            }
            y = hal_Rounded((long double)((flags & HALBM_FLIPY) ? -tileH : tileH) + y);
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
        HalBitmapNode* P32* head = (HalBitmapNode* P32*)&g_halTransBuckets[g_halViewCount * 0x60 + 0x40 + bucket];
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
                    tileW = hal_Rounded((long double)(f32)(s16)w * bm->scaleX);
                    if (!(tileW != 0.0f))
                        tileW = 1.0f;
                    tileH = hal_Rounded((long double)(f32)(s16)h * bm->scaleY);
                    if (!(tileH != 0.0f))
                        tileH = 1.0f;
                    TileCoords(uv, flags, tileW, tileH);    // of the scaled size here
                    x = hal_Rounded((long double)pos[0] * bm->scaleX + x0);
                    y = hal_Rounded((long double)pos[1] * bm->scaleY + y0);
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
                    x = hal_Rounded((long double)bm->shadowDx * 0.25f + x);
                    y = hal_Rounded((long double)bm->shadowDy * 0.25f + y);
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, bm->rgba[3][0], bm->rgba[3][1], bm->rgba[3][2],
                                  bm->rgba[3][3]);
                } else if (flags & HALBM_DROPSHADOW) {
                    // the shadow, then the tile over it
                    u8 shadowA;
                    if (flags & HALBM_TILEFADE)
                        shadowA = (u8)(((u32)bm->rgba[freePos ? bm->tiles[idx] >> 14 : 0][3] * bm->shadowAlpha) >> 8);
                    else
                        shadowA = bm->rgba[3][3];
                    x = hal_Rounded((long double)bm->shadowDx * 0.25f + x);
                    y = hal_Rounded((long double)bm->shadowDy * 0.25f + y);
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, bm->rgba[3][0], bm->rgba[3][1], bm->rgba[3][2], shadowA);
                    const u8* c = bm->rgba[freePos ? bm->tiles[idx] >> 14 : 0];
                    x = hal_Rounded(x - (long double)bm->shadowDx * 0.25f);
                    y = hal_Rounded(y - (long double)bm->shadowDy * 0.25f);
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, c[0], c[1], c[2],
                                  (flags & HALBM_TILEFADE) ? c[3] : bm->rgba[0][3]);
                } else {
                    dl = EmitRect(dl, x, y, tileW, tileH, uv, r, g, b, a);
                }
            }
            x = hal_Rounded((long double)((flags & HALBM_FLIPX) ? -tileW : tileW) + x);
            idx++;
            pos += 2;
        }
        y = hal_Rounded((long double)((flags & HALBM_FLIPY) ? -tileH : tileH) + y);
    }
    dl[0] = 0x00;
}
RE_HOOK(0x0040AC80, hal_EmitBitmap);
