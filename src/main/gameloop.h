// The game thread and the loop that runs a level.
// ghidra: 75
#pragma once
#include "hal/hal.h"
#include "main/model.h"

typedef struct LevelStats {
    u8  complete;               // +0x00
    u8  pad_01[3];
    s32 time;                   // +0x04 seconds
    u32 shots;                  // +0x08
    u32 hits;                   // +0x0c
    u16 kills;                  // +0x10
    u8  bonusActors;            // +0x12 friendly saves
    u8  bonus;                  // +0x13 the weapon picked up, 0 = none
    s8  lives;                  // +0x14
    u8  failure;                // +0x15 why the level is lost: from its first text on
    u8  unk_16[2];
} LevelStats;
RE_CHECK_LAYOUT(sizeof(LevelStats) == 24, "LevelStats");

// What is drawn in one view. The start is what the handlers see as ModelView.
typedef struct DrawView {
    HalView* view;              // +0x00
    ModelCamera* camera;        // +0x04 NULL = not used
    HalNode* lists[6];          // +0x08
    HalNode  farNode;           // +0x20
    HalNode  nearNode;          // +0x30
    HalNodeData farData;        // +0x40
    HalNodeData nearData;       // +0x74
    HalObject farObject;        // +0xa8 its prims are the sprites of the effects
    HalObject nearObject;       // +0xf8
} DrawView;
RE_LAYOUT32(DrawView, 0x148);

// Data of the draw message.
typedef struct DrawMsg {
    DrawView views[2];
    f32 dt;                     // +0x290
} DrawMsg;
RE_CHECK_LAYOUT32(__builtin_offsetof(DrawMsg, dt) == 0x290, "DrawMsg");

// Argument of the update message.
typedef struct UpdateMsg {
    f32 dt;
    ModelCamera* cameras[2];
} UpdateMsg;

void __cdecl GameLoop_BeforeFlip(void);
void __fastcall GameLoop_RequestEnd(u8 complete);
u32 __cdecl GameLoop_IsEnding(void);
void __cdecl GameLoop_Init(void);
void __cdecl GameLoop_Run(void);
void __cdecl GameLoop_Shutdown(void);
void __cdecl GameLoop_OnPause(void);
void __cdecl GameLoop_OnUnpause(void);
void __fastcall GameLoop_DrawView(DrawView* dv);
