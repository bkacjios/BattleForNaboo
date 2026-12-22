// The page of the modern renderer in the options menu (RE_MODERN_RENDERER, not original code).
#pragma once
#include "gsys/base.h"

enum { GRAPHICS_RENDERER, GRAPHICS_DISPLAY, GRAPHICS_AA, GRAPHICS_TEXTURES, GRAPHICS_LIGHTING, GRAPHICS_AO, GRAPHICS_BACK,
       GRAPHICS_ITEMS };

const char* Graphics_ItemName(u32 item);        // with its value; valid until the next call
void Graphics_Change(u32 item, int step);       // the next (1) or the previous (-1) value, used and saved at once
