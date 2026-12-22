// What the renderer needs from the window and the menus' scale (dx_glue/windowed.h, dx_glue/menu_scale.h). As long as a build
// has no such file, these stand in: the picture as large as the display mode, fitted into the window's client area.
#pragma once
#include "re/hook.h"
#include "dx_glue/d3d.h"

#if __has_include("dx_glue/windowed.h")
#include "dx_glue/windowed.h"
#define MODERN_HAS_WINDOWED
#else
static inline void windowed_Resize(u32 width, u32 height) { (void)width; (void)height; }
static inline void windowed_Pace(void) {}
static inline int  windowed_ShotDue(void) { return -1; }
static inline void windowed_SaveShot(int sec, const u32* rgba, u32 width, u32 height) { (void)sec; (void)rgba; (void)width; (void)height; }
static inline void windowed_FitPicture(s32 clientW, s32 clientH, s32 srcW, s32 srcH, s32* x, s32* y, s32* w, s32* h)
{
    *w = clientW;
    *h = clientH;
    if (clientW * srcH > clientH * srcW)
        *w = clientH * srcW / srcH;
    else
        *h = clientW * srcH / srcW;
    *x = (clientW - *w) / 2;
    *y = (clientH - *h) / 2;
}
#endif

#if __has_include("dx_glue/menu_scale.h")
#include "dx_glue/menu_scale.h"
#define MODERN_HAS_MENU_SCALE
#else
#define g_menuScaleD3D RE_GLOBAL(0x0059E6C0, D3DState)
static inline int  menuScale_Pick(s32 width, s32 height) { (void)width; (void)height; return 0; }
static inline s32  menuScale_Width(void) { return g_menuScaleD3D.width; }
static inline s32  menuScale_Height(void) { return g_menuScaleD3D.modeHeight; }
static inline void menuScale_Factors(f32* x, f32* y) { *x = *y = 1.0f; }
static inline s32  menuScale_X(s32 x) { return x; }
static inline s32  menuScale_Y(s32 y) { return y; }
#endif
