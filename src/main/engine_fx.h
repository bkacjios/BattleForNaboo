// The engines of the player's craft: the trails behind their nozzles, and the flames and glows of the model.
// ghidra: 112
#pragma once
#include "craft/craft_vars.h"
#include "main/model.h"
#include "main/object.h"

// One engine nozzle of a craft type.
typedef struct EngineNozzle {
    const char* locator;            // name of one in the model
    u8 flags;                       // 1 always, 2 boosting, 4 on level 3; high nibble: colour
    u8 unk_05[3];
    f32 width;                      // +08
    f32 count;                      // +0c
    u32 life;                       // +10 the trail's
    f32 length;                     // +14
    f32 seconds;                    // +18 an always-on trail lasts
} EngineNozzle;                     // 0x1c
RE_LAYOUT32(EngineNozzle, 0x1c);

typedef struct EngineSet {
    u8 count;
    u8 unk_01[3];
    const EngineNozzle* nozzles;
} EngineSet;                        // 8
RE_LAYOUT32(EngineSet, 8);

struct EngineGlow;

void __fastcall EngineGlow_Jitter(s16 (*dst)[4], const s16 (*src)[4], u32 range);
struct EngineGlow* __fastcall EngineGlow_Create(ModelInst* inst, s32 player);
void __fastcall EngineGlow_Update(struct EngineGlow* g, const HalVec3* velocity, f32 dt);
void __fastcall EngineGlow_Stretch(struct EngineGlow* g, const HalVec3* velocity, f32 dt);
void __fastcall EngineGlow_Free(struct EngineGlow* g);
void __fastcall EngineTrail_Stop(u8 player);
void __fastcall EngineTrail_Fade(u8 player);
void __fastcall EngineTrail_Reset(u8 player);
void __fastcall EngineTrail_Init(CraftVars* craft, u8 player, const EngineSet* set);
void __fastcall EngineTrail_Free(u8 player);
void __fastcall EngineTrail_SetOn(u8 player, u8 on);
u8 __fastcall EngineTrail_IsOn(u8 player);
x87_ret __fastcall EngineTrail_TimeLeft(u8 player);
void __thiscall EngineTrail_Update(u8 player, f32 dt);
