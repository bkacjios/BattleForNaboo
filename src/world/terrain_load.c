// Loading the ground of a level: its map, textures and waves; and what stands in for it in a level without ground.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/texpool.h"
#include "world/level_params.h"
#include "world/terrain.h"
#include "world/terrain_local.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define g_LevelResGroup   RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId    RE_GLOBAL(0x00543298, u32)
#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_HasGround       RE_GLOBAL(0x0054310C, u8)
#define g_ShadeScale      RE_GLOBAL(0x00521BBC, f32)
#define g_NoRoomColour    RE_ARRAY(0x00521BC0, u8)              // [3]
#define g_SingleLevelTextures      RE_GLOBAL(0x00543419, u8)
#define g_NoSky           RE_GLOBAL(0x0054384B, u8)
RE_VAR_DEF(0x00543120, 4, GroundMap*, g_Map);
RE_VAR_DEF(0x00543140, 0xac, GroundNode, g_LevelSky);
#define g_WaterFlags      RE_GLOBAL(0x00549E40, u32)
#define g_GroundFlags     RE_GLOBAL(0x00549ED0, u32)
#define g_GroundMem       RE_GLOBAL(0x00549EDC, u32)
#define g_GroundShiftEnd      RE_GLOBAL(0x00549E3C, f32)
#define g_GroundShift      RE_GLOBAL(0x00549E50, HalVec3)
#define g_GroundShifts      RE_GLOBAL(0x00549E7C, u8)
#define g_GroundShiftTo       RE_GLOBAL(0x00549E88, HalVec3)
#define g_GroundShiftFrom    RE_GLOBAL(0x00549EA0, HalVec3)
#define g_GroundShiftStart   RE_GLOBAL(0x00549F00, f32)
#define g_MapOriginCopy   RE_GLOBAL(0x00549EB0, HalVec3)
RE_VAR(0x00549E94, u8*, g_SpansNear);   // columns to draw of each row
RE_VAR(0x00549E64, u8*, g_SpansWater);
RE_VAR(0x00549EBC, u8* [2], g_SpansFar);             // [2]
RE_VAR(0x00549E98, u16*, g_CornerOrder);
RE_VAR_DEF(0x00549E98, 4, u16*, g_CornerOrder);
#define g_NoGroundCell    RE_ARRAY(0x00549F68, u8)              // [0x50]
RE_VAR(0x00549FB8, GroundMap, g_NoGroundMap);
RE_VAR_DEF(0x00549FB8, 0x74, GroundMap, g_NoGroundMap);
#define g_WaterTextures   RE_ARRAY(0x0054A0FC, u16)
RE_VAR(0x0054A114, s8*, g_WaveTable);
RE_VAR_DEF(0x0054A114, 4, s8*, g_WaveTable);
#define g_WaveX           RE_GLOBAL(0x0054A118, f32)
#define g_WaveZ           RE_GLOBAL(0x0054A11C, f32)

// By level: strength and range of the second half of the wave table.
typedef struct WaveShade {
    f32 base, range;
} WaveShade;
#define g_WaveShades      RE_ARRAY(0x00527FD8, const WaveShade)

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (void* object));
RE_FUNC(0x0047CBF0, void, __cdecl, Terrain_AllocPieces, (void));

// Order of the corners of a pair of squares, for each way of splitting them.
void __cdecl Terrain_MakeCornerOrder(void)
{
    static const u16 a[4][4] = { { 2, 1, 0, 0 }, { 2, 3, 1, 0 }, { 4, 3, 2, 0 }, { 4, 5, 3, 0 } };
    static const u16 b[4][4] = { { 0, 3, 2, 0 }, { 0, 1, 3, 0 }, { 2, 5, 4, 0 }, { 2, 3, 5, 0 } };
    static const u16 corner[6] = { 0, 1, 10, 11, 20, 21 };
    g_CornerOrder = gsys_malloc(0xf0, 0);
    s32 row = 0;
    for (s32 turn = 6; turn > 0; turn -= 2, row += 5) {
        for (s32 i = 0; i < 4; i++) {
            for (s32 k = 0; k < 3; k++) {
                g_CornerOrder[(row + i) * 4 + 1 + k] = corner[(a[i][k] + turn) % 6] * 2;
                g_CornerOrder[(row + i) * 4 + 61 + k] = corner[(b[i][k] + turn) % 6] * 2;
            }
        }
    }
}
RE_HOOK(0x00472BE0, Terrain_MakeCornerOrder);

