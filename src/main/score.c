// HUD: the display object, weapon indicators and helpers. Hud_Draw and the rest of the score screen are still original.
#include "re/hook.h"
#include "main/score.h"
#include "main/radar.h"

#define g_GameConfigs    RE_ARRAY(0x0054C700, u8*)         // [2] players
#define g_ConfigFlags    RE_GLOBAL(0x0054C694, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_LevelFlags     RE_ARRAY(0x00531B94, u8)          // [level][4]
#define g_LevelFlagCount RE_GLOBAL(0x005438CB, u8)
#define g_HudObject      RE_GLOBAL(0x005570BC, u32)
#define g_HudValue       RE_GLOBAL(0x005570D0, u32)
#define g_HudIconKeys    RE_ARRAY(0x00532058, u8)          // pairs (key, ?), ended by 0xff
#define g_HudIcons       RE_ARRAY(0x00557100, u16)         // one per pair

RE_FUNC(0x0042FB70, s32, __fastcall, msg_SendToList, (u32 list, s32 msg, void* data));
RE_FUNC(0x0042FE60, u32, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));

void __thiscall Hud_ScaleSprite(HudSprite* sprite, f32 scale)
{
    f32 x = (f32)((double)scale * sprite->x);
    sprite->scaleY = scale;
    sprite->scaleX = scale;
    sprite->x = x;
    sprite->y = (f32)((double)scale * sprite->y);
}
RE_HOOK(0x004CA1F0, Hud_ScaleSprite);

// Copies a sprite one pixel down and to the right, in black, and draws it after the original.
u8 __fastcall Hud_AddShadow(HudSprite* sprite, HudSprite* shadow, u32 unused)
{
    *shadow = *sprite;
    sprite->next = shadow;
    shadow->color[2] = 0;
    shadow->color[1] = 0;
    shadow->color[0] = 0;
    shadow->x = (f32)((double)shadow->x + 1.0f);
    shadow->y = (f32)((double)shadow->y + 1.0f);
    return 0;
}
RE_HOOK(0x004CA230, Hud_AddShadow);

void __cdecl Hud_Create(void)
{
    u8 count = 0;
    for (int i = 0; i < 4; i++) {
        if (g_LevelFlags[g_StartLevel * 4 + i] != 0)
            count++;
    }
    g_LevelFlagCount = count;
    g_HudObject = Obj_Create((void*)RE_CODE(0x0040201D), NULL, 4, 100);
    Hud_Reset();
}
RE_HOOK(0x004CB750, Hud_Create);

void __cdecl Hud_Reset(void)
{
    msg_SendToList(g_HudObject, 9, NULL);
    Radar_Reset();
}
RE_HOOK(0x004CB7A0, Hud_Reset);

void __thiscall Hud_SetValue(const u32* value, u32 param)
{
    g_HudValue = *value;
    msg_SendToList(g_HudObject, 5, &param);
}
RE_HOOK(0x004CB7D0, Hud_SetValue);

// The player's craft's health as a fraction of full health.
x87_ret __fastcall Hud_GetHealth(u32 player)
{
    const u8* craft = *(u8**)((player < 2 ? g_GameConfigs[player] : NULL) + 0x6C);
    f32 health = *(const f32*)(craft + 0x34);
    if (!(health > 0.0f))
        return 0.0f;
    x87_ret full = *(const f32*)(g_GameConfigs[0] + 0xEC);
    if ((g_ConfigFlags >> 1) & 1)
        full *= (x87_ret)0.9090909f;
    return (x87_ret)health / full;
}
RE_HOOK(0x004CB800, Hud_GetHealth);

u16 __fastcall Hud_FindIcon(u32 key)
{
    u32 at = 0;
    while (g_HudIconKeys[at] != 0xFF && g_HudIconKeys[at] != key)
        at += 2;
    if (g_HudIconKeys[at] != 0xFF)
        return g_HudIcons[at >> 1];
    return 0;
}
RE_HOOK(0x004CB890, Hud_FindIcon);
