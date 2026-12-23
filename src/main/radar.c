// The radar: a map of the terrain around the player that scrolls two cells at a time, blips of the objects on it, a
// pointer to the nearest marker, its timers and the texture upload.
#include "re/hook.h"
#include "main/radar.h"
#include "main/object.h"
#include "main/hal_helper.h"
#include "gsys/gsys.h"
#include "ai/ai.h"

#include <math.h>
#include <string.h>

RE_VAR(0x00557110, Radar* P32, g_Radar);
RE_VAR_DEF(0x00557110, 4, Radar* P32, g_Radar);
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]
#define g_AlertTime     RE_GLOBAL(0x005570E0, f32)
#define g_AlertOn       RE_GLOBAL(0x005570E4, u32)
#define g_AlertBlink    RE_GLOBAL(0x005570EC, u32)
#define g_ListCount     RE_GLOBAL(0x005570F4, s16)
#define g_List          RE_ARRAY(0x00557114, u32)       // [32]
#define g_LevelHasRooms RE_GLOBAL(0x00542D35, u8)
#define g_HasTerrain    RE_GLOBAL(0x0054310C, u8)
#define g_Terrain       RE_GLOBAL(0x00543120, const u8* P32)
RE_VAR(0x00544914, u8* P32* P32, g_LevelData);
RE_VAR(0x0054C4B8, u8* P32, g_Level);
#define g_StartLevel    RE_GLOBAL(0x00542D34, u8)
#define g_LevelFlags    RE_ARRAY(0x00543110, u32)       // [4]
#define g_LevelCounters RE_ARRAY(0x00542D54, s32)       // [0x80]
#define g_ObjLists      RE_ARRAY(0x005430A8, ObjId)     // [21]
#define g_RadarAlpha    RE_GLOBAL(0x005570D4, f32)
#define g_MapRows       RE_GLOBAL(0x005570E8, u32)      // of the terrain's height map
#define g_MapColumns    RE_GLOBAL(0x005570F0, u32)
#define g_MarkerNear    RE_GLOBAL(0x005570F8, f32)      // the pointer: from this distance
#define g_MarkerFar     RE_GLOBAL(0x005570FC, f32)      // and widest from this one
#define g_HudIcons    RE_ARRAY(0x00557100, u16)       // one per pair
#define g_HudIconKeys    RE_ARRAY(0x00532058, u8)        // pairs of an object list and a colour, ended by 0xff
#define g_RadarPalette  RE_ARRAY(0x00532060, u8)
#define g_HeightShades  RE_ARRAY(0x00532090, u8)        // [16]

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
u8 __fastcall Radar_GetFlag(const Radar* radar)
{
    return radar->unk_dec;
}
RE_HOOK(0x004CC0E0, Radar_GetFlag);

// How well the radar's heading matches the craft's: 1 within 10 degrees, fading out to 0 at 30.
x87_ret __fastcall Radar_GetAlignment(const Radar* radar)
{
    const u8* craft = *(u8* P32*)(g_GameConfig + 0x6C);
    f32 yaw_y = *(const f32*)(craft + 0xC);
    f32 yaw_x = *(const f32*)(craft + 0x14);
    x87_ret angle = Math_Atan2(yaw_y, yaw_x) * (x87_ret)57.29578f;
    if (radar->pointing == 0.0f)
        return 1.0f;
    x87_ret off = __builtin_fabsl(radar->heading - angle);
    if (off < 30.0) {
        if (off < 10.0)
            return 1.0f;
        return 1.0 - (off - 10.0) * 0.05;
    }
    return 0.0f;
}
RE_HOOK(0x004CC100, Radar_GetAlignment);

void __thiscall Radar_UpdateTimers(Radar* radar, f32 dt)
{
    if (radar->fade < 1.0f)
        radar->fade = (f32)((double)dt + radar->fade);
    double left = (double)g_AlertTime - dt;
    g_AlertTime = (f32)left;
    if (left < 0.0) {
        g_AlertOn = 0;
        g_AlertBlink = 0;
    } else {
        // Read back from memory: the time rounded to f32, as the original has it.
        g_AlertBlink = (s32)((double)*(volatile f32*)&g_AlertTime * 4.0f) & 1;
    }
}
RE_HOOK(0x004CDDF0, Radar_UpdateTimers);

// Draws the whole map anew at the craft's position.
void __cdecl Radar_Reset(void)
{
    const f32* craft = *(f32* P32*)(g_GameConfig + 0x6C);
    Radar* radar = g_Radar;
    radar->row = (s32)((double)radar->scaleX * craft[0]) & ~1;
    radar->column = (s32)((double)radar->scaleZ * craft[2]) & ~1;
    if (g_LevelHasRooms != 0) {
        for (s32 i = -32; i < 32; i += 2)
            Radar_RoomRow(radar, radar->row + i);
    } else if (g_HasTerrain != 0) {
        for (s32 i = -32; i < 32; i += 2)
            Radar_TerrainRow(radar, radar->row + i);
    } else {
        memset(radar->pixels, 0, sizeof(radar->pixels));
    }
    radar->numBlips = 0;
    Radar_SwizzleTexture(radar->texture, radar->pixels);
    radar->marker = -1;
    radar->fade = 0.0f;
}
RE_HOOK(0x004CDE80, Radar_Reset);

