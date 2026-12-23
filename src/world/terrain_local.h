// What the files of the ground share. The window (g_Ring*) is only used with little memory.
// ghidra: 115
#pragma once
#include "main/light_set.h"
#include "re/hook.h"
#include "main/gameloop.h"
#include "world/terrain.h"

#ifdef RE_ENHANCEMENTS
enum { GROUND_SPAN_ROWS = 1024 };                               // rows of the lists of what to draw
#endif

#define g_SecondPass        RE_GLOBAL(0x005423EC, u8)           // the level has water to draw
#define g_Map               RE_GLOBAL(0x00543120, GroundMap* P32)
#define g_MapScaleX         RE_GLOBAL(0x00543128, f32)
#define g_MapScaleY         RE_GLOBAL(0x0054312C, f32)
#define g_MapScaleZ         RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX        RE_GLOBAL(0x00543134, f32)
#define g_MapOriginY        RE_GLOBAL(0x00543138, f32)
#define g_MapOriginZ        RE_GLOBAL(0x0054313C, f32)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_VertexRows        RE_ARRAY(0x00549F40, s32)           // [2] by level of detail
#define g_WaterColours      RE_GLOBAL(0x00549F48, u32* P32)
#define g_VertexStride      RE_ARRAY(0x00549F4C, s32)           // [2]
#define g_CellNormals       RE_GLOBAL(0x00549F54, HalVec3* P32)     // [16] of the cell being filled
#define g_RingStride        RE_GLOBAL(0x00549F58, s32)
#define g_RingRow           RE_ARRAY(0x00549F5C, s32)           // [2] row of cells of the camera: now, a frame before
#define g_UnlitVertices     RE_GLOBAL(0x0054A02C, u32* P32)         // second copy, the one that lights change
#define g_NumVertices       RE_GLOBAL(0x0054A030, s32)
#define g_DoneBack          RE_GLOBAL(0x0054A034, u32)          // cells filled of each side of the window
#define g_RingTileX         RE_ARRAY(0x0054A038, s32)           // [2] cell of the camera: now, a frame before
#define g_RingTileZ         RE_ARRAY(0x0054A040, s32)           // [2]
#define g_DoneRight         RE_GLOBAL(0x0054A048, u32)
#define g_RingTiles         RE_GLOBAL(0x0054A04C, s32)
#define g_TerrainFilled     RE_GLOBAL(0x0054A050, u8)
#define g_DoneLeft          RE_GLOBAL(0x0054A054, u32)
#define g_Vertices          RE_ARRAY(0x0054A058, u32* P32)          // [2] by level of detail
#define g_RingBase          RE_ARRAY(0x0054A060, u32* P32)          // [2] now, a frame before
#define g_DoneFront         RE_GLOBAL(0x0054A068, u32)
#define g_RingColumn        RE_GLOBAL(0x0054A06C, s32)
#define g_RingNextRow       RE_GLOBAL(0x0054A070, s32)
#define g_WindowX           RE_GLOBAL(0x0054A078, f32)
#define g_WindowZ           RE_GLOBAL(0x0054A07C, f32)
#define g_WaterVertices     RE_ARRAY(0x0054A080, u32* P32)
#define g_NumLit            RE_GLOBAL(0x0054A0D4, s32)          // cells with lights, at most 50
#define g_NumLitBefore      RE_GLOBAL(0x0054A0D8, s32)
#define g_LitMap            RE_GLOBAL(0x0054A0DC, u8* P32)          // by cell: number in the list
#define g_LitCellsBefore    RE_GLOBAL(0x0054A0E0, u16* P32)         // x + z * 256
#define g_LitVertices       RE_GLOBAL(0x0054A0E4, u32* P32)
#define g_LitMapBefore      RE_GLOBAL(0x0054A0E8, u8* P32)
#define g_LitCells          RE_GLOBAL(0x0054A0EC, u16* P32)
#define g_LitVerticesBefore RE_GLOBAL(0x0054A0F0, u32* P32)

// Fog of a level, and of a script command that changes it: near and far colour, where it starts and ends.
typedef struct FogSettings {
    u8  unk_00[2];
    u8  red, green;             /* +0x02 near; blue at +0x10 */
    f32 start, end;             /* +0x04 */
    f32 time;                   /* +0x0c seconds to change to this, 0 = at once */
    u8  blue;                   /* +0x10 */
    u8  amount;                 /* +0x11 percent of the near colour */
    u8  farRgb[3];              /* +0x12 */
    u8  farAmount;              /* +0x15 */
    u8  smooth;                 /* +0x16 slow at both ends */
} FogSettings;

#define g_FogBlend          RE_GLOBAL(0x0054A0C4, f32)          // 0..1 from one to the other
#define g_FogFrom           RE_GLOBAL(0x0054A0C8, const FogSettings* P32)
#define g_Fog               RE_GLOBAL(0x0054A0CC, const FogSettings* P32)

void __fastcall Fog_Set(FogSettings* fog);
void __fastcall Fog_Update(u8* rgb, u8* farRgb, f32* start, f32* end, s32* amount, s32* farAmount, f32 dt);
void __fastcall Terrain_LightCell(u32* out, u8 single, s32 stride, s32 cx, s32 cz, const HalVec3* normals);
void __fastcall Terrain_AddLight(const GroundLight* light);
void __fastcall Terrain_AddLightToCell(const GroundLight* light, s32 cx, s32 cz);
void __fastcall Terrain_MoveWindow(DrawView* views);
void __fastcall Ground_SetStart(const HalVec3* pos);
