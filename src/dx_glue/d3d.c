// Direct3D 7 back end: device lifetime, fog, flipping, frame buffer access and gamma.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"
#include "dx_glue/windowed.h"

#define g_halWidth      RE_GLOBAL(0x005F54C0, s16)
#define g_halViewHeight RE_GLOBAL(0x005F54C2, s16)
#define g_hMainWnd      RE_GLOBAL(0x005FB848, HWND)
#define g_d3dBackLocked RE_GLOBAL(0x0053AAB9, u8)

enum { D3D_FLAG_VSYNC = 2 };

static inline void SetRS(D3DRENDERSTATETYPE state, u32 value)
{
    g_d3d.device->lpVtbl->SetRenderState(g_d3d.device, state, value);
}

static inline u32 FloatBits(f32 f)
{
    union { f32 f; u32 u; } c;
    c.f = f;
    return c.u;
}

// Eye space z to 0..1 between the near and far planes.
f32 __stdcall d3d_NormalizeZ(f32 z)
{
    return (z - g_d3d.zNear) / (g_d3d.zFar - g_d3d.zNear);
}
RE_HOOK(0x0041DD50, d3d_NormalizeZ);

void __fastcall d3d_SetFogColor(u8 r, u8 g, u8 b)
{
    SetRS(D3DRENDERSTATE_FOGCOLOR, 0xff000000u | ((u32)r << 16) | ((u32)g << 8) | b);
}
RE_HOOK(0x0041DC10, d3d_SetFogColor);

// The HAL passes a density-like value as `end`.
void __stdcall d3d_SetFogRange(f32 start, f32 end)
{
    g_d3d.fogStart = start;
    g_d3d.fogEnd = 32.0f / end + start;
}
RE_HOOK(0x0041DC60, d3d_SetFogRange);

// With vertex fog the factor is computed per vertex from the normalised range; otherwise the device does table fog.
void __fastcall d3d_ApplyFog(void)
{
    if (!g_d3d.vertexFog) {
        SetRS(D3DRENDERSTATE_FOGTABLEMODE, D3DFOG_LINEAR);
        SetRS(D3DRENDERSTATE_FOGTABLESTART, FloatBits(g_d3d.fogStart));
        SetRS(D3DRENDERSTATE_FOGTABLEEND, FloatBits(g_d3d.fogEnd));
        return;
    }
    g_d3d.fogStartZ = d3d_NormalizeZ(g_d3d.fogStart);
    f32 endZ = d3d_NormalizeZ(g_d3d.fogEnd);
    g_d3d.fogEndZ = endZ;
    g_d3d.fogScale = 255.0f / (endZ - g_d3d.fogStartZ);
}
RE_HOOK(0x0041DC90, d3d_ApplyFog);

// If the surfaces were lost, restore them and let the next frame redraw.
void d3d_Flip(void)
{
    HRESULT hr;
    if (g_d3d.flags & D3D_FLAG_VSYNC)
        hr = g_d3d.primary->lpVtbl->Flip(g_d3d.primary, NULL, DDFLIP_WAIT);
    else
        hr = g_d3d.primary->lpVtbl->Flip(g_d3d.primary, NULL, DDFLIP_WAIT | DDFLIP_NOVSYNC);
    if (hr == DDERR_SURFACELOST)
        g_ddraw.dd->lpVtbl->RestoreAllSurfaces(g_ddraw.dd);
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled())
        windowed_PresentFlip(g_d3d.flags & D3D_FLAG_VSYNC);
#endif
}
RE_HOOK(0x00419E40, d3d_Flip);

void d3d_ReleaseDevice(void)
{
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled())
        windowed_ReleaseDevice();
#endif
    g_d3d.d3d->lpVtbl->EvictManagedTextures(g_d3d.d3d);
    g_d3d.device->lpVtbl->Release(g_d3d.device);
    g_d3d.d3d->lpVtbl->Release(g_d3d.d3d);
    g_d3d.primary->lpVtbl->Release(g_d3d.primary);
}
RE_HOOK(0x0041E860, d3d_ReleaseDevice);

// Allocate the vertex buffers and set the mode. The last argument is unused.
u8 __fastcall d3d_Init(u16 width, u16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync, u32 unused)
{
    g_d3d.clipVerts = gsys_malloc(0x50000, 0x80);
    if (!g_d3d.clipVerts) {
        gsys_LogLine((const char*)RE_ADDR(0x0051F95C));      // "Fatal: Could not allocate memory."
        return 0;
    }
    g_d3d.tlVerts = gsys_malloc(0x40000, 0x80);
    if (!g_d3d.tlVerts) {
        gsys_free(g_d3d.clipVerts);
        gsys_LogLine((const char*)RE_ADDR(0x0051F95C));
        return 0;
    }
    g_d3d.width = -1;
    return d3d_SetMode((s16)width, (s16)height, bpp, borderTop, borderBottom, vsync) != 0;
}
RE_HOOK(0x0041E8A0, d3d_Init);