void __cdecl Radar_ClearList(void)
{
    g_ListCount = 0;
}
RE_HOOK(0x004CDF90, Radar_ClearList);

void __fastcall Radar_AddToList(u32 obj)
{
    s16 count = g_ListCount;
    if (count < 32) {
        g_List[count] = obj;
        g_ListCount = count + 1;
    }
}
RE_HOOK(0x004CDFB0, Radar_AddToList);

// Starts the alert for the object named at data + 0x38.
void __fastcall Radar_Alert(const u8* data)
{
    u32 id = *(const u32*)(data + 0x38);
    if (id == 0xFFFF)
        return;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL)
        return;
    g_AlertTime = 2.0f;
    g_AlertOn = 1;
    g_AlertBlink = 1;
    obj->flags |= 0x100;
}
RE_HOOK(0x004CDFE0, Radar_Alert);

// Copies 64 rows of 32 bytes, with the two halves of every 8 bytes swapped in every other row.
void __fastcall Radar_SwizzleTexture(u8* dst, const u8* src)
{
    for (int row = 0; row < 64; row++) {
        u32 swap = (row & 1) << 2;
        for (u32 i = 0; i < 32; i++)
            dst[i ^ swap] = *src++;
        dst += 32;
    }
}
RE_HOOK(0x004CE030, Radar_SwizzleTexture);

// ---- loading and the frame ----

