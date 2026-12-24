// The vertices of the ground: colour and height, one dword each, for the whole map or, with little memory, for a window
// of cells around the camera. The window is a ring: moving it by a cell only fills the cells that come in, one per side
// and frame. The rows of the map run backwards in memory.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "camera/camera.h"
#include "main/hal_helper.h"
#include "main/object.h"
#include "world/terrain.h"
#include "world/terrain_local.h"
#include <math.h>
#include <string.h>

RE_VAR_DEF(0x0054A060, 0x8, u32* [2], g_RingBase);

RE_VAR_DEF(0x0054A058, 0x8, u32* [2], g_Vertices);
RE_VAR_DEF(0x0054A080, 4, u32*, g_WaterVertices);

RE_VAR_DEF(0x00549F48, 4, u32*, g_WaterColours);
RE_VAR_DEF(0x00549F54, 4, HalVec3*, g_CellNormals);
RE_VAR_DEF(0x0054A02C, 4, u32*, g_UnlitVertices);
RE_VAR_DEF(0x0054A0DC, 4, u8*, g_LitMap);
RE_VAR_DEF(0x0054A0E0, 4, u16*, g_LitCellsBefore);
RE_VAR_DEF(0x0054A0E4, 4, u32*, g_LitVertices);
RE_VAR_DEF(0x0054A0E8, 4, u8*, g_LitMapBefore);
RE_VAR_DEF(0x0054A0EC, 4, u16*, g_LitCells);
RE_VAR_DEF(0x0054A0F0, 4, u32*, g_LitVerticesBefore);

static inline s32 FloorToInt(f32 v)
{
    return v < 0.0f ? (s32)v - 1 : (s32)v;
}

static inline void SetHeight(u32* v, u32 colour, s8 height)
{
    *v = (colour & 0xffffff) | (u32)(u8)(height + 0x80) << 24;
}

// Normals of the 4 x 4 corners of a cell, for squares of 1 << lod.
void __fastcall Terrain_CellNormals(s32 cx, s32 cz, s32 lod)
{
    const GroundMap* map = g_Map;
    const s32 n = 1 << lod, stride = map->cols + 1;
    const long double kz = (long double)map->scale.x * map->scale.y, kx = (long double)map->scale.y * map->scale.z,
                      ky = (long double)(n * 8) * map->scale.x * map->scale.z;
    HalVec3* out = g_CellNormals;
    for (s32 j = 0; j < 4; j++) {
        const s32 z = (cz * 4 + j) * n;
        for (s32 i = 0; i < 4; i++, out++) {
            const s32 x = (cx * 4 + i) * n;
            const s8* h = map->heights;
            const s32 left = h[z * stride + (x - n > 0 ? x - n : 0)], right = h[z * stride + x + n];
            const s32 back = h[(z - n > 0 ? z - n : 0) * stride + x], front = h[(z + n) * stride + x];
            const f32 nx = hal_Rounded((left - right) * kx), ny = hal_Rounded(ky), nz = hal_Rounded((back - front) * kz);
            const long double inv = 1.0f / sqrtl((long double)nx * nx + (long double)ny * ny + (long double)nz * nz);
            out->x = inv * nx;
            out->y = inv * ny;
            out->z = inv * nz;
        }
    }
}
RE_HOOK(0x00476B50, Terrain_CellNormals);

// The 4 x 4 vertices of a cell. The cells past the right and the front edge only close the last squares: they take the
// colours next to them. wrapped: the row in front is at the other end of the ring; single: no second copy.
void __fastcall Terrain_FillCell(u32* out, u8 single, u8 wrapped, s32 stride, s32 cx, s32 cz, s32 lod)
{
    const GroundMap* map = g_Map;
    if (cx < 0 || cx > map->width || cz < 0 || cz > map->height)
        return;
    if (cx < map->width && cz < map->height) {
        Terrain_CellNormals(cx, cz, lod);
        Terrain_LightCell(out, single, stride, cx, cz, g_CellNormals);
        return;
    }
    if (cx == map->width) {
        const s32 count = cz >= map->height ? 1 : 4;
        for (s32 k = 0; k < count; k++) {
            u32* v = &out[(3 - k) * stride];
            const s8 h = map->heights[(map->cols + 1) * (cz * 4 + k) + cx * 4];
            SetHeight(v, v[-1], h);
            if (!single)
                SetHeight(&v[g_NumVertices], v[g_NumVertices], h);
        }
        return;
    }
    u32* v = &out[3 * stride];
    const u32* next = v + (wrapped ? stride - g_RingStride * g_RingStride : stride);
    for (s32 k = 0; k < 4; k++) {
        const s8 h = map->heights[((map->cols + 1) * cz + cx) * 4 + k];
        SetHeight(&v[k], next[k], h);
        if (!single)
            SetHeight(&v[g_NumVertices + k], next[g_NumVertices + k], h);
    }
}
RE_HOOK(0x004768A0, Terrain_FillCell);

