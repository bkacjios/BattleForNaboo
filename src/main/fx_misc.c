// Small pieces of several of the effect and screen systems.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/players.h"
#include "main/fx_misc.h"
#include "main/hangar.h"
#include "main/hangar_engines.h"
#include "main/light_set.h"
#include "main/speech.h"
#include "main/spray.h"

RE_VAR(0x0055B618, LightSet*, g_LightSet);
RE_VAR(0x0055B628, const LevelActor* [10], g_CutsceneTargets);
RE_VAR_DEF(0x0055B628, 0x28, const LevelActor* [10], g_CutsceneTargets);
#define g_TargetCount      RE_GLOBAL(0x0055B6DC, u32)
#define g_IntroTime        RE_GLOBAL(0x0055B66C, f32)          // seconds left of the level intro
#define g_BarHeight        RE_GLOBAL(0x0055B6FC, f32)          // of the black bars
#define g_BarHeightTo      RE_GLOBAL(0x0055B704, f32)          // what it goes to
#define g_SavedSettings    RE_ARRAY(0x0055B8C8, SavedSettings)   // [12] by craft
RE_VAR(0x0055D27C, HangarEngines*, g_Engines);
RE_VAR(0x0055D284, void*, g_SprayPool);
RE_VAR_DEF(0x0055D284, 4, void*, g_SprayPool);

#define g_AnnounceTimer    RE_GLOBAL(0x0055CDD4, f32)
#define g_AnnouncePlayer   RE_GLOBAL(0x0055B988, u32)
#define g_AnnounceSounds   RE_ARRAY(0x00532E00, u16)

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
    LightEntry* head = g_LightSet->used;
    if (head != NULL)
        head->prev = e;
    head = g_LightSet->used;
    e->prev = NULL;
    e->next = head;
    g_LightSet->used = e;
    g_LightSet->numEntries++;
}
RE_HOOK(0x004E4A20, Unk_4E4A20_Link);

// All 32 entries back on the free list.
void __cdecl Unk_4E4A70_Reset(void)
{
    LightSet* set = g_LightSet;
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
        g_CutsceneTargets[i] = NULL;
    g_TargetCount = 0;
    g_IntroTime = 0.0f;
}
RE_HOOK(0x004E6340, Unk_4E6340_ClearSet);

void __fastcall Unk_4E6370_AddToSet(const LevelActor* actor)
{
    g_CutsceneTargets[g_TargetCount] = actor;
    g_TargetCount++;
}
RE_HOOK(0x004E6370, Unk_4E6370_AddToSet);

u8 __fastcall Unk_4E63A0_InSet(const LevelActor* actor)
{
    for (u32 i = 0; i < g_TargetCount; i++) {
        if (g_CutsceneTargets[i] == actor)
            return 1;
    }
    return 0;
}
RE_HOOK(0x004E63A0, Unk_4E63A0_InSet);

void __cdecl Unk_4E6600_Reset(void)
{
    g_BarHeightTo = 0.0f;
    g_BarHeight = 0.0f;
}
RE_HOOK(0x004E6600, Unk_4E6600_Reset);

void __stdcall Unk_4E6630_Set(f32 value)
{
    g_BarHeightTo = value;
}
RE_HOOK(0x004E6630, Unk_4E6630_Set);

// Remembers three settings of the current player.
void __cdecl Unk_4E8E30_SaveSettings(void)
{
    CraftVars* config = g_GameConfig;
    SavedSettings* slot = &g_SavedSettings[config->type];
    slot->used = 1;
    slot->unk_34 = *(const u32*)&config->obj->shield;
    slot->unk_150 = config->obj->ammo;
    slot->unk_420 = config->obj->recharging;
}
RE_HOOK(0x004E8E30, Unk_4E8E30_SaveSettings);

void __cdecl Unk_4E8EA0_RestoreSettings(void)
{
    const SavedSettings* slot = &g_SavedSettings[g_GameConfig->type];
    if (slot->used == 0)
        return;
    *(u32*)&g_GameConfig->obj->shield = slot->unk_34;
    g_GameConfig->obj->ammo = slot->unk_150;
    g_GameConfig->obj->recharging = slot->unk_420;
}
RE_HOOK(0x004E8EA0, Unk_4E8EA0_RestoreSettings);

void __cdecl Unk_4EF480_SetFlag(void)
{
    if (g_Engines != NULL)
        g_Engines->closing = 1;
}
RE_HOOK(0x004EF480, Unk_4EF480_SetFlag);

void __cdecl Unk_4EF740_Create(void)
{
    if (g_SprayPool != NULL)
        gsys_free(g_SprayPool);
    g_SprayPool = Spray_Alloc();
}
RE_HOOK(0x004EF740, Unk_4EF740_Create);

void __cdecl Unk_4EF770_Destroy(void)
{
    if (g_SprayPool != NULL)
        gsys_free(g_SprayPool);
    g_SprayPool = NULL;
}
RE_HOOK(0x004EF770, Unk_4EF770_Destroy);

void __fastcall Unk_4E62F0_Query(ModelInst* inst, u8* rgbOut, const void* place, LevelActor* actor)
{
    union {
        u32 all;
        u8 rgb[4];
    } buf;
    buf.all = (u32)(uintptr_t)actor;    // Quirk: what is in the register; all of it is written over
    Model_UpdateColour(inst, buf.rgb, 0.0f, place, actor);
    if (rgbOut != NULL) {
        rgbOut[0] = buf.rgb[0];
        rgbOut[1] = buf.rgb[1];
        rgbOut[2] = buf.rgb[2];
    }
    Model_UpdateLights(inst, 1);
}
RE_HOOK(0x004E62F0, Unk_4E62F0_Query);

// The place of a hangar.
void __thiscall Unk_4E8FD0_CopyPlayer(u32 index, void* out)
{
    __builtin_memcpy(out, &h_Hangars[index], 0x30);
}
RE_HOOK(0x004E8FD0, Unk_4E8FD0_CopyPlayer);

// Says the line for the player's current entry every 30 seconds, and runs the speech.
void __stdcall Unk_4E9920_Announce(f32 seconds)
{
    double left = (double)g_AnnounceTimer - seconds;
    g_AnnounceTimer = (f32)left;
    if (!(left >= 0.0)) {
        const Hangar* hangar = &h_Hangars[g_AnnouncePlayer];
        u32 n = hangar->current;
        u16 sound = g_AnnounceSounds[hangar->crafts[n].craft];
        if (sound != 0)
            Speech_PlayNext((u16)(sound - 1), 0x73, 0.0f, 0x81);
        g_AnnounceTimer = 30.0f;
    }
    Speech_Update(seconds);
}
RE_HOOK(0x004E9920, Unk_4E9920_Announce);