// Creates the radar. node and mtx get its scene node and the matrix that places it on the screen.
Radar* __fastcall Radar_Load(HalNode* P32* node, HalMatrix* P32* mtx)
{
    Radar* radar = gsys_malloc(sizeof(Radar), 0);
    memset(radar, 0, sizeof(Radar));
    g_Radar = radar;
    if (g_LevelHasRooms) {
        // Through memory, so that 1 / scale is worked out at run time in the precision of the FPU.
        f32 third = hal_Rounded(1.0f / 3.0f);
        radar->scaleZ = third;
        radar->scaleX = third;
        radar->stepX = 0.768f;
        radar->stepZ = (f32)(1.0 / third * 0.256f);
        radar->originX = (f32)((double)*(const f32*)(*g_LevelData + 0x40) * -10.0f);
        radar->originZ = (f32)((double)*(const f32*)(*g_LevelData + 0x44) * -10.0f);
        g_MapRows = 0;
        g_MapColumns = 0;
        memset(radar->pixels, 0, sizeof(radar->pixels));
        u8 buffer[0x100];
        crt_sprintf((char*)buffer, "level/m%02d/map", g_StartLevel);
        radar->mapRes = Data_LoadResourceEx((char*)buffer, 0);
        radar->mapWidth = (u16)(radar->mapRes[0x13] << 8 | radar->mapRes[0x12]);
        radar->mapHeight = (u16)(radar->mapRes[0x17] << 8 | radar->mapRes[0x16]);
        radar->mapBits = radar->mapRes + (radar->mapRes[0xB] << 8 | radar->mapRes[0xA]);
        radar->originX = (f32)(((double)radar->mapWidth * -1.953125f
                                - (double)*(const f32*)(*g_LevelData + 0x40) * 10.0f) * -0.256f);
        radar->originZ = (f32)(((double)radar->mapHeight * -1.953125f
                                - (double)*(const f32*)(*g_LevelData + 0x44) * 10.0f) * -0.256f);
        radar->mapWidth = (u16)((radar->mapWidth + 0x1F) & 0xFFE0);
        // The bitmap is stored upside down.
        u32 half = radar->mapHeight >> 1;
        u32 stride = radar->mapWidth >> 3;
        for (u32 i = 0, at = 0; i < half; i++, at += stride) {
            hal_MemCopy(buffer, radar->mapBits + at, stride);
            hal_MemCopy(radar->mapBits + at, radar->mapBits + (radar->mapHeight - i - 1) * stride, stride);
            hal_MemCopy(radar->mapBits + (radar->mapHeight - i - 1) * stride, buffer, stride);
        }
        g_MarkerNear = 20.0f;
        g_MarkerFar = 70.0f;
    } else {
        f32 scale = hal_Rounded(g_HasTerrain ? 0.05f : 0.025f);
        radar->scaleZ = scale;
        radar->scaleX = scale;
        const u8* terrain = g_Terrain;
        radar->stepX = (f32)(1.0 / ((double)*(const f32*)(terrain + 0x1C) * 4.0f) * (1.0 / radar->scaleX));
        radar->stepZ = (f32)(1.0 / ((double)*(const f32*)(terrain + 0x24) * 4.0f) * (1.0 / radar->scaleZ));
        radar->originX = (f32)(1.0 / ((double)*(const f32*)(terrain + 0x1C) * 4.0f) * *(const f32*)(terrain + 0x10));
        radar->originZ = (f32)(1.0 / ((double)*(const f32*)(terrain + 0x24) * 4.0f) * *(const f32*)(terrain + 0x18));
        g_MapColumns = *(const u16*)terrain + 1;
        g_MapRows = *(const u16*)(terrain + 2) + 1;
        g_MarkerNear = 50.0f;
        g_MarkerFar = 150.0f;
    }
    if (g_StartLevel == 0x10)
        g_MarkerFar = (f32)((double)g_MarkerFar + g_MarkerFar);

    radar->material.flags = 1;
    memcpy(radar->material.name, "radar_disp", 11);
    radar->tex.mip[0] = radar->pixels;
    radar->tex.palette = g_RadarPalette;
    radar->tex.name = radar->material.name;
    radar->tex.mipCount = 1;
    radar->tex.height = 0x40;
    radar->tex.width = 0x40;
    radar->tex.flags = 0x3000000;
    radar->mapMaterial = hal_MaterialCreateAuto(&radar->material, &radar->tex, 0);
    radar->texture = gsys_malloc(0x1000, 0);
    radar->dirMaterial = Texture_LoadResource("ov/ov_rdir", NULL, 0);

    radar->node.children = NULL;
    radar->node.prev = NULL;
    radar->node.next = NULL;
    radar->node.data = &radar->nodeData;
    radar->nodeData.objects = &radar->obj;
    radar->obj.next = NULL;
    radar->obj.source = NULL;
    radar->obj.flags = 0x2770000;
    radar->obj.renderFlags = 0;
    radar->obj.lights = NULL;
    radar->obj.prims = &radar->mesh;
    radar->obj.verts = radar->verts;
    radar->obj.normals = NULL;
    radar->obj.numVerts = 0xB;
    hal_ClearObjectViewFlags(&radar->obj);
    radar->mesh.unk_04 = 0;
    radar->mesh.next = NULL;
    radar->mesh.polys = (u32*)radar->tris;
    radar->mesh.numPolys = 8;

    for (s32 i = 0; i < 16; i++) {
        RadarTri* t = &radar->tris[i];
        t->offsets = 0x90C8005;
        t->material = 0;
        t->flags = 0x86;
        t->vtx[0] = 10;
        t->vtx[1] = (u16)(i % 8);
        t->vtx[2] = (u16)((i + 1) % 8);
        t->uv[0][0] = 0x800;
        t->uv[0][1] = 0x1000;
        t->uv[1][0] = 0;
        t->uv[1][1] = 0;
        t->uv[2][0] = 0x1000;
        t->uv[2][1] = 0;
        if (i >= 8) {
            t->material = (u32)radar->mapMaterial << 16;
            t->rgba[0] = 0xFF;
            t->rgba[1] = 0xFF;
            t->rgba[2] = 0xFF;
            t->rgba[3] = 0xD2;
        } else {
            t->material = (u32)radar->dirMaterial << 16;
            t->rgba[0] = 0xFF;
            t->rgba[1] = 0x8F;
            t->rgba[2] = 0x20;
            t->rgba[3] = 0xFF;
        }
    }
    for (s32 i = 0; i < 8; i++) {
        long double angle = (long double)i * 0.7853981852531433 - 0.39269909262657166;
        radar->verts[i].x = (s16)(s32)(__builtin_sinl(angle) * 256.0f);
        radar->verts[i].y = (s16)(s32)(__builtin_cosl(angle) * -256.0f);
        radar->verts[i].z = 0;
    }
    radar->verts[10].x = 0;
    radar->verts[10].y = 0;
    radar->verts[10].z = 0;
    radar->unk_dec = 0;
    *node = &radar->node;
    *mtx = &radar->screenMtx;
    if (g_LevelHasRooms) {
        hal_MtxSetScale(&radar->screenMtx, 0.207308993f, 0.207308993f, 0.207308993f);
        hal_MtxAddTranslation(&radar->screenMtx, 0.825133979f, -0.541149974f, 1.2f);
    } else {
        hal_MtxSetScale(&radar->screenMtx, 0.109113999f, 0.109113999f, 0.109113999f);
        hal_MtxAddTranslation(&radar->screenMtx, 0.445037991f, -0.295491993f, 1.2f);
    }
    radar->numBlips = 0;
    radar->marker = -1;
    radar->fade = 2.0f;
    g_AlertOn = 0;
    g_AlertBlink = 0;
    g_AlertTime = 0.0f;
    return radar;
}
RE_HOOK(0x004CB8E0, Radar_Load);