// Forgets the lit cells.
void __cdecl Terrain_ClearLitCells(void)
{
    memset(g_LitMapBefore, 0, g_Map->height * g_Map->width);
    g_NumLitBefore = 0;
}
RE_HOOK(0x00479270, Terrain_ClearLitCells);

// Fills the whole window around a place, in squares.
void __fastcall Terrain_FillWindow(const f32* pos)
{
    Terrain_ClearLitCells();
    const s32 tiles = g_RingTiles;
    g_RingBase[0] = g_Vertices[0] + g_Map->cols;
    g_RingColumn = tiles / 2;
    g_RingNextRow = tiles / 2;
    g_RingRow[0] = tiles / 2;
    const s32 cx = FloorToInt(pos[0]) / 4, cz = FloorToInt(pos[1]) / 4;
    g_RingTileX[0] = cx;
    g_RingTileZ[0] = cz;
    for (s32 j = 0; j < g_RingTiles; j++)
        for (s32 i = 0; i < g_RingTiles; i++)
            Terrain_FillCell(g_RingBase[0] + ((g_RingTiles - j - 1) * g_RingStride + i) * 4, 0, 0, g_RingStride,
                             i - g_RingColumn + cx, j - g_RingNextRow + cz, 0);
    g_DoneRight = g_DoneLeft = (1 << (tiles - 2)) - 1;
    g_DoneBack = g_DoneFront = (1 << tiles) - 1;
    g_WindowX = pos[0];
    g_WindowZ = pos[1];
}
RE_HOOK(0x004766F0, Terrain_FillWindow);

// Number of bits set from bit n - 1 down.
s32 __fastcall Bits_CountTop(u32 mask, s32 n)
{
    s32 i = n - 1;
    while (i >= 0 && mask & 1u << i)
        i--;
    return n - i - 1;
}
RE_HOOK(0x00477240, Bits_CountTop);

// Number of bits set from bit 0 up.
s32 __fastcall Bits_CountBottom(u32 mask, s32 n)
{
    s32 i = 0;
    while (i < n && mask & 1u << i)
        i++;
    return i;
}
RE_HOOK(0x00477270, Bits_CountBottom);

// Fills the next cell of one side of the window: a column or a row of n cells, those done in the mask.
void __fastcall Terrain_FillNext(u8 column, u8 enabled, u8 fromTop, u32* mask, s32 n, s32 cx, s32 cz, s32 at, s32 row)
{
    if (!enabled || *mask == (1u << n) - 1)
        return;
    s32 k, down;                                            // rows down the ring
    if (fromTop) {
        k = Bits_CountTop(*mask, n);
        *mask |= (s32)(1u << n) >> (k + 1);
        down = n - k;
    } else {
        k = Bits_CountBottom(*mask, n);
        *mask |= 1u << k;
        down = k + 1;
    }
    u32* out = g_RingBase[0] + at;
    u8 wrapped = 0;
    if (column) {
        out += (down * g_RingStride) * 4 - (row < down ? g_RingStride * g_RingStride : 0);
        wrapped = row == down;
        cz -= down;
    } else {
        const s32 i = fromTop ? k : n - k - 1;
        out += i * 4;
        cx += i;
    }
    Terrain_FillCell(out, 0, wrapped, g_RingStride, cx, cz, 0);
}
RE_HOOK(0x00477090, Terrain_FillNext);

