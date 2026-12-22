// HAL core: display-list blocks, stopwatches, per-frame reset, init and shutdown, state setters and the frame-buffer
// lock. The only back end is Direct3D (g_halDriverType 1); the other driver types do nothing.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

#include <windows.h>
#include <string.h>
#include <x86intrin.h>


// Back end.
RE_FUNC(0x0041DC10, void, __fastcall, d3d_SetFogColor, (u32 r, u32 g, u32 b));
RE_FUNC(0x0041DC60, void, __stdcall, d3d_SetFogRange, (f32 start, f32 end));
RE_FUNC(0x0041DD80, void, __cdecl, d3d_BeginFrame, (void));
RE_FUNC(0x0041DDC0, u32, __cdecl, d3d_GetVendorQuirk, (void));
RE_FUNC(0x0041E8A0, u8, __fastcall, d3d_Init, (u32 width, u32 height, u32 colorDepth, u32 top, u32 bottom, u32 a9, u32 a10));
RE_FUNC(0x0041E220, u8, __fastcall, d3d_SetMode, (u32 width, u32 height, u32 colorDepth, u32 top, u32 bottom, u32 a9));
RE_FUNC(0x0041E960, void, __cdecl, d3d_Shutdown, (void));
RE_FUNC(0x0041E9A0, void, __cdecl, d3d_Suspend, (void));
RE_FUNC(0x0041E9E0, void, __cdecl, d3d_Resume, (void));
RE_FUNC(0x0041EA30, u8, __stdcall, d3d_SetGamma, (f32 gamma));
RE_FUNC(0x0041EB40, u8, __fastcall, d3d_LockFrameBuffer, (u8 back, HalFrameBufferInfo* info));
RE_FUNC(0x0041EC80, u8, __cdecl, d3d_UnlockFrameBuffer, (void));
RE_FUNC(0x0041FCF0, u32, __fastcall, d3dtex_GetWord0, (u32 handle));
RE_FUNC(0x0041FD70, void, __cdecl, d3dtex_Func_41fd70, (void));
RE_FUNC(0x00421A10, u32, __fastcall, d3dtex_GetRecordFlags, (u32 handle));
RE_FUNC(0x00421A30, u8, __cdecl, d3dtex_GetByte_59e836, (void));

// Other HAL files.
RE_FUNC(0x0040CD00, void, __cdecl, hal_EndScene_40cd00, (void));
RE_FUNC(0x0040DCB0, void, __cdecl, hal_ClearHooks, (void));
RE_FUNC(0x0040DCE0, void, __cdecl, hal_HookInit, (void));
RE_FUNC(0x0040DE00, void, __cdecl, hal_HookShutdown, (void));
RE_FUNC(0x0040DE30, void, __cdecl, hal_TexInit, (void));
RE_FUNC(0x0040DE60, void, __cdecl, hal_TexFreeAll, (void));
RE_FUNC(0x0040E070, void, __cdecl, hal_MaterialFreeAll, (void));
RE_FUNC(0x0040E0F0, u16, __fastcall, hal_MaterialCreateAuto, (const HalMaterial* desc, u32 arg2, u32 arg3));

u8 __cdecl hal_Unk_406c60(void);
u8 __fastcall hal_SetUnk5394F8(u32 value);
u8 __fastcall hal_SetViewRect(u32 unused, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b);
u8 __cdecl hal_ClearViewRect(void);

#define g_AppDesc          RE_GLOBAL(0x005F52A4, AppDescriptor*)
#define g_VideoDevices     RE_GLOBAL(0x00538E00, VideoDeviceList)
#define g_halDriverType    RE_GLOBAL(0x005F5510, u8)     // 1 Direct3D
#define g_halModeChanged   RE_GLOBAL(0x005F5511, u8)
#define g_halFrameParity   RE_GLOBAL(0x005F54F8, u8)
#define g_halFogEnable     RE_GLOBAL(0x005F54F9, u8)
#define g_halUnk5F54FA     RE_GLOBAL(0x005F54FA, u8)
#define g_halBorderFlagA   RE_GLOBAL(0x005F54FB, u8)
#define g_halBorderFlagB   RE_GLOBAL(0x005F54FC, u8)
#define g_halBorderFlagC   RE_GLOBAL(0x005F54FD, u8)
#define g_halBorderR       RE_GLOBAL(0x005F54FE, u8)
#define g_halBorderG       RE_GLOBAL(0x005F54FF, u8)
#define g_halBorderB       RE_GLOBAL(0x005F5500, u8)
#define g_halWidth         RE_GLOBAL(0x005F54C0, s16)
#define g_halViewHeight    RE_GLOBAL(0x005F54C2, s16)    // without the borders
#define g_halTopBorder     RE_GLOBAL(0x005F54C4, s16)
#define g_halModeHeight    RE_GLOBAL(0x005F54C6, s16)
#define g_halAspect        RE_GLOBAL(0x005F54C8, f32)
#define g_halColorDepth    RE_GLOBAL(0x005F54CC, u16)
#define g_halDefaultRenderMode   RE_GLOBAL(0x005F54D0, u32)
#define g_halRenderModeDefaults  RE_ARRAY(0x0051DF58, u32)
#define g_halRenderModeByQuality RE_ARRAY(0x0051DF54, u32)   // index 1..7
#define g_halUnk5F54F4     RE_GLOBAL(0x005F54F4, u32)
#define g_halUnk5394F8     RE_GLOBAL(0x005394F8, u32)