// Scrolls the map toward the player, then draws the map, the pointer and the blips.
void __fastcall Radar_Update(Radar* radar)
{
    const ObjFrame* frame = *(const ObjFrame* P32*)(g_GameConfig + 0x6C);
    Radar_ClearBlips(radar);
    s32 x = (s32)((double)radar->scaleX * frame->pos.x) & ~1;
    s32 z = (s32)((double)radar->scaleZ * frame->pos.z) & ~1;
    if (x < radar->row) {
        if (g_LevelHasRooms)
            Radar_RoomRow(radar, radar->row - 32);
        else
            Radar_TerrainRow(radar, radar->row - 32);
        radar->row -= 2;
    } else if (x > radar->row) {
        if (g_LevelHasRooms)
            Radar_RoomRow(radar, radar->row + 32);
        else
            Radar_TerrainRow(radar, radar->row + 32);
        radar->row += 2;
    }
    if (z < radar->column) {
        if (g_LevelHasRooms)
            Radar_RoomColumn(radar, radar->column - 32);
        else
            Radar_TerrainColumn(radar, radar->column - 32);
        radar->column -= 2;
    } else if (z > radar->column) {
        if (g_LevelHasRooms)
            Radar_RoomColumn(radar, radar->column + 32);
        else
            Radar_TerrainColumn(radar, radar->column + 32);
        radar->column += 2;
    }
    f32 fx = frame->fwd.x, fz = frame->fwd.z;
    radar->obj.verts = radar->verts;
    radar->nodeData.local = radar->screenMtx;
    f32 alpha = g_RadarAlpha;
    f32 len = hal_Rounded(__builtin_sqrtl((long double)fz * fz + (long double)fx * fx));
    Radar_MapTerrain(radar, frame, (f32)((double)frame->fwd.x / len), (f32)((double)frame->fwd.z / len), alpha);
    Radar_UpdateMarker(radar, frame, &frame->fwd, alpha);
    Radar_DrawPointer(radar, (f32)((double)frame->fwd.x / len), (f32)((double)frame->fwd.z / len));
    Radar_CollectBlips(radar, frame);
    hal_MaterialReload(radar->mapMaterial, &radar->material, &radar->tex, 0);
}
RE_HOOK(0x004CC1C0, Radar_Update);

// ---- the map ----

// Two texels of the map from the height map: the high byte of each of two samples of a row, as shades.
u32 __fastcall Radar_SampleTerrain(const s8* heights, s32 x0, s32 x1, s32 z)
{
    s32 width = (s32)g_MapColumns;
    const s8* line;
    if (z < 0) {
        line = heights;
    } else {
        s32 rows = (s32)g_MapRows;
        if ((z >> 8) >= rows)
            line = heights + (rows - 1) * width;
        else
            line = heights + (z >> 8) * width;
    }
    s32 a = 0;
    if (x0 >= 0)
        a = (x0 >> 8) < width ? x0 >> 8 : width - 1;
    s32 b = 0;
    if (x1 >= 0)
        b = (x1 >> 8) < width ? x1 >> 8 : width - 1;
    u32 low = (u8) ~(u8)((u8)line[b] - 0x80);
    return (u32)((s32)((u32)(s32)line[a] << 8) - 0x7F01) ^ low;
}
RE_HOOK(0x004CC570, Radar_SampleTerrain);

static u8 ShadeTexels(u32 sample)
{
    sample &= 0xFFFF;
    return (u8)(g_HeightShades[sample >> 12] << 4 | g_HeightShades[(sample >> 4) & 0xF]);
}

// Draws the two-cell-wide strip of the image for map row `row` (along x), 64 cells around the centre.
void __fastcall Radar_TerrainRow(Radar* radar, s32 row)
{
    if (!g_HasTerrain)
        return;
    s32 x0 = (s32)(((double)row * radar->stepX + radar->originX) * 256.0f);
    s32 x1 = x0 - (s32)((double)radar->stepX * -256.0f);
    s32 i = radar->column - 32;
    s32 z = (s32)(((double)i * radar->stepZ + radar->originZ) * 256.0f);
    s32 zStep = (s32)((double)radar->stepZ * 256.0f);
    const s8* heights = *(const s8* P32 const*)(g_Terrain + 0x50);
    u8* out = radar->pixels + ((row >> 1) & 0x1F);
    for (s32 end = i + 64; i < end; i++) {
        u32 sample = Radar_SampleTerrain(heights, x0, x1, z);
        out[((i & 0x3F) << 6) / 2] = ShadeTexels(sample);
        z += zStep;
    }
}
RE_HOOK(0x004CC410, Radar_TerrainRow);

void __fastcall Radar_TerrainColumn(Radar* radar, s32 column)
{
    if (!g_HasTerrain)
        return;
    s32 first = radar->row - 32;
    s32 x = (s32)(((double)first * radar->stepX + radar->originX) * 256.0f);
    s32 z = (s32)(((double)column * radar->stepZ + radar->originZ) * 256.0f);
    s32 z1 = z - (s32)((double)radar->stepZ * -256.0f);
    s32 xStep = (s32)((double)radar->stepX * 256.0f);
    const s8* heights = *(const s8* P32 const*)(g_Terrain + 0x50);
    u8* out = radar->pixels + ((column & 0x3F) << 6) / 2;
    s32 i = first / 2;
    for (s32 end = i + 32; i < end; i++) {
        u32 sample = Radar_SampleTerrain(heights, x, x + xStep, z);
        out[i & 0x1F] = ShadeTexels(sample);
        sample = Radar_SampleTerrain(heights, x, x + xStep, z1);
        out[(i & 0x1F) + 0x20] = ShadeTexels(sample);
        x += xStep * 2;
    }
}
RE_HOOK(0x004CC860, Radar_TerrainColumn);

