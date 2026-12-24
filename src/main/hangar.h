// The hangars of a level, where the player changes craft: their records, the craft turning on show and the arrows.
// ghidra: 106
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "world/l3d.h"

enum {
    HANGARS       = 4,
    HANGAR_CRAFTS = 12
};

// The state of the hangar's screen (h_State)
enum {
    HANGAR_CLOSED = 1,
    HANGAR_ENTER  = 2,      // flying in
    HANGAR_CHOOSE = 3,
    HANGAR_LEAVE  = 4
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
RE_CHECK_LAYOUT32(sizeof(HangarCraft) == 0x24, "HangarCraft");

typedef struct Hangar {
    ObjFrame frame;                  // +000
    HalVec3 velocity;                // +024
    ModelInst* inst;                 // +030 while its locators are read
    LevelActor* actor;               // +034
    u32 flags;                       // +038
    u32 numCrafts;                   // +03c
    HangarCraft crafts[HANGAR_CRAFTS]; // +040
    f32 spin;                        // +1f0 of the craft on show, degrees
    u32 current;                     // +1f4 the craft in front
    u32 next;                        // +1f8 and the one the carousel turns to
    HalLight ambient;                // +1fc the lights of the craft: this one, then
    HalLight light;                  // +240 one with a direction
    HalLight moreLights[4];
    f32 turnLeft;                    // +394 degrees the carousel still has to turn
    u8 turnBack;                     // +398
    u8 unk_399[3];
    f32 turn;                        // +39c the whole carousel, degrees
    u8 doorGroup[2];                 // +3a0 "enta1", "enta2"; 0xff = none
    u8 unk_3a2[2];
    ObjBody door[2];                 // +3a4
    u8 goGroup[2];                   // +404 "entg1", "entg2"
    u8 unk_406[2];
    ObjBody go[2];                   // +408
    u8 waitGroup[2];                 // +468 "entw1", "entw2"
    u8 unk_46a[2];
    ObjBody wait[2];                 // +46c
    u8 ready;                        // +4cc the craft models are loaded
    u8 unk_4cd[3];
    f32 pulse;                       // +4d0 0..1
} Hangar;                            // 0x4d4
RE_CHECK_LAYOUT32(sizeof(Hangar) == 0x4d4, "Hangar");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hangar, light) == 0x240, "Hangar");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hangar, doorGroup) == 0x3a0, "Hangar");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hangar, ready) == 0x4cc, "Hangar");
RE_VAR(0x0055B9A8, Hangar [HANGARS], h_Hangars);
RE_VAR(0x0052B7C0, const char* [HANGAR_CRAFTS], g_CraftModelName);     // by craft type
RE_VAR(0x0052B7F0, const char* [2], g_CraftModelAlt);                  // with the cheat: any level, level 5

u8 __fastcall Hangar_CraftFits(const void* craftVars, u32 wingman);
u32 __cdecl Hangar_Count(void);
void __fastcall Hangar_GetLocators(u32 hangar, u32 kind, void** first, void** second);
u8 __cdecl Hangar_GetChoice(void);
u8 __fastcall Hangar_IsOpen(u32 hangar);
void __cdecl Hangar_AllowAll(void);
u8 __fastcall Hangar_CraftUnlocked(u32 craft);
u8 __fastcall Hangar_CraftOffered(u32 craft);
void __fastcall Hangar_LoadCraft(Hangar* h, HangarCraft* c);
void __fastcall Hangar_SetUpCarousel(Hangar* h);
void __fastcall Hangar_Add(LevelActor* actor);
void __cdecl Hangar_Clear(void);
void __cdecl Hangar_LoadArrows(void);

// The hangar's screen.
void __fastcall Hangar_Open(u32 hangar, u8 choice, u8 inFlight);
void __cdecl Hangar_Close(void);
void __fastcall Hangar_Update(const f32* dt);
void __fastcall Hangar_Draw(ModelView* views);
void __cdecl Hangar_InitRise(void);
void __cdecl Hangar_SetRise(void);
void __cdecl Hangar_InitDrop(void);
void __cdecl Hangar_SetDrop(void);
void __cdecl Hangar_LoadPreview(void);
void __cdecl Hangar_LoadPreviewSmall(void);
void __cdecl Hangar_LoadPreviewFull(void);
void __cdecl Hangar_FreePreview(void);
void __cdecl Hangar_StartDeparture(void);
void __stdcall Hangar_UpdateDeparture(f32 dt);
u8 __stdcall Hangar_ShrinkPreview(f32 dt);
void __fastcall Hangar_DrawScene(ModelView* views);
void __cdecl Hangar_Nop9F20(void);
void __cdecl Hangar_InitAll(void);
void __cdecl Hangar_Reset(void);
