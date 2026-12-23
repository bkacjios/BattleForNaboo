// The frame: each view compiles a setup list, its objects and its 2D bitmaps into display-list blocks. hal_LinkFrameDL
// strings them together in draw order into one list, which hal_EndFrame hands to the back end.
#include <windows.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"
#include "dx_glue/d3d.h"
#include "main/frame_step.h"
#ifdef RE_MODERN_RENDERER
#include "bgfx_glue/modern.h"
#endif

#define g_halDriverType    RE_GLOBAL(0x005F5510, u8)
#define g_halFrameStamp    RE_GLOBAL(0x005F54F4, u32)
#define g_halViewCount     RE_GLOBAL(0x005F52A0, u32)
#define g_halViewRecords   RE_ARRAY(0x005FB720, HalViewRecord)      // [16]
#define g_halSolidList     RE_ARRAY(0x005FB880, HalSolidEntry)      // [0x400]
#define g_halSolidCount    RE_GLOBAL(0x006024E4, u32)
#define g_halTransBuckets  RE_ARRAY(0x005FF8A0, void* P32)              // [16][0x60]: 0x40 of HalTransEntry, 0x20 of HalBitmapNode
RE_VAR(0x0061BD80, u8* P32[64], g_halBitmapDL);                // one list per bitmap
#define g_halBitmapCount   RE_GLOBAL(0x005FB874, u32)
RE_VAR(0x005F52B8, u8* P32, g_halMatrixPoolCur);
RE_VAR(0x005F5514, u8* P32, g_halFrameDL);   // start of the linked list
RE_VAR_DEF(0x005F5514, 4, u8* P32, g_halFrameDL);
RE_VAR(0x005FB700, u8* P32, g_halFrameDLTail);
RE_VAR_DEF(0x005FB700, 4, u8* P32, g_halFrameDLTail);               // unwritten slot at its end
#define g_halIdentity      RE_ADDR(0x0051DF70)
#define g_halDefaultColour RE_GLOBAL(0x0051DFA0, u32)
#define g_halClipX0        RE_GLOBAL(0x006024E0, s16)
#define g_halClipY0        RE_GLOBAL(0x00616D08, s16)
#define g_halClipX1        RE_GLOBAL(0x00616D00, s16)
#define g_halClipY1        RE_GLOBAL(0x0061BD68, s16)
#define g_halWidth         RE_GLOBAL(0x005F54C0, s16)
#define g_halViewHeight    RE_GLOBAL(0x005F54C2, s16)
#define g_halTopBorder     RE_GLOBAL(0x005F54C4, s16)
#define g_halModeHeight    RE_GLOBAL(0x005F54C6, s16)
#define g_halAspect        RE_GLOBAL(0x005F54C8, f32)
#define g_halFrameParity   RE_GLOBAL(0x005F54F8, u8)
#define g_halBorderFlagA   RE_GLOBAL(0x005F54FB, u8)
#define g_halBorderFlagB   RE_GLOBAL(0x005F54FC, u8)
#define g_halBorderFlagC   RE_GLOBAL(0x005F54FD, u8)
#define g_halBorderR       RE_GLOBAL(0x005F54FE, u8)
#define g_halBorderG       RE_GLOBAL(0x005F54FF, u8)
#define g_halBorderB       RE_GLOBAL(0x005F5500, u8)
#define g_halViewRectX     RE_GLOBAL(0x005F5502, u16)
#define g_halViewRectY     RE_GLOBAL(0x005F5504, u16)
#define g_halViewRectW     RE_GLOBAL(0x005F5506, u16)
#define g_halViewRectH     RE_GLOBAL(0x005F5508, u16)
#define g_halViewRectR     RE_GLOBAL(0x005F550A, u8)
#define g_halViewRectG     RE_GLOBAL(0x005F550B, u8)
#define g_halViewRectB     RE_GLOBAL(0x005F550C, u8)
#define g_halViewRectOn    RE_GLOBAL(0x005F550E, u8)
RE_VAR(0x005394F8, HalRectList* P32, g_halClearRects);
RE_VAR_DEF(0x005394F8, 4, HalRectList* P32, g_halClearRects);
RE_VAR(0x00539540, HANDLE P32, g_halRenderSemaphore);
RE_VAR_DEF(0x00539540, 4, HANDLE P32, g_halRenderSemaphore);
#define g_AppActive        RE_GLOBAL(0x005FB870, u8)

