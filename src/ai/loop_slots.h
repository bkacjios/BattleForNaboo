// Two looped 3d sounds shared by the level's vehicles, and a dust emitter they use.
// ghidra: 128
#pragma once
#include "musyx/lib.h"
#include "hal/hal.h"
#include "main/object.h"

typedef struct AiLoopSlot {
    SND_EMITTER em;             // +00
    u8 volume;                  // +48 for updates
    u8 unk_49[3];
} AiLoopSlot;                   // 0x4c

typedef struct AiLoopSlots {
    AiLoopSlot slots[2];
    u8 used;                    // +98 a bit per slot
} AiLoopSlots;                  // 0x9c
RE_LAYOUT32(AiLoopSlots, 0x9c);
RE_VAR(0x00549AF8, AiLoopSlots, g_VehicleLoops);

void __fastcall AiLoopSlots_Reset(AiLoopSlots* s);
u8 __thiscall AiLoopSlots_Start(AiLoopSlots* s, const HalVec3* pos, u32 sound);
u8 __fastcall AiLoop_Add(SND_EMITTER* em, const HalVec3* pos, u32 sound);
void __thiscall AiLoopSlots_Stop(AiLoopSlots* s, u8 slot);
void __thiscall AiLoopSlots_Move(AiLoopSlots* s, u8 slot, const HalVec3* pos);
ObjId __fastcall Ai_SpawnDust(const HalVec3* pos);
