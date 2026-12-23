// Heightmap objects: the back end draws the terrain itself; the display list carries the material, the colour and either
// the whole map or its visible cells.
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)
#define g_halTexRecords    RE_ARRAY(0x00594920, const u16* P32)         // by texture handle: u32 flags, u16 ?, width, height
#define g_halViewCount     RE_GLOBAL(0x005F52A0, u32)
#define g_halMatrixPoolCur RE_GLOBAL(0x005F52B8, HalMatrix* P32)
#define g_halSolidList     RE_ARRAY(0x005FB880, HalSolidEntry)
#define g_halSolidCount    RE_GLOBAL(0x006024E4, u32)
#define g_halTransList     RE_ARRAY(0x00602500, HalTransEntry)
#define g_halTransCount    RE_GLOBAL(0x005FB878, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, HalTransEntry* P32)     // [16][0x60]

static inline u8* EmitPointer(u8* dl, u8 op, const void* p)
{
    dl = DLReserve(dl, 8);
    dl[0] = op;
    *(const void* P32*)(dl + 4) = p;
    return dl + 8;
}

// DL opcode 0x60: the parameters of the map, or of one cell.
static inline u8* EmitMap(u8* dl, const void* data, u32 count, const HalHeightmap* hm, const u16* texture, u32 last)
{
    dl = DLReserve(dl, 0x30);
    dl[0] = 0x60;
    *(const void* P32*)(dl + 4) = data;
    *(u32*)(dl + 8) = count;
    *(u32*)(dl + 0xc) = *(const u32*)hm->rgba;
    *(f32*)(dl + 0x10) = (f32)texture[3];
    *(f32*)(dl + 0x14) = (f32)texture[4];
    *(f32*)(dl + 0x18) = hm->unk_08;
    *(f32*)(dl + 0x1c) = hm->unk_0c;
    *(f32*)(dl + 0x20) = hm->unk_20;
    *(f32*)(dl + 0x24) = hm->unk_24;
    *(u32*)(dl + 0x28) = last;
    *(const HalHeightmap* P32*)(dl + 0x2c) = hm;
    return dl + 0x30;
}

// The list is translucent or opaque as a whole, by the texture's flags. An invisible colour or an odd size leaves the
// object's lists as they were.
void __fastcall hal_BuildHeightmapDL(const HalMatrix* modelView, HalObject* obj, const HalView* view)
{
    const HalHeightmap* hm = obj->prims;
    if (hm->rgba[3] == 0)
        return;
    const u16* texture = g_halTexRecords[g_halMaterials[hm->material].texture];
    if ((u8)hm->size & 0x1f)
        return;
    u8 trans = (*(const u32*)texture & 0xac000000) != 0;

    u8* dl = hal_DLAllocBlock()->data;
    g_halDLEnd = dl + 0xfff;
    if (trans) {
        obj->solidDL = NULL;
        obj->transDL = dl;
        s32 depth = (s32)(modelView->t.z * 256.0f * 0.001953125f);
        if (depth < 0)
            depth = 0;
        else if (depth >= 0x40)
            depth = 0x3F;
        HalTransEntry* P32* head = &g_halTransBuckets[g_halViewCount * 0x60 + depth];
        HalTransEntry* e = &g_halTransList[g_halTransCount];
        HalTransEntry* prev = *head;
        *head = e;
        e->next = prev;
        e->dl = dl;
        e->modelView = g_halMatrixPoolCur;
        e->viewToModel = NULL;
        e->object = obj;
        g_halTransCount++;
    } else {
        obj->solidDL = dl;
        obj->transDL = NULL;
        HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
        e->dl = dl;
        e->modelView = g_halMatrixPoolCur;
        e->viewToModel = NULL;
        e->object = obj;
        g_halSolidCount++;
    }

    dl = hal_EmitRenderMode(dl, obj->flags, view);
    dl = DLReserve(dl, 4);
    dl[0] = 0x08;                               // sort pass 0
    dl[1] = 0;
    dl += 4;
    dl = DLReserve(dl, 4);
    dl[0] = 0x0D;                               // culling off
    dl[1] = 0;
    dl += 4;
    if (trans)
        dl = hal_EmitSurfaceTrans(dl, hm->material, obj->flags, 0);
    else
        dl = hal_EmitSurface(dl, hm->material, obj->flags, 0);

    if (hm->flags & HALHM_CELLS) {
        if (hm->flags & HALHM_DETAIL) {
            u32 last64 = 0, last65 = 0, last66 = 0;
            if (hm->flags & HALHM_UNK8)
                dl = EmitPointer(dl, 0x69, hm->unk_38);
            if (hm->flags & HALHM_UNK4000)
                dl = EmitPointer(dl, 0x63, hm->unk_48);
            for (const HalHeightCell* cell = hm->cells; cell != NULL; cell = cell->next) {
                if (!cell->enabled)
                    continue;
                if (cell->unk_10 != last64) {
                    dl = EmitPointer(dl, 0x64, (const void*)cell->unk_10);
                    last64 = cell->unk_10;
                }
                if (cell->unk_14 != last65) {
                    dl = EmitPointer(dl, 0x65, (const void*)cell->unk_14);
                    last65 = cell->unk_14;
                }
                if (cell->unk_0c != last66) {
                    dl = EmitPointer(dl, 0x66, (const void*)cell->unk_0c);
                    last66 = cell->unk_0c;
                }
                dl = DLReserve(dl, 0x20);
                dl[0] = 0x61;
                *(const void* P32*)(dl + 4) = cell->data;
                *(u32*)(dl + 8) = cell->unk_0c;
                *(u32*)(dl + 0xc) = hm->unk_30;
                *(u32*)(dl + 0x10) = hm->unk_34;
                *(s32*)(dl + 0x14) = (s32)(hm->unk_2c * 4096.0f);
                *(u32*)(dl + 0x18) = hm->flags;
                *(const HalHeightCell* P32*)(dl + 0x1c) = cell;
                dl += 0x20;
            }
        }
        for (const HalHeightCell* cell = hm->cells; cell != NULL; cell = cell->next) {
            if (cell->enabled)
                dl = EmitMap(dl, cell->data, 1, hm, texture, cell->enabled);
        }
    } else {
        dl = EmitMap(dl, obj->verts, (u32)hm->size >> 5, hm, texture, 0xffffffff);
    }
    dl[0] = 0x00;
}
RE_HOOK(0x004090A0, hal_BuildHeightmapDL);
