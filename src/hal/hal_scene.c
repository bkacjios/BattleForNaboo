// The scene walk: every node's objects are compiled into display lists (or their kept list is used) and queued, opaque
// parts on a list and translucent parts in depth buckets, together with their matrices in the frame's matrix pool.
#include "re/hook.h"
#include "hal/hal.h"

RE_FUNC(0x004083E0, void, __fastcall, hal_BuildMeshDL,
        (HalMatrix* modelView, HalMatrix* viewToModel, HalObject* geometry, HalObject* obj, const HalView* view,
         u8 queue));
RE_FUNC(0x004090A0, void, __fastcall, hal_BuildDL_4090a0, (HalMatrix* modelView, HalObject* obj, const HalView* view));
RE_FUNC(0x00409940, void, __fastcall, hal_BuildSpriteDL, (HalMatrix* modelView, HalObject* obj, const HalView* view));

#define g_halFrameStamp    RE_GLOBAL(0x005F54F4, u32)
#define g_halViewIndex     RE_GLOBAL(0x005F52A0, u32)
#define g_halMatrixPoolCur RE_GLOBAL(0x005F52B8, HalMatrix*)
#define g_halSolidList     RE_ARRAY(0x005FB880, HalSolidEntry)      // [0x400]
#define g_halSolidCount    RE_GLOBAL(0x006024E4, u32)
#define g_halTransList     RE_ARRAY(0x00602500, HalTransEntry)      // [0x200]
#define g_halTransCount    RE_GLOBAL(0x005FB878, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, HalTransEntry*)     // [16][0x60]; 64 depth buckets used
#define g_halRenderModeFog  RE_GLOBAL(0x006024D0, f32)
#define g_halRenderModeNear RE_GLOBAL(0x0061BE80, f32)
#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)        // [0x800]
#define g_halSortKeys      RE_ARRAY(0x0061AD28, u8)                 // [0x1002]
#define g_halSortTable     RE_ARRAY(0x006020C0, u8)                 // [0x400]
#define g_halSortStampInit RE_GLOBAL(0x006024C0, u8)
#define g_halSortCount     RE_GLOBAL(0x006024C4, u32)
#define g_halSortNext      RE_GLOBAL(0x005FB820, u32)

// Compiles an object's display list outside the scene walk and keeps it. Sprites and terrain cannot be.
// Quirk: an object with a fixed depth reads the fog distances through a null view.
void __fastcall hal_CompileObject(HalObject* obj)
{
    if (obj->flags & HALOBJ_FIXEDDEPTH)
        hal_SetFogDistance(NULL, obj->fogDist);
    if (obj->flags & (HALOBJ_SPRITES | HALOBJ_HEIGHTMAP))
        return;
    obj->flags = (obj->flags & ~(u32)HALOBJ_CACHED) | HALOBJ_CACHE;
    HalMatrix identity;
    hal_MtxIdentity(&identity);
    hal_BuildMeshDL(&identity, NULL, obj, obj, NULL, 0);
}
RE_HOOK(0x00408370, hal_CompileObject);

// Advances the sort stamp and clears the next 32 entries of the two sort tables. Returns the table they index.
u8* __cdecl hal_NextSortStamp(void)
{
    if (++g_halSortStampInit == 0)
        g_halSortStampInit = 1;
    u32 key = g_halSortCount;
    u32 next = g_halSortNext;
    for (int i = 0; i < 32; i++) {
        g_halSortKeys[key] = 0;
        if (++key == 0x1002)
            key = 0;
        g_halSortTable[next] = 0;
        if (++next == 0x400)
            next = 0;
    }
    g_halSortNext = next;
    g_halSortCount = key;
    return (u8*)RE_ADDR(0x005F5520);
}
RE_HOOK(0x00408E80, hal_NextSortStamp);

// Material, depth and blend commands of an opaque surface. Flag 4: no texture.
u8* __fastcall hal_EmitSurface(u8* dl, u16 material, u32 objectFlags, u8 materialFlags)
{
    if ((g_halMaterials[material].flags & 1) && !(materialFlags & 4)) {
        dl = hal_EmitMaterial(dl, material, materialFlags);
        return hal_EmitBlendOpaque(dl, objectFlags, material, materialFlags);
    }
    return hal_EmitBlendOpaque(dl, objectFlags, material, materialFlags | 4);
}
RE_HOOK(0x00408F00, hal_EmitSurface);

u8* __fastcall hal_EmitSurfaceTrans(u8* dl, u16 material, u32 objectFlags, u8 materialFlags)
{
    materialFlags |= 1;
    if ((g_halMaterials[material].flags & 1) && !(materialFlags & 4)) {
        dl = hal_EmitMaterial(dl, material, materialFlags);
        return hal_EmitBlendTrans(dl, objectFlags, material, materialFlags);
    }
    return hal_EmitBlendTrans(dl, objectFlags, material, materialFlags | 4);
}
RE_HOOK(0x00408F70, hal_EmitSurfaceTrans);

// Marks the object as built this frame and, if it keeps its list, starts a new block chain on it.
void __fastcall hal_ObjectBeginDL(HalObject* obj)
{
    hal_ObjectStamp(obj);
    if (obj->flags & HALOBJ_CACHE) {
        RE_GLOBAL(0x006010A0, HalDLBlock**) = &obj->dlBlocks;
        RE_GLOBAL(0x006024CC, HalDLBlock**) = &obj->dlTail;
        obj->dlBlocks = NULL;
        obj->dlTail = NULL;
        obj->flags |= HALOBJ_CACHED;
    }
}
RE_HOOK(0x00408FF0, hal_ObjectBeginDL);

