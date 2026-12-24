// Small pieces of several of the effect and screen systems.
// ghidra: 102
#pragma once
#include "gsys/base.h"

// Three settings of a player's craft, kept while it is replaced.
typedef struct SavedSettings {
    u8 used;
    u8 unk_01[3];
    u32 unk_34;                 // +04 named after their places in the craft's variables
    u32 unk_150;                // +08
    u8 unk_420;                 // +0c
    u8 unk_0d[3];
} SavedSettings;
RE_CHECK_LAYOUT32(sizeof(SavedSettings) == 0x10, "SavedSettings");

struct LightEntry;
struct LightSet;

void __cdecl Unk_4E4200_Free(void);
void __fastcall Unk_4E4230_Clear(struct LightSet* set);
void __fastcall Unk_4E4590_Clear(u8* rgb);
void __fastcall Unk_4E4A20_Link(struct LightEntry* e);
void __cdecl Unk_4E4A70_Reset(void);
void __cdecl Unk_4E6340_ClearSet(void);
void __fastcall Unk_4E6370_AddToSet(u32 value);
u8 __fastcall Unk_4E63A0_InSet(u32 value);
void __cdecl Unk_4E6600_Reset(void);
void __stdcall Unk_4E6630_Set(f32 value);
void __cdecl Unk_4E8E30_SaveSettings(void);
void __cdecl Unk_4E8EA0_RestoreSettings(void);
void __cdecl Unk_4EF480_SetFlag(void);
void __cdecl Unk_4EF740_Create(void);
void __cdecl Unk_4EF770_Destroy(void);
void __fastcall Unk_4E62F0_Query(void* a, u8* rgbOut, u32 b, u32 c);
void __thiscall Unk_4E8FD0_CopyPlayer(u32 index, void* out);
void __stdcall Unk_4E9920_Announce(f32 seconds);
