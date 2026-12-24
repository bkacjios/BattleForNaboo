// The per-level settings table of the game.
// ghidra: 98
#pragma once
#include "hal/hal.h"

// One record of the table at 0x528130, by level number.
typedef struct LevelParams {
    u16 unk_00;
    u16 briefing;               /* +0x02 string number */
    u8 unk_04[0x2c];
    f32 unk_30;                 /* +0x30 */
    f32 unk_34;
    u32 unk_38;
    u8 colour[3];               /* +0x3c */
    u8 unk_3f;
    s16 unk_40;
    u16 unk_42;
    f32 unk_44;
    f32 unk_48;
    u32 unk_4c;
    u32 unk_50;
    u8 modeColour[3];           /* +0x54 copied to the descriptor when the level starts */
    u8 unk_57[9];
} LevelParams;                  /* 0x60 */
RE_LAYOUT(LevelParams, 0x60);

// What LevelParams_GetUnk fills.
typedef struct LevelParamsOut {
    u32 unk_00;
    f32 unk_04, unk_08;
    u32 unk_0c, unk_10;
} LevelParamsOut;
RE_LAYOUT(LevelParamsOut, 0x14);

void __fastcall LevelParams_GetUnk(LevelParamsOut* out);
