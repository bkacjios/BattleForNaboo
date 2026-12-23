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
#define g_AppDescriptor    RE_GLOBAL(0x00521590, AppDescriptor)
#define g_AppDescCopy      RE_GLOBAL(0x00542F68, AppDescriptor)
#define g_AppUnk_543418    RE_GLOBAL(0x00543418, u8)
#define g_AppUnk_543419    RE_GLOBAL(0x00543419, u8)
#define g_Unk_543078       RE_GLOBAL(0x00543078, u8)
#define g_ScreenWidth      RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight     RE_GLOBAL(0x00542D2E, u16)
RE_VAR(0x0054A164, void* P32, g_PieceVertices);
RE_VAR_DEF(0x0054A164, 4, void* P32, g_PieceVertices);
#define g_Unk_555f30       RE_GLOBAL(0x00555F30, f32)
#define g_Unk_555f34       RE_GLOBAL(0x00555F34, f32)

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x004F5500, u32, __fastcall, sndFXKeyOff, (u32 voice));
RE_FUNC(0x00455660, void, __fastcall, Sfx_Unk455660, (u8 unk));

f32 __cdecl LevelParams_Get30(void)
{
    return g_LevelParams[g_StartLevel].unk_30;
}
RE_HOOK(0x00480010, LevelParams_Get30);

f32 __cdecl LevelParams_Get34(void)
{
    return g_LevelParams[g_StartLevel].unk_34;
}
RE_HOOK(0x00480040, LevelParams_Get34);

void __fastcall LevelParams_GetColour(u8* out)
{
    out[0] = g_LevelParams[g_StartLevel].colour[0];
    out[1] = g_LevelParams[g_StartLevel].colour[1];
    out[2] = g_LevelParams[g_StartLevel].colour[2];
}
RE_HOOK(0x00480070, LevelParams_GetColour);

void __fastcall LevelParams_Get38(u32* out)
{
    *out = g_LevelParams[g_StartLevel].unk_38;
}
RE_HOOK(0x004800E0, LevelParams_Get38);

s32 __cdecl LevelParams_Get40(void)
{
    return g_LevelParams[g_StartLevel].unk_40;
}
RE_HOOK(0x00480110, LevelParams_Get40);

// Four identical functions in the original.
f32 __cdecl LevelParams_Get44(void)
{
    return g_LevelParams[g_StartLevel].unk_44;
}
RE_HOOK(0x00480370, LevelParams_Get44);

f32 __cdecl LevelParams_Get44B(void)
{
    return g_LevelParams[g_StartLevel].unk_44;
}
RE_HOOK(0x004803A0, LevelParams_Get44B);

f32 __cdecl LevelParams_Get44C(void)
{
    return g_LevelParams[g_StartLevel].unk_44;
}
RE_HOOK(0x004803D0, LevelParams_Get44C);

f32 __cdecl LevelParams_Get44D(void)
{
    return g_LevelParams[g_StartLevel].unk_44;
}
RE_HOOK(0x00480400, LevelParams_Get44D);

void __fastcall LevelParams_GetUnk(LevelParamsOut* out)
{
    if (g_Unk_543078 & 1) {
        out->unk_04 = 3.0f;
        out->unk_08 = 2.0f;
    } else {
        out->unk_04 = g_LevelParams[g_StartLevel].unk_44;
        out->unk_08 = g_LevelParams[g_StartLevel].unk_48;
    }
    out->unk_0c = g_LevelParams[g_StartLevel].unk_4c;
    out->unk_10 = g_LevelParams[g_StartLevel].unk_50;
}
RE_HOOK(0x00480430, LevelParams_GetUnk);

// The string shown before the level.
u32 __cdecl LevelParams_GetBriefing(void)
{
    if (g_AppUnk_543418)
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

// On level 16, removes the actors of types 0x29, 0x2a and 0x2b.
void __cdecl Level_RemoveSomeActors(void)
{
    if (g_StartLevel != 0x10)
        return;
    LevelActor* P32* actors = g_Level->byId;
    for (s32 i = 0; i < (s32)g_Level->numById; i++) {
        u16 type = actors[i]->type;
        if (type >= 0x29 && (type <= 0x2a || type == 0x2b))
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
        Sfx_Unk455660(0);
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
    u8* sound = &desc->sound.enabled;               // that, the voices and the channels
    for (int i = 0; i < 3; i++)
        sound[i] = g_LevelParams[level].modeColour[i];
    if (level == 20) {
        desc->video.fullscreen = 1;
        desc->sound.channels = 4;
        desc->sound.enabled = 0x15;
        desc->sound.voices = 0x11;
        g_AppUnk_543419 = 0;
    } else if (level == 21) {
        desc->sound.channels = 4;
    }
    gsys_ChangeMode(&desc->video, &desc->hal, &desc->sound);
    g_Unk_555f34 = 1.0f;
    g_Unk_555f30 = 1.0f;
}
RE_HOOK(0x0047FEF0, Level_Change);

void __cdecl Unk54a164_Alloc(void)
{
    g_PieceVertices = gsys_malloc(0x1a5e0, 0);
}
RE_HOOK(0x0047CBF0, Unk54a164_Alloc);