// Materials of the ground's textures.
void __cdecl Terrain_LoadTextures(void)
{
    char name[32];
    g_Map->materials = gsys_malloc(g_Map->numTextures * 2, 0);
    sprintf(name, "level/l%02d/tex", g_StartLevel);
    TexDesc* const list = Data_LoadResourceEx(name, 0);
    s32 i = 0;
    for (TexDesc* t = list; t->id != 0; t = (TexDesc*)TexDesc_Next(t), i++) {
        t->flags |= 0x40000;
        if (t->flags & 0x400)
            t->flags |= 0x3000000;
        else
            t->flags &= ~0x3000000;
        g_Map->materials[i] = TexPool_GetMaterial(TexPool_Get(t));
    }
    gsys_free(list);
}
RE_HOOK(0x00472EB0, Terrain_LoadTextures);

#if UINTPTR_MAX > 0xffffffffu
// The file with its offsets, all from its start: GroundMap up to the heights, then the tables.
typedef struct GroundMapFile {
    u8 head[0x50];
    u32 heights;                // +0x50
    u32 cells;
    u32 unk_58;
    u32 materials;
    u32 water;                  // +0x60
    u32 colours;
    u32 lights;
    u32 lightCells;
    u32 lightLists;             // +0x70
} GroundMapFile;
RE_LAYOUT(GroundMapFile, 0x74);

typedef struct WaterDefFile {
    f32 height, waveX, waveZ, scrollX, scrollZ;
    u32 rows;                   // +0x14
    u32 spans;                  // +0x18
} WaterDefFile;
RE_LAYOUT(WaterDefFile, 0x1c);

static void* InFile(void* file, u32 offset)
{
    return offset != 0 ? (u8*)file + offset : NULL;
}

// A map of the machine's own pointers. Its tables stay in the file.
static GroundMap* GroundMap_Build(void* data)
{
    const GroundMapFile* file = data;
    _Static_assert(offsetof(GroundMap, heights) == offsetof(GroundMapFile, heights), "GroundMap");
    const u16 numWater = ((const GroundMap*)data)->numWater;
    GroundMap* map = gsys_malloc(sizeof(GroundMap) + numWater * sizeof(WaterDef), 0);
    memset(map, 0, sizeof(GroundMap));
    memcpy(map, file->head, sizeof(file->head));
    map->heights = InFile(data, file->heights);
    map->cells = InFile(data, file->cells);
    map->unk_58 = file->unk_58;
    map->colours = InFile(data, file->colours);
    map->lights = InFile(data, file->lights);
    map->lightCells = InFile(data, file->lightCells);
    map->lightLists = InFile(data, file->lightLists);
    map->water = file->water != 0 ? (WaterDef*)(map + 1) : NULL;
    const WaterDefFile* from = InFile(data, file->water);
    for (s32 i = 0; i < numWater; i++, from++) {
        WaterDef* w = &map->water[i];
        w->height = from->height;
        w->waveX = from->waveX;
        w->waveZ = from->waveZ;
        w->scrollX = from->scrollX;
        w->scrollZ = from->scrollZ;
        w->rows = InFile(data, from->rows);
        w->spans = InFile(data, from->spans);
    }
    return map;
}
#else
static inline void Relocate(void* field, u32 base)
{
    if (*(u32*)field)
        *(u32*)field += base;
}
#endif

void __cdecl Terrain_LoadMap(void)
{
    char name[32];
    sprintf(name, g_StartLevel ? "level/l%02d/hmp" : "level/lv_w/hmp", g_StartLevel);
    const u32 size = gsys_GetResourceLength(g_LevelResGroup, name);
    g_Map = gsys_malloc(size, 0);
    const s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, size, g_Map);
    gsys_UnloadResource(g_GameThreadId, slot);
