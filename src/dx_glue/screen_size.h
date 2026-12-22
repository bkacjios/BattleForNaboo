// The resolution, and how wide 2D pictures are laid out on wide screens (RE_ENHANCEMENTS). Not original code.
#pragma once
#include "re/hook.h"
#include "gsys/base.h"

#ifdef RE_ENHANCEMENTS
// The game's resolution where the launcher (chosen = 1) or nothing (0) has set *width x *height.
void screen_Choose(u16* width, u16* height, int chosen);

// The game lays its pictures, texts and the display of a mission out for a 4:3 screen and stretches them to its width. On a
// wider screen they get the width that a 4:3 screen of this height has, and stay in the middle.
static inline s32 screen_LayoutWidth(void)
{
    const s32 w = RE_GLOBAL(0x00542D2C, u16), h = RE_GLOBAL(0x00542D2E, u16);   // g_ScreenWidth, g_ScreenHeight
    return w * 3 > h * 4 ? (h * 4 + 1) / 3 : w;
}

// From the edge of such a picture to that of the screen.
static inline s32 screen_SideWidth(void)
{
    return (RE_GLOBAL(0x00542D2C, u16) - screen_LayoutWidth()) / 2;
}

// Width by height of the screen as shown. Screens that are not wide count as 4:3, 1280x1024 too, as in the original.
static inline f32 screen_Aspect(s32 width, s32 height)
{
    return width * 3 > height * 4 ? (f32)width / (f32)height : 1.33333337f;
}
#endif
