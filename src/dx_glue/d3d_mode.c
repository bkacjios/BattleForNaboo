// Direct3D 7 back end: the list of devices and display modes, and setting a mode with its surfaces and device.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"
#include "dx_glue/windowed.h"

// The game's import stubs.
RE_FUNC(0x004F2C94, HRESULT, __stdcall, DirectDrawEnumerateExA_, (void* callback, void* context, u32 flags));
RE_FUNC(0x004F2C9A, HRESULT, __stdcall, DirectDrawCreate_, (GUID* guid, IDirectDraw** dd, void* outer));

RE_VAR(0x0053A4F8, const DDCAPS*, g_d3dEnumCaps);   // of the device whose modes are being listed
RE_VAR_DEF(0x0053A4F8, 4, const DDCAPS*, g_d3dEnumCaps);
RE_VAR(0x0053A580, D3DDisplayMode*, g_d3dEnumModes);   // and its list
RE_VAR_DEF(0x0053A580, 4, D3DDisplayMode*, g_d3dEnumModes);
#define g_d3dModeLists      RE_ARRAY(0x0053A588, D3DDisplayMode)        // [4][D3D_MAX_MODES]
#define g_d3dEnumDevices    RE_GLOBAL(0x0053AAB8, u8)                   // devices listed
#define IID_DDRAW4       ((const GUID*)RE_ADDR(0x0051A530))
#define IID_D3D7         ((const GUID*)RE_ADDR(0x0051A360))
#define IID_D3DHAL       ((const GUID*)RE_ADDR(0x0051A390))

HRESULT __stdcall d3d_EnumZBufferCallback(DDPIXELFORMAT* pf, void* best);

// List the display devices that can do 3D, with their modes.
s32 __fastcall d3d_EnumerateDevices(VideoDeviceList* list)
{
    g_d3dEnumDevices = 0;
    return DirectDrawEnumerateExA_((void*)d3d_EnumDeviceCallback, list, DDENUM_NONDISPLAYDEVICES);
}
RE_HOOK(0x0041DE10, d3d_EnumerateDevices);

// Devices of the primary display (monitor 0), at most 4: kept when it can do 3D and has a usable mode.
s32 __stdcall d3d_EnumDeviceCallback(GUID* guid, char* desc, char* name, VideoDeviceList* list, void* monitor)
{
    (void)name;
    if (monitor)
        return 1;
    if (list->count == 4 || g_d3dEnumDevices == 4)
        return 0;
    list->modes[list->count] = &g_d3dModeLists[g_d3dEnumDevices * D3D_MAX_MODES];
    g_d3dEnumModes = list->modes[list->count];

    IDirectDraw* dd;
    IDirectDraw4* dd4;
    if (DirectDrawCreate_(guid, &dd, NULL) != 0)
        return 1;
    if (dd->lpVtbl->QueryInterface(dd, IID_DDRAW4, (void**)&dd4) == 0) {
        list->numModes[list->count] = 0;
        DDCAPS caps, helCaps;
        caps.dwSize = 0x17c;
        helCaps.dwSize = 0x17c;
        if (dd4->lpVtbl->GetCaps(dd4, &caps, &helCaps) == 0) {
            g_d3dEnumCaps = &caps;                 // left pointing at the stack
            if (caps.dwCaps & DDCAPS_3D) {
                DDSURFACEDESC2 ddsd;
                memset(&ddsd, 0, sizeof ddsd);
                ddsd.dwSize = sizeof ddsd;
                ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT | DDSD_PIXELFORMAT;
                ddsd.ddsCaps.dwCaps = DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_PRIMARYSURFACE | DDSCAPS_3DDEVICE |
                                      DDSCAPS_VIDEOMEMORY;
                ddsd.dwBackBufferCount = 1;
                ddsd.ddpfPixelFormat.dwFlags = 0x2000;                  // as the original has it
                ddsd.ddpfPixelFormat.dwRGBBitCount = 16;
                HRESULT hr = dd4->lpVtbl->EnumDisplayModes(dd4, 0, &ddsd, &list->numModes[list->count],
                                                           (LPDDENUMMODESCALLBACK2)d3d_EnumModeCallback);
                if (hr == 0 && list->numModes[list->count] == 0) {
                    ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
                    hr = dd4->lpVtbl->EnumDisplayModes(dd4, 0, &ddsd, &list->numModes[list->count],
                                                       (LPDDENUMMODESCALLBACK2)d3d_EnumModeCallback);
                }
                if (hr == 0 && list->numModes[list->count] != 0) {
                    char* deviceName = (char*)&list->devices[list->count];      // 0x100 bytes per device
                    strncpy(deviceName, desc, 0xff);
                    deviceName[0xff] = 0;
                    list->driverType[list->count] = 2;
                    DDDEVICEIDENTIFIER ident;
                    if (dd4->lpVtbl->GetDeviceIdentifier(dd4, &ident, 0) == 0) {
                        memcpy(list->guids[list->count], &ident.guidDeviceIdentifier, 16);
                        list->ddrawDevice[list->count] = g_d3dEnumDevices;
                        list->count++;
                        g_d3dEnumDevices++;
                    }
                }
            }
        }
        dd4->lpVtbl->Release(dd4);
    }
    dd->lpVtbl->Release(dd);
    return 1;
}
RE_HOOK(0x0041DE40, d3d_EnumDeviceCallback);

