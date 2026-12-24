// The radio call-outs about the kinds of targets of a level: every marked object takes a set of lines, and the
// pilots speak one now and then when the player hits it.
// ghidra: 129
#pragma once
#include "re/hook.h"
#include "hal/hal.h"

// What a marked object keeps.
typedef struct AiCallout {
    s8 set;                     // +00 0xff none
    u8 left;                    // +01 a bit per line not yet spoken
    u8 unk_02[2];
    u32 unk_04;
    u8 canReplace;                  // +08 set by the object when the line bits may be replaced
    u8 replaced;                  // +09 they were
} AiCallout;                    // 0x0c

void __cdecl AiCallouts_Reset(void);
void __stdcall AiCallouts_Tick(f32 dt);
u8 __fastcall AiCallouts_Assign(s32 kind);
void __fastcall AiCallout_Release(AiCallout* c);
void __fastcall AiCallout_Init(AiCallout* c, s32 kind);
void __fastcall AiCallout_Speak(AiCallout* c);