// In levels with rooms the map is a one bit picture: set pixels are drawn in shade 11.
void __fastcall Radar_RoomRow(Radar* radar, s32 row)
{
    s32 x0 = (s32)((((double)row * radar->stepX + radar->originX) * 256.0f + 512.0f) * 0.00390625f);
    s32 x1 = (s32)((((double)(row + 1) * radar->stepX + radar->originX) * 256.0f + 512.0f) * 0.00390625f);
    if (x0 < 0)
        x0 = 0;
    else if (x0 >= radar->mapWidth)
        x0 = radar->mapWidth - 1;
    if (x1 < 0)
        x1 = 0;
    else if (x1 >= radar->mapWidth)
        x1 = radar->mapWidth - 1;
    u8 mask0 = (u8)(0x80 >> (x0 & 7));
    u8 mask1 = (u8)(0x80 >> (x1 & 7));
    s32 i = radar->column - 32;
    s32 z = 0x80 - (s32)(((double)i * radar->stepZ + radar->originZ) * -256.0f);
    s32 zStep = (s32)((double)radar->stepZ * 256.0f);
    u8* out = radar->pixels + ((row >> 1) & 0x1F);
    for (s32 end = i + 64; i < end; i++) {
        s32 line = 0;
        if (z >= 0)
            line = (z >> 8) < radar->mapHeight ? z >> 8 : radar->mapHeight - 1;
        const u8* bits = radar->mapBits + (radar->mapWidth >> 3) * line;
        u8 left = bits[x0 >> 3], right = bits[x1 >> 3];
        out[((i & 0x3F) << 6) / 2] = (u8)((left & mask0 ? 0xB0 : 0) | (right & mask1 ? 0x0B : 0));
        z += zStep;
    }
}
RE_HOOK(0x004CC610, Radar_RoomRow);

// A line of the one bit map, clamped to it.
static const u8* RoomLine(const Radar* radar, s32 z)
{
    if (z < 0)
        return radar->mapBits;
    s32 line = (z >> 8) < radar->mapHeight ? z >> 8 : radar->mapHeight - 1;
    return radar->mapBits + (radar->mapWidth >> 3) * line;
}

void __fastcall Radar_RoomColumn(Radar* radar, s32 column)
{
    s32 first = radar->row - 32;
    s32 x0 = (s32)(((double)first * radar->stepX + radar->originX) * 256.0f + 512.0f);
    s32 x1 = x0 - (s32)((double)radar->stepX * -256.0f);
    s32 xStep = (s32)((double)radar->stepX * 512.0f);
    s32 z = 0x80 - (s32)(((double)column * radar->stepZ + radar->originZ) * -256.0f);
    const u8* line0 = RoomLine(radar, z);
    const u8* line1 = RoomLine(radar, z + (s32)((double)radar->stepZ * 256.0f));
    u8* out = radar->pixels + ((column & 0x3F) << 6) / 2;
    s32 i = first / 2;
    for (s32 end = i + 32; i < end; i++) {
        u8 top = 0, bottom = 0;
        if (x0 > 0 && (x0 >> 8) < radar->mapWidth) {
            u8 mask = (u8)(0x80 >> ((x0 >> 8) & 7));
            top = line0[x0 >> 11] & mask ? 0xB0 : 0;
            bottom = line1[x0 >> 11] & mask ? 0xB0 : 0;
        }
        if (x1 > 0 && (x1 >> 8) < radar->mapWidth) {
            u8 mask = (u8)(0x80 >> ((x1 >> 8) & 7));
            if (line0[x1 >> 11] & mask)
                top |= 0x0B;
            if (line1[x1 >> 11] & mask)
                bottom |= 0x0B;
        }
        out[i & 0x1F] = top;
        out[(i & 0x1F) + 0x20] = bottom;
        x0 += xStep;
        x1 += xStep;
    }
}
RE_HOOK(0x004CCA30, Radar_RoomColumn);