// View rectangle override (hal_SetViewRect).
#define g_halViewRectX     RE_GLOBAL(0x005F5502, s16)
#define g_halViewRectY     RE_GLOBAL(0x005F5504, s16)
#define g_halViewRectW     RE_GLOBAL(0x005F5506, s16)
#define g_halViewRectH     RE_GLOBAL(0x005F5508, s16)
#define g_halViewRectR     RE_GLOBAL(0x005F550A, u8)
#define g_halViewRectG     RE_GLOBAL(0x005F550B, u8)
#define g_halViewRectB     RE_GLOBAL(0x005F550C, u8)
#define g_halViewRectOn    RE_GLOBAL(0x005F550E, u8)

#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)        // [0x800]
#define g_halTexRecords    RE_ARRAY(0x00594920, u32*)               // by texture handle; word 0 = flags
#define g_halFrameChain    RE_ARRAY(0x006024D8, HalDLBlock*)        // [2], by frame parity
#define g_halFrameTail     RE_GLOBAL(0x005FB2E0, HalDLBlock*)
#define g_halDLHeadPtr     RE_GLOBAL(0x006010A0, HalDLBlock**)      // of the chain being built
#define g_halDLTailPtr     RE_GLOBAL(0x006024CC, HalDLBlock**)
#define g_halRenderModeFog RE_GLOBAL(0x006024D0, u32)               // fog start in DLOP_RENDER_MODE
#define g_halRenderModeNear RE_GLOBAL(0x0061BE80, u32)
#define g_halUncacheCount  RE_GLOBAL(0x005F52A8, u32)
#define g_halUncacheList   RE_ARRAY(0x005FB300, HalDLBlock*)
#define g_halMatrixPool    RE_ARRAY(0x005F5518, u8*)                // [2], 0xc000 bytes
#define g_halMatrixPoolCur RE_GLOBAL(0x005F52B8, u8*)
#define g_halBigPool       RE_ARRAY(0x005F52B0, u8*)                // [2], 0xc0000 bytes
#define g_halUnk5F52A0     RE_GLOBAL(0x005F52A0, u32)
#define g_halUnk5F52BC     RE_GLOBAL(0x005F52BC, u32)
#define g_halUnk5FB700     RE_GLOBAL(0x005FB700, u32)
#define g_halUnk5FB874     RE_GLOBAL(0x005FB874, u32)
#define g_halUnk5FB878     RE_GLOBAL(0x005FB878, u32)
#define g_halUnk6024C8     RE_GLOBAL(0x006024C8, u32)
#define g_halUnk6024E4     RE_GLOBAL(0x006024E4, u32)
#define g_halViewBuckets   RE_ARRAY(0x005FF8A0, u8)                 // 16 views of 0x180 bytes

#define g_halSortKeys      RE_ARRAY(0x0061AD28, u16)                // [0x801]
#define g_halSortTable     RE_ARRAY(0x006020C0, u32)                // [0x100]
#define g_halSortStampInit RE_GLOBAL(0x006024C0, u8)
#define g_halSortCount     RE_GLOBAL(0x006024C4, u32)
#define g_halSortNext      RE_GLOBAL(0x005FB820, u32)

#define g_halRenderSemaphore RE_GLOBAL(0x00539540, HANDLE)
#define g_halFBSemaphore     RE_GLOBAL(0x00539544, HANDLE)

#define g_CpuMHz           RE_GLOBAL(0x005FB86E, u16)
#define g_gsysUnk53CCC0    RE_GLOBAL(0x0053CCC0, u32)
#define g_halSwRender      RE_ARRAY(0x0053951C, u32)
#define g_halSwFrame       RE_ARRAY(0x00539524, u32)
#define g_halSwTotal       RE_ARRAY(0x0053952C, u32)
#define g_halSwFlip        RE_ARRAY(0x00539534, u32)
#define g_halTimeRender    RE_GLOBAL(0x00539510, f32)
#define g_halTimeFrame     RE_GLOBAL(0x00539514, f32)
#define g_halTimeTotal     RE_GLOBAL(0x00539518, f32)
#define g_halTimeFlip      RE_GLOBAL(0x0053953C, f32)
#define g_halFrameSum      RE_GLOBAL(0x00539500, f32)
#define g_halFrameCount    RE_GLOBAL(0x00539504, f32)
#define g_halRenderSum     RE_GLOBAL(0x00539508, f32)
#define g_halRenderCount   RE_GLOBAL(0x0053950C, f32)

