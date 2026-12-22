// Which resolution the game runs in (RE_ENHANCEMENTS). Not original code.
//
// The original takes it from the launcher, which offers the modes of the graphics card that the game lists (at most 32). In a
// window or borderless nothing has to be in a list: the environment variable RE_RESOLUTION=WxH goes first, then the launcher's
// choice, and without one the game takes the resolution of the monitor.
#ifdef RE_ENHANCEMENTS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "re/hook.h"
#include "dx_glue/screen_size.h"
#include "dx_glue/windowed.h"

enum {
    LEAST_W = 640, LEAST_H = 480,
    D3D7_MOST = 2048,                       // Direct3D 7 cannot draw into larger surfaces
    MOST = 16384,
};

static int Usable(u32 w, u32 h, u32 most)
{
    return w >= LEAST_W && h >= LEAST_H && w <= most && h <= most;
}

// The largest mode of the monitor in its own shape that the renderer can do, or that shape scaled down.
static void OfMonitor(u32* width, u32* height, u32 most)
{
    DEVMODEA now = {.dmSize = sizeof now}, dm = {.dmSize = sizeof dm};
    u32 w = (u32)GetSystemMetrics(SM_CXSCREEN), h = (u32)GetSystemMetrics(SM_CYSCREEN);
    if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &now)) {
        w = now.dmPelsWidth;
        h = now.dmPelsHeight;
    }
    if (!Usable(w, h, most) && w >= LEAST_W && h >= LEAST_H) {
        u32 bestW = 0, bestH = 0;
        for (DWORD i = 0; EnumDisplaySettingsA(NULL, i, &dm); i++) {
            const u32 mw = dm.dmPelsWidth, mh = dm.dmPelsHeight;
            const s32 off = (s32)(mw * h) - (s32)(mh * w);
            if (Usable(mw, mh, most) && (u32)abs(off) <= mh * w / 100 && mw > bestW) {
                bestW = mw;
                bestH = mh;
            }
        }
        if (!bestW) {
            const u32 longer = w > h ? w : h;
            bestW = (u32)MulDiv((int)w, (int)most, (int)longer) & ~1u;
            bestH = (u32)MulDiv((int)h, (int)most, (int)longer) & ~1u;
        }
        w = bestW;
        h = bestH;
    }
    if (Usable(w, h, most)) {
        *width = w;
        *height = h;
    }
}

void screen_Choose(u16* width, u16* height, int chosen)
{
#ifdef RE_MODERN_RENDERER
    const u32 most = MOST;
#else
    const u32 most = D3D7_MOST;
#endif
    char text[32];
    u32 w = *width, h = *height, ew, eh;
    const DWORD n = GetEnvironmentVariableA("RE_RESOLUTION", text, sizeof text);
    if (n > 0 && n < sizeof text && sscanf(text, "%ux%u", &ew, &eh) == 2 && Usable(ew, eh, most)) {
        w = ew;
        h = eh;
    } else if (!chosen && windowed_Enabled()) {
        OfMonitor(&w, &h, most);
    }
    re_Log("screen: %ux%u", w, h);
    *width = (u16)w;
    *height = (u16)h;
}
#endif
