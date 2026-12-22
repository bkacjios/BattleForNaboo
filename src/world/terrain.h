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

// What Ground_HitSegment looks for and fills.
enum {
    HITF_POS       = 0x001,
    HITF_NORMAL    = 0x002,
    HITF_UNIT      = 0x004,     // normal of length 1
    HITF_DIST      = 0x008,
    HITF_VOLUME    = 0x010,     // of the box that was hit
    HITF_NO_GROUND = 0x040,     // in a level without ground: test the static actors
    HITF_WATER     = 0x400
};

u8 __fastcall Ground_HitSegment(const HalVec3* pos, const HalVec3* move, WorldHit* hit, u32 flags);
u8 __fastcall Terrain_HitSquare(const HalVec3* pos, const HalVec3* dir, f32 t, f32 y, s32 ix, s32 iz, u32 enter, u32 leave,
                                WorldHit* hit, u32 flags);
u8 __fastcall Ground_HitObstacles(const HalVec3* pos, const HalVec3* move, s32 count, const u16* lists, const u16* dirs,
                                  u8 hitGround, WorldHit* hit, u32 flags);

void __fastcall Terrain_CellNormals(s32 cx, s32 cz, s32 lod);
void __fastcall Terrain_FillCell(u32* out, u8 single, u8 wrapped, s32 stride, s32 cx, s32 cz, s32 lod);
void __cdecl Terrain_ClearLitCells(void);
void __fastcall Terrain_FillWindow(const f32* pos);
s32 __fastcall Bits_CountTop(u32 mask, s32 n);
s32 __fastcall Bits_CountBottom(u32 mask, s32 n);
void __fastcall Terrain_FillNext(u8 column, u8 enabled, u8 fromTop, u32* mask, s32 n, s32 cx, s32 cz, s32 at, s32 row);
void __fastcall Terrain_FillSides(s32 cx, s32 cz, u8 plusX, u8 plusZ);
void __fastcall Terrain_ShiftWindow(s32 cx, s32 cz, u8 plusX, u8 plusZ);
void __fastcall Terrain_FillMap(s32 lod);
u32* __fastcall Terrain_WindowCell(s32 cx, s32 cz, s32 before);
void __cdecl Terrain_SwapLitCells(void);
void __cdecl Terrain_AllocLitCells(void);
void __cdecl Terrain_MakeCornerOrder(void);
void __cdecl Terrain_LoadTextures(void);
void __cdecl Terrain_LoadMap(void);
void __cdecl Terrain_MakeEmptyMap(void);
void __cdecl Terrain_FreeMap(void);
void __cdecl Terrain_FreeLitCells(void);
void __cdecl Water_MakeWaveTable(void);
void __fastcall Water_PrepareTexture(HalTexInfo* tex);
void __cdecl Water_Load(void);
void __cdecl Water_Free(void);
void __cdecl Ground_Load(void);
void __cdecl Ground_Free(void);