// 1 for Direct3D (driver type 0 or 2), 0 for type 1; other values are passed through. The type is the chosen video
// device's, or the video mode's preference when no device was chosen.
u8 __cdecl hal_SelectDriverType(void)
{
    u8 type = g_AppDesc->hal.videoDevice;
    if (type == 0xFF)
        type = g_AppDesc->video.driverPref;
    else
        type = g_VideoDevices.driverType[type];
    switch (type) {
    case 0:
    case 2:
        return 1;
    case 1:
        return 0;
    default:
        return type;
    }
}
RE_HOOK(0x004063D0, hal_SelectDriverType);

// ---------------------------------------------------------------- display-list blocks

// A new block at the end of the chain being built. NULL if there is no memory.
HalDLBlock* __cdecl hal_DLAllocBlock(void)
{
    HalDLBlock* b = gsys_malloc(sizeof(HalDLBlock), 0);
    if (b == NULL)
        return b;
    HalDLBlock* tail = *g_halDLTailPtr;
    if (tail == NULL) {
        b->next = tail;
        b->prev = tail;
        *g_halDLHeadPtr = b;
    } else {
        tail->next = b;
        b->next = NULL;
        b->prev = *g_halDLTailPtr;
    }
    *g_halDLTailPtr = b;
    return b;
}
RE_HOOK(0x00406420, hal_DLAllocBlock);

void __fastcall hal_DLFreeChain(HalDLBlock* block)
{
    while (block != NULL) {
        HalDLBlock* next = block->next;
        gsys_free(block);
        block = next;
    }
}
RE_HOOK(0x00406490, hal_DLFreeChain);

HalDLBlock* __fastcall hal_DLBlockFromData(u8* data)
{
    return (HalDLBlock*)(data - 8);
}
RE_HOOK(0x004064C0, hal_DLBlockFromData);       // 4 bytes, padding follows

// A new block at the end of a chain of its own. Quirk: without memory it writes to address 0.
void __fastcall hal_DLChainAlloc(HalDLChain* chain)
{
    HalDLBlock* b = gsys_malloc(sizeof(HalDLBlock), 0);
    if (b != NULL) {
        if (chain->head == NULL) {
            chain->head = b;
            b->prev = NULL;
            b->next = NULL;
            chain->tail = b;
            chain->data = b->data;
            return;
        }
        chain->tail->next = b;
        b->prev = chain->tail;
    }
    b->next = NULL;
    chain->tail = b;
    chain->data = b->data;
}
RE_HOOK(0x004064E0, hal_DLChainAlloc);

// Puts a chain of its own behind the chain being built.
void __fastcall hal_DLAppendChain(const HalDLChain* chain)
{
    (*g_halDLTailPtr)->next = chain->head;
    *g_halDLTailPtr = chain->tail;
}
RE_HOOK(0x00406550, hal_DLAppendChain);

// ---------------------------------------------------------------- stopwatches (RDTSC)

void __cdecl hal_TimerStart(u32* stopwatch)
{
    unsigned long long now = __rdtsc();
    stopwatch[0] = (u32)now;
    stopwatch[1] = (u32)(now >> 32);
}
RE_HOOK(0x0042BB80, hal_TimerStart);

// Cycles since the last start (low 32 bits), and starts again.
u32 __cdecl hal_TimerLap(u32* stopwatch)
{
    unsigned long long now = __rdtsc();
    u32 elapsed = (u32)now - stopwatch[0];
    stopwatch[0] = (u32)now;
    stopwatch[1] = (u32)(now >> 32);
    return elapsed;
}
RE_HOOK(0x0042BB92, hal_TimerLap);

static inline f32 CyclesToSeconds(u32 cycles)
{
    return (f32)((long double)cycles / ((long double)g_CpuMHz * 1000000.0f));
}

void __cdecl hal_TimerStartRender(void)
{
    hal_TimerStart(g_halSwRender);
}
RE_HOOK(0x00406580, hal_TimerStartRender);

void __cdecl hal_TimerStopRender(void)
{
    g_halTimeRender = CyclesToSeconds(hal_TimerLap(g_halSwRender));
}
RE_HOOK(0x004065A0, hal_TimerStopRender);