// RGB modes of at least 15 bits whose two buffers and 16 bit depth buffer fit in video memory, at most 32.
s32 __stdcall d3d_EnumModeCallback(const struct _DDSURFACEDESC2* desc, u8* count)
{
    if (*count == D3D_MAX_MODES)
        return 0;
    u32 bpp = desc->ddpfPixelFormat.dwRGBBitCount;
    if ((desc->ddpfPixelFormat.dwFlags & DDPF_RGB) && bpp >= 15) {
        u32 pixels = desc->dwHeight * desc->dwWidth;
        u32 bytes = ((((bpp + 7) & 0xfff8) * pixels * 2) >> 3) + pixels * 2;
        if (bytes <= g_d3dEnumCaps->dwVidMemTotal) {
            g_d3dEnumModes[*count].width = desc->dwWidth;
            g_d3dEnumModes[*count].height = desc->dwHeight;
            g_d3dEnumModes[*count].bpp = desc->ddpfPixelFormat.dwRGBBitCount;
            (*count)++;
        }
    }
    return 1;
}
RE_HOOK(0x0041E150, d3d_EnumModeCallback);

// Which blend factors the device has for transparency, whether it filters between mip levels and tests alpha.
static inline void ReadDeviceCaps(void)
{
    const D3DDEVICEDESC7* caps = (const D3DDEVICEDESC7*)g_d3d.caps;
    u32 src = caps->dpcTriCaps.dwSrcBlendCaps;
    u32 dst = caps->dpcTriCaps.dwDestBlendCaps;
    g_d3d.noAdditive = 0;
    g_d3d.invertAlpha = 0;
    if ((src & D3DPBLENDCAPS_SRCALPHA) && (dst & D3DPBLENDCAPS_INVSRCALPHA)) {
        g_d3d.invertAlpha = 0;
    } else if ((src & D3DPBLENDCAPS_INVSRCALPHA) && (dst & D3DPBLENDCAPS_SRCALPHA)) {
        g_d3d.invertAlpha = 1;
    } else if (src & (D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA)) {
        g_d3d.invertAlpha = 1;
        g_d3d.noAdditive = 1;
    }
    g_d3d.vertexFog = 1;
    u32 filter = caps->dpcTriCaps.dwTextureFilterCaps;
    u32 compare = caps->dpcTriCaps.dwAlphaCmpCaps;
    g_d3d.mipFilter = (filter & (D3DPTFILTERCAPS_MIPNEAREST | D3DPTFILTERCAPS_LINEARMIPNEAREST |
                                 D3DPTFILTERCAPS_LINEARMIPLINEAR)) != 0;
    g_d3d.trilinear = (filter & (D3DPTFILTERCAPS_LINEARMIPNEAREST | D3DPTFILTERCAPS_LINEARMIPLINEAR)) != 0;
    g_d3d.useAlphaTest = compare != D3DPCMPCAPS_ALWAYS && compare != D3DPCMPCAPS_NEVER && compare != 0;
}

// Exclusive display mode of width x (borderTop + height + borderBottom), primary with one back buffer, depth buffer and
// HAL device. Nothing is done if this mode is already set. Quirk: after a failure the mode counts as set, so asking for
// it again succeeds.
u8 __fastcall d3d_SetMode(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync)
{
    u8 same = width == g_d3d.width;
    g_d3d.borderTop = borderTop;
    g_d3d.flags = (vsync & 1) << 1;           // D3D_FLAG_VSYNC
    g_d3d.borderBottom = borderBottom;
    g_d3d.height = height;
    if (same && height + borderTop + borderBottom == g_d3d.modeHeight && g_d3d.bpp == (u16)bpp)
        return 1;
    if (g_d3d.width != -1)
        d3d_ReleaseDevice();
    g_d3d.modeHeight = height + borderTop + borderBottom;
    g_d3d.bpp = bpp;
    g_d3d.width = width;

    IDirectDraw7* dd = g_ddraw.dd;
    HRESULT hr = 0;
    if (!windowed_Enabled())
        hr = dd->lpVtbl->SetDisplayMode(dd, width, g_d3d.modeHeight, (u8)bpp, 0, 0);
    if (hr != 0) {
        d3d_ReportError("changing resolution", hr);
        goto fail;
    }

    DDSURFACEDESC2 ddsd;
    memset(&ddsd, 0, sizeof ddsd);
    ddsd.dwSize = sizeof ddsd;
    ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    ddsd.ddsCaps.dwCaps = DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_PRIMARYSURFACE | DDSCAPS_3DDEVICE |
                          DDSCAPS_VIDEOMEMORY;
    ddsd.dwBackBufferCount = 1;
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled())
        hr = windowed_CreateSurfaces(g_ddraw.dd, (u32)width, (u32)g_d3d.modeHeight, (u8)bpp, &g_d3d.primary);
    else