typedef struct {
    u8  op;
    u8  pad[3];
    s16 x0, y0, x1, y1;
    f32 zNear, zFar;
} HalDLViewport;                // DLOP_VIEWPORT (4)

static inline u8* EmitViewport(u8* dl, s16 x0, s16 y0, s16 x1, s16 y1, f32 zNear, f32 zFar)
{
    dl = DLReserve(dl, sizeof(HalDLViewport));
    HalDLViewport* vp = (HalDLViewport*)dl;
    vp->op = 0x04;
    vp->x0 = x0;
    vp->y0 = y0;
    vp->x1 = x1;
    vp->y1 = y1;
    vp->zNear = zNear;
    vp->zFar = zFar;
    return dl + sizeof(HalDLViewport);
}

// op, a 32-bit operand at +4
static inline u8* EmitPointer(u8* dl, u8 op, const void* p)
{
    dl = DLReserve(dl, 8);
    DLCmdPointer* c = (DLCmdPointer*)dl;
    c->op = op;
    c->ptr = p;
    return dl + 8;
}

static inline u8* EmitValue(u8* dl, u8 op, u32 value)
{
    dl = DLReserve(dl, 8);
    dl[0] = op;
    *(u32*)(dl + 4) = value;
    return dl + 8;
}

// Compiles one view: its setup list (screen, projection, viewport, view lights), the scene and the 2D bitmaps.
void __fastcall hal_RenderView(HalView* view)
{
#ifdef RE_MODERN_RENDERER
    modern_RtNoteCamera(&view->view);           // for the sun shadows
#endif
    g_halClipX0 = (s16)(view->centerX - view->width / 2);
    g_halClipX1 = (s16)(view->width / 2 + view->centerX - 1);
    g_halClipY0 = (s16)(g_halTopBorder - view->height / 2 + view->centerY);
    g_halClipY1 = (s16)(view->height / 2 + g_halTopBorder + view->centerY - 1);

    u8* dl = hal_DLAllocBlock()->data;
    HalSolidEntry* e = &g_halSolidList[g_halSolidCount];
    e->dl = dl;
    e->modelView = NULL;
    e->viewToModel = NULL;
    g_halDLEnd = dl + 0xfff;
    g_halViewRecords[g_halViewCount].firstSolid = g_halSolidCount;
    g_halSolidCount++;

    dl = DLReserve(dl, 4);
    dl[0] = 0x11;                               // begin view
    dl += 4;
    dl = DLReserve(dl, 0x14);
    dl[0] = 0x0C;                               // screen
    *(f32*)(dl + 4) = (f32)view->centerX;
    *(f32*)(dl + 8) = (f32)((s32)g_halTopBorder + view->centerY);
    *(f32*)(dl + 0xc) = (f32)view->width;
    *(f32*)(dl + 0x10) = (f32)view->height;
    dl += 0x14;

    long double aspect = (long double)view->width / (long double)view->height;
    aspect = (long double)g_halModeHeight / (long double)g_halWidth * aspect;
    Mtx44_Perspective((HalMatrix44*)g_halMatrixPoolCur, view->fovDeg, (f32)(aspect * g_halAspect), view->zNear,
                      view->zFar);
    dl = EmitPointer(dl, 0x06, g_halMatrixPoolCur);     // projection
    g_halMatrixPoolCur += 0x40;

    dl = EmitViewport(dl, g_halClipX0 < 0 ? 0 : g_halClipX0,
                      g_halClipY0 < g_halTopBorder ? g_halTopBorder : g_halClipY0,
                      g_halClipX1 < g_halWidth ? g_halClipX1 : (s16)(g_halWidth - 1),
                      g_halClipY1 < g_halViewHeight + g_halTopBorder ? g_halClipY1
                                                                     : (s16)(g_halViewHeight + g_halTopBorder - 1),
                      view->zNear, view->zFar);

    if (g_halBorderFlagA && (g_halBorderFlagB || g_halBorderFlagC))
        dl = hal_EmitViewClear(dl, g_halBorderFlagC, g_halBorderFlagB);

    for (const HalLight* light = view->lights; light != NULL; light = light->next) {
        dl = DLReserve(dl, 4 + sizeof(HalLight));
        dl[0] = 0x50;
        dl[1] = 1;                              // view light
        memcpy(dl + 4, light, sizeof(HalLight));
        dl += 4 + sizeof(HalLight);
    }
    dl[0] = 0x00;

    if (view->root != NULL)
        hal_DrawNodeList(view->root, &view->view, NULL, view);
    g_halViewRecords[g_halViewCount].endSolid = g_halSolidCount;
    hal_DrawBitmapList(view->bitmaps, view, 0);
    hal_DrawBitmapList(view->overlays, view, 1);
    g_halViewCount++;
    if (++g_halFrameStamp == 0)
        g_halFrameStamp = 1;
}
RE_HOOK(0x0040A710, hal_RenderView);