__attribute__((noinline)) void __cdecl hal_TimerStartFrame(void)
{
    hal_TimerStart(g_halSwFrame);
}
RE_HOOK(0x004065F0, hal_TimerStartFrame);

void __cdecl hal_TimerStopFrame(void)
{
    g_halTimeFrame = CyclesToSeconds(hal_TimerLap(g_halSwFrame));
}
RE_HOOK(0x00406610, hal_TimerStopFrame);

void __cdecl hal_TimerStartTotal(void)
{
    hal_TimerStart(g_halSwTotal);
}
RE_HOOK(0x00406660, hal_TimerStartTotal);

void __cdecl hal_TimerStopTotal(void)
{
    g_halTimeTotal = CyclesToSeconds(hal_TimerLap(g_halSwTotal));
}
RE_HOOK(0x00406680, hal_TimerStopTotal);

void __cdecl hal_TimerStartFlip(void)
{
    hal_TimerStart(g_halSwFlip);
}
RE_HOOK(0x004066D0, hal_TimerStartFlip);

// Stores 0 if the stopwatch was never started.
void __cdecl hal_TimerStopFlip(void)
{
    if (g_halSwFlip[0] == 0xFFFFFFFF && g_halSwFlip[1] == 0xFFFFFFFF)
        g_halTimeFlip = 0.0f;
    else
        g_halTimeFlip = CyclesToSeconds(hal_TimerLap(g_halSwFlip));
}
RE_HOOK(0x004066F0, hal_TimerStopFlip);

void __cdecl hal_TimerReset(void)
{
    g_halFrameSum = 0.0f;
    g_halFrameCount = 0.0f;
    g_halRenderSum = 0.0f;
    g_halRenderCount = 0.0f;
    g_halTimeRender = 0.0f;
    g_halTimeFrame = 0.0f;
    g_halTimeFlip = 0.0f;
    g_halSwFlip[1] = 0xFFFFFFFF;
    g_halSwFlip[0] = 0xFFFFFFFF;
    g_halSwTotal[1] = 0xFFFFFFFF;
    g_halSwTotal[0] = 0xFFFFFFFF;
    hal_TimerStartFrame();
}
RE_HOOK(0x00406780, hal_TimerReset);

u8 __fastcall hal_GetFrameTiming(HalFrameTiming* out)
{
    if (g_halSwTotal[0] == 0xFFFFFFFF && g_halSwTotal[1] == 0xFFFFFFFF) {
        g_halTimeTotal = 0.0f;
        hal_TimerStartTotal();
    } else {
        hal_TimerStopTotal();
    }
    g_halFrameSum += g_halTimeFrame;
    g_halFrameCount += 1.0f;
    g_halRenderSum += g_halTimeRender;
    g_halRenderCount += 1.0f;
    out->unk_00[0] = 0.0f;
    out->unk_00[1] = 0.0f;
    out->unk_00[2] = 0.0f;
    out->frameTime = g_halTimeFrame;
    out->renderTime = g_halTimeRender;
    out->unk_1c = 0.0f;
    out->totalTime = g_halTimeTotal;
    out->avgFrameTime = g_halFrameSum / g_halFrameCount;
    out->avgRenderTime = g_halRenderSum / g_halRenderCount;
    out->flipTime = g_halTimeFlip;
    return 1;
}
RE_HOOK(0x00406810, hal_GetFrameTiming);

u32 __cdecl hal_GetUnk53CCC0Ms(void)
{
    return g_gsysUnk53CCC0 / ((u32)g_CpuMHz * 1000);
}
RE_HOOK(0x00427350, hal_GetUnk53CCC0Ms);

void __fastcall hal_MemCopy(void* dst, const void* src, u32 n)
{
    memcpy(dst, src, n);
}
RE_HOOK(0x00427380, hal_MemCopy);

// ---------------------------------------------------------------- per frame

void __cdecl hal_ClearTransBuckets(void)
{
    g_halUnk5F52A0 = 0;
    g_halUnk6024E4 = 0;
    g_halUnk5FB878 = 0;
    g_halUnk5FB874 = 0;
    g_halUnk5F52BC = 0;
    for (u8* view = g_halViewBuckets; view < g_halViewBuckets + 16 * 0x180; view += 0x180) {
        memset(view, 0, 0x100);
        memset(view + 0x100, 0, 0x80);
    }
}
RE_HOOK(0x00406920, hal_ClearTransBuckets);

void __cdecl hal_Nop_406990(void)
{
}
RE_HOOK(0x00406990, hal_Nop_406990);            // 1 byte, padding follows