// One cell for each side that the camera moves towards.
void __fastcall Terrain_FillSides(s32 cx, s32 cz, u8 plusX, u8 plusZ)
{
    const s32 tiles = g_RingTiles, half = tiles / 2, n = tiles - 2;
    const s32 row = (g_RingNextRow + half) % tiles;
    Terrain_FillNext(1, plusX, !plusZ, &g_DoneRight, n, cx + half, cz + half, tiles * 4 - 4, row);
    Terrain_FillNext(1, !plusX, !plusZ, &g_DoneLeft, n, cx - half, cz + half, 0, row);
    Terrain_FillNext(0, plusZ, !plusX, &g_DoneFront, tiles, cx - half, cz + half, 0, row);
    const s32 last = row == tiles - 1 ? tiles - 1 : -1;
    Terrain_FillNext(0, !plusZ, !plusX, &g_DoneBack, tiles, cx - half, cz - half, last * g_RingStride * 4, row);
}
RE_HOOK(0x00476F60, Terrain_FillSides);

// Moves the window to the cell of the camera, at most one cell each way, and marks what has to be filled.
void __fastcall Terrain_ShiftWindow(s32 cx, s32 cz, u8 plusX, u8 plusZ)
{
    const s32 tiles = g_RingTiles;
    const u32 inner = (1u << (tiles - 2)) - 1, all = (1u << tiles) - 1;
    g_RingBase[1] = g_RingBase[0];
    if (cx != g_RingTileX[0]) {
        if (plusX) {
            g_RingColumn++;
            g_RingBase[0] += 4;
            g_DoneRight = 0;
            g_DoneLeft = inner;
            g_DoneFront = g_DoneFront * 2 & all;
            g_DoneBack = g_DoneBack * 2 & all;
        } else {
            g_RingColumn--;
            g_RingBase[0] -= 4;
            g_DoneLeft = 0;
            g_DoneRight = inner;
            g_DoneFront = (s32)g_DoneFront >> 1;
            g_DoneBack = (s32)g_DoneBack >> 1;
        }
    }
    if (cz != g_RingTileZ[0]) {
        const u32 middle = (1u << (tiles - 1)) - 2;
        if (plusZ) {
            if (++g_RingNextRow == tiles)
                g_RingNextRow = 0;
            g_RingBase[0] -= g_RingStride * 4;
            if (g_RingNextRow == tiles / 2 + 1)
                g_RingBase[0] += g_RingStride * g_RingStride;
            const u32 bit = 1u << (tiles - 3);
            g_DoneFront = 0;
            // Quirk: the last term is always 0, the mask has no such bit.
            g_DoneBack = middle | (s32)(bit & g_DoneRight) >> (tiles - 3) | (bit * 4 & g_DoneLeft);
            g_DoneLeft = g_DoneLeft * 2 & inner;
            g_DoneRight = g_DoneRight * 2 & inner;
        } else {
            if (--g_RingNextRow < 0)
                g_RingNextRow = tiles - 1;
            g_RingBase[0] += g_RingStride * 4;
            if (g_RingNextRow == tiles / 2)
                g_RingBase[0] -= g_RingStride * g_RingStride;
            g_DoneBack = 0;
            g_DoneFront = (g_DoneLeft & 1) << (tiles - 1) | middle | (g_DoneRight & 1);
            g_DoneLeft = (s32)g_DoneLeft >> 1;
            g_DoneRight = (s32)g_DoneRight >> 1;
        }
    }
    g_RingRow[1] = g_RingRow[0];
    g_RingRow[0] = g_RingNextRow;
}
RE_HOOK(0x004772A0, Terrain_ShiftWindow);

// Follows the camera, before the ground is drawn.
void __fastcall Terrain_MoveWindow(DrawView* views)
{
    const Camera* camera = (const Camera*)views->camera;
    const f32 x = hal_Rounded(((long double)g_MapOriginX + camera->eye.x) * g_MapScaleX * 0.25f);
    const f32 z = hal_Rounded(((long double)g_MapOriginZ + camera->eye.z) * g_MapScaleZ * 0.25f);
    const u8 plusX = x > g_WindowX, plusZ = z > g_WindowZ;
    const s32 cx = FloorToInt(x) / 4, cz = FloorToInt(z) / 4;
    if (g_LowMemory)
        Terrain_ShiftWindow(cx, cz, plusX, plusZ);
    g_RingTileX[1] = g_RingTileX[0];
    g_RingTileZ[1] = g_RingTileZ[0];
    g_WindowZ = z;
    g_RingTileX[0] = cx;
    g_RingTileZ[0] = cz;
    g_WindowX = x;
    if (g_LowMemory) {
        Terrain_FillSides(cx, cz, plusX, plusZ);
        Terrain_FillSides(cx, cz, plusX, plusZ);
    }
}
RE_HOOK(0x00476DB0, Terrain_MoveWindow);

