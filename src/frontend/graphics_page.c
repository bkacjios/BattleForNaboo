// The page of the modern renderer in the options menu: what modern_options.c reads, to be chosen in the game. Not original
// code.
#ifdef RE_MODERN_RENDERER
#include "re/hook.h"
#include "frontend/graphics_page.h"
#include "bgfx_glue/modern.h"
#include "dx_glue/windowed.h"

#include <ctype.h>
#include <stdio.h>

static const char* const s_displays[] = {"WINDOW", "BORDERLESS", "FULL SCREEN"};
static const char* const s_filters[] = {"ORIGINAL", "MIPMAPS", "ANISOTROPIC"};
static const char* const s_aos[] = {"OFF", "SSAO", "HBAO", "GTAO"};
static const struct { u8 mode; const char* name; } s_lights[] = {
    {MODERN_LIGHT_ORIGINAL, "ORIGINAL"}, {MODERN_LIGHT_VERTEX, "PER VERTEX"}, {MODERN_LIGHT_PIXEL, "PER PIXEL"},
    {MODERN_LIGHT_DYNAMIC, "SHADOW MAPS"}, {MODERN_LIGHT_RAYTRACED, "TRACED SHADOWS"}};
enum { NUM_LIGHTS = sizeof s_lights / sizeof s_lights[0] };

static int Turn(int value, int step, int count)
{
    return (value + step + count) % count;
}

static int LightRow(void)
{
    for (int i = 0; i < NUM_LIGHTS; i++)
        if (s_lights[i].mode == g_modernOptions.lighting)
            return i;
    return 0;
}

const char* Graphics_ItemName(u32 item)
{
    static char text[64];
    switch (item) {
    case GRAPHICS_RENDERER:
        snprintf(text, sizeof text, "RENDERER: %s%s", modern_ApiName(modern_NextApi()),
                 modern_NextApi() != modern_ChosenApi() ? " (RESTART)" : "");
        for (char* c = text; *c; c++)           // the names are also those of the log
            *c = (char)toupper((unsigned char)*c);
        break;
    case GRAPHICS_DISPLAY:
        snprintf(text, sizeof text, "DISPLAY: %s", s_displays[windowed_Display()]);
        break;
    case GRAPHICS_AA:
        if (g_modernOptions.samples == 0)
            return "ANTIALIASING: OFF";
        snprintf(text, sizeof text, "ANTIALIASING: %uX", g_modernOptions.samples);
        break;
    case GRAPHICS_TEXTURES:
        snprintf(text, sizeof text, "TEXTURES: %s", s_filters[g_modernOptions.filter]);
        break;
    case GRAPHICS_LIGHTING:
        snprintf(text, sizeof text, "LIGHTING: %s", s_lights[LightRow()].name);
        break;
    case GRAPHICS_AO:
        snprintf(text, sizeof text, "AMBIENT OCCLUSION: %s", s_aos[g_modernOptions.ao]);
        break;
    default:
        return "";
    }
    return text;
}

void Graphics_Change(u32 item, int step)
{
    switch (item) {
    case GRAPHICS_RENDERER:
#if defined _WIN32 && !defined RE_64
        modern_SetNextApi(Turn(modern_NextApi() + 1, step, modern_ApiCount() + 1) - 1);     // -1: Direct3D 7
#else
        modern_SetNextApi(Turn(modern_NextApi(), step, modern_ApiCount()));
#endif
        return;
    case GRAPHICS_DISPLAY:
        windowed_SetDisplay(Turn(windowed_Display(), step, windowed_CanSwitchMode() ? DISPLAYS : DISPLAY_FULLSCREEN));
        return;
    case GRAPHICS_AA: {
        static const u8 samples[] = {0, 2, 4, 8};
        int i = 0;
        while (i < 3 && samples[i] != g_modernOptions.samples)
            i++;
        g_modernOptions.samples = samples[Turn(i, step, 4)];
        break;
    }
    case GRAPHICS_TEXTURES:
        g_modernOptions.filter = (u8)Turn(g_modernOptions.filter, step, MODERN_FILTERS);
        break;
    case GRAPHICS_LIGHTING:
        g_modernOptions.lighting = s_lights[Turn(LightRow(), step, NUM_LIGHTS)].mode;
        break;
    case GRAPHICS_AO:
        g_modernOptions.ao = (u8)Turn(g_modernOptions.ao, step, MODERN_AOS);
        break;
    default:
        return;
    }
    modern_SaveOptions();
}
#endif