void __cdecl hal_BeginFrame(void)
{
    hal_DLFreeChain(g_halFrameChain[g_halFrameParity]);
    g_halFrameTail = NULL;
    g_halFrameChain[g_halFrameParity] = NULL;
    hal_ResetFrameDL();
    g_halUncacheCount = 0;
    g_halUnk5FB700 = 0;
    g_halUnk6024C8 = 0;
    g_halMatrixPoolCur = g_halMatrixPool[g_halFrameParity];
    hal_ClearTransBuckets();
    if (g_halDriverType == 1)
        d3d_BeginFrame();
}
RE_HOOK(0x004069B0, hal_BeginFrame);

// Display-list blocks go to this frame's chain.
void __cdecl hal_ResetFrameDL(void)
{
    g_halDLTailPtr = &g_halFrameTail;
    g_halDLHeadPtr = &g_halFrameChain[g_halFrameParity];
}
RE_HOOK(0x00406A50, hal_ResetFrameDL);

void __cdecl hal_ClearSortTables(void)
{
    memset(g_halSortKeys, 0, 0x801 * sizeof(u16));
    memset(g_halSortTable, 0, 0x400);
    g_halSortStampInit = 1;
    g_halSortCount = 0;
    g_halSortNext = 0;
}
RE_HOOK(0x00406A90, hal_ClearSortTables);

// DLOP_RENDER_MODE (0x14 bytes) for an object: point sampling, fixed depth and fog from the object flags, the quality
// index, and the view's depth range (0.2 .. 1 without a view).
u8* __fastcall hal_EmitRenderMode(u8* dl, u32 objectFlags, const HalView* view)
{
    u16 flags = (objectFlags >> 15) & 1;
    if (objectFlags & 0x80000)
        flags |= 2;
    if (!(objectFlags & 0x10000) && g_halFogEnable)
        flags |= 4;
    u8 quality;
    if (objectFlags & 0x1C00000)
        quality = (u8)g_halRenderModeByQuality[(objectFlags >> 22) & 7];
    else
        quality = (u8)g_halDefaultRenderMode;

    dl = DLReserve(dl, 0x14);
    dl[0] = 0x07;
    *(u16*)(dl + 2) = flags;
    dl[1] = quality;
    *(u32*)(dl + 4) = g_halRenderModeFog;
    *(u32*)(dl + 8) = g_halRenderModeNear;
    *(f32*)(dl + 0x0C) = view ? view->zNear : 0.2f;
    *(f32*)(dl + 0x10) = view ? view->zFar : 1.0f;
    return dl + 0x14;
}
RE_HOOK(0x00406AE0, hal_EmitRenderMode);

u8 __fastcall hal_MaterialHasFlag30(u16 handle)
{
    if (g_halDriverType == 1)
        return (d3dtex_GetRecordFlags(handle) >> 30) & 1;
    return 0;
}
RE_HOOK(0x00406C20, hal_MaterialHasFlag30);

u8 __cdecl hal_Unk_406c60(void)
{
    if (g_halDriverType == 0)
        return 1;
    if (g_halDriverType == 1)
        return d3dtex_GetByte_59e836();
    return 0;
}
RE_HOOK(0x00406C60, hal_Unk_406c60);

// ---------------------------------------------------------------- uncache, render lock

// Frees the block chains of the objects uncached during the frame.
void __cdecl hal_FreeUncached(void)
{
    for (u32 i = 0; i < g_halUncacheCount; i++)
        hal_DLFreeChain(g_halUncacheList[i]);
}
RE_HOOK(0x0040CE50, hal_FreeUncached);

void __cdecl hal_RenderLock(void)
{
    WaitForSingleObject(g_halRenderSemaphore, INFINITE);
}
RE_HOOK(0x0040CE90, hal_RenderLock);

void __cdecl hal_RenderUnlock(void)
{
    ReleaseSemaphore(g_halRenderSemaphore, 1, NULL);
}
RE_HOOK(0x0040CEB0, hal_RenderUnlock);

void __fastcall hal_ClearObjectViewFlags(u8* object)
{
    *(u32*)(object + 0x2C) = 0;
}
RE_HOOK(0x0040CEE0, hal_ClearObjectViewFlags);

// Queues the object's block chain for freeing and drops its cache flags. No limit check.
void __fastcall hal_UncacheObject(u8* object)
{
    g_halUncacheList[g_halUncacheCount] = *(HalDLBlock**)(object + 0x3C);
    g_halUncacheCount++;
    *(u32*)(object + 8) &= ~0x18u;
}
RE_HOOK(0x0040CF00, hal_UncacheObject);

void __cdecl hal_Nop_40cf30(void)
{
}
RE_HOOK(0x0040CF30, hal_Nop_40cf30);            // 1 byte, padding follows

// ---------------------------------------------------------------- state setters

void __stdcall hal_SetAspect(f32 aspect)
{
    g_halAspect = aspect;
}
RE_HOOK(0x0040CF50, hal_SetAspect);

