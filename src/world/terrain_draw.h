// Drawing the ground: the visible squares (terrain_draw.c) and the pieces they are drawn in (terrain_piece.c).
// ghidra: 116
#pragma once
#include "hal/hal.h"
#include "world/ground.h"
#include "world/terrain_local.h"

// Squares of a row, both ends included; empty when first > last.
typedef struct DrawSpan {
    s16 first, last;
} DrawSpan;

// Corner of a piece, in 1/256 squares from the camera's cell.
typedef struct PieceVertex {
    s16 x, y, z;
    u16 unk_06;
} PieceVertex;

#define g_GroundDL      RE_GLOBAL(0x00549ED4, u8* P32)
#define g_WaterChain    RE_GLOBAL(0x00549E70, HalDLChain)       // the water has a list of its own
#define g_WaterDL       RE_GLOBAL(0x00549E78, u8* P32)              // its end
#define g_PieceVertices RE_GLOBAL(0x0054A164, PieceVertex* P32)     // [27] of each piece
#define g_PieceMaterial RE_GLOBAL(0x0054A144, u16)
#define g_LastMaterial  RE_GLOBAL(0x0054A180, u16)              // 0 = no texture
#define g_NumPieces     RE_GLOBAL(0x0054A184, u32)

// What the pieces are drawn with; ramps are 16.16 over the squared distance.
#define g_DrawEyeX      RE_GLOBAL(0x0054A128, u16)
#define g_DrawEyeZ      RE_GLOBAL(0x0054A12A, u16)
#define g_DrawLift      RE_GLOBAL(0x0054A12C, u16)              // height at the horizon
#define g_DrawStride    RE_GLOBAL(0x0054A12E, s16)
#define g_DrawFogStart  RE_GLOBAL(0x0054A130, s32)
#define g_DrawFarStart  RE_GLOBAL(0x0054A134, s32)
#define g_DrawFarSlope  RE_GLOBAL(0x0054A138, s32)
#define g_DrawFogSlope  RE_GLOBAL(0x0054A13C, s32)
#define g_DrawSink      RE_GLOBAL(0x0054A140, u32)              // how fast the ground goes to that height
#define g_DrawLevel     RE_GLOBAL(0x0054A146, u16)              // height of the water
#define g_DrawBlend     RE_ARRAY(0x0054A148, s32)               // [2] ramp to the coarse shape
#define g_DrawWaveX     RE_GLOBAL(0x0054A150, s32)
#define g_DrawWaveZ     RE_GLOBAL(0x0054A154, s32)
#define g_DrawStep      RE_GLOBAL(0x0054A158, u8)
#define g_DrawFadeStart RE_GLOBAL(0x0054A15C, s32)
#define g_DrawPhaseX    RE_GLOBAL(0x0054A160, u8)
#define g_DrawPhaseZ    RE_GLOBAL(0x0054A161, u8)
#define g_DrawFadeSlope RE_GLOBAL(0x0054A168, s32)
#define g_DrawRest      RE_GLOBAL(0x0054A16C, u16)              // height of still water
#define g_DrawFogMax    RE_GLOBAL(0x0054A16E, u16)
#define g_DrawFarMax    RE_GLOBAL(0x0054A170, u16)
#define g_DrawFogRgb    RE_ARRAY(0x0054A174, u8)                // [4]
#define g_DrawFarRgb    RE_ARRAY(0x0054A178, u8)                // [4]
#define g_DrawWaves     RE_GLOBAL(0x0054A17C, s8* P32)

void __fastcall Draw_SetGround(u8* P32* dl, const u16* cornerOrder, s32 eyeX, s32 eyeZ, u32 fadeStart, s32 fadeStartHi,
                               u32 fadeSlope, s32 fadeSlopeHi, u32 fogStart, s32 fogStartHi, u32 fogSlope,
                               s32 fogSlopeHi, u32 farStart, s32 farStartHi, u32 farSlope, s32 farSlopeHi, u8 fogR,
                               u8 fogG, u8 fogB, u8 farR, u8 farG, u8 farB, s32 fogMax, s32 farMax, u32 sink,
                               s32 sinkHi);
