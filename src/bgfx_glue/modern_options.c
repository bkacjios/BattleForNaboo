// RE_MODERN_RENDERER: the choices of the player. Each comes from an environment variable or else from the values that the game's
// launcher keeps (pc/pc_registry.c), by these names:
//
//   RE_VIDEO     Renderer          d3d7, d3d11, d3d12, opengl, vulkan; the command line's -v NAME goes first
//   RE_AA        Antialiasing      0, 2, 4, 8 samples
//   RE_FILTER    Filtering         original, mipmaps, anisotropic
//   RE_LIGHTING  Lighting          original, vertex, pixel, raytraced, dynamic
//   RE_AO        AmbientOcclusion  off, ssao, hbao, gtao
//   RE_FOG       Fog               original, distance
#ifdef RE_MODERN_RENDERER
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "bgfx_glue/modern.h"
#include "pc/pc_registry.h"

ModernOptions g_modernOptions;

static char s_commandLine[16];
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

void modern_LoadOptions(void)
{
    static const char* const filters[] = {"original", "mipmaps", "anisotropic"};
    static const char* const lights[] = {"original", "vertex", "pixel", "raytraced", NULL, "dynamic"};
    static const char* const aos[] = {"off", "ssao", "hbao", "gtao"};
    static const char* const fogs[] = {"original", "distance"};
    char v[32];
    const int samples = Read("RE_AA", "Antialiasing", v) ? atoi(v) : 0;
    g_modernOptions.samples = (u8)(samples >= 8 ? 8 : samples >= 4 ? 4 : samples >= 2 ? 2 : 0);
    g_modernOptions.filter = Choice("RE_FILTER", "Filtering", filters, MODERN_FILTERS, MODERN_FILTER_ORIGINAL);
    g_modernOptions.lighting = Choice("RE_LIGHTING", "Lighting", lights, MODERN_LIGHTS, MODERN_LIGHT_ORIGINAL);
    g_modernOptions.ao = Choice("RE_AO", "AmbientOcclusion", aos, MODERN_AOS, MODERN_AO_OFF);
    g_modernOptions.fog = Choice("RE_FOG", "Fog", fogs, MODERN_FOGS, MODERN_FOG_ORIGINAL);
    re_Log("modern: antialiasing %d, filter %d, lighting %d, ambient occlusion %d, fog %d\n", g_modernOptions.samples,
           g_modernOptions.filter, g_modernOptions.lighting, g_modernOptions.ao, g_modernOptions.fog);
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
            return s_api;
        s_api = modern_FindApi(v);
        if (s_api < 0 && lstrcmpiA(v, "d3d7") != 0)
            re_Log("modern: unknown renderer \"%s\", Direct3D 7 is used\n", v);
    }
    return s_api;
}

// The window's place in the settings comes with the settings file; until then nothing of it is kept.
int  modern_SavedDisplay(int other) { return other; }
void modern_SaveDisplay(int display) { (void)display; }
void modern_SavedWindow(u32* w, u32* h, int* maximized) { (void)w; (void)h; (void)maximized; }
void modern_SaveWindow(u32 w, u32 h, int maximized) { (void)w; (void)h; (void)maximized; }
#endif