u8 __fastcall hal_SetDefaultRenderMode(u8 mode)
{
    g_halDefaultRenderMode = g_halRenderModeDefaults[mode];
    return 1;
}
RE_HOOK(0x0040CF70, hal_SetDefaultRenderMode);

u8 __cdecl hal_Stub_40cfa0(void)
{
    return 1;
}
RE_HOOK(0x0040CFA0, hal_Stub_40cfa0);           // 3 bytes, padding follows

void __fastcall hal_SetFog(u32 r, u32 g, u32 b, f32 start, f32 end)
{
    if (g_halDriverType == 1) {
        d3d_SetFogColor(r, g, b);
        d3d_SetFogRange(start, end);
    }
}
RE_HOOK(0x0040CFC0, hal_SetFog);

void __fastcall hal_SetFogColor(u32 r, u32 g, u32 b)
{
    if (g_halDriverType == 1)
        d3d_SetFogColor(r, g, b);
}
RE_HOOK(0x0040D000, hal_SetFogColor);

void __fastcall hal_EnableFog(u8 on)
{
    g_halFogEnable = on;
}
RE_HOOK(0x0040D030, hal_EnableFog);

void __fastcall hal_SetBorderColor(u8 r, u8 g, u8 b)
{
    g_halBorderR = r;
    g_halBorderG = g;
    g_halBorderB = b;
}
RE_HOOK(0x0040D050, hal_SetBorderColor);

void __fastcall hal_SetBorderFlagA(u8 on)
{
    g_halBorderFlagA = on;
}
RE_HOOK(0x0040D080, hal_SetBorderFlagA);

void __fastcall hal_SetBorderFlagB(u8 on)
{
    g_halBorderFlagB = on;
}
RE_HOOK(0x0040D0A0, hal_SetBorderFlagB);

void __fastcall hal_SetBorderFlagC(u8 on)
{
    g_halBorderFlagC = on;
}
RE_HOOK(0x0040D0C0, hal_SetBorderFlagC);

u8 __cdecl hal_TakeModeChanged(void)
{
    u8 changed = g_halModeChanged;
    g_halModeChanged = 0;
    return changed;
}
RE_HOOK(0x0040D0E0, hal_TakeModeChanged);

u8 __stdcall hal_SetGamma(f32 gamma)
{
    if (g_halDriverType == 1)
        return d3d_SetGamma(gamma);
    return 0;
}
RE_HOOK(0x0040D100, hal_SetGamma);

// ---------------------------------------------------------------- init and shutdown

u8 __fastcall hal_Init(u32 width, u32 height, u32 colorDepth, u32 topBorder, u32 bottomBorder, u32 a6, u32 a7,
                       u32 driverType, u32 a9, u32 a10)
{
    u8 ok;
    if ((u8)driverType == 1)
        ok = d3d_Init(width, height, colorDepth, topBorder, bottomBorder, a9, a10);
    else
        ok = (u8)driverType;
    if (!ok) {
        gsys_LogLine((const char*)RE_ADDR(0x0051DFFC));     // Gfx driver level could not be initialized
        return 0;
    }
    if (!hal_InitCommon((u16)width, (u16)height, colorDepth, topBorder, bottomBorder, driverType)) {
        gsys_LogLine((const char*)RE_ADDR(0x0051DFB4));     // Logic level could not be initialized
        return 0;
    }
    hal_ClearHooks();
    hal_HookInit();
    hal_CreateFBSemaphore();
    return 1;
}
RE_HOOK(0x0040D140, hal_Init);

void __cdecl hal_Nop_40d210(void)
{
}
RE_HOOK(0x0040D210, hal_Nop_40d210);            // 1 byte, padding follows