#endif
    hr = g_ddraw.dd->lpVtbl->CreateSurface(g_ddraw.dd, &ddsd, &g_d3d.primary, NULL);
    if (hr != 0) {
        d3d_ReportError("creating surface", hr);
        goto failDisplay;
    }
    hr = g_ddraw.dd->lpVtbl->QueryInterface(g_ddraw.dd, IID_D3D7, (void**)&g_d3d.d3d);
    if (hr != 0) {
        d3d_ReportError("querying interface", hr);
        goto failPrimary;
    }
    DDSCAPS2 back = {0};
    back.dwCaps = DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE;
    hr = g_d3d.primary->lpVtbl->GetAttachedSurface(g_d3d.primary, &back, &g_d3d.backBuffer);
    if (hr != 0) {
        d3d_ReportError("getting backbuffer surface", hr);
        goto failD3D;
    }

    // Does the device need a depth buffer for hidden surface removal? Asked of a temporary one.
    g_d3d.useZBuffer = 1;
    hr = g_d3d.d3d->lpVtbl->CreateDevice(g_d3d.d3d, IID_D3DHAL, g_d3d.primary, &g_d3d.device);
    if (hr == 0) {
        hr = g_d3d.device->lpVtbl->GetCaps(g_d3d.device, (D3DDEVICEDESC7*)g_d3d.caps);
        if (hr == 0)
            g_d3d.useZBuffer = !(((const D3DDEVICEDESC7*)g_d3d.caps)->dpcTriCaps.dwRasterCaps &
                                 D3DPRASTERCAPS_ZBUFFERLESSHSR);
        else
            d3d_ReportError("temporarely getting device capabilities", hr);
        g_d3d.device->lpVtbl->Release(g_d3d.device);
    } else {
        d3d_ReportError("temporarely creating D3D device", hr);
    }

    if (g_d3d.useZBuffer) {
        g_d3d.flags |= D3D_FLAG_Z_AS_SCREEN;
        g_d3d.zBufferDepth = 0;
        hr = g_d3d.d3d->lpVtbl->EnumZBufferFormats(g_d3d.d3d, IID_D3DHAL,
                                                   (LPD3DENUMPIXELFORMATSCALLBACK)d3d_EnumZBufferCallback,
                                                   &ddsd.ddpfPixelFormat);
        if (hr != 0) {
            d3d_ReportError("enumerating z-buffer formats", hr);
            goto failD3D;
        }
        if (g_d3d.zBufferDepth == 0)
            goto failD3D;
        ddsd.dwHeight = g_d3d.modeHeight;
        ddsd.dwWidth = g_d3d.width;
        ddsd.dwSize = sizeof ddsd;
        ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT;
        ddsd.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
        hr = g_ddraw.dd->lpVtbl->CreateSurface(g_ddraw.dd, &ddsd, &g_d3d.zBuffer, NULL);
        if (hr != 0) {
            d3d_ReportError("creating z-buffer surface", hr);
            goto failD3D;
        }
        hr = g_d3d.backBuffer->lpVtbl->AddAttachedSurface(g_d3d.backBuffer, g_d3d.zBuffer);
        if (hr != 0) {
            d3d_ReportError("attaching z-buffer", hr);
            g_d3d.zBuffer->lpVtbl->Release(g_d3d.zBuffer);
            goto failD3D;
        }
    } else {
        g_d3d.zBuffer = NULL;
        gsys_LogLine("Note: Device supports z-buffer less hidden surface removal.");
    }

    hr = g_d3d.d3d->lpVtbl->CreateDevice(g_d3d.d3d, IID_D3DHAL, g_d3d.backBuffer, &g_d3d.device);
    if (hr != 0) {
        d3d_ReportError("creating device", hr);
        goto failD3D;
    }
    hr = g_d3d.device->lpVtbl->GetCaps(g_d3d.device, (D3DDEVICEDESC7*)g_d3d.caps);
    if (hr != 0) {
        d3d_ReportError("getting final device capabilities", hr);
        goto failD3D;
    }
    ReadDeviceCaps();
    return 1;

failD3D:
    g_d3d.d3d->lpVtbl->Release(g_d3d.d3d);
failPrimary:
    g_d3d.primary->lpVtbl->Release(g_d3d.primary);
failDisplay:
    if (!windowed_Enabled())
        g_ddraw.dd->lpVtbl->RestoreDisplayMode(g_ddraw.dd);
fail:
    gsys_LogLine("*** D3D could not beinitialized due to an error.");
    return 0;
}
RE_HOOK(0x0041E220, d3d_SetMode);