// Clears the view in the border colour: once, or once per rectangle of the registered list.
u8* __fastcall hal_EmitViewClear(u8* dl, u8 flagA, u8 flagB)
{
    s16 rect[4];
    HalRectList one;
    HalRectList* list = g_halClearRects;
    if (list == NULL) {
        rect[0] = g_halClipX0;
        rect[1] = (s16)(g_halClipY0 - g_halTopBorder);
        rect[2] = g_halClipX1;
        rect[3] = (s16)(g_halClipY1 - g_halTopBorder);
        one.count = 1;
        one.rects = rect;
        list = &one;
    }
    for (u32 i = 0; i < list->count; i++) {
        dl = DLReserve(dl, 8);
        dl[0] = 0x03;                           // clear
        dl[1] = flagA;
        dl[2] = flagB;
        dl[4] = g_halBorderR;
        dl[5] = g_halBorderG;
        dl[6] = g_halBorderB;
        dl[7] = 0xff;
        dl += 8;
    }
    return dl;
}
RE_HOOK(0x0040BD10, hal_EmitViewClear);

// Builds the lists of a chain of bitmaps and records their range in the view's record.
void __fastcall hal_DrawBitmapList(struct HalBitmap* list, const HalView* view, u8 overlay)
{
    if (list == NULL) {
        if (overlay) {
            g_halViewRecords[g_halViewCount].overlayFirst = 0;
            g_halViewRecords[g_halViewCount].overlayEnd = 0;
        } else {
            g_halViewRecords[g_halViewCount].bitmapFirst = 0;
            g_halViewRecords[g_halViewCount].bitmapEnd = 0;
        }
        return;
    }
    if (overlay)
        g_halViewRecords[g_halViewCount].overlayFirst = (u16)g_halBitmapCount;
    else
        g_halViewRecords[g_halViewCount].bitmapFirst = (u16)g_halBitmapCount;
    do {
        hal_EmitBitmap(list, view);
        list = list->next;
    } while (list != NULL);
    if (overlay)
        g_halViewRecords[g_halViewCount].overlayEnd = (u16)g_halBitmapCount;
    else
        g_halViewRecords[g_halViewCount].bitmapEnd = (u16)g_halBitmapCount;
}
RE_HOOK(0x0040AB70, hal_DrawBitmapList);

// Links what was compiled so far and empties the per-view lists.
void __cdecl hal_FinishView(void)
{
    hal_LinkFrameDL();
    hal_ClearTransBuckets();
}
RE_HOOK(0x0040BF30, hal_FinishView);

// The commands of one list entry: matrices, the object's state and lights, then a call of its list.
static inline u8* EmitEntry(u8* dl, const HalMatrix* modelView, const HalMatrix* viewToModel, const HalObject* obj,
                            u8* P32 const* list)
{
    dl = EmitPointer(dl, 0x05, modelView != NULL ? (const void*)modelView : (const void*)g_halIdentity);
    if (obj->renderFlags & HALOBJR_UNK8) {
        dl = DLReserve(dl, 4);
        dl[0] = 0x67;
        dl[1] = 1;
    } else {
        dl = DLReserve(dl, 4);
        dl[0] = 0x67;
        dl[1] = 0;
        dl = DLReserve(dl + 4, 4);
        dl[0] = 0x68;
        dl[1] = (u8)((obj->renderFlags >> 11) & 1);
    }
    dl += 4;
    if (viewToModel != NULL) {
        dl = EmitPointer(dl, 0x53, viewToModel);        // light matrix
        dl = hal_EmitObjectLights(dl, obj);
    }
    dl = EmitValue(dl, 0x62, (obj->renderFlags & HALOBJR_COLOUR) ? obj->unk_14 : g_halDefaultColour);
    dl = EmitValue(dl, 0x70, (obj->renderFlags & HALOBJR_LATE) ? 1 : 0);
    return EmitPointer(dl, 0x02, *list);                // call
}