// Fills the vertices of the whole map: 1 = every second one, for the distance, otherwise all of them.
void __fastcall Terrain_FillMap(s32 lod)
{
    const GroundMap* map = g_Map;
    if (lod != 1) {
        for (s32 cz = 0; cz <= map->height; cz++)
            for (s32 cx = 0; cx <= map->width; cx++)
                Terrain_FillCell(g_Vertices[0] + ((map->height - cz) * 4 - 3) * g_VertexStride[0] + cx * 4, 0, 0,
                                 g_VertexStride[0], cx, cz, 0);
        return;
    }

    u32* v = gsys_malloc(16 * sizeof *v, 0);
    const s32 stride = g_VertexStride[1], columns = map->cols + 1;
    u32* const front = g_Vertices[1] + (map->rows >> 1) * stride;       // the row at z = 0
    const s8* h = map->heights;
    s32 cx = 0, cz;
    for (cz = 0; cz < map->height; cz++) {
        for (cx = 0; cx < map->width; cx++) {
            u32* out = front - cz * 2 * stride + cx * 2;
            Terrain_FillCell(v, 1, 0, 4, cx, cz, 0);
            out[0] = v[12];
            out[1] = v[14];
            out[-stride] = v[4];
            out[1 - stride] = v[6];
            if (cz == map->height - 1) {
                SetHeight(&v[0], v[0], h[(columns * (cz + 1) + cx) * 4]);
                SetHeight(&v[2], v[2], h[(columns * (cz + 1) + cx) * 4 + 2]);
                out[-2 * stride] = v[0];
                out[1 - 2 * stride] = v[2];
            }
            if (cx == map->width - 1) {
                SetHeight(&v[15], v[15], h[(columns * cz + cx) * 4 + 4]);
                SetHeight(&v[7], v[7], h[columns * (cz * 4 + 2) + cx * 4 + 4]);
                out[2] = v[15];
                out[2 - stride] = v[7];
            }
        }
    }
    SetHeight(&v[3], v[3], h[(columns * cz + cx) * 4]);
    front[cx * 2 - cz * 2 * stride] = v[3];
    gsys_free(v);
}
RE_HOOK(0x00477C00, Terrain_FillMap);

// Ground_DrawPiece looks one row further than it draws, at the edge of the map behind the last one.
#ifdef RE_FIXES
enum { EXTRA_ROWS = 1 };
#else
enum { EXTRA_ROWS = 0 };
#endif

// Before a level is played, and when the camera jumps.
void __fastcall Ground_SetStart(const HalVec3* pos)
{
    if (!g_TerrainFilled) {
        const GroundMap* map = g_Map;
        g_CellNormals = gsys_malloc(16 * sizeof(HalVec3), 0);
        g_VertexStride[1] = ((map->cols >> 1) + 2) & ~1;
        g_VertexRows[1] = (map->rows >> 1) + 1;
        g_Vertices[1] = gsys_malloc((g_VertexRows[1] + EXTRA_ROWS) * g_VertexStride[1] * 4, 0);
        Terrain_FillMap(1);
        if (g_LowMemory) {
            g_RingStride = 0x4c;
            g_VertexStride[0] = 0x4c;
            g_RingTiles = 0x13;
            g_NumVertices = map->cols * 2 + 0x1690;
            g_Vertices[0] = gsys_malloc((g_SecondPass ? 4 : 2) * g_NumVertices * 4, 0);
            g_WaterVertices = g_Vertices[0] + g_NumVertices * 2;
            g_WaterColours = g_Vertices[0] + g_NumVertices * 3;
        } else {
            g_VertexStride[0] = (map->cols + 2) & ~1;
            g_VertexRows[0] = map->rows + 1;
            g_NumVertices = g_VertexRows[0] * g_VertexStride[0];
            g_Vertices[0] = gsys_malloc(g_NumVertices * 8 + EXTRA_ROWS * g_VertexStride[0] * 4, 0);
            g_UnlitVertices = g_Vertices[0] + g_NumVertices;
            if (g_SecondPass) {
                g_WaterVertices = gsys_malloc(g_NumVertices * 8, 0);
                g_WaterColours = g_WaterVertices + g_NumVertices;
            }
            Terrain_FillMap(0);
        }
        g_TerrainFilled = 1;
    }
    if (g_LowMemory) {
        f32 at[2];
        at[0] = hal_Rounded(((long double)g_MapOriginX + pos->x) * g_MapScaleX * 0.25f);
        at[1] = hal_Rounded(((long double)g_MapOriginZ + pos->z) * g_MapScaleZ * 0.25f);
        Terrain_FillWindow(at);
    }
}
RE_HOOK(0x004779E0, Ground_SetStart);

