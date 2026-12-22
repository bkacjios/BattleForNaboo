// Creation of the DirectDraw 7 object for the chosen 3D capable device.
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include "re/hook.h"
#include "dx_glue/d3d.h"
#include "dx_glue/windowed.h"

#define g_hMainWnd      RE_GLOBAL(0x005FB848, HWND)
#define g_ddEnumCounter RE_GLOBAL(0x0053AFB4, u8)

// The game's import stubs.
RE_FUNC(0x004F2C94, HRESULT, __stdcall, DirectDrawEnumerateExA_, (void* callback, void* context, u32 flags));
RE_FUNC(0x004F2C9A, HRESULT, __stdcall, DirectDrawCreate_, (GUID* guid, IDirectDraw** dd, void* outer));
RE_FUNC(0x004F2CA0, HRESULT, __stdcall, DirectDrawCreateEx_, (GUID* guid, void** dd, const GUID* iid, void* outer));

// Enumeration callback: count the 3D capable devices on the primary display (monitor 0) up to the wanted index and
// store that device's GUID.
s32 __stdcall ddraw_EnumCallback(GUID* guid, char* desc, char* name, u8* wanted, void* monitor)
{
    (void)desc;
    (void)name;
    if (monitor)
        return 1;
    IDirectDraw* dd;
    IDirectDraw4* dd4;
    DDCAPS caps, helCaps;
    caps.dwCaps = 0;
    if (DirectDrawCreate_(guid, &dd, NULL) == 0) {
        if (dd->lpVtbl->QueryInterface(dd, (const GUID*)RE_ADDR(0x0051A530), (void**)&dd4) == 0) {   // IDirectDraw4
            caps.dwSize = 0x17c;
            helCaps.dwSize = 0x17c;
            if (dd4->lpVtbl->GetCaps(dd4, &caps, &helCaps) != 0)
                caps.dwCaps = 0;
            dd4->lpVtbl->Release(dd4);
        }
        dd->lpVtbl->Release(dd);
    }
    if (!(caps.dwCaps & DDCAPS_3D))
        return 1;
    if (g_ddEnumCounter != *wanted) {
        g_ddEnumCounter++;
        return 1;
    }
    if (guid) {
        *(GUID*)g_ddraw.deviceGuid = *guid;
        g_ddraw.useGuid = 1;
    } else {
        g_ddraw.useGuid = 0;
    }
    return 0;
}
RE_HOOK(0x00422DB0, ddraw_EnumCallback);

// Driver 0 has no DirectDraw object; driver 1 takes the `device`th 3D device in exclusive full screen. Returns 0 on
// failure; the object is not released then.
u8 __fastcall ddraw_Init(u8 driver, u32 unused, u32 device)
{
    (void)unused;
    if (driver == 0) {
        g_ddraw.dd = NULL;
        return 1;
    }
    if (driver != 1)
        return 0;
    g_ddEnumCounter = 0;
    if (DirectDrawEnumerateExA_((void*)RE_CODE(0x00422DB0), &device, DDENUM_NONDISPLAYDEVICES))
        return 0;
    if (DirectDrawCreateEx_(g_ddraw.useGuid ? (GUID*)g_ddraw.deviceGuid : NULL, (void**)&g_ddraw.dd,
                            (const GUID*)RE_ADDR(0x0051A540), NULL))        // IDirectDraw7
        return 0;
    g_ddraw.dd->lpVtbl->GetDeviceIdentifier(g_ddraw.dd, (DDDEVICEIDENTIFIER2*)g_ddraw.ident, 0);
    g_ddraw.driverCaps[0] = 0x17c;
    g_ddraw.helCaps[0] = 0x17c;
    if (g_ddraw.dd->lpVtbl->GetCaps(g_ddraw.dd, (DDCAPS*)g_ddraw.driverCaps, (DDCAPS*)g_ddraw.helCaps) != 0)
        return 0;
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled())
        return g_ddraw.dd->lpVtbl->SetCooperativeLevel(g_ddraw.dd, g_hMainWnd, windowed_Setup(g_hMainWnd)) == 0;
#endif
    return g_ddraw.dd->lpVtbl->SetCooperativeLevel(g_ddraw.dd, g_hMainWnd,
                                                   DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE | DDSCL_MULTITHREADED | DDSCL_FPUSETUP) == 0;
}
RE_HOOK(0x00422CA0, ddraw_Init);

void ddraw_Shutdown(void)
{
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
    if (windowed_Enabled())
        windowed_Shutdown();
#endif
    if (g_ddraw.dd)
        g_ddraw.dd->lpVtbl->Release(g_ddraw.dd);
}
RE_HOOK(0x00422F10, ddraw_Shutdown);
