// Native Linux build: there is no Direct3D 7 (dx_glue/d3d*.c, ddraw.c). The modern renderer always runs (modern_ChosenApi), so
// the functions of the old one, which the game calls for the driver types 0 and 1 only, are never reached.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"
#include "dx_glue/d3d_enum.h"

s32 __fastcall d3d_EnumerateDevices(VideoDeviceList* list) { (void)list; return 0; }     // it stays empty

static void Missing(const char* name)
{
    re_Log("linux: %s called, but there is no Direct3D 7", name);
}

u8 __fastcall ddraw_Init(u8 driver, u32 unused, u32 device) { (void)driver, (void)unused, (void)device; Missing(__func__); return 0; }
RE_HOOK(0x00422CA0, ddraw_Init);
void ddraw_Shutdown(void) {}
RE_HOOK(0x00422F10, ddraw_Shutdown);

void __fastcall d3d_SetFogColor(u8 r, u8 g, u8 b) { (void)r, (void)g, (void)b; Missing(__func__); }
void __stdcall d3d_SetFogRange(f32 start, f32 end) { (void)start, (void)end; Missing(__func__); }
void d3d_Flip(void) { Missing(__func__); }
u8 __fastcall d3d_Init(u16 width, u16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync, u32 unused)
{
    (void)width, (void)height, (void)bpp, (void)borderTop, (void)borderBottom, (void)vsync, (void)unused;
    Missing(__func__);
    return 0;
}
void d3d_Shutdown(void) { Missing(__func__); }
void d3d_Suspend(void) { Missing(__func__); }
void d3d_Resume(void) { Missing(__func__); }
u8 __stdcall d3d_SetGamma(f32 gamma) { (void)gamma; Missing(__func__); return 0; }
u8 __fastcall d3d_LockFrameBuffer(u8 back, HalFrameBufferInfo* info) { (void)back, (void)info; Missing(__func__); return 0; }
u8 d3d_UnlockFrameBuffer(void) { Missing(__func__); return 0; }
void d3d_BeginFrame(void) { Missing(__func__); }
void d3d_EndScene(void) { Missing(__func__); }
u32 d3d_GetVendorQuirk(void) { return 0; }
u8 __fastcall d3d_SetMode(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync)
{
    (void)width, (void)height, (void)bpp, (void)borderTop, (void)borderBottom, (void)vsync;
    Missing(__func__);
    return 0;
}
u8 d3d_IsRenderReady(void) { return 0; }
u8 __fastcall d3d_ExecuteDL(u8* dl) { (void)dl; Missing(__func__); return 0; }

void d3dtex_Init(void) { Missing(__func__); }
void d3dtex_FreeAll(void) { Missing(__func__); }
void __fastcall d3dtex_FreeTexture(u16 texture) { (void)texture; Missing(__func__); }
u16 __fastcall d3dtex_CreatePalette(u16 palette, const u8* rgb, u16 count)
{
    (void)palette, (void)rgb, (void)count;
    Missing(__func__);
    return 0xffff;
}
u16 __fastcall d3dtex_CreateTexture(u16 oldTexture, u8* P32* mip, const u8* palette, u16 width, u16 height, u32 flags,
                                    u8 mipCount, u8 alphaPlaneShift, u32* colourKey, char* name)
{
    (void)oldTexture, (void)mip, (void)palette, (void)width, (void)height, (void)flags, (void)mipCount;
    (void)alphaPlaneShift, (void)colourKey, (void)name;
    Missing(__func__);
    return 0xffff;
}
void __fastcall d3dtex_TexAnimReadBack(u8* dst, HalTexLock* lock) { (void)dst, (void)lock; Missing(__func__); }
void __fastcall d3dtex_TexAnimUnlock(HalTexLock* lock, u8* src) { (void)lock, (void)src; Missing(__func__); }
void* __fastcall d3dtex_LockSurface(u16 texture) { (void)texture; Missing(__func__); return NULL; }
void __fastcall d3dtex_UnlockSurface(u16 texture) { (void)texture; Missing(__func__); }
void __fastcall d3dtex_GetPixelFormatDesc(u16 texture, HalPixelFormatDesc* out) { (void)texture, (void)out; Missing(__func__); }