#if UINTPTR_MAX > 0xffffffffu
    g_Map = GroundMap_Build(g_Map);
#endif

    GroundMap* map = g_Map;
    g_MapScaleX = 1.0L / map->scale.x;
    g_MapScaleY = 1.0L / map->scale.y;
    g_MapScaleZ = 1.0L / map->scale.z;
    g_MapOriginX = -map->origin.x;
    g_MapOriginY = -map->origin.y;
    g_MapOriginZ = -map->origin.z;
#if UINTPTR_MAX <= 0xffffffffu
    const u32 base = (u32)map;
    Relocate(&map->heights, base);
    Relocate(&map->cells, base);
    Relocate(&map->colours, base);
    Relocate(&map->lights, base);
    Relocate(&map->lightCells, base);
    Relocate(&map->lightLists, base);
#endif
    g_SecondPass = map->numWater > 0;
    if (map->scale.x > 10.0f)
        g_SecondPass = 0;
#if UINTPTR_MAX <= 0xffffffffu
    Relocate(&map->water, base);
    for (s32 i = 0; i < map->numWater; i++) {
        Relocate(&map->water[i].rows, base);
        Relocate(&map->water[i].spans, base);
    }
#endif
    Terrain_LoadTextures();
    g_TerrainFilled = 0;
}
RE_HOOK(0x00477750, Terrain_LoadMap);

// A level without ground: a map of nothing, so that code that asks for scale and light works.
void __cdecl Terrain_MakeEmptyMap(void)
{
    GroundMap* map = &g_NoGroundMap;
    memset(g_NoGroundCell, 0, 0x50);
    memset(map, 0, sizeof(*map));
    g_MapOriginX = g_MapOriginY = g_MapOriginZ = 0.0f;
    g_SecondPass = 0;
    map->scale = (HalVec3){ 1.5f, 1.0f, 1.5f };
    for (s32 i = 0; i < 3; i++)
        g_NoRoomColour[i] = 0xff;
    map->ambient = map->light = (HalVec3){ 255.0f, 255.0f, 255.0f };
    map->lightDir.y = 1.0f;
    memset(map->unk_4c, 0xff, 4);
    map->heights = (s8*)g_NoGroundCell;
    map->cells = (MapCell*)g_NoGroundCell;
    g_MapScaleX = g_MapScaleY = g_MapScaleZ = 1.0f;
    g_Map = map;
    g_ShadeScale = 0.0f;
}
RE_HOOK(0x004775E0, Terrain_MakeEmptyMap);

// The table of the waves: a sine, then the brightness by height.
void __cdecl Water_MakeWaveTable(void)
{
    g_WaveTable = gsys_malloc(0x200, 0);
    s8* const table = g_WaveTable;
    for (s32 i = 0; i < 256; i++) {
        const long double v = sinl(i * (long double)RE_GLOBAL(0x0051B078, const double)) * 127.0f;
        table[i] = (s32)(v > 0.0f ? v + 0.5f : v - 0.5f);
    }
    const WaveShade* shade = &g_WaveShades[g_StartLevel];
    for (s32 i = 0; i < 255; i++)
        table[0x1fe - i] = (s32)((long double)i * 0.003937008f * 254.0f / shade->range + (long double)shade->base * 100.0f);
}
RE_HOOK(0x0047A6E0, Water_MakeWaveTable);

// Makes the water's texture more transparent: alpha 110..255 becomes about -26..-1, as a byte.
void __fastcall Water_PrepareTexture(HalTexInfo* tex)
{
    u8* p = tex->mip[0];
    for (s32 y = 0; y < (s16)tex->height; y++) {
        for (s32 x = 0; x < (s16)tex->width; x++) {
            u8* a = &p[(y * (s16)tex->width + x) * 4 + 3];
            *a = (*a - 110) * 255 / 145 * 25 / 255 - 26;
        }
    }
}
RE_HOOK(0x0047A550, Water_PrepareTexture);

