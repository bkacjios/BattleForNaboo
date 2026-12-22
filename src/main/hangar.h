// The hangars of a level, where the player changes craft: their records, the craft turning on show and the arrows.
// ghidra: 106
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

enum {
    HANGARS       = 4,
    HANGAR_CRAFTS = 12
};

// A craft on the carousel.
typedef struct HangarCraft {
    u32 craft;              // +00
    ModelInst* inst;        // +04
    HalVec3 pos;            // +08
    f32 angle;              // +14 place on the carousel, degrees
    f32 height;             // +18
    f32 scale;              // +1c
    u32 unk_20;             // +20
} HangarCraft;              // 0x24
_Static_assert(sizeof(HangarCraft) == 0x24, "HangarCraft");

typedef struct Hangar {
    ObjFrame frame;                  // +000
    u8 unk_frame[0x30 - sizeof(ObjFrame)];
    ModelInst* inst;                 // +030 while its locators are read
    u8* actor;                       // +034 LevelActor
    u32 flags;                       // +038
    u32 numCrafts;                   // +03c
    HangarCraft crafts[HANGAR_CRAFTS]; // +040
    u32 unk_1f0[3];
    HalLight* lights;                // +1fc
    u8 unk_200[4];
    u8 unk_204;
    u8 unk_205[0x220 - 0x205];
    u32 unk_220[3];
    u8 unk_22c[0x240 - 0x22c];
    HalLight light;                  // +240
    u8 unk_284[0x39c - 0x284];
    f32 unk_39c;
    u8 doorGroup[2];                 // +3a0 "enta1", "enta2"; 0xff = none
    u8 unk_3a2[2];
    u8 door[2][0x30];                // +3a4
    u8 goGroup[2];                   // +404 "entg1", "entg2"
    u8 unk_406[2];
    u8 go[2][0x30];                  // +408
    u8 waitGroup[2];                 // +468 "entw1", "entw2"
    u8 unk_46a[2];
    u8 wait[2][0x30];                // +46c
    u8 unk_4cc;
    u8 unk_4cd[3];
    u32 unk_4d0;
} Hangar;                            // 0x4d4
_Static_assert(sizeof(Hangar) == 0x4d4, "Hangar");
_Static_assert(__builtin_offsetof(Hangar, light) == 0x240, "Hangar");
_Static_assert(__builtin_offsetof(Hangar, doorGroup) == 0x3a0, "Hangar");
_Static_assert(__builtin_offsetof(Hangar, unk_4cc) == 0x4cc, "Hangar");

u8 __fastcall Hangar_CraftFits(const u8* obj, u32 wingman);
u32 __cdecl Hangar_Count(void);
void __fastcall Hangar_GetLocators(u32 hangar, u32 kind, void** first, void** second);
u8 __cdecl Hangar_GetChoice(void);
u8 __fastcall Hangar_IsOpen(u32 hangar);
void __cdecl Hangar_AllowAll(void);
u8 __fastcall Hangar_CraftUnlocked(u32 craft);
u8 __fastcall Hangar_CraftOffered(u32 craft);
void __fastcall Hangar_LoadCraft(Hangar* h, HangarCraft* c);
void __fastcall Hangar_SetUpCarousel(Hangar* h);
void __fastcall Hangar_Add(u8* actor);
void __cdecl Hangar_Clear(void);
void __cdecl Hangar_LoadArrows(void);
void __cdecl Hangar_Nop9F20(void);
void __cdecl Hangar_InitAll(void);
void __cdecl Hangar_Reset(void);
