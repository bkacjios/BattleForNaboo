// The ground of a level: heights, colours, water.
// ghidra: 114
#pragma once
#include "hal/hal.h"
#include "world/ground.h"
#include "world/move.h"

#define TERRAIN_GROUND 1        // WorldHit.unk_00
#define TERRAIN_WATER  3

// ghidra: off
x87_ret __thiscall Terrain_Height(WorldHit* hit, f32 x, f32 z);
x87_ret __thiscall Terrain_SurfaceHeight(WorldHit* hit, f32 x, f32 z);
void __thiscall Terrain_GetColour(u8* rgb, f32 x, f32 z);
// ghidra: on
void __stdcall Water_Scroll(f32 dt);
