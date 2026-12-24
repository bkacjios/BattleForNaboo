// RE_MODERN_RENDERER: the choices of the player. Each comes from an environment variable or else from the values that the game's
// launcher keeps (pc/pc_registry.c), by these names:
//
//   RE_VIDEO     Renderer          d3d7, d3d11, d3d12, opengl, vulkan; the command line's -v NAME goes first
//   RE_AA        Antialiasing      0, 2, 4, 8 samples
//   RE_FILTER    Filtering         original, mipmaps, anisotropic
//   RE_LIGHTING  Lighting          original, vertex, pixel, raytraced, dynamic
//   RE_AO        AmbientOcclusion  off, ssao, hbao, gtao
#ifdef RE_MODERN_RENDERER
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bgfx_glue/modern.h"
#include "pc/pc_registry.h"

ModernOptions g_modernOptions;

static char s_commandLine[16];
#if defined _WIN32 && defined RE_SDL
enum { DEFAULT_API = 3 };       // Direct3D 11 (s_apis in modern_dev.c); if it does not start, modern_Init tries the others
#elif defined _WIN32
enum { DEFAULT_API = -1 };      // Direct3D 7
#else
enum { DEFAULT_API = 1 };       // Vulkan (s_apis in modern_dev.c)
#endif
static int s_api = -1, s_apiKnown;

static int Read(const char* variable, const char* name, char out[32])
{
    const char* env = getenv(variable);
    if (env) {
        lstrcpynA(out, env, 32);
        return 1;
    }
    memset(out, 0, 32);
    return PcRegistry_ReadValue(out, name, 32) == 0 && out[0];
}

// The number of the value among names; other if there is none or it is unknown.
static u8 Choice(const char* variable, const char* name, const char* const* names, u8 count, u8 other)
{
    char v[32];
    if (!Read(variable, name, v))
        return other;
    for (u8 i = 0; i < count; i++)
        if (names[i] && lstrcmpiA(names[i], v) == 0)
            return i;
    re_Log("modern: unknown %s \"%s\"\n", name, v);
    return other;
}

static const char* const s_filters[] = {"original", "mipmaps", "anisotropic"};
static const char* const s_lights[] = {"original", "vertex", "pixel", "raytraced", NULL, "dynamic"};
static const char* const s_aos[] = {"off", "ssao", "hbao", "gtao"};

void modern_LoadOptions(void)
{
    char v[32];
    const int samples = Read("RE_AA", "Antialiasing", v) ? atoi(v) : 0;
    g_modernOptions.samples = (u8)(samples >= 8 ? 8 : samples >= 4 ? 4 : samples >= 2 ? 2 : 0);
    g_modernOptions.filter = Choice("RE_FILTER", "Filtering", s_filters, MODERN_FILTERS, MODERN_FILTER_ORIGINAL);
    g_modernOptions.lighting = Choice("RE_LIGHTING", "Lighting", s_lights, MODERN_LIGHTS, MODERN_LIGHT_ORIGINAL);
    g_modernOptions.ao = Choice("RE_AO", "AmbientOcclusion", s_aos, MODERN_AOS, MODERN_AO_OFF);
    re_Log("modern: antialiasing %d, filter %d, lighting %d, ambient occlusion %d\n", g_modernOptions.samples,
           g_modernOptions.filter, g_modernOptions.lighting, g_modernOptions.ao);
}

char* modern_ChooseApi(char* commandLine)
{
    char* p = strstr(commandLine, "-v ");
    if (!p || (p != commandLine && p[-1] != ' '))
        return commandLine;
    p += 3;
    while (*p == ' ')
        p++;
    const size_t n = strcspn(p, " ");
    if (n && n < sizeof s_commandLine) {
        memcpy(s_commandLine, p, n);
        s_commandLine[n] = 0;
    }
    s_apiKnown = 0;
    return strncmp(commandLine, "-v ", 3) == 0 ? p + n : commandLine;
}

int modern_ChosenApi(void)
{
    if (!s_apiKnown) {
        char v[32];
        s_apiKnown = 1;
        s_api = -1;
        if (s_commandLine[0])
            lstrcpynA(v, s_commandLine, sizeof v);
        else if (!Read("RE_VIDEO", "Renderer", v))
            return s_api = DEFAULT_API;
        s_api = modern_FindApi(v);
        if (s_api < 0 && lstrcmpiA(v, "d3d7") != 0)
            re_Log("modern: unknown renderer \"%s\", Direct3D 7 is used\n", v);
#if !defined _WIN32 || defined RE_64
        if (s_api < 0)                  // also "d3d7", which is only there on 32-bit Windows
            s_api = DEFAULT_API;
#endif
    }
    return s_api;
}

// ---- saving, by the options menu (frontend/graphics_page.c) and the window ----

static int s_nextApi = -2;      // -2: not changed

int modern_NextApi(void)
{
    return s_nextApi == -2 ? modern_ChosenApi() : s_nextApi;
}

void modern_SetNextApi(int api)
{
    s_nextApi = api;
    PcRegistry_WriteValue("Renderer", modern_ApiOption(api));
}

void modern_SaveOptions(void)
{
    char samples[4];
    wsprintfA(samples, "%u", g_modernOptions.samples);
    PcRegistry_WriteValue("Antialiasing", samples);
    PcRegistry_WriteValue("Filtering", s_filters[g_modernOptions.filter]);
    PcRegistry_WriteValue("Lighting", s_lights[g_modernOptions.lighting]);
    PcRegistry_WriteValue("AmbientOcclusion", s_aos[g_modernOptions.ao]);
}

static const char* const s_displays[] = {"window", "borderless", "fullscreen"};     // DISPLAY_...

int modern_SavedDisplay(int other)
{
    char v[32];
    memset(v, 0, sizeof v);
    if (PcRegistry_ReadValue(v, "Display", sizeof v) == 0)
        for (int i = 0; i < 3; i++)
            if (lstrcmpiA(v, s_displays[i]) == 0)
                return i;
    return other;
}

void modern_SaveDisplay(int display)
{
    PcRegistry_WriteValue("Display", s_displays[display]);
}

// "WxH", and " maximized" after it.
void modern_SavedWindow(u32* w, u32* h, int* maximized)
{
    char v[32];
    unsigned width, height;
    memset(v, 0, sizeof v);
    if (PcRegistry_ReadValue(v, "Window", sizeof v) != 0 || sscanf(v, "%ux%u", &width, &height) != 2 || width < 320 ||
        height < 240 || width > 16384 || height > 16384)
        return;
    *w = width;
    *h = height;
    *maximized = strstr(v, "maximized") != NULL;
}

void modern_SaveWindow(u32 w, u32 h, int maximized)
{
    u32 oldW = 640, oldH = 480;
    int old = 0;
    modern_SavedWindow(&oldW, &oldH, &old);
    if (w == 0)
        w = oldW, h = oldH;
    if (w == oldW && h == oldH && maximized == old)
        return;
    char v[32];
    wsprintfA(v, "%ux%u%s", w, h, maximized ? " maximized" : "");
    PcRegistry_WriteValue("Window", v);
}
#endif