// The texture coordinates of the map fan: the player's place in the image and eight points around it, turned by the
// heading (dirX, dirZ).
void __fastcall Radar_MapTerrain(Radar* radar, const ObjFrame* frame, f32 dirX, f32 dirZ, f32 alpha)
{
    s16 u0 = (s16)((s32)fmodl((long double)radar->scaleX * frame->pos.x * 64.0f, 4096.0) + 0x1000);
    s16 v0 = (s16)((s32)fmodl((long double)radar->scaleZ * frame->pos.z * 64.0f, 4096.0) + 0x1000);
    long double s = __builtin_sinl(-0.39269909262657166L), c = __builtin_cosl(-0.39269909262657166L);
    s16 u = (s16)(u0 - (s32)((c * dirX + s * dirZ) * 0.45f * -4096.0f));
    s16 v = (s16)(v0 - (s32)((c * dirZ - s * dirX) * -0.45f * 4096.0f));
    u8 a = (u8)(s32)((double)alpha * 210.0f);
    for (s32 i = 1; i <= 8; i++) {
        RadarTri* t = &radar->tris[7 + i];
        t->uv[0][0] = u0;
        t->uv[0][1] = v0;
        t->uv[1][0] = u;
        t->uv[1][1] = v;
        long double angle = (long double)i * 0.7853981852531433 - 0.39269909262657166;
        f32 sine = hal_Rounded(__builtin_sinl(angle));
        c = __builtin_cosl(angle);
        u = (s16)(u0 - (s32)((c * dirX + (long double)sine * dirZ) * 0.45f * -4096.0f));
        v = (s16)(v0 - (s32)((c * dirZ - (long double)sine * dirX) * -0.45f * 4096.0f));
        t->uv[2][0] = u;
        t->uv[2][1] = v;
        t->rgba[3] = a;
    }
}
RE_HOOK(0x004CCCF0, Radar_MapTerrain);

// ---- blips ----

// Restores the texels under the blips, newest first.
void __fastcall Radar_ClearBlips(Radar* radar)
{
    for (s32 i = radar->numBlips - 1; i >= 0; i--) {
        const RadarBlip* b = &radar->blips[i];
        u32 ofs = b->ofs;
        radar->pixels[ofs] = b->saved[0];
        radar->pixels[(ofs + 1) & 0x7FF] = b->saved[1];
        radar->pixels[(ofs + 0x20) & 0x7FF] = b->saved[2];
        radar->pixels[(ofs + 0x21) & 0x7FF] = b->saved[3];
    }
    radar->numBlips = 0;
}
RE_HOOK(0x004CCED0, Radar_ClearBlips);

void __fastcall Radar_CollectBlips(Radar* radar, const ObjFrame* frame)
{
    long double x = (long double)frame->pos.x * radar->scaleX;
    s32 minX = (s32)(x - 28.8f), maxX = (s32)(x + 28.8f);
    long double z = (long double)frame->pos.z * radar->scaleZ;
    s32 minZ = (s32)(z - 28.8f), maxZ = (s32)(z + 28.8f);
    u8* pixels = radar->pixels;
    s32 count = 0;
    for (s32 pair = 0; g_HudIconKeys[pair] != 0xFF && count < 64; pair += 2) {
        u8 colour = g_HudIconKeys[pair + 1];
        u32 next;
        for (ObjId id = List_First(g_ObjLists[g_HudIconKeys[pair]], &next); id != 0xFFFF; id = List_Next(&next)) {
            GameObj* obj = Obj_Get(id);
            if (obj == NULL || obj->frame == NULL)
                continue;
            const ObjFrame* f = obj->frame;
            s32 ex = (s32)((long double)f->pos.x * radar->scaleX - 1.0f);
            s32 ez = (s32)((long double)f->pos.z * radar->scaleZ - 1.0f);
            if (ex <= minX || ex >= maxX || ez <= minZ || ez >= maxZ)
                continue;
            s32 at = ((ez & 0x3F) << 6) / 2 + ((ex >> 1) & 0x1F);
            u32 p = (u16)at;
            u8* below = &pixels[(p + 0x20) & 0x7FF];
            RadarBlip* b = &radar->blips[count];
            b->ofs = (u16)at;
            b->saved[0] = pixels[p];
            b->saved[1] = pixels[(p + 1) & 0x7FF];
            b->saved[2] = *below;
            b->saved[3] = pixels[(p + 0x21) & 0x7FF];
            u8 c = colour;
            u16 flags = obj->flags;
            if (flags & 0x100) {
                if (g_AlertOn == 0)
                    obj->flags = flags & 0xFEFF;
                if (g_AlertBlink != 0)
                    c = 0xF;
            }
            if (c == 0xE && !(flags & 0x100 && g_AlertBlink != 0)) {
                if (ex & 1)
                    pixels[p] = (u8)((pixels[p] & 0xFE) | 0xE);
                else
                    pixels[p] = (u8)((pixels[p] & 0xF) | 0xE0);
            } else if (!(ex & 1)) {
                u8 both = (u8)(c << 4 | c);
                pixels[p] = both;
                *below = both;
            } else {
                // Two texels right of the first byte, in two rows.
                pixels[p] = (u8)((pixels[p] & 0xF0) | c);
                u32 n = (at + 1) & 0x7FF;
                pixels[n] = (u8)((pixels[n] & 0xF) | (u8)(c << 4));
                n = (n + 0x1F) & 0x7FF;
                pixels[n] = (u8)((pixels[n] & 0xF0) | c);
                n = (n + 1) & 0x7FF;
                pixels[n] = (u8)((pixels[n] & 0xF) | (u8)(c << 4));
            }
            if (++count >= 64)
                break;
        }
        g_HudIcons[pair >> 1] = 0;
    }
    radar->numBlips = (u16)count;
}
RE_HOOK(0x004CCF70, Radar_CollectBlips);