void __fastcall Draw_SetDetail(u8* P32* dl, s16 stride, u8 step, u8 step2, u16 lift, u32 start, s32 startHi, u32 slope,
                               s32 slopeHi);
void __fastcall Draw_SetWaterDetail(u8* P32* dl, s16 stride, u8 step, u8 step2, u16 lift, u32 start, s32 startHi,
                                    u32 slope, s32 slopeHi);
void __fastcall Draw_SetWater(u8* P32* dl, u8 phaseX, u8 phaseZ, s32 level, const u16* cornerOrder, s32 eyeX, s32 eyeZ,
                              s8* waves, u32 fadeStart, s32 fadeStartHi, u32 fadeSlope, s32 fadeSlopeHi, u32 fogStart,
                              s32 fogStartHi, u32 fogSlope, s32 fogSlopeHi, u32 farStart, s32 farStartHi, u32 farSlope,
                              s32 farSlopeHi, u8 fogR, u8 fogG, u8 fogB, u8 farR, u8 farG, u8 farB, s32 fogMax,
                              s32 farMax, u32 waveX, s32 waveXHi, u32 waveZ, s32 waveZHi, u32 sink, s32 sinkHi);
void __fastcall Terrain_Ramp(s32 sign, s32 amount, f32 from, f32 to, s32* start, s32* startHi, s32* slope, s32* slopeHi);
void __fastcall Terrain_SetDetail(const GroundNode* draw, s32 lod);
void __fastcall Circle_Start(DrawSpan* span, s32 lod, f32 radius);
void __fastcall Circle_NextRow(DrawSpan* span, s32 lod);
void __fastcall Outline_NextEdge(s32 side, const s32* outline, const f32 (*points)[2], f32* leftX, f32* leftZ,
                                 f32* stepX, f32* stepZ, s32* column, s32* before, s32* row, s32* right, s32* edge);
void __fastcall Terrain_SplitSpans(const GroundNode* draw);
void __fastcall Terrain_FindSpans(const GroundNode* draw, const s32* outline, const f32 (*points)[2]);
u32 __fastcall Span_Mask(s32 column, const DrawSpan* span, s32 step);
void __fastcall Water_Mask(u8 right, u8 up, s32 x, s32 z, const u32* squares, u32* out);
void __fastcall Mask_Both(s32 step, u8 up, s32 x, s32 z, u32* a, u32* b);
void __fastcall Terrain_DrawColumn(u8 right, u8 up, s32 row, s32 x, s32 z, s32 lod, s32 eyeX, s32 eyeZ, s32 cellZ,
                                   s32 ring, const DrawSpan* columns, const DrawSpan* spans, u32* vertices);
void __fastcall Terrain_DrawColumns(u8 right, s32 lod, s32 x, s32 firstZ, s32 lastZ, s32 eyeX, s32 eyeZ, s32 cellZ,
                                    s32 firstRing, s32 lastRing, const DrawSpan* columns, const DrawSpan* spans,
                                    u32* firstVertices, u32* lastVertices);

// Draw 8 x 2 squares; the masks say which, highest bit first, from `start` on in direction stepX. `shaped` are the
// squares near enough for a texture, `buffer` 3 or more means the walk goes towards the camera.
void __fastcall Ground_DrawPiece(u8* P32* dl, u8 start, s32 unk, u16 buffer, s8 x, s8 stepX, s8 z, s32 firstA, s32 countA,
                                 s32 firstB, s32 countB, u8 shapedA, u8 squaresA, u8 shapedB, u8 squaresB, s32 first,
                                 const u32* vertices, s32 last, const u32* unlit);
void __fastcall Water_DrawPiece(u8* P32* dl, u8 start, s32 unk, u16 buffer, s8 x, s8 stepX, s8 z, s32 firstA, s32 countA,
                                s32 firstB, s32 countB, u8 shapedA, u8 squaresA, u8 shapedB, u8 squaresB, s32 first,
                                const u32* vertices, s32 last, const u32* colours);

// ghidra: off
void __thiscall Terrain_SetDraw(const GroundNode* draw, f32 dt);
void __thiscall Terrain_DrawGround(const GroundNode* draw, f32 dt);
// ghidra: on
