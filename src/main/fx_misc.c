// Small pieces of several of the effect and screen systems.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/craft_vars.h"
#include "main/fx_misc.h"
#include "main/hangar.h"
#include "main/hangar_engines.h"
#include "main/light_set.h"
#include "main/speech.h"

RE_VAR(0x0055B618, LightSet* P32, g_LightSet);
#define g_Unk55B618 g_LightSet
#define g_Set              RE_ARRAY(0x0055B628, u32)
#define g_SetCount         RE_GLOBAL(0x0055B6DC, u32)
#define g_SetUnk           RE_GLOBAL(0x0055B66C, u32)
#define g_Unk55B6FC        RE_GLOBAL(0x0055B6FC, u32)
#define g_Unk55B704        RE_GLOBAL(0x0055B704, f32)
#define g_GameConfig       RE_GLOBAL(0x0054C700, CraftVars* P32)
#define g_SavedSettings    RE_ARRAY(0x0055B8C8, SavedSettings)   // [12] by craft
RE_VAR(0x0055D27C, HangarEngines* P32, g_Engines);
#define g_Unk55D27C g_Engines
RE_VAR(0x0055D284, void* P32, g_Unk55D284);
RE_VAR_DEF(0x0055D284, 4, void* P32, g_Unk55D284);

#define g_AnnounceTimer    RE_GLOBAL(0x0055CDD4, f32)
#define g_AnnouncePlayer   RE_GLOBAL(0x0055B988, u32)
#define g_PlayerBlocks     RE_ARRAY(0x0055B9A8, Hangar)
#define g_AnnounceSounds   RE_ARRAY(0x00532E00, u16)

RE_FUNC(0x004E54F0, u8, __fastcall, Unk_4E54F0, (void* a, u8* rgb, f32 dt, u32 c, u32 d));
RE_FUNC(0x004E5B30, u8, __fastcall, Unk_4E5B30, (void* a, u8 b));
RE_FUNC(0x004EF6B0, void*, __cdecl, Unk_4EF6B0, (void));

void __cdecl Unk_4E4200_Free(void)
{
    if (g_LightSet != NULL)
        gsys_free(g_LightSet);
    g_LightSet = NULL;
}
RE_HOOK(0x004E4200, Unk_4E4200_Free);

void __fastcall Unk_4E4230_Clear(LightSet* set)
{
    set->count = 0;
    set->unk_fc0 = 0;
}
RE_HOOK(0x004E4230, Unk_4E4230_Clear);

void __fastcall Unk_4E4590_Clear(u8* rgb)
{
    rgb[0] = 0;
    rgb[2] = 0;
    rgb[1] = 0;
}
RE_HOOK(0x004E4590, Unk_4E4590_Clear);

// Puts an entry at the head of the used list.
void __fastcall Unk_4E4A20_Link(LightEntry* e)
{
    LightEntry* head = g_Unk55B618->used;
    if (head != NULL)
        head->prev = e;
    head = g_Unk55B618->used;
    e->prev = NULL;
    e->next = head;
    g_Unk55B618->used = e;
    g_Unk55B618->numEntries++;
}
RE_HOOK(0x004E4A20, Unk_4E4A20_Link);

// All 32 entries back on the free list.
void __cdecl Unk_4E4A70_Reset(void)
{
    LightSet* set = g_Unk55B618;
    LightEntry* e = set->entries;
    for (u32 i = 0; i < LIGHTSET_ENTRIES; i++, e++) {
        e->flags = 0;
        e->prev = i != 0 ? e - 1 : NULL;
        e->next = i < LIGHTSET_ENTRIES - 1 ? e + 1 : NULL;
    }
    set->used = NULL;
    set->numEntries = 0;
    set->freeList = set->entries;
}
RE_HOOK(0x004E4A70, Unk_4E4A70_Reset);

void __cdecl Unk_4E6340_ClearSet(void)
{
    for (s32 i = 0; i < 10; i++)
        g_Set[i] = 0;
    g_SetCount = 0;
    g_SetUnk = 0;
}
RE_HOOK(0x004E6340, Unk_4E6340_ClearSet);

void __fastcall Unk_4E6370_AddToSet(u32 value)
{
    g_Set[g_SetCount] = value;
    g_SetCount++;
}
RE_HOOK(0x004E6370, Unk_4E6370_AddToSet);

