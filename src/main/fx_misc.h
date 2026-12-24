// Small pieces of several of the effect and screen systems.
// ghidra: 102
#pragma once
#include "gsys/base.h"
#include "main/model.h"
#include "world/l3d.h"

// Three settings of a player's craft, kept while it is replaced.
typedef struct SavedSettings {
    u8 used;
    u8 unk_01[3];
    u32 shield;                 // +04 named after their places in the craft's variables
    u32 ammo;                // +08
    u8 recharging;                 // +0c
    u8 unk_0d[3];
} SavedSettings;
RE_CHECK_LAYOUT(sizeof(SavedSettings) == 0x10, "SavedSettings");

struct LightEntry;
struct LightSet;

void __cdecl LightSet_Free(void);
void __fastcall LightSet_Clear(struct LightSet* set);
void __fastcall Rgb_Clear(u8* rgb);
void __fastcall LightSet_LinkEntry(struct LightEntry* e);
void __cdecl LightSet_ResetEntries(void);
void __cdecl ActorSet_Clear(void);
void __fastcall ActorSet_Add(const void* actor);
u8 __fastcall ActorSet_Has(const void* actor);
void __cdecl Cutscene_ResetBars(void);
void __stdcall Cutscene_SetBars(f32 value);
void __cdecl Craft_SaveSettings(void);
void __cdecl Craft_RestoreSettings(void);
void __cdecl HangarEngines_Close(void);
void __cdecl Spray_Init(void);
void __cdecl Spray_Shutdown(void);
// The colour and the lights a model starts with. place: an ObjFrame or ObjBody, or NULL.
void __fastcall Model_InitLighting(ModelInst* inst, u8* rgbOut, const void* place, const void* actor);
void __thiscall Hangar_GetPlace(u32 index, void* out);
void __stdcall Hangar_Announce(f32 seconds);
