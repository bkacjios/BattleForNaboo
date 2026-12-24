// The per-level settings table of the game.
// ghidra: 98
#pragma once
#include "hal/hal.h"

// One record of the table at 0x528130, by level number.
typedef struct LevelParams {
    u16 unk_00;
    u16 briefing;               /* +0x02 string number */
    u8 unk_04[0x2c];
    f32 skyHeight;                 /* +0x30 */
    f32 skyFollow;
    u32 rimColour;
    u8 colour[3];               /* +0x3c */
    u8 unk_3f;
    s16 skirtDrop;
    u16 unk_42;
    f32 waveX;
    f32 waveZ;
    u32 scrollX;
    u32 scrollZ;
    u8 modeColour[3];           /* +0x54 copied to the descriptor when the level starts */
    u8 unk_57[9];
} LevelParams;                  /* 0x60 */
RE_LAYOUT(LevelParams, 0x60);

// What LevelParams_GetWater fills.
typedef struct WaterParams {
    u32 height;
    f32 waveX, waveZ;
    u32 scrollX, scrollZ;
} WaterParams;
RE_LAYOUT(WaterParams, 0x14);

void __fastcall LevelParams_GetWater(WaterParams* out);