u8 __fastcall hal_InitCommon(u16 width, u16 height, u32 colorDepth, u32 topBorder, u32 bottomBorder, u32 driverType)
{
    g_halViewHeight = height;
    g_halTopBorder = (s16)topBorder;
    g_halColorDepth = (u16)colorDepth;
    g_halWidth = width;
    g_halModeHeight = (s16)(height + topBorder + bottomBorder);
    g_halAspect = 1.33333337f;
    g_halDriverType = (u8)driverType;
    g_halFrameParity = 0;
    g_halModeChanged = 0;
    g_halFrameChain[0] = NULL;
    g_halFrameChain[1] = NULL;
    for (int i = 0; i < 0x800; i++)
        g_halMaterials[i].flags = 0;

    HalMaterial desc;
    memcpy(desc.name, RE_ARRAY(0x0051E034, char), 12);  // "mat_default"
    desc.flags = 4;
    if (hal_MaterialCreateAuto(&desc, 0, 1) == 0xFFFF)
        return 0;
    g_halMatrixPool[0] = gsys_malloc(0xC000, 0);
    if (g_halMatrixPool[0] == NULL)
        return 0;
    g_halMatrixPool[1] = gsys_malloc(0xC000, 0);
    if (g_halMatrixPool[1] != NULL) {
        g_halBigPool[0] = gsys_malloc(0xC0000, 0);
        if (g_halBigPool[0] != NULL) {
            g_halBigPool[1] = gsys_malloc(0xC0000, 0);
            if (g_halBigPool[1] != NULL) {
                hal_TexInit();
                hal_ClearSortTables();
                hal_SetDefaultFog();
                hal_EnableFog(0);
                hal_SetBorderColor(60, 60, 200);
                hal_SetBorderFlagA(1);
                hal_SetBorderFlagB(1);
                hal_SetBorderFlagC(1);
                hal_SetUnk5394F8(0);
                g_halUnk5F54F4 = 1;
                g_halDefaultRenderMode = 2;
                g_halUnk5F54FA = hal_Unk_406c60();
                hal_ClearViewRect();
                hal_TimerReset();
                return 1;
            }
            gsys_free(g_halBigPool[0]);
        }
        gsys_free(g_halMatrixPool[1]);
    }
    gsys_free(g_halMatrixPool[0]);
    return 0;
}
RE_HOOK(0x0040D230, hal_InitCommon);

void __cdecl hal_SetDefaultFog(void)
{
    hal_SetFog(0xFF, 0xFF, 0xFF, 400.0f, 0.1f);
}
RE_HOOK(0x0040D450, hal_SetDefaultFog);

u8 __fastcall hal_SetMode(u32 width, u32 height, u32 colorDepth, u32 topBorder, u32 bottomBorder, u32 a6, u32 a7,
                          u32 driverType, u32 a9)
{
    u8 ok;
    if ((u8)driverType == 1)
        ok = d3d_SetMode(width, height, colorDepth, topBorder, bottomBorder, a9);
    else
        ok = (u8)driverType;
    if (!ok)
        return 0;
    return hal_InitCommon((u16)width, (u16)height, colorDepth, topBorder, bottomBorder, driverType);
}
RE_HOOK(0x0040D480, hal_SetMode);

// The two 0xc0000 byte pools are not freed, like the original.
u8 __cdecl hal_Shutdown(void)
{
    hal_HookShutdown();
    hal_CloseFBSemaphore();
    hal_DLFreeChain(g_halFrameChain[0]);
    hal_DLFreeChain(g_halFrameChain[1]);
    if (g_halMatrixPool[0] != NULL)
        gsys_free(g_halMatrixPool[0]);
    if (g_halMatrixPool[1] != NULL)
        gsys_free(g_halMatrixPool[1]);
    hal_TexFreeAll();
    if (g_halDriverType == 1)
        d3d_Shutdown();
    hal_CloseRenderSemaphore();
    return 1;
}
RE_HOOK(0x0040D500, hal_Shutdown);

void __cdecl hal_CloseRenderSemaphore(void)
{
    CloseHandle(g_halRenderSemaphore);
}
RE_HOOK(0x0040D580, hal_CloseRenderSemaphore);

void __cdecl hal_FreeAll(void)
{
    hal_DLFreeChain(g_halFrameChain[0]);
    hal_DLFreeChain(g_halFrameChain[1]);
    hal_MaterialFreeAll();
    hal_ClearTransBuckets();
}
RE_HOOK(0x0040D5A0, hal_FreeAll);

void __cdecl hal_ShutdownCommon(void)
{
    hal_EndScene_40cd00();
    gsys_QuitApp();
}
RE_HOOK(0x0040D5D0, hal_ShutdownCommon);

void __cdecl hal_Suspend(void)
{
    if (g_halDriverType == 1)
        d3d_Suspend();
}
RE_HOOK(0x0040D5F0, hal_Suspend);

void __cdecl hal_Resume(void)
{
    g_halModeChanged = 1;
    if (g_halDriverType == 1)
        d3d_Resume();
}
RE_HOOK(0x0040D620, hal_Resume);

// ---------------------------------------------------------------- frame buffer

void __cdecl hal_CreateFBSemaphore(void)
{
    g_halFBSemaphore = CreateSemaphoreA(NULL, 1, 1, NULL);
}
RE_HOOK(0x0040D650, hal_CreateFBSemaphore);

void __cdecl hal_CloseFBSemaphore(void)
{
    CloseHandle(g_halFBSemaphore);
}
RE_HOOK(0x0040D680, hal_CloseFBSemaphore);