// The vertices of a cell in the window's second copy: 0 = the window as it is, 1 = as it was a frame before.
u32* __fastcall Terrain_WindowCell(s32 cx, s32 cz, s32 before)
{
    const s32 stride = g_VertexStride[0], tiles = stride / 4, half = tiles / 2;
    const s32 z = (cz - half - g_RingTileZ[before]) * 4, x = (half - g_RingTileX[before] + cx) * 4;
    u32* v = g_RingBase[before] + (x - stride * z + g_NumVertices);
    if (z + (g_RingRow[before] + half) % tiles * 4 + 3 < 0)
        v -= stride * stride;
    return v;
}
RE_HOOK(0x00478E90, Terrain_WindowCell);

static inline u32* Terrain_LitCell(u16 cell, s32 before)
{
    const s32 cx = cell & 0xff, cz = cell >> 8;
    if (g_LowMemory)
        return Terrain_WindowCell(cx, cz, before);
    return g_UnlitVertices + ((g_Map->height - cz) * 4 - 3) * g_VertexStride[0] + cx * 4;
}

// Lights on the ground last one frame: puts back the cells of the frame before and swaps in those of this one.
void __cdecl Terrain_SwapLitCells(void)
{
    for (s32 i = 0; i < g_NumLitBefore; i++) {
        const u16 cell = g_LitCellsBefore[i];
        const u32* saved = &g_LitVerticesBefore[i * 16];
        u32* v = Terrain_LitCell(cell, 1);
        for (s32 x = 0; x < 4; x++)
            for (s32 z = 0; z < 4; z++)
                v[g_VertexStride[0] * z + x] = saved[z * 4 + x];
        g_LitMapBefore[g_Map->width * (cell >> 8) + (cell & 0xff)] = 0;
    }
    for (s32 i = 0; i < g_NumLit; i++) {
        u32* lit = &g_LitVertices[i * 16];
        u32* v = Terrain_LitCell(g_LitCells[i], 0);
        for (s32 x = 0; x < 4; x++) {
            for (s32 z = 0; z < 4; z++) {
                u32* to = &v[g_VertexStride[0] * z + x];
                const u32 old = *to;
                *to = lit[z * 4 + x];
                lit[z * 4 + x] = old;
            }
        }
    }
    u8* map = g_LitMap;
    g_LitMap = g_LitMapBefore;
    g_LitMapBefore = map;
    u32* vertices = g_LitVertices;
    g_LitVertices = g_LitVerticesBefore;
    g_LitVerticesBefore = vertices;
    u16* cells = g_LitCells;
    g_LitCells = g_LitCellsBefore;
    g_LitCellsBefore = cells;
    g_NumLitBefore = g_NumLit;
    g_NumLit = 0;
}
RE_HOOK(0x00478F70, Terrain_SwapLitCells);

void __cdecl Terrain_AllocLitCells(void)
{
    const s32 cells = g_Map->height * g_Map->width;
    u8* p = gsys_malloc(cells * 2 + 0x19c8, 0);
    memset(p, 0, cells * 2 + 0x19c8);
    g_LitVertices = (u32*)p;                                // 50 cells of 16
    g_LitVerticesBefore = (u32*)(p + 0xc80);
    g_LitCells = (u16*)(p + 0x1900);
    g_LitCellsBefore = (u16*)(p + 0x1964);
    g_LitMap = p + 0x19c8;
    g_LitMapBefore = p + 0x19c8 + cells;
    g_NumLitBefore = 0;
    g_NumLit = 0;
}
RE_HOOK(0x00479E90, Terrain_AllocLitCells);
