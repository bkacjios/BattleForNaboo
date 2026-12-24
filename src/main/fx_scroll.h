// Four sets of up to 16 meshes that share a material whose texture scrolls and whose alpha pulses.
// ghidra: 84
#pragma once
#include "hal/hal.h"
#include "main/model.h"

// One for each texture slot.
typedef struct TexRecord {
    u32 unk_00[2];
    u32 unk_08;
    u32 unk_0c;
    u32 unk_10[5];
    u32 unk_24;
} TexRecord;                // 0x28
RE_CHECK_LAYOUT(sizeof(TexRecord) == 0x28, "TexRecord");

typedef struct FxScrollSet {
    ModelInst* items[16]; // +00
    u16 count;              // +40
    u16 material;           // +42
    s32 u;                  // +44 scroll, 1024 = 1.0
    s32 v;                  // +48
    f32 phaseU;             // +4c 0..1
    f32 phaseV;             // +50
    f32 speedU;             // +54 per second
    f32 speedV;             // +58
    u32 unk_5c;
    f32 unk_60;
    f32 phaseAlpha;         // +64
    f32 speedAlpha;         // +68
    u8 unk_6c;
    u8 alpha;               // +6d
    u8 unk_6e[2];
} FxScrollSet;              // 0x70
RE_LAYOUT32(FxScrollSet, 0x70);

void __fastcall FxScroll_GetOffset(u32* a, u32* b);
void __fastcall FxScroll_SetAlpha(u8 alpha);
void __fastcall FxScroll_SetNodesByte17(HalNode* node, u8 value, u8 all);
void __cdecl FxScroll_Reset(void);
void __cdecl FxScroll_Shutdown(void);
u16 __fastcall FxScroll_CreateMaterial(const HalMaterial* desc, HalTexInfo* tex, u16 set);
void __fastcall FxScroll_InitSet1(FxScrollSet* set);
void __fastcall FxScroll_InitSet2(FxScrollSet* set);
void __fastcall FxScroll_InitSet3(FxScrollSet* set);
void __fastcall FxScroll_InitSet4(FxScrollSet* set);
void __fastcall FxScroll_SetNodesByte1C(HalNode* node, u8 value, u8 all);
void __fastcall FxScroll_SetListFlags(HalObject* list, u32 set1, u32 clear1, u32 set2, u32 clear2);
void __fastcall FxScroll_SetNodesFlags(HalNode* node, u32 set1, u32 clear1, u32 set2, u32 clear2);
void __fastcall FxScroll_AddItem(FxScrollSet* set, ModelInst* item);
void __fastcall FxScroll_RemoveFromSet(void* def, ModelInst* item, u16 set);
void __fastcall FxScroll_RemoveItem(FxScrollSet* set, ModelInst* item);
void __stdcall FxScroll_Update(f32 dt);
void __thiscall FxScroll_UpdateSet1(FxScrollSet* set, f32 dt);
void __thiscall FxScroll_UpdateSet2(FxScrollSet* set, f32 dt);
void __thiscall FxScroll_UpdateSet3(FxScrollSet* set, f32 dt);
void __thiscall FxScroll_UpdateSet4(FxScrollSet* set, f32 dt);