u8 __fastcall Unk_4E63A0_InSet(u32 value)
{
    for (u32 i = 0; i < g_SetCount; i++) {
        if (g_Set[i] == value)
            return 1;
    }
    return 0;
}
RE_HOOK(0x004E63A0, Unk_4E63A0_InSet);

void __cdecl Unk_4E6600_Reset(void)
{
    g_Unk55B704 = 0.0f;
    g_Unk55B6FC = 0;
}
RE_HOOK(0x004E6600, Unk_4E6600_Reset);

void __stdcall Unk_4E6630_Set(f32 value)
{
    g_Unk55B704 = value;
}
RE_HOOK(0x004E6630, Unk_4E6630_Set);

// Remembers three settings of the current player.
void __cdecl Unk_4E8E30_SaveSettings(void)
{
    CraftVars* config = g_GameConfig;
    SavedSettings* slot = &g_SavedSettings[config->type];
    slot->used = 1;
    slot->unk_34 = *(u32*)(*(u8* P32*)((u8*)config + 0x6C) + 0x34);
    slot->unk_150 = *(u32*)(*(u8* P32*)((u8*)config + 0x6C) + 0x150);
    slot->unk_420 = (*(u8* P32*)((u8*)config + 0x6C))[0x420];
}
RE_HOOK(0x004E8E30, Unk_4E8E30_SaveSettings);

void __cdecl Unk_4E8EA0_RestoreSettings(void)
{
    const SavedSettings* slot = &g_SavedSettings[g_GameConfig->type];
    if (slot->used == 0)
        return;
    *(u32*)(*(u8* P32*)((u8*)g_GameConfig + 0x6C) + 0x34) = slot->unk_34;
    *(u32*)(*(u8* P32*)((u8*)g_GameConfig + 0x6C) + 0x150) = slot->unk_150;
    (*(u8* P32*)((u8*)g_GameConfig + 0x6C))[0x420] = slot->unk_420;
}
RE_HOOK(0x004E8EA0, Unk_4E8EA0_RestoreSettings);

void __cdecl Unk_4EF480_SetFlag(void)
{
    if (g_Unk55D27C != NULL)
        g_Unk55D27C->closing = 1;
}
RE_HOOK(0x004EF480, Unk_4EF480_SetFlag);

void __cdecl Unk_4EF740_Create(void)
{
    if (g_Unk55D284 != NULL)
        gsys_free(g_Unk55D284);
    g_Unk55D284 = Unk_4EF6B0();
}
RE_HOOK(0x004EF740, Unk_4EF740_Create);

void __cdecl Unk_4EF770_Destroy(void)
{
    if (g_Unk55D284 != NULL)
        gsys_free(g_Unk55D284);
    g_Unk55D284 = NULL;
}
RE_HOOK(0x004EF770, Unk_4EF770_Destroy);

void __fastcall Unk_4E62F0_Query(void* a, u8* rgbOut, u32 b, u32 c)
{
    union {
        u32 all;
        u8 rgb[4];
    } buf;
    buf.all = c;
    Unk_4E54F0(a, buf.rgb, 0.0f, b, c);
    if (rgbOut != NULL) {
        rgbOut[0] = buf.rgb[0];
        rgbOut[1] = buf.rgb[1];
        rgbOut[2] = buf.rgb[2];
    }
    Unk_4E5B30(a, 1);
}
RE_HOOK(0x004E62F0, Unk_4E62F0_Query);

// The place of a hangar.
void __thiscall Unk_4E8FD0_CopyPlayer(u32 index, void* out)
{
    __builtin_memcpy(out, &g_PlayerBlocks[index], 0x30);
}
RE_HOOK(0x004E8FD0, Unk_4E8FD0_CopyPlayer);

// Says the line for the player's current entry every 30 seconds, and runs the speech.
void __stdcall Unk_4E9920_Announce(f32 seconds)
{
    double left = (double)g_AnnounceTimer - seconds;
    g_AnnounceTimer = (f32)left;
    if (!(left >= 0.0)) {
        const Hangar* hangar = &g_PlayerBlocks[g_AnnouncePlayer];
        u32 n = hangar->current;
        u16 sound = g_AnnounceSounds[hangar->crafts[n].craft];
        if (sound != 0)
            Speech_PlayNext((u16)(sound - 1), 0x73, 0.0f, 0x81);
        g_AnnounceTimer = 30.0f;
    }
    Speech_Update(seconds);
}
RE_HOOK(0x004E9920, Unk_4E9920_Announce);