// Takes the render and frame-buffer semaphores; hal_UnlockFrameBuffer releases them. With another driver type nothing
// releases them.
u8 __fastcall hal_LockFrameBuffer(u8 back, HalFrameBufferInfo* info)
{
    hal_RenderLock();
    hal_FBLockWait();
    if (g_halDriverType == 1)
        return d3d_LockFrameBuffer(back, info);
    return 0;
}
RE_HOOK(0x0040D6A0, hal_LockFrameBuffer);

void __cdecl hal_FBLockWait(void)
{
    WaitForSingleObject(g_halFBSemaphore, INFINITE);
}
RE_HOOK(0x0040D6F0, hal_FBLockWait);

u8 __cdecl hal_UnlockFrameBuffer(void)
{
    u8 ok = 0;
    if (g_halDriverType == 1)
        ok = d3d_UnlockFrameBuffer();
    hal_FBLockRelease();
    hal_RenderUnlock();
    return ok;
}
RE_HOOK(0x0040D710, hal_UnlockFrameBuffer);

void __cdecl hal_FBLockRelease(void)
{
    ReleaseSemaphore(g_halFBSemaphore, 1, NULL);
}
RE_HOOK(0x0040D760, hal_FBLockRelease);

// ---------------------------------------------------------------- small ones

u32 __cdecl hal_GetVendorQuirk(void)
{
    return d3d_GetVendorQuirk();
}
RE_HOOK(0x0040D790, hal_GetVendorQuirk);

// A black view rectangle below a bar of `height` lines; 0 or less switches it off.
void __fastcall hal_SetTopBar(s32 height)
{
    if (height > 0)
        hal_SetViewRect(0, 0, (s16)height, g_halWidth, (s16)(g_halViewHeight - height), 0, 0, 0);
    else
        hal_ClearViewRect();
}
RE_HOOK(0x0040D7B0, hal_SetTopBar);

void __cdecl hal_Nop_40d7f0(void)
{
}
RE_HOOK(0x0040D7F0, hal_Nop_40d7f0);            // 1 byte, padding follows

u32 __cdecl hal_Get0x32000(void)
{
    return 0x32000;
}
RE_HOOK(0x0040D810, hal_Get0x32000);

void __cdecl hal_Nop_40d830(void)
{
}
RE_HOOK(0x0040D830, hal_Nop_40d830);            // 1 byte, padding follows

u32 __stdcall hal_Stub_40d850(u32 a, u32 b, u32 c, u32 d, u32 e)
{
    return 0;
}
RE_HOOK(0x0040D850, hal_Stub_40d850);

u32 __stdcall hal_Stub_40d870(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    return 0;
}
RE_HOOK(0x0040D870, hal_Stub_40d870);

u32 __stdcall hal_Stub_40d890(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g)
{
    return 0;
}
RE_HOOK(0x0040D890, hal_Stub_40d890);

void __thiscall hal_SetUnk59E858(u32 a, u32 b)
{
    RE_GLOBAL(0x0059E858, u32) = a;
    RE_GLOBAL(0x0059E85C, u32) = b;
}
RE_HOOK(0x0040D8B0, hal_SetUnk59E858);

// A texture with flag 30 gets flag 30 cleared and flag 29 toggled.
void __fastcall hal_MaterialClearFlag30(u16 material)
{
    u32* record = g_halTexRecords[g_halMaterials[material].texture];
    u32 flags = *record;
    if (flags & 0x40000000)
        *record = flags ^ 0x60000000;
}
RE_HOOK(0x0040D8E0, hal_MaterialClearFlag30);

// ---------------------------------------------------------------- view rectangle

u8 __fastcall hal_SetUnk5394F8(u32 value)
{
    g_halUnk5394F8 = value;
    return 1;
}
RE_HOOK(0x0040BE30, hal_SetUnk5394F8);

// Overrides the view rectangle and its clear colour. The first argument is not used.
u8 __fastcall hal_SetViewRect(u32 unused, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b)
{
    g_halViewRectX = x;
    g_halViewRectY = y;
    g_halViewRectW = w;
    g_halViewRectH = h;
    g_halViewRectR = r;
    g_halViewRectG = g;
    g_halViewRectB = b;
    g_halViewRectOn = 1;
    return 1;
}
RE_HOOK(0x0040BE50, hal_SetViewRect);

u8 __cdecl hal_ClearViewRect(void)
{
    g_halViewRectOn = 0;
    return 1;
}
RE_HOOK(0x0040BED0, hal_ClearViewRect);

void __cdecl hal_Nop_40bef0(void)
{
}
RE_HOOK(0x0040BEF0, hal_Nop_40bef0);            // 1 byte, padding follows

void __cdecl hal_Nop_40bf10(void)
{
}
RE_HOOK(0x0040BF10, hal_Nop_40bf10);            // 1 byte, padding follows