// ---- the pointer ----

// A condition on a level flag (0x20000 and up) or on the state of an AI side. Returns -1 if value names none.
static s32 MarkerFlag(u32 value)
{
    if (value == 0 || (value & 0xFFFF) == 0xFFFF)
        return -1;
    s32 f = (value & 0xFFFF0000) == 0x20000 ? (s32)(value & 0x7F) : (s32)(value & 0x7F) + 0x80;
    if (f == 0)
        return -1;
    if (f > 0 && f < 0x80)
        return (g_LevelFlags[(f >> 5) & 3] & (1u << (f & 0x1F))) != 0;
    return Ai_IsTwo(f - 0x80) != 0;
}

// Whether value names a level counter.
static bool MarkerCounter(u32 value)
{
    return value != 0 && (value & 0xFFFF) != 0xFFFF && (value & 0xFFFF0000) == 0x30000 && (value & 0x7F) != 0;
}

// Picks the nearest marker whose conditions hold and aims the pointer at it. A marker record: +10 position, +2c the
// object it follows, +30 a flag that must be set, +34 a counter condition that must hold, +40 a flag that hides it,
// +44 a counter condition that hides it.
void __fastcall Radar_UpdateMarker(Radar* radar, const ObjFrame* frame, const HalVec3* forward, f32 alpha)
{
    (void)forward;
    s32 best = -1;
    f32 bestDist = 0.0f; // rounded
    u8 ok = 1;
    for (s32 i = 0; i < g_ListCount; i++) {
        u8* m = (u8*)(uintptr_t)g_List[i];
        ok = 1;
        if (MarkerFlag(*(u32*)(m + 0x30)) == 0)
            goto hidden;
        if (MarkerCounter(*(u32*)(m + 0x34))) {
            u32 op = *(u32*)(m + 0x38);
            s32 c = g_LevelCounters[*(u32*)(m + 0x34) & 0x7F], v = *(const s32*)(m + 0x3C);
            if (op <= 5) {
                switch (op) {
                case 0: ok = c == v; break;
                case 1: ok = c != v; break;
                case 2: ok = c < v; break;
                case 3: ok = c <= v; break;
                case 4: ok = c > v; break;
                default: ok = c >= v; break;
                }
                if (!ok)
                    goto hidden;
            }
        }
        if (MarkerFlag(*(u32*)(m + 0x40)) == 1 || !ok)
            goto hidden;
        if (MarkerCounter(*(u32*)(m + 0x44))) {
            u32 op = *(u32*)(m + 0x48);
            s32 c = g_LevelCounters[*(u32*)(m + 0x44) & 0x7F], v = *(const s32*)(m + 0x4C);
            switch (op) {
            case 0: ok = c != v; break;
            case 1: ok = c == v; break;
            case 2: ok = c >= v; break;
            case 3: ok = c > v; break;
            case 4: ok = c <= v; break;
            case 5: ok = c < v; break;
            }
        }
        if (!ok)
            goto hidden;
        u32 link = *(u32*)(m + 0x2C);
        if (link != 0 && (link & 0xFFFF) != 0xFFFF) {
            const u8* target = ((u8* P32*)*(u8* P32*)(g_Level + 0x54))[(s32)(link - 1)];
            u32 id = *(const u32*)(target + 0x38);
            const ObjFrame* f = id != 0xFFFF ? Obj_GetFrame(id) : NULL;
            *(HalVec3*)(m + 0x10) = f != NULL ? f->pos : *(const HalVec3*)(target + 0x10);
        }
        {
            long double dx = (long double)*(const f32*)(m + 0x10) - frame->pos.x;
            long double dz = (long double)*(const f32*)(m + 0x18) - frame->pos.z;
            long double d = dz * dz + dx * dx;
            if (best < 0 || d < bestDist) {
                bestDist = hal_Rounded(d);
                best = i;
            }
        }
        continue;
    hidden:
        if (i == radar->marker)
            radar->marker = -1;
    }

    // Another marker takes over if it is clearly nearer.
    bool change = radar->marker < 0;
    if (!change && best != radar->marker && best >= 0) {
        const u8* m = (const u8*)(uintptr_t)g_List[radar->marker];
        long double dx = (long double)*(const f32*)(m + 0x10) - frame->pos.x;
        long double dz = (long double)*(const f32*)(m + 0x18) - frame->pos.z;
        change = (dz * dz + dx * dx) * 1.5625f > bestDist;
    }
    if (change) {
        radar->marker = (s16)best;
        radar->fade = 0.0f;
    }

    if (radar->marker >= 0) {
        const u8* m = (const u8*)(uintptr_t)g_List[radar->marker];
        f32 dx = hal_Rounded((long double)*(const f32*)(m + 0x10) - frame->pos.x);
        long double dz = (long double)*(const f32*)(m + 0x18) - frame->pos.z;
        f32 dzf = hal_Rounded(dz);
        long double dist = __builtin_sqrtl(dz * dzf + (long double)dx * dx);
        if (dist > g_MarkerNear) {
            if (dist > g_MarkerFar)
                dist = g_MarkerFar;
            f32 k = hal_Rounded(1.0f - (dist - g_MarkerNear) / ((long double)g_MarkerFar - g_MarkerNear));
            radar->heading = (f32)(Math_Atan2(dx, dzf) * 57.29578f);
            radar->spread = (f32)((long double)k * 145.0f + 15.0f);
            radar->pointing = (f32)((1.0f - (long double)k) * alpha);
            return;
        }
    }
    radar->pointing = 0.0f;
}
RE_HOOK(0x004CD300, Radar_UpdateMarker);

