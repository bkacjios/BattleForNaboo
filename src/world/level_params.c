// Getters of the per-level settings, and what changes with the level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "musyx/lib.h"
#include "world/l3d.h"
#include "world/l3d_local.h"
#include "world/level_params.h"
#include "world/weather.h"
#include "dx_glue/screen_size.h"

#define g_LevelParams      RE_ARRAY(0x00528130, LevelParams)
RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
RE_VAR(0x00542F68, AppDescriptor, g_AppDescCopy);
#define g_OptionFlags2     RE_GLOBAL(0x00543078, u32)
#define g_ScreenWidth      RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight     RE_GLOBAL(0x00542D2E, u16)
RE_VAR(0x0054A164, void*, g_PieceVertices);
RE_VAR_DEF(0x0054A164, 4, void*, g_PieceVertices);
#define g_MenuScaleX       RE_GLOBAL(0x00555F30, f32)
#define g_MenuScaleY       RE_GLOBAL(0x00555F34, f32)

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x004F5500, u32, __fastcall, sndFXKeyOff, (u32 voice));
RE_FUNC(0x00455660, void, __fastcall, Sound_SetReverb, (u8 reverb));

f32 __cdecl LevelParams_GetSkyHeight(void)
{
    return g_LevelParams[g_StartLevel].skyHeight;
}
RE_HOOK(0x00480010, LevelParams_GetSkyHeight);

f32 __cdecl LevelParams_GetSkyFollow(void)
{
    return g_LevelParams[g_StartLevel].skyFollow;
}
RE_HOOK(0x00480040, LevelParams_GetSkyFollow);

void __fastcall LevelParams_GetColour(u8* out)
{
    out[0] = g_LevelParams[g_StartLevel].colour[0];
    out[1] = g_LevelParams[g_StartLevel].colour[1];
    out[2] = g_LevelParams[g_StartLevel].colour[2];
}
RE_HOOK(0x00480070, LevelParams_GetColour);

void __fastcall LevelParams_GetRimColour(u32* out)
{
    *out = g_LevelParams[g_StartLevel].rimColour;
}
RE_HOOK(0x004800E0, LevelParams_GetRimColour);

s32 __cdecl LevelParams_GetSkirtDrop(void)
{
    return g_LevelParams[g_StartLevel].skirtDrop;
}
RE_HOOK(0x00480110, LevelParams_GetSkirtDrop);

// Four identical functions in the original.
f32 __cdecl LevelParams_GetWaveX(void)
{
    return g_LevelParams[g_StartLevel].waveX;
}
RE_HOOK(0x00480370, LevelParams_GetWaveX);

f32 __cdecl LevelParams_GetWaveXB(void)
{
    return g_LevelParams[g_StartLevel].waveX;
}
RE_HOOK(0x004803A0, LevelParams_GetWaveXB);

f32 __cdecl LevelParams_GetWaveXC(void)
{
    return g_LevelParams[g_StartLevel].waveX;
}
RE_HOOK(0x004803D0, LevelParams_GetWaveXC);

f32 __cdecl LevelParams_GetWaveXD(void)
{
    return g_LevelParams[g_StartLevel].waveX;
}
RE_HOOK(0x00480400, LevelParams_GetWaveXD);

void __fastcall LevelParams_GetWater(WaterParams* out)
{
    if (g_OptionFlags2 & 1) {
        out->waveX = 3.0f;
        out->waveZ = 2.0f;
    } else {
        out->waveX = g_LevelParams[g_StartLevel].waveX;
        out->waveZ = g_LevelParams[g_StartLevel].waveZ;
    }
    out->scrollX = g_LevelParams[g_StartLevel].scrollX;
    out->scrollZ = g_LevelParams[g_StartLevel].scrollZ;
}
RE_HOOK(0x00480430, LevelParams_GetWater);

// The string shown before the level.
u32 __cdecl LevelParams_GetBriefing(void)
{
    if (g_LowMemory)
        return g_LevelParams[g_StartLevel].briefing;
    if (g_StartLevel == 0xe)
        return g_LevelParams[14].briefing + 0x1b8;
    return g_LevelParams[g_StartLevel].briefing + 0x190;
}
RE_HOOK(0x004804D0, LevelParams_GetBriefing);

u16 __cdecl Screen_GetWidth(void)
{
#ifdef RE_ENHANCEMENTS
    return (u16)screen_LayoutWidth();
#else
    return g_ScreenWidth;
#endif
}
RE_HOOK(0x00480550, Screen_GetWidth);

u16 __cdecl Screen_GetHeight(void)
{
    return g_ScreenHeight;
}
RE_HOOK(0x00480570, Screen_GetHeight);

// On level 16, removes the scenery, the parts of the core and the guns there.
void __cdecl Level_RemoveSomeActors(void)
{
    if (g_StartLevel != 0x10)
        return;
    LevelActor** actors = g_Level->byId;
    for (s32 i = 0; i < (s32)g_Level->numById; i++) {
        u16 type = actors[i]->type;
        if (type >= ACTORTYPE_SCENERY && (type <= ACTORTYPE_CORE_PART || type == ACTORTYPE_GUN_2B))
            Actor_Despawn(actors[i]);
    }
}
RE_HOOK(0x00480590, Level_RemoveSomeActors);

// The level's own continuous sound ends.
void __fastcall LevelParams_StopSound(const Sky* sky)
{
    switch (g_StartLevel) {
    case 1: case 3: case 5: case 8: case 15:
        sndFXKeyOff(sky->voice);
        break;
    case 18:
        Sound_SetReverb(0);
        break;
    }
}
RE_HOOK(0x0047FE80, LevelParams_StopSound);

// Changes the level and sets the video mode for it, from the descriptor saved for the menus.
void __fastcall Level_Change(u32 level)
{
    g_StartLevel = (u8)level;
    hal_MemCopy(&g_AppDescriptor, &g_AppDescCopy, sizeof(AppDescriptor));
    AppDescriptor* desc = &g_AppDescriptor;
    u8* sound = &desc->sound.numVoices;               // that, the voices and the channels
    for (int i = 0; i < 3; i++)
        sound[i] = g_LevelParams[level].modeColour[i];
    if (level == 20) {
        desc->video.fullscreen = 1;
        desc->sound.sfxVoices = 4;
        desc->sound.numVoices = 0x15;
        desc->sound.musicVoices = 0x11;
        g_SingleLevelTextures = 0;
    } else if (level == 21) {
        desc->sound.sfxVoices = 4;
    }
    gsys_ChangeMode(&desc->video, &desc->hal, &desc->sound);
    g_MenuScaleY = 1.0f;
    g_MenuScaleX = 1.0f;
}
RE_HOOK(0x0047FEF0, Level_Change);

void __cdecl Terrain_AllocPieces(void)
{
    g_PieceVertices = gsys_malloc(0x1a5e0, 0);
}
RE_HOOK(0x0047CBF0, Terrain_AllocPieces);