// Appends this frame's views to the frame list. Per view: the setup list, the bitmaps behind the scene, the opaque
// objects, the translucent depth buckets far to near, the late opaque objects, the bitmaps over the scene and the
// translucent bitmap buckets. The slot left at the end becomes a jump if more views follow.
void __cdecl hal_LinkFrameDL(void)
{
    u8* dl = hal_DLAllocBlock()->data;
    g_halDLEnd = dl + 0xfff;
    if (g_halFrameDLTail != NULL) {
        DLCmdPointer* jump = (DLCmdPointer*)g_halFrameDLTail;
        jump->op = 0x01;
        jump->ptr = dl;
    } else {
        g_halFrameDL = dl;
    }

    for (u32 v = 0; v < g_halViewCount; v++) {
        const HalViewRecord* rec = &g_halViewRecords[v];
        void* P32* buckets = &g_halTransBuckets[v * 0x60];

        dl = EmitPointer(dl, 0x02, g_halSolidList[rec->firstSolid].dl);
        dl = EmitValue(dl, 0x70, 0);
        for (int i = rec->bitmapFirst; i < rec->bitmapEnd; i++)
            dl = EmitPointer(dl, 0x02, g_halBitmapDL[i]);
        for (int i = rec->firstSolid + 1; i < (int)rec->endSolid; i++) {
            const HalObject* obj = g_halSolidList[i].object;
            if (!(obj->renderFlags & HALOBJR_LATE))
                dl = hal_EmitSolidEntry(dl, i, obj);
        }
        for (int b = 0x3f; b >= 0; b--) {
            for (const HalTransEntry* t = buckets[b]; t != NULL; t = t->next)
                dl = EmitEntry(dl, t->modelView, t->viewToModel, t->object, (u8* P32 const*)&t->dl);
        }
        for (int i = rec->firstSolid + 1; i < (int)rec->endSolid; i++) {
            const HalObject* obj = g_halSolidList[i].object;
            if (obj->renderFlags & HALOBJR_LATE)
                dl = hal_EmitSolidEntry(dl, i, obj);
        }
        dl = EmitValue(dl, 0x70, 0);
        for (int i = rec->overlayFirst; i < rec->overlayEnd; i++)
            dl = EmitPointer(dl, 0x02, g_halBitmapDL[i]);
        for (int b = 0x5f; b >= 0x40; b--) {
            for (void* P32 const* node = buckets[b]; node != NULL; node = node[0])
                dl = EmitPointer(dl, 0x02, node[1]);
        }
    }
    dl = DLReserve(dl, 8);
    g_halFrameDLTail = dl;
}
RE_HOOK(0x0040BF50, hal_LinkFrameDL);

// The object's own lights. Unlike the geometry, an instance's lights are its own, not its source's.
u8* __fastcall hal_EmitObjectLights(u8* dl, const HalObject* obj)
{
    for (const HalLight* light = obj->lights; light != NULL; light = light->next) {
        dl = DLReserve(dl, 4 + sizeof(HalLight));
        dl[0] = 0x50;
        dl[1] = 0;
        memcpy(dl + 4, light, sizeof(HalLight));
        dl += 4 + sizeof(HalLight);
    }
    return dl;
}
RE_HOOK(0x0040C580, hal_EmitObjectLights);

u8* __fastcall hal_EmitSolidEntry(u8* dl, u32 index, const HalObject* obj)
{
    const HalSolidEntry* e = &g_halSolidList[index];
    return EmitEntry(dl, e->modelView, e->viewToModel, obj, &e->dl);
}
RE_HOOK(0x0040C600, hal_EmitSolidEntry);

// The last link of a frame: bars around the view rectangle, the debug text and the end of the list.
// Quirk: the end byte is written without checking for room.
void __cdecl hal_TerminateFrameDL(void)
{
    hal_LinkFrameDL();
    u8* dl = g_halFrameDLTail;
    if (g_halViewRectOn)
        dl = hal_EmitViewRectBars(dl);
    dl = hal_EmitDebugText(dl);
    dl[0] = 0x00;
}
RE_HOOK(0x0040C8B0, hal_TerminateFrameDL);