void __cdecl Water_Load(void)
{
    if (!g_SecondPass)
        return;
    char name[32];
    LevelParams_GetWater((WaterParams*)g_Map->water);
    g_WaveZ = 0.0f;
    g_WaveX = 0.0f;
    Water_MakeWaveTable();
    sprintf(name, "level/water_l%02d", g_StartLevel == 12 ? 13 : g_StartLevel);
    if (gsys_GetResourceLength(g_LevelResGroup, name) != 0)
        Texture_LoadSet(name, NULL, g_WaterTextures, 0x83040103, g_LowMemory ? 2 : 0, Water_PrepareTexture);
}
RE_HOOK(0x0047A610, Water_Load);

void __cdecl Water_Free(void)
{
    if (g_SecondPass)
        gsys_free(g_WaveTable);
}
RE_HOOK(0x0047A7F0, Water_Free);

void __cdecl Terrain_FreeMap(void) {}                       // the level's memory goes as a whole
RE_HOOK(0x004779C0, Terrain_FreeMap);
void __cdecl Terrain_FreeLitCells(void) {}
RE_HOOK(0x00479F50, Terrain_FreeLitCells);

void __cdecl Ground_Load(void)
{
    // the original clears 0x178 bytes from g_Map on: the map, its node and as much again
    g_Map = NULL;
    g_CellLists = NULL;
    memset((void*)RE_ADDR(0x00543128), 0, 0x18);
    memset(&g_LevelSky, 0, sizeof(g_LevelSky));
    memset((void*)RE_ADDR(0x005431EC), 0, 0xac);
    const u32 flags = g_SingleLevelTextures ? 0x30000000 : 0;
    g_GroundShiftTo = (HalVec3){ 0 };
    g_GroundShiftFrom = (HalVec3){ 0 };
    g_GroundShift = (HalVec3){ 0 };
    g_GroundShiftEnd = 0.0f;
    g_GroundShiftStart = 0.0f;
    g_WaterFlags = flags | 0x80040000;
    g_LevelSky.object.flags = flags | 0x80040000;
    g_GroundShifts = 0;
    g_NoSky = 0;
    g_GroundMem = 0;
    g_GroundFlags = flags | 0x80020000;
    hal_ClearObjectViewFlags(&g_LevelSky.object);
    if (g_HasGround) {
#ifdef RE_ENHANCEMENTS
        // A wide view covers more rows than the 100 and 56 of the original, which wrote past the end then.
        g_SpansNear = gsys_malloc(GROUND_SPAN_ROWS * 4 * 4, 0);
        g_SpansWater = g_SpansNear + GROUND_SPAN_ROWS * 4;
        g_SpansFar[0] = g_SpansNear + GROUND_SPAN_ROWS * 8;
        g_SpansFar[1] = g_SpansNear + GROUND_SPAN_ROWS * 12;
#else
        g_SpansNear = gsys_malloc(0x4e0, 0);
        g_SpansWater = g_SpansNear + 0x190;
        g_SpansFar[0] = g_SpansNear + 0x320;
        g_SpansFar[1] = g_SpansNear + 0x400;
#endif
        Terrain_AllocPieces();
        Terrain_MakeCornerOrder();
        Terrain_LoadMap();
        Water_Load();
        Terrain_AllocLitCells();
    } else {
        Terrain_MakeEmptyMap();
    }
    g_MapOriginCopy = g_Map->origin;
}
RE_HOOK(0x00472A30, Ground_Load);

void __cdecl Ground_Free(void)
{
    Terrain_FreeLitCells();
    Water_Free();
    Terrain_FreeMap();
    gsys_free(g_CornerOrder);
    gsys_free(g_SpansNear);
}
RE_HOOK(0x00472DF0, Ground_Free);

// Empty in this version; only the one that returns 0 has no caller.
void __cdecl Ground_Nop_472E30(void) {}
RE_HOOK(0x00472E30, Ground_Nop_472E30);
void __cdecl Ground_Nop_472E50(void) {}
RE_HOOK(0x00472E50, Ground_Nop_472E50);
u16 __cdecl Ground_Zero_472E70(void) { return 0; }
RE_HOOK(0x00472E70, Ground_Zero_472E70);
void __cdecl Ground_Nop_472E90(void) {}
RE_HOOK(0x00472E90, Ground_Nop_472E90);
