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
    DLCmdPointer* c = (DLCmdPointer*)dl;
    c->op = op;
    c->ptr = p;
    return dl + 8;
}

// The parameters of the map, or of one cell.
static inline u8* EmitMap(u8* dl, const HalPoint* points, u32 rows, const HalHeightmap* hm, const u16* texture, u32 enabled)
{
    dl = DLReserve(dl, 0x30);
    DLCmdPoints* c = (DLCmdPoints*)dl;
    c->op = 0x60;
    c->points = points;
    c->rows = rows;
    *(u32*)c->rgba = *(const u32*)hm->rgba;
    c->texWidth = (f32)texture[3];
    c->texHeight = (f32)texture[4];
    c->width = hm->width;
    c->height = hm->height;
    c->maxWidth = hm->maxWidth;
    c->maxHeight = hm->maxHeight;
    c->enabled = enabled;
    c->map = hm;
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
            const s16 (*lastA)[4] = NULL;
            const s16 (*lastB)[4] = NULL;
            const HalPointState* lastState = NULL;
            if (hm->flags & HALHM_WRAP)
                dl = EmitPointer(dl, 0x69, hm->wrapBox);
            if (hm->flags & HALHM_RESPAWN)
                dl = EmitPointer(dl, 0x63, hm->respawnBox);
            for (const HalHeightCell* cell = hm->cells; cell != NULL; cell = cell->next) {
                if (!cell->enabled)
                    continue;
                if (cell->velocityA != lastA) {
                    dl = EmitPointer(dl, 0x64, cell->velocityA);
                    lastA = cell->velocityA;
                }
                if (cell->velocityB != lastB) {
                    dl = EmitPointer(dl, 0x65, cell->velocityB);
                    lastB = cell->velocityB;
                }
                if (cell->state != lastState) {
                    dl = EmitPointer(dl, 0x66, cell->state);
                    lastState = cell->state;
                }
                dl = DLReserve(dl, 0x20);
                DLCmdMovePoints* c = (DLCmdMovePoints*)dl;
                c->op = 0x61;
                c->points = (HalPoint*)cell->points;
                c->state = cell->state;
                ((u32*)c->velocity)[0] = ((const u32*)hm->velocity)[0];
                ((u32*)c->velocity)[1] = ((const u32*)hm->velocity)[1];
                c->dt = (s32)(hm->frameTime * 4096.0f);
                c->flags = hm->flags;
                c->cell = (HalHeightCell*)cell;
                dl += 0x20;
            }
        }
        for (const HalHeightCell* cell = hm->cells; cell != NULL; cell = cell->next) {
            if (cell->enabled)
                dl = EmitMap(dl, cell->points, 1, hm, texture, cell->enabled);
        }
    } else {
        dl = EmitMap(dl, obj->verts, (u32)hm->size >> 5, hm, texture, 0xffffffff);
    }
    dl[0] = 0x00;
}
RE_HOOK(0x004090A0, hal_BuildHeightmapDL);