void d3d_Shutdown(void)
{
    d3d_ReleaseDevice();
    if (!windowed_Enabled())
        g_ddraw.dd->lpVtbl->RestoreDisplayMode(g_ddraw.dd);
    gsys_free(g_d3d.clipVerts);
    gsys_free(g_d3d.tlVerts);
}
RE_HOOK(0x0041E960, d3d_Shutdown);

// App deactivated: give the display back.
void d3d_Suspend(void)
{
    if (windowed_Enabled())
        return;
    g_ddraw.dd->lpVtbl->RestoreDisplayMode(g_ddraw.dd);
    g_ddraw.dd->lpVtbl->SetCooperativeLevel(g_ddraw.dd, g_hMainWnd, DDSCL_NORMAL | DDSCL_MULTITHREADED | DDSCL_FPUSETUP);
}
RE_HOOK(0x0041E9A0, d3d_Suspend);

// App reactivated: exclusive full screen and the game mode again.
void d3d_Resume(void)
{
    if (windowed_Enabled())
        return;
    g_ddraw.dd->lpVtbl->SetCooperativeLevel(g_ddraw.dd, g_hMainWnd,
                                            DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE | DDSCL_MULTITHREADED | DDSCL_FPUSETUP);
    g_ddraw.dd->lpVtbl->SetDisplayMode(g_ddraw.dd, g_d3d.width, g_d3d.modeHeight, g_d3d.bpp, 0, 0);
}
RE_HOOK(0x0041E9E0, d3d_Resume);

// The game's CRT pow with operands and result in x87 registers (_CIpow). It rounds the operands to doubles and works
// at 53 bits whatever the precision control says.
static inline long double CrtPow(long double x, long double y)
{
    long double r;
    __asm__ volatile("call *%3" : "=t"(r) : "0"(y), "u"(x), "r"(RE_ADDR(0x005047E0))
                     : "st(1)", "eax", "ecx", "edx", "memory", "cc");
    return r;
}

// Set a gamma ramp (i / 255) ^ (1 / gamma) if the driver can calibrate gamma. Returns 1 on success.
u8 __stdcall d3d_SetGamma(f32 gamma)
{
    u8 ok = 0;
    if (!(g_ddraw.driverCaps[2] & DDCAPS2_CANCALIBRATEGAMMA))      // DDCAPS.dwCaps2
        return 0;
    IDirectDrawGammaControl* gc;
    if (g_ddraw.dd->lpVtbl->QueryInterface(g_ddraw.dd, (const GUID*)RE_ADDR(0x0051A5D0), (void**)&gc) != 0)
        return 0;
    DDGAMMARAMP ramp;
    f32 invGamma = hal_Rounded((long double)1.0f / gamma);      // the original stores it as a float
    for (int i = 0; i < 256; i++) {
        u16 v = (u16)(s32)(CrtPow((long double)i * 0.003921569f, invGamma) * 255.0);
        ramp.red[i] = v;
        ramp.green[i] = v;
        ramp.blue[i] = v;
    }
    if (gc->lpVtbl->SetGammaRamp(gc, 0, &ramp) == 0)
        ok = 1;
    gc->lpVtbl->Release(gc);
    return ok;
}
RE_HOOK(0x0041EA30, d3d_SetGamma);

// Lock the primary or back buffer and describe it in `info`. Returns 1 on success. The first pixel is that of the
// first row below the top border.
u8 __fastcall d3d_LockFrameBuffer(u8 back, HalFrameBufferInfo* info)
{
    DDSURFACEDESC2 desc;
    IDirectDrawSurface7* surf = back ? g_d3d.backBuffer : g_d3d.primary;

    desc.dwSize = sizeof(DDSURFACEDESC2);
    if (surf->lpVtbl->Lock(surf, NULL, &desc, DDLOCK_WAIT, NULL) != 0)
        return 0;

    info->width = g_halWidth;
    info->height = g_halViewHeight;
    info->bpp = (u8)desc.ddpfPixelFormat.dwRGBBitCount;
    info->type = 4;
    d3dtex_MaskToShiftBits(&info->rShift, &info->rBits, desc.ddpfPixelFormat.dwRBitMask);
    d3dtex_MaskToShiftBits(&info->gShift, &info->gBits, desc.ddpfPixelFormat.dwGBitMask);
    d3dtex_MaskToShiftBits(&info->bShift, &info->bBits, desc.ddpfPixelFormat.dwBBitMask);
    if (desc.ddpfPixelFormat.dwFlags & DDPF_ALPHAPIXELS) {
        d3dtex_MaskToShiftBits(&info->aShift, &info->aBits, desc.ddpfPixelFormat.dwRGBAlphaBitMask);
    } else {
        info->aBits = 0;
        info->aShift = 0;
    }

    if (desc.dwFlags & 0xfff9ee)
        info->pitch = desc.lPitch;
    else
        info->pitch = (s32)((u32)info->width * info->bpp) / 8;

    info->pixels = (u8*)desc.lpSurface + g_d3d.borderTop * info->pitch;
    g_d3dBackLocked = back;
    return 1;
}
RE_HOOK(0x0041EB40, d3d_LockFrameBuffer);