void __fastcall hal_ObjectStamp(HalObject* obj)
{
    obj->frameStamp = g_halFrameStamp;
}
RE_HOOK(0x00409040, hal_ObjectStamp);

// The fog parameters of objects drawn at a fixed depth.
void __fastcall hal_SetFogDistance(const HalView* view, f32 distance)
{
    g_halRenderModeFog = (distance - view->zNear) / (view->zFar - view->zNear);
    g_halRenderModeNear = view->zNear / distance;
}
RE_HOOK(0x00409060, hal_SetFogDistance);

// Queues the object's display list, building it first unless this frame's or the kept one can be used.
void __fastcall hal_DrawObject(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* obj, const HalView* view)
{
    HalObject* src;
    if (obj->flags & HALOBJ_INSTANCE) {
        src = obj->source;
        if (g_halFrameStamp != src->frameStamp && !(src->flags & HALOBJ_CACHED)) {
            hal_BuildObjectDL(modelView, viewToModel, src, obj, view);
            src->flags2 |= HALOBJ2_BUILT;
            return;
        }
    } else if ((obj->flags & HALOBJ_CACHE) && (obj->flags & HALOBJ_CACHED)) {
        src = obj;
    } else {
        if (!(obj->flags2 & HALOBJ2_BUILT)) {
            hal_BuildObjectDL(modelView, viewToModel, obj, obj, view);
            return;
        }
        u32 stamp = obj->frameStamp;
        obj->flags2 &= ~(u32)HALOBJ2_BUILT;
        if (g_halFrameStamp != stamp) {
            hal_BuildObjectDL(modelView, viewToModel, obj, obj, view);
            return;
        }
        src = obj->source;
    }

    HalMatrix* matrices = g_halMatrixPoolCur;
    if (src->solidDL != NULL) {
        HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
        e->dl = src->solidDL;
        e->modelView = matrices;
        e->viewToModel = matrices + 1;
        e->object = obj;
        g_halSolidCount++;
    }
    if (src->transDL != NULL) {
        // depth bucket: view-space z of the origin, two units each
        s32 bucket = (s32)(modelView->t.z * 256.0f) / 512;
        if (bucket < 0)
            bucket = 0;
        else if (bucket >= 0x40)
            bucket = 0x3F;
        HalTransEntry** head = &g_halTransBuckets[g_halViewIndex * 0x60 + bucket];
        HalTransEntry* e = &g_halTransList[g_halTransCount];
        HalTransEntry* prev = *head;
        *head = e;
        e->next = prev;
        e->dl = src->transDL;
        e->modelView = g_halMatrixPoolCur;
        e->viewToModel = g_halMatrixPoolCur + 1;
        e->object = obj;
        g_halTransCount++;
    }
}
RE_HOOK(0x004096C0, hal_DrawObject);

// Builds the display list of `geometry` for obj (the same object unless obj is an instance).
void __fastcall hal_BuildObjectDL(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* geometry, HalObject* obj,
                                  const HalView* view)
{
    if (geometry->flags & HALOBJ_FIXEDDEPTH)
        hal_SetFogDistance(view, geometry->fogDist);
    if (geometry->flags & HALOBJ_SPRITES)
        hal_BuildSpriteDL(modelView, geometry, view);
    else if (geometry->flags & 0x200)
        hal_BuildDL_4090a0(modelView, geometry, view);
    else if (geometry->flags & HALOBJ_HEIGHTMAP)
        hal_DrawTerrainObject(modelView, geometry, view);
    else
        hal_BuildMeshDL(modelView, viewToModel, geometry, obj, view, 1);
}
RE_HOOK(0x00409880, hal_BuildObjectDL);

// Terrain has a ready list; it is queued on the opaque list without the second matrix.
void __fastcall hal_DrawTerrainObject(const HalMatrix* modelView, HalObject* obj, const HalView* view)
{
    HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
    e->dl = obj->solidDL;
    e->modelView = g_halMatrixPoolCur;
    e->viewToModel = NULL;
    e->object = obj;
    g_halSolidCount++;
}
RE_HOOK(0x0040A550, hal_DrawTerrainObject);

// Walks the nodes: modelView = parent * local, viewToModel = inverse(local) * parent's. Returns 0 when there is
// nothing to draw at this level.
u8 __fastcall hal_DrawNodeList(HalNode* node, const HalMatrix* parentModelView, const HalMatrix* parentViewToModel,
                               const HalView* view)
{
    if (node == NULL || node->data == NULL)
        return 0;
    HalNodeData* data = node->data;
    u8 ok = 1;
    do {
        HalMatrix modelView, viewToModel, inverse;
        hal_MtxMul(parentModelView, &data->local, &modelView);
        if (parentViewToModel != NULL) {
            hal_MtxInverse(&inverse, &data->local);
            hal_MtxMul(&inverse, parentViewToModel, &viewToModel);
        } else {
            hal_MtxInverse(&viewToModel, &data->local);
        }
        if (data->objects != NULL) {
            g_halMatrixPoolCur[0] = modelView;
            g_halMatrixPoolCur[1] = viewToModel;
            for (HalObject* obj = data->objects; obj != NULL && ok; obj = obj->next)
                hal_DrawObject(g_halMatrixPoolCur, g_halMatrixPoolCur + 1, obj, view);
            g_halMatrixPoolCur += 2;
        }
        if (node->children != NULL)
            ok = hal_DrawNodeList(node->children, &modelView, &viewToModel, view);
        node = node->next;
    } while (node != NULL && (data = node->data) != NULL && ok);
    return ok;
}
RE_HOOK(0x0040A5A0, hal_DrawNodeList);