static inline u8* EmitBar(u8* dl, s16 x0, s16 y0, s16 x1, s16 y1, u8 r, u8 g, u8 b)
{
    dl = EmitViewport(dl, x0, y0, x1, y1, 0.5f, 1.0f);
    dl = DLReserve(dl, 8);
    dl[0] = 0x03;                               // clear
    dl[1] = 1;
    dl[2] = 0;
    dl[4] = r;
    dl[5] = g;
    dl[6] = b;
    dl[7] = 0xff;
    return dl + 8;
}

// Up to four cleared bands around the rectangle set with hal_SetViewRect: above, below, left and right.
u8* __fastcall hal_EmitViewRectBars(u8* dl)
{
    u8 r = g_halViewRectR, g = g_halViewRectG, b = g_halViewRectB;
    if ((s16)g_halViewRectY > 0) {      // -1 (menu.c): no bar, and the side bars start at the top line
        dl = EmitBar(dl, 0, g_halTopBorder, (s16)(g_halWidth - 1), (s16)(g_halTopBorder + g_halViewRectY), r, g, b);
    }
    if (g_halViewRectH < g_halViewHeight) {
        dl = EmitBar(dl, 0, (s16)(g_halViewRectH + g_halTopBorder), (s16)(g_halWidth - 1),
                     (s16)(g_halViewHeight + g_halTopBorder - 1), r, g, b);
    }
    if (g_halViewRectX > 0) {
        dl = EmitBar(dl, 0, (s16)(g_halTopBorder + g_halViewRectY + 1), (s16)g_halViewRectX,
                     (s16)(g_halViewRectH + g_halTopBorder), r, g, b);
    }
    if (g_halViewRectW < g_halWidth) {
        dl = EmitBar(dl, (s16)g_halViewRectW, (s16)(g_halTopBorder + g_halViewRectY + 1), (s16)(g_halWidth - 1),
                     (s16)(g_halViewRectH + g_halTopBorder), r, g, b);
    }
    return dl;
}
RE_HOOK(0x0040C8F0, hal_EmitViewRectBars);

void __cdecl hal_BackendEndScene(void)
{
    if (g_halDriverType == 1)
        d3d_EndScene();
}
RE_HOOK(0x0040CD00, hal_BackendEndScene);

// Runs the finished frame list and flips, under the render semaphore. While the application is inactive it gives the
// semaphore up and waits. The previous frame is flipped to the front before this one is drawn.
void __cdecl hal_EndFrame(void)
{
    hal_TimerStopFrame();
#ifdef RE_ENHANCEMENTS
    Frame_Limit();
#endif
    WaitForSingleObject(g_halRenderSemaphore, INFINITE);
    if (!g_AppActive) {
        ReleaseSemaphore(g_halRenderSemaphore, 1, NULL);
        do {
            if ((u8)gsys_IsQuitRequested())
                gsys_AppThreadDone();
            Sleep(50);
        } while (!g_AppActive);
        WaitForSingleObject(g_halRenderSemaphore, INFINITE);
    } else if ((u8)gsys_IsQuitRequested()) {
        ReleaseSemaphore(g_halRenderSemaphore, 1, NULL);
        gsys_AppThreadDone();
    }
    if (g_halDriverType == 1 && d3d_IsRenderReady()) {
        d3d_Flip();
        hal_TimerStopFlip();
        hal_TimerStartFlip();
        hal_TimerStartFrame();
        hal_FreeUncached();
        g_halFrameParity ^= 1;
        d3d_ExecuteDL(g_halFrameDL);
    }
#ifdef RE_MODERN_RENDERER
    else if (g_halDriverType == HAL_DRIVER_MODERN) {
        modern_Flip();
        hal_TimerStopFlip();
        hal_TimerStartFlip();
        hal_TimerStartFrame();
        hal_FreeUncached();
        g_halFrameParity ^= 1;
        modern_RenderFrame(g_halFrameDL);
    }
    modern_RtNoteCamera(NULL);                  // the frame is done with, drawn or not
#endif
    ReleaseSemaphore(g_halRenderSemaphore, 1, NULL);
}
RE_HOOK(0x0040CD30, hal_EndFrame);