u8 d3d_UnlockFrameBuffer(void)
{
    IDirectDrawSurface7* surf = g_d3dBackLocked ? g_d3d.backBuffer : g_d3d.primary;
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled() && !g_d3dBackLocked) {
        const u8 ok = surf->lpVtbl->Unlock(surf, NULL) == 0;
        windowed_Present();
        return ok;
    }
#endif
    return surf->lpVtbl->Unlock(surf, NULL) == 0;
}
RE_HOOK(0x0041EC80, d3d_UnlockFrameBuffer);

// z test and z write; nothing without a z buffer. The test is LESSEQUAL if the device has the ZTEST raster cap, else
// LESS; off is ALWAYS.
void __fastcall d3d_SetDepthState(u8 zTest, u8 zWrite)
{
    if (!g_d3d.useZBuffer)
        return;
    D3DDEVICEDESC7* caps = (D3DDEVICEDESC7*)g_d3d.caps;
    u32 mask = (caps->dpcTriCaps.dwRasterCaps & D3DPRASTERCAPS_ZTEST) ? 0xfffffffcu : 0xfffffffau;
    SetRS(D3DRENDERSTATE_ZFUNC, (zTest ? mask : 0u) + 8);
    SetRS(D3DRENDERSTATE_ZWRITEENABLE, zWrite != 0);
}
RE_HOOK(0x0041DB30, d3d_SetDepthState);

void d3d_AlphaBlendOff(void)
{
    SetRS(D3DRENDERSTATE_ALPHABLENDENABLE, 0);
}
RE_HOOK(0x0041DBA0, d3d_AlphaBlendOff);

// Source alpha blending; the factors are left alone if the device cannot do them.
void d3d_AlphaBlendOn(void)
{
    if (!g_d3d.noAdditive) {
        SetRS(D3DRENDERSTATE_SRCBLEND, D3DBLEND_SRCALPHA);
        SetRS(D3DRENDERSTATE_DESTBLEND, D3DBLEND_INVSRCALPHA);
    }
    SetRS(D3DRENDERSTATE_ALPHABLENDENABLE, 1);
}
RE_HOOK(0x0041DBC0, d3d_AlphaBlendOn);

// 1 = TI Permedia 2 (104c:3d07), 2 = NVIDIA Riva 128 (12d2:0018), else 0.
void d3d_BeginFrame(void)
{
}
RE_HOOK(0x0041DD80, d3d_BeginFrame);

void d3d_EndScene(void)
{
}
RE_HOOK(0x0041DDA0, d3d_EndScene);

u32 d3d_GetVendorQuirk(void)
{
    const DDDEVICEIDENTIFIER2* id = (const DDDEVICEIDENTIFIER2*)g_ddraw.ident;
    u32 vendor = id->dwVendorId;
    u32 device = id->dwDeviceId;
    if (vendor == 0x104c)
        return device == 0x3d07 ? 1 : 0;
    if (vendor == 0x12d2)
        return device == 0x18 ? 2 : 0;
    return 0;
}
RE_HOOK(0x0041DDC0, d3d_GetVendorQuirk);

// EnumZBufferFormats callback: keep the deepest z buffer format (with the TNT quirk only one of the display depth)
// and copy it to `best`.
HRESULT __stdcall d3d_EnumZBufferCallback(DDPIXELFORMAT* pf, void* best)
{
    if (pf->dwFlags & DDPF_ZBUFFER) {
        u32 depth = pf->dwZBufferBitDepth;
        if (g_d3d.zBufferDepth < depth && (!(g_d3d.flags & 0x80) || g_d3d.bpp == depth)) {
            g_d3d.zBufferDepth = depth;
            *(DDPIXELFORMAT*)best = *pf;
        }
    }
    return 1;
}
RE_HOOK(0x0041E7F0, d3d_EnumZBufferCallback);
