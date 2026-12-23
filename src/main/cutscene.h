// In-game cutscenes: a level's records of them, the camera moves and events, and the actors that play.
// ghidra: 105
#pragma once
#include "hal/hal.h"
#include "world/l3d.h"

typedef struct CutsceneEvent {
    f32 time;               // +00 -1 = at the end
    u8* P32 script;             // +04
    f32 speed;              // +08 along the camera's path, 1 = its length
    u16 target;             // +0c actor the camera looks at
    u16 path;               // +0e actor the camera moves along
    f32 fovFrom;            // +10
    f32 fovTo;              // +14
    f32 fovTime;            // +18
    u8 moveCamera;          // +1c
    u8 zoom;                // +1d
    u8 unk_1e;
    u8 runScript;           // +1f
} CutsceneEvent;            // 0x20
_Static_assert(sizeof(CutsceneEvent) == 0x20, "CutsceneEvent");

// The camera's offset over a part of a cutscene.
typedef struct CutsceneKey {
    f32 time;               // +00
    u8 unk_04[4];
    f32 mark;               // +08 -1 = an event starts here
    u8 unk_0c[4];
    HalVec3 offset;         // +10
    f32 ease[4];            // +1c cubic in the time since the key
} CutsceneKey;              // 0x2c
_Static_assert(sizeof(CutsceneKey) == 0x2c, "CutsceneKey");

typedef struct Cutscene {
    HalVec3 pos;            // +00 camera
    HalVec3 fwd;            // +0c
    HalVec3 up;             // +18
    f32 fov;                // +24
    u16 path;               // +28
    u16 target;             // +2a
    f32 length;             // +2c seconds
    u16* P32 shownA;            // +30 actors shown, removed afterwards
    u16* P32 shownB;            // +34
    u16 numA;               // +38
    u16 numB;               // +3a
    CutsceneEvent* P32 events;  // +3c
    u16 numEvents;          // +40
    u8 unk_42[2];
    u16 playerActor;        // +44
    u16 numC;               // +46
    u16* P32 wingmen;           // +48
    u8 unk_4c[4];
    CutsceneKey* P32 keys;      // +50
    u16 numKeys;            // +54
    u8 unk_56[2];
} Cutscene;                 // 0x58
_Static_assert(sizeof(Cutscene) == 0x58, "Cutscene");

void __fastcall Cutscene_StartIntro(LevelActor* actor);
void __stdcall Cutscene_UpdateIntro(f32 dt);
void __stdcall Cutscene_UpdateBar(f32 rate);
u8 __fastcall Cutscene_PlayLine(u32 cutscene, u8 done);
x87_ret __cdecl Cutscene_TimeLeft(void);
u8 __fastcall Script_FindEndCommand(const u8* script);
u32 __cdecl Cutscene_NextPath(void);
void __fastcall Cutscene_RunEvent(const CutsceneEvent* e, u8 force);
x87_ret __thiscall CutsceneKey_Ease(const CutsceneKey* key, f32 time);
void __fastcall Cutscene_BlendKeys(const CutsceneKey* a, const CutsceneKey* b, f32 blend, f32 time);
void __thiscall Actor_SetPathPos(u16 id, f32 at);
void __fastcall Actor_SetShown(u16 id, u8 shown);
u32 __cdecl Cutscene_Count(void);
u8 __cdecl Cutscene_Relocate(void);
void __cdecl Cutscene_Nop73D0(void);
void __cdecl Cutscene_ClearStage(void);
void __cdecl Cutscene_Setup(void);
void __cdecl Cutscene_Nop7BE0(void);
void __fastcall Cutscene_StartLater(u8 cutscene, f32 delay);
void __fastcall Cutscene_Start(u32 cutscene);
void __cdecl Cutscene_End(void);
void __stdcall Cutscene_Update(f32 dt);