// Vertex dst of the pointer: between ring points a and b.
static void RingPoint(RadarVtx* v, s32 dst, s32 a, s32 b, long double t)
{
    v[dst].x = (s16)((s16)(s32)((long double)(v[b].x - v[a].x) * t) + v[a].x);
    v[dst].y = (s16)((s16)(s32)((long double)(v[b].y - v[a].y) * t) + v[a].y);
    v[dst].z = (s16)((s16)(s32)((long double)(v[b].z - v[a].z) * t) + v[a].z);
}

// The arc of the ring from heading - spread to heading + spread, relative to the player's direction (dirX, dirZ), made
// of up to eight triangles (tris[7] downwards); the ends are cut at ring points 8 and 9. Orange, flashing blue-white
// three times while fade rises.
void __thiscall Radar_DrawPointer(Radar* radar, f32 dirX, f32 dirZ)
{
    s32 n = 0;
    RadarTri* t = &radar->tris[7];
    RadarVtx* v = radar->obj.verts;
    if (radar->pointing > 0.0f) {
        u8 rgba[4];
        if (radar->fade < 1.0f) {
            long double k = (__builtin_sinl((long double)radar->fade * 18.84955644607544 - 1.5707963705062866) + 1.0f)
                            * 0.5f;
            rgba[0] = 0xFF;
            rgba[1] = (u8)(0x8F - (u8)(s32)(k * -77.0f));
            rgba[2] = (u8)(0x20 - (u8)(s32)(k * -188.0f));
            long double a = (long double)radar->fade * 3.0f;
            rgba[3] = a < 1.0f ? (u8)(s32)(a * 255.0f) : 0xFF;
        } else {
            rgba[0] = 0xFF;
            rgba[1] = 0x8F;
            rgba[2] = 0x20;
            rgba[3] = 0xFF;
        }
        rgba[3] = (u8)(s32)((double)rgba[3] * radar->pointing);
        f32 facing;
        if (dirZ > 0.0f)
            facing = hal_Rounded(Math_Asin(dirX));
        else
            facing = hal_Rounded(3.1415927f - Math_Asin(dirX));
        f32 from = hal_Rounded(fmodl(((long double)radar->heading - radar->spread) * 0.017453292f + 12.566371f - facing,
                                     6.2831854820251465));
        long double toExact = fmodl(((long double)radar->spread + radar->heading) * 0.017453292f + 12.566371f - facing,
                                    6.2831854820251465);
        f32 to = hal_Rounded(toExact);
        if (toExact < from)
            to = hal_Rounded((long double)to + 6.2831855f);
        long double a = (long double)from * 1.2732395f;
        to = hal_Rounded((long double)to * 1.2732395f);
        f32 done = 0.0f;
        f32 span = hal_Rounded(to - a);
        while (a < to) {
            f32 frac = hal_Rounded((a + 0.5f) - (long double)(s32)(a + 0.5f));
            s32 seg = (s32)(a + 0.5f) % 8;
            s32 seg1 = (seg + 1) % 8;
            t->vtx[1] = (u16)seg;
            t->vtx[2] = (u16)seg1;
            if (n == 0) {
                RingPoint(v, 8, seg, seg1, frac);
                t->vtx[1] = 8;
            }
            t->uv[1][0] = (s16)(s32)((long double)done / span * 4096.0f);
            long double step = 1.0f - (long double)frac;
            long double sum = step + done;
            done = hal_Rounded(sum);
            if (sum > span)
                done = span;
            t->uv[2][0] = (s16)(s32)((long double)done / span * 4096.0f);
            a = step + a;
            if (a > to) {
                long double last = (long double)to + 0.5f;
                last = last - (s32)last;
                RingPoint(v, 9, seg, seg1, last);
                a = to;
                t->vtx[2] = 9;
            }
            memcpy(t->rgba, rgba, 4);
            t--;
            if (++n >= 8)
                break;
        }
    }
    radar->mesh.polys = (u32*)(t + 1);
    radar->mesh.numPolys = n + 8;
}
RE_HOOK(0x004CD8C0, Radar_DrawPointer);
