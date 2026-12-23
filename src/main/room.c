// Levels made of rooms joined by portals (levels 1, 15, 18 and 21): loading, building the objects of the rooms, and
// finding the rooms that are seen.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/hal_helper.h"
#include "main/room.h"
#include "main/texpool.h"
#include "dx_glue/screen_size.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

RE_VAR(0x00544914, RoomLevel* P32, g_LevelData);
RE_VAR_DEF(0x00544914, 4, RoomLevel* P32, g_LevelData);
#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_LevelResGroup   RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId    RE_GLOBAL(0x00543298, u32)
#define g_ScreenWidth     RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight    RE_GLOBAL(0x00542D2E, u16)
#define g_BorderTop       RE_GLOBAL(0x005215C4, u16)                // g_AppDescriptor +34
#define g_BorderBottom    RE_GLOBAL(0x005215C6, u16)
#define g_Unk_543419      RE_GLOBAL(0x00543419, u8)
RE_VAR(0x00543E20, u8* P32, g_StreamBuffer);
RE_VAR(0x0055B618, u8* P32, g_LightSet);
#define g_NumStreaming    RE_GLOBAL(0x0054698C, u16)
#define g_NoRoomColour    RE_ARRAY(0x00521BC0, u8)                  // [3]
#define g_MaterialSlots   RE_ARRAY(0x00604D02, u16)                 // texture handle of a material, stride 0x24 bytes
#define g_halTexRecords   RE_ARRAY(0x00594920, const u16* P32)
#define g_DrawCount       RE_GLOBAL(0x00532D6C, u8)
#define g_LastDrawCount   RE_GLOBAL(0x00532D6D, u8)

// Building a room
RE_VAR(0x00545D3C, u32* P32, g_BuildPolys0);   // of 0x4000 bytes
RE_VAR_DEF(0x00545D3C, 4, u32* P32, g_BuildPolys0);
RE_VAR(0x005477CC, u32* P32, g_BuildPolys1);   // 0x2000
RE_VAR_DEF(0x005477CC, 4, u32* P32, g_BuildPolys1);
RE_VAR(0x00546990, u32* P32, g_BuildSurfaces);
RE_VAR_DEF(0x00546990, 4, u32* P32, g_BuildSurfaces);
#define g_BuildPoint      RE_GLOBAL(0x00544910, u32)
RE_VAR(0x00545D70, s16* P32, g_BuildTexCoords);   // three for each point
RE_VAR_DEF(0x00545D70, 4, s16* P32, g_BuildTexCoords);
RE_VAR(0x005477E0, u16* P32, g_BuildPoints);
RE_VAR_DEF(0x005477E0, 4, u16* P32, g_BuildPoints);
#define g_BuildRoom       RE_GLOBAL(0x00545D80, u32)
#define g_RoomMaterials   RE_ARRAY(0x00546994, u16)                 // slots in the texture pool
#define g_MaxObjects      RE_GLOBAL(0x005477E4, u16)

// Finding the visible rooms
#define g_RoomCamera      RE_GLOBAL(0x00545D40, HalMatrix)
#define g_RoomView        RE_GLOBAL(0x00547798, HalMatrix)          // the inverse
RE_VAR(0x00545D74, const HalVec3* P32, g_CameraPos);
RE_VAR_DEF(0x00545D74, 4, const HalVec3* P32, g_CameraPos);
#define g_ProjScale       RE_GLOBAL(0x005477C8, f32)
#define g_ProjAspect      RE_GLOBAL(0x00544908, f32)
RE_VAR(0x0054490C, u16* P32, g_VisibleRooms);   // ends at 0xffff
RE_VAR_DEF(0x0054490C, 4, u16* P32, g_VisibleRooms);
#define g_MaxVisible      RE_GLOBAL(0x005477D8, u16)
RE_VAR(0x00545D7C, RoomRect* P32, g_RoomRects);   // in the same order
RE_VAR_DEF(0x00545D7C, 4, RoomRect* P32, g_RoomRects);
#define g_RoomRectIndex   RE_ARRAY(0x00544A18, u16)
#define g_RoomSeen        RE_ARRAY(0x00545C18, u32)                 // a bit for each room
#define g_WholeScreen     RE_GLOBAL(0x00523508, RoomRect)

// The rooms that are still to be visited; up to 64, in practice 32.
#define g_Open            RE_ARRAY(0x00545F8C, u32)                 // room << 16 | id
#define g_RoomOpenId      RE_ARRAY(0x0054608C, u8)                  // id + 1, 0 = not open
#define g_OpenUsed        RE_GLOBAL(0x005477D0, u64)                // the ids
#define g_OpenDist        RE_ARRAY(0x00544918, f32)                 // by id: distance squared
#define g_OpenRects       RE_ARRAY(0x00547198, RoomRect)
#define g_OpenPortals     RE_ARRAY(0x00545D88, u64)                 // the portals that face the camera
#define g_OpenKnown       RE_ARRAY(0x00547598, u64)                 // the ids whose order to this one is known
#define g_OpenBehind      RE_ARRAY(0x005477E8, u64)                 // the ids that have to be visited first

typedef struct RoomStart {
    ObjFrame frame;             // +00
    u8       unk_24[0x3c];
    u16* P32     surfaceVerts;      // +60 the first vertex of each surface
} RoomStart;                    // 0x64

RE_VAR(0x00545D38, RoomStart* P32, g_RoomStart);
RE_VAR_DEF(0x00545D38, 4, RoomStart* P32, g_RoomStart);
_Static_assert(sizeof(RoomStart) == 0x64, "RoomStart");

typedef long double fx;         // values the original keeps in a register

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* obj));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* obj));
RE_FUNC(0x0040D810, u32, __cdecl, hal_Get0x32000, (void));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x004E4A70, void, __cdecl, Unk_4E4A70_Reset, (void));
RE_FUNC(0x004E4250, HalLight*, __fastcall, LightSet_Collect, (u8* set, DrawView* views));
RE_FUNC(0x004E4650, u8, __fastcall, LightSet_ReachesRoom, (const RoomDef* room));
RE_FUNC(0x004E5020, void, __stdcall, Unk_4E5020, (f32 dt));

void __fastcall Room_GetColour(u16 room, u8* rgb)
{
    const u8* colour = g_NoRoomColour;
    if (g_LevelHasRooms && room < g_LevelData->header->numRooms)
        colour = g_LevelData->rooms[room].colour;
    rgb[0] = colour[0];
    rgb[1] = colour[1];
    rgb[2] = colour[2];
}
RE_HOOK(0x0043A950, Room_GetColour);

static void* LoadPart(u32 number, const char* format)
{
    char name[64];
    sprintf(name, format, number);
    return Data_LoadResourceEx(name, 0);
}

RoomCache* __fastcall RoomCache_Create(RoomLevel* level, u8 number, u32 unused);

void __fastcall Room_Load(u32 number)
{
    g_BuildPolys0 = (u32*)g_StreamBuffer;
    g_BuildPolys1 = (u32*)(g_StreamBuffer + 0x4000);
    g_BuildSurfaces = (u32*)(g_StreamBuffer + 0x6000);
    RoomLevel* level = gsys_malloc(sizeof(RoomLevel), 0);
    memset(level, 0, sizeof *level);
    g_MaxObjects = ROOM_OBJECTS;
    g_MaxVisible = 0x400;
    level->freeObjects = ROOM_OBJECTS;
    g_LevelData = level;
    level->header = LoadPart(number, "level/m%02d/wrld");
    fx scale = 120.0L / level->header->unk_3c;
    level->unk_1310 = hal_Rounded(scale < 1.0f ? 1.0L : scale > 8.0f ? 8.0L : scale);
    level->unk_20 = gsys_malloc(level->header->unk_16 * 10, 0);

    TexDesc* textures = LoadPart(number, "level/m%02d/tmat");
    u16* material = g_RoomMaterials;
    for (const TexDesc* desc = textures; desc->id != 0; desc = TexDesc_Next(desc))
        *material++ = TexPool_Get(desc);
    gsys_free(textures);
    level->verts = LoadPart(number, "level/m%02d/vert");
    level->normals = LoadPart(number, "level/m%02d/norm");
    level->surfaces = LoadPart(number, "level/m%02d/esrf");
    level->rooms = LoadPart(number, "level/m%02d/sect");
    level->portals = LoadPart(number, "level/m%02d/port");
    level->portalList = LoadPart(number, "level/m%02d/plst");
    memset(&level->data, 0, sizeof level->data);
    hal_MtxIdentity(&level->data.local);

    level->objects = gsys_malloc(g_MaxObjects * sizeof(HalObject), 0);
    memset(level->objects, 0, g_MaxObjects * sizeof(HalObject));
    g_RoomRects = gsys_malloc(g_MaxVisible * sizeof(RoomRect), 0);
    memset(g_RoomRects, 0, g_MaxVisible * sizeof(RoomRect));
    g_VisibleRooms = gsys_malloc(g_MaxVisible * 2, 0);
    memset(g_VisibleRooms, 0xff, g_MaxVisible * 2);
    memset(level->roomObject, 0xff, sizeof level->roomObject);
    level->normalDist = gsys_malloc(level->header->numNormals * 2, 0);
    memset(level->normalDist, 0, level->header->numNormals * 2);
    level->unk_74 = gsys_malloc(g_MaxVisible * 8, 0);
    level->pvs = PvsCache_Create(level, number, 20);
    level->node.data = &level->data;
    level->unk_78 = 0;
    level->light[0] = level->light[1] = level->light[2] = 0xff;
    level->brightness = 0xff;
    if (g_StartLevel == 21)
        level->light[0] = level->light[1] = level->light[2] = 0x7f;
    g_LevelData = level;
    RoomCache_Create(level, number, 3);
    PointCache_Create(0x4000);
    Unk_4E4A70_Reset();
    memset(g_LevelData->roomVerts, 0, sizeof g_LevelData->roomVerts);
    memset(g_LevelData->roomRemap, 0, 0x1200);
    memset(g_LevelData->roomNumVerts, 0, sizeof g_LevelData->roomNumVerts);
}
RE_HOOK(0x0043A9C0, Room_Load);

void __fastcall Room_Init(const ObjFrame* frame);
void __fastcall RoomCache_SetRoom(RoomCache* cache, u16 room);

void __fastcall Room_SetStart(const ObjFrame* frame)
{
    Room_Init(frame);
    if (g_LevelData->currentRoom != NO_ROOM)
        RoomCache_SetRoom(g_LevelData->cache, g_LevelData->currentRoom);
}
RE_HOOK(0x0043AE90, Room_SetStart);

void __fastcall RoomCache_Unload(RoomLevel* level)
{
    RoomCache* cache = level->cache;
    gsys_UnloadResource(g_GameThreadId, cache->pointsRes);
    gsys_UnloadResource(g_GameThreadId, cache->surfaceRes);
}
RE_HOOK(0x0043BE20, RoomCache_Unload);

// Only closes the files; the memory goes with the level's.
void __cdecl Room_Free(void)
{
    RoomCache_Unload(g_LevelData);
    PvsCache_Unload(g_LevelData->pvs);
}
RE_HOOK(0x0043AED0, Room_Free);

RoomCache* __fastcall RoomCache_Create(RoomLevel* level, u8 number, u32 unused)
{
    (void)unused;
    char name[64];
    RoomCache* cache = gsys_malloc(sizeof(RoomCache), 0);
    memset(cache, 0, sizeof *cache);
    level->cache = cache;
    cache->rowSize = (level->header->numRooms + 7) >> 3;
    sprintf(name, "level/m%02d/pnts", number);
    cache->pointsRes = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    sprintf(name, "level/m%02d/gsrf", number);
    cache->surfaceRes = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    cache->unk_1448 = 0;
    return cache;
}
RE_HOOK(0x0043B280, RoomCache_Create);

void __fastcall Room_Build(RoomLevel* level, u16 room);

// Builds all rooms that can be seen from this one.
void __fastcall RoomCache_SetRoom(RoomCache* cache, u16 room)
{
    const u8* visible = PvsCache_Get(g_LevelData, g_LevelData->pvs, room);
    hal_MemCopy(cache->visible, visible, cache->rowSize);
    hal_MemCopy(cache->built, visible, cache->rowSize);
    cache->unk_1454 = 0;
    for (s32 i = 0; i < g_LevelData->header->numRooms; i++)
        if (cache->visible[i >> 3] & (1 << (i & 7)))
            Room_Build(g_LevelData, i);
}
RE_HOOK(0x0043B390, RoomCache_SetRoom);

// Quirk: nobody checks that there is a free object.
u16 __fastcall RoomLevel_AllocObject(RoomLevel* level)
{
    u32 i = 0, word = 0;
    for (; i < g_MaxObjects; i++) {
        if ((i & 31) == 0) {
            word = level->usedObjects[i >> 5];
            if (word == 0xffffffff) {
                i += 31;
                continue;
            }
        }
        if ((word & (1u << (i & 31))) == 0)
            break;
    }
    level->usedObjects[i >> 5] |= 1u << (i & 31);
    level->freeObjects--;
    return i;
}
RE_HOOK(0x0043BAE0, RoomLevel_AllocObject);

static void FreeObject(RoomLevel* level, u32 object)
{
    u32 bit = 1u << (object & 31);
    object = (object & 0xffff) >> 5;
    if (level->usedObjects[object] & bit) {
        level->usedObjects[object] ^= bit;
        level->freeObjects++;
    }
}

// Appends a surface of g_BuildRoom as a polygon. Bits 0-10 of the surface: material, 0x7ff = none; 13-18: vertices.
void __fastcall Room_BuildPoly(RoomLevel* level, u32* P32* out, u32 surface, u32* count, u8* transparent, u8* unused)
{
    (void)unused;
    u32 n = (surface >> 13) & 0x3f;
    u32 material = surface & 0x7ff;
    f32 scaleU = 0.0f, scaleV = 0.0f;       // Quirk: not set without a material
    if (material == 0x7ff) {
        material = 0;
    } else {
        u16 slot = g_RoomMaterials[material];
        if (TexPool_IsTransparent(slot))
            *transparent = 1;
        material = TexPool_GetMaterial(slot);
        const u16* texture = g_halTexRecords[g_MaterialSlots[material * 18]];
        scaleU = hal_Rounded(64.0L / texture[3]);
        scaleV = hal_Rounded(64.0L / texture[4]);
    }
    // after the header: colours, vertex indices, texture coordinates; all offsets in words
    u32 indexAt = n + 3;
    u32 coordAt = ((n + 1) >> 1) + indexAt;
    u32 size = coordAt + n;
    u32* poly = *out;
    poly[0] = 0x1854;
    poly[1] = (size << 6 | indexAt) << 18 | coordAt | 0x3000;
    poly[2] = material << 16 | (n + 0xfffffe) << 8;
    if (surface & 0x1000)
        poly[0] = 0x18d4;
    if (surface & 0x800)
        poly[0] |= 2;
    u8* colour = (u8*)(poly + 3);
    u16* index = (u16*)(poly + indexAt);
    s16* coord = (s16*)(poly + coordAt);
    for (; n > 0; n--) {
        const s16* source = &g_BuildTexCoords[g_BuildPoint * 3];
        *index++ = level->roomRemap[g_BuildRoom][g_BuildPoint];
        coord[0] = (s32)((fx)source[0] * scaleU);
        coord[1] = (s32)((fx)source[1] * scaleV);
        u32 light = (u16)source[2];
        colour[0] = light >> 8 | 7;
        colour[1] = light >> 3 | 3;
        colour[2] = light << 3 | 3;
        colour[3] = 0xff;
        coord += 2;
        colour += 4;
        g_BuildPoint++;
    }
    *out += size;
    ++*count;
}
RE_HOOK(0x0043BB80, Room_BuildPoly);

// Makes the objects of a room: one for the surfaces without bit 11, and one for those with.
void __fastcall Room_Build(RoomLevel* level, u16 room)
{
    RoomDef* def = &level->rooms[room];
    u32 numPoints = def->numPoints & 0x1fff;
    if (numPoints == 0 || def->numSurfaces == 0) {
        level->roomObject[room] = 0xffff;
        return;
    }
#ifdef RE_FIXES
    if (level->freeObjects < 2) {       // the room stays invisible until others are given up
        level->roomObject[room] = 0xffff;
        return;
    }
#endif
    HalMesh meshes[2];
    memset(meshes, 0, sizeof meshes);
    u32 ids[2];
    for (s32 k = 0; k < 2; k++)
        ids[k] = RoomLevel_AllocObject(level);
    g_BuildPoint = 0;
    g_BuildTexCoords = gsys_malloc(numPoints * 6 + numPoints * 2 + 16, 0);
    g_BuildPoints = (u16*)(((u32)g_BuildTexCoords + numPoints * 6 + 15) & ~15u);
    u32 first = def->points | (u32)(def->numPoints & 0x8000) << 1;
    gsys_GetData(g_GameThreadId, NULL, level->cache->pointsRes, first * 2, numPoints * 2, g_BuildPoints);
    gsys_GetData(g_GameThreadId, NULL, level->cache->pointsRes, (level->header->texCoords + first * 3) * 2, numPoints * 6,
                 g_BuildTexCoords);
    gsys_GetData(g_GameThreadId, NULL, level->cache->surfaceRes, def->firstSurface * 4, def->numSurfaces * 4, g_BuildSurfaces);

    HalObject* P32 objects[2];
    for (s32 k = 0; k < 2; k++) {
        HalObject* obj = objects[k] = &level->objects[ids[k]];
        obj->normals = NULL;
        obj->prims = &meshes[k];
        if (g_LevelData->roomNumVerts[room] == 0) {
            g_LevelData->roomVerts[room] = gsys_malloc(numPoints * 8, 0);
            g_LevelData->roomRemap[room] = gsys_malloc(numPoints * 2, 0);
            s32 count = 0;
            for (u32 i = 0; i < numPoints; i++) {
                const s16* v = g_LevelData->verts[(g_BuildPoints[i] & 0x7fff) + def->firstVert];
                s16 (*verts)[4] = g_LevelData->roomVerts[room];
                s32 j = 0;
                while (j < count && (verts[j][0] != v[0] || verts[j][1] != v[1] || verts[j][2] != v[2]))
                    j++;
                if (j == count) {
                    verts[count][0] = v[0];
                    verts[count][1] = v[1];
                    verts[count][2] = v[2];
                    count++;
                }
                g_LevelData->roomRemap[room][i] = j;
            }
            g_LevelData->roomNumVerts[room] = count;
        }
        obj->verts = g_LevelData->roomVerts[room];
        obj->numVerts = g_LevelData->roomNumVerts[room];
        obj->flags = 8;
        g_BuildRoom = room;
        if (g_Unk_543419)
            obj->flags |= 0x30000000;
        obj->renderFlags = 5;
    }

    u32* P32 out[2] = { g_BuildPolys0, g_BuildPolys1 };
    u32 counts[2] = { 0, 0 };
    u8 unused = 0, transparent = 0;
    for (u32 i = 0; i < def->numSurfaces; i++) {
        u32 surface = g_BuildSurfaces[i];
        u32 k = (surface >> 11) & 1;
        Room_BuildPoly(level, &out[k], surface, &counts[k], &transparent, &unused);
    }
    for (s32 k = 0; k < 2; k++) {
        if (counts[k] == 0) {
            FreeObject(level, ids[k]);
            continue;
        }
        meshes[k].polys = k ? g_BuildPolys1 : g_BuildPolys0;
        meshes[k].numPolys = counts[k];
        if (transparent) {
            objects[k]->renderFlags |= 0x200;
            def->flags |= ROOMF_LIT;
        }
        Nop_439BA0();
        hal_ClearObjectViewFlags(objects[k]);
        hal_CompileObject(objects[k]);
        Nop_439BC0();
    }
    // "source" of the first object is the second one here
    if (counts[0] == 0 && counts[1] == 0) {
        level->roomObject[room] = 0xffff;
    } else {
        u32 id = counts[0] != 0 ? ids[0] : ids[1];
        level->roomObject[room] = id;
        level->objects[id].source = (HalObject*)(counts[0] != 0 && counts[1] != 0 ? ids[1] : 0xffff);
    }
    gsys_free(g_BuildTexCoords);
}
RE_HOOK(0x0043B460, Room_Build);

// Empty in the released game.
void __cdecl Room_StreamStep(void) {}
RE_HOOK(0x0043BE60, Room_StreamStep);

// Whether the position, in the units of the rooms, is in the room.
u8 __fastcall Room_Contains(const HalVec3* pos, u32 room)
{
    const RoomLevel* level = g_LevelData;
    const RoomDef* def = &level->rooms[room & 0xffff];
    s32 x = (s16)(s32)((fx)pos->x * 256.0f);
    s32 y = (s16)(s32)((fx)pos->y * 256.0f);
    s32 z = (s16)(s32)((fx)pos->z * 256.0f);
    s32 dx = def->centre[0] - x, dy = def->centre[1] - y, dz = def->centre[2] - z;
    if (dz * dz + dy * dy + dx * dx > def->radius * def->radius)
        return 0;
    if (def->firstPortal != 0xffff) {
        const u32* list = &level->portalList[def->firstPortal];
        u32 entry;
        do {
            entry = *list++;
            const RoomPortal* portal = (const RoomPortal*)&level->portals[entry & 0xffff];
            const s16* n = level->normals[portal->normal];
            const s16* v = level->verts[portal->verts[0]];
            u8 outside = (v[2] - z) * n[2] + (v[1] - y) * n[1] + (v[0] - x) * n[0] >= 0;
            if (entry & PLST_FLIP)
                outside = !outside;
            if (outside)
                return 0;
        } while ((entry & PLST_LAST) == 0);
    }
    u32 end = def->firstSurface + def->numSurfaces;
    for (u32 i = def->firstSurface; i < end; i++) {
        const s16* n = level->normals[level->surfaces[i].normal & 0x3fff];
        const s16* v = level->verts[g_RoomStart->surfaceVerts[i]];
        fx rx = pos->x - (fx)v[0] * 0.00390625f;
        fx ry = pos->y - (fx)v[1] * 0.00390625f;
        fx rz = pos->z - (fx)v[2] * 0.00390625f;
        fx d = 6.1035156e-05f / sqrtl(rz * rz + ry * ry + rx * rx) * (n[2] * rz + n[1] * ry + n[0] * rx);
        if (!(d >= -0.002f) || d > 1.002f)
            return 0;
    }
    return 1;
}
RE_HOOK(0x0043C9B0, Room_Contains);

// The room of a position in the units of the rooms. room is tried first, and returned if there is none.
s16 __fastcall Room_Find(const HalVec3* pos, u16 room)
{
    if (room != NO_ROOM && Room_Contains(pos, room))
        return room;
    for (u32 i = 0; i < g_LevelData->header->numRooms; i++)
        if (Room_Contains(pos, i))
            return i;
    return room;
}
RE_HOOK(0x0043C930, Room_Find);

void __fastcall Room_Init(const ObjFrame* frame)
{
    RoomStart* start = g_RoomStart = gsys_malloc(sizeof(RoomStart), 0);
    memset(start, 0, sizeof *start);
    g_RoomStart->surfaceVerts = gsys_malloc(g_LevelData->header->numSurfaces * 2, 0);
    for (u32 i = 0; i < g_LevelData->header->numSurfaces; i++)
        g_RoomStart->surfaceVerts[i] = *RoomSurface_GetPoints(&g_LevelData->surfaces[i]) & 0x7fff;
    start = g_RoomStart;
    start->frame.pos = frame->pos;
    start->frame.fwd.x = 0.0f;
    start->frame.fwd.y = 1.0f;
    start->frame.fwd.z = 0.0f;
    start->frame.up.x = 0.0f;
    start->frame.up.y = 0.0f;
    start->frame.up.z = 1.0f;
    start->frame.pos.z = hal_Rounded((fx)start->frame.pos.z + 0.2f);
    Frame_Orthonormalize(&start->frame);
    g_LevelData->currentRoom = Room_Find(&frame->pos, NO_ROOM);
}
RE_HOOK(0x0043CD00, Room_Init);

static void ToRoomPos(HalVec3* out, const HalVec3* pos)
{
    const HalVec3* origin = &g_LevelData->header->origin;
    out->x = hal_Rounded((fx)pos->x * 0.1f + origin->x);
    out->y = hal_Rounded((fx)pos->z * 0.1f + origin->y);
    out->z = hal_Rounded(origin->z - (fx)pos->y * 0.1f);
}

// Whether a sphere is in the area of the screen that its room is seen in. Without pos the centre of the model is taken.
u8 __fastcall Room_InstVisible(ModelInst* inst, const HalVec3* pos, f32 radius)
{
    HalVec3 p, v;
    if (pos == NULL) {
        hal_MtxTransformPoint(&inst->nodes[0].draw.local, &inst->def->sphereCentre, &v);
        pos = &v;
    }
    ToRoomPos(&p, pos);
    if (inst->unk_0e == NO_ROOM)
        inst->unk_0e = Room_Find(&p, NO_ROOM);
    u32 room = inst->unk_0e;
    const RoomRect* rect = &g_WholeScreen;
    if (room != NO_ROOM) {
        if ((g_RoomSeen[room >> 5] & (1u << (room & 31))) == 0)
            return 0;
        rect = &g_RoomRects[g_RoomRectIndex[room]];
    }
    hal_MtxTransformPoint(&g_RoomView, &p, &v);
    fx r = hal_Rounded((fx)radius * 0.1f);
    if (!(v.z + r > 0.0f))
        return 0;
    fx scale = v.z == 0.0f ? (fx)100000.0f : (fx)g_ProjScale / v.z;
    r = hal_Rounded(scale * r);
    fx y = scale * v.y;
    if (y + r < rect->minY || y - r > rect->maxY)
        return 0;
    fx x = scale * g_ProjAspect * v.x;
    if (x + r < rect->minX || x - r > rect->maxX)
        return 0;
    return 1;
}
RE_HOOK(0x0043CE20, Room_InstVisible);

// The same for something that moves: looks for its room every time. Without pos the position of the model is taken.
u8 __fastcall Room_InstVisibleMoving(u32 unused, ModelInst* inst, const HalVec3* pos, f32 radius)
{
    (void)unused;
    HalVec3 p, v;
    ToRoomPos(&p, pos != NULL ? pos : &inst->nodes[0].draw.local.t);
    u32 room = (u16)Room_Find(&p, inst->unk_0e);
    if (room == NO_ROOM)
        return 0;
    inst->unk_0e = room;
    if ((g_RoomSeen[room >> 5] & (1u << (room & 31))) == 0)
        return 0;
    hal_MtxTransformPoint(&g_RoomView, &p, &v);
    if (!((fx)v.z + radius > 0.0f))             // Quirk: not in the units of the rooms
        return 0;
    const RoomRect* rect = &g_RoomRects[g_RoomRectIndex[room]];
    fx scale = (fx)g_ProjScale / v.z;
    fx r = hal_Rounded(scale * radius * 0.1f);
    scale = hal_Rounded(scale);
    fx y = v.y * scale;
    if (y + r < rect->minY || y - r > rect->maxY)
        return 0;
    fx x = (fx)g_ProjAspect * v.x * scale;
    if (x + r < rect->minX || x - r > rect->maxX)
        return 0;
    return 1;
}
RE_HOOK(0x0043D040, Room_InstVisibleMoving);

// A frame of the world as a matrix in the units of the rooms, which have y and z swapped and z up.
void __fastcall Room_FrameToMatrix(HalMatrix* out, const ObjFrame* f, f32 scale)
{
    const HalVec3* origin = &g_LevelData->header->origin;
    out->m[0] = hal_Rounded(((fx)f->fwd.z * f->up.y - (fx)f->fwd.y * f->up.z) * scale);
    out->m[3] = hal_Rounded(((fx)f->up.x * f->fwd.y - (fx)f->up.y * f->fwd.x) * scale);
    out->m[6] = hal_Rounded(((fx)f->up.x * f->fwd.z - (fx)f->up.z * f->fwd.x) * scale);
    out->m[1] = hal_Rounded((fx)scale * f->up.x);
    out->m[4] = hal_Rounded((fx)scale * f->up.z);
    out->m[7] = hal_Rounded(-((fx)scale * f->up.y));
    out->m[2] = hal_Rounded((fx)scale * f->fwd.x);
    out->m[5] = hal_Rounded((fx)scale * f->fwd.z);
    out->m[8] = hal_Rounded(-((fx)scale * f->fwd.y));
    out->t.x = hal_Rounded((fx)f->pos.x * 0.1f + origin->x);
    out->t.y = hal_Rounded((fx)f->pos.z * 0.1f + origin->y);
    out->t.z = hal_Rounded(origin->z - (fx)f->pos.y * 0.1f);
}
RE_HOOK(0x0043E110, Room_FrameToMatrix);

// Frees the objects of some rooms that cannot be seen from this one and were not drawn for a while.
void __fastcall RoomCache_Purge(RoomLevel* level, u16 room)
{
    RoomCache* cache = level->cache;
    if (room != level->currentRoom)
        hal_MemCopy(cache->visible, PvsCache_Get(level, level->pvs, room), cache->rowSize);
    Nop_439BA0();
    u8 force = hal_Get0x32000() < 0x25800 || level->freeObjects < 8 || RE_GLOBAL(0x005448E0, u16) < 20;
    for (s32 i = 0; i < 0x80; i++) {
        s32 n = cache->cursor + i;
        u8* built = &cache->built[n >> 3];
        if ((i & 7) == 0 && (*built == 0 || cache->visible[n >> 3] == 0xff)) {
            i += 7;
            continue;
        }
        u8 bit = 1 << (n & 7);
        if ((cache->visible[n >> 3] & bit) || (*built & bit) == 0)
            continue;
        if (cache->clock - cache->lastDrawn[n] <= 300 && !force)
            continue;
        u32 first = level->roomObject[n];
        if (first != 0xffff) {
            u32 second = (u32)level->objects[first].source;
            hal_UncacheObject(&level->objects[first]);
            if (second != 0xffff)
                hal_UncacheObject(&level->objects[second]);
            level->roomObject[n] = 0xffff;
            FreeObject(level, first);
            if (second != 0xffff)
                FreeObject(level, second);
        }
        *built &= ~bit;
    }
    Nop_439BC0();
    cache->cursor += 0x80;
    if (cache->cursor >= (s16)level->header->numRooms)
        cache->cursor = 0;
    if (++cache->clock == 0)
        memset(cache->lastDrawn, 0, level->header->numRooms * 2);
}
RE_HOOK(0x0043E220, RoomCache_Purge);

static void Extend(RoomRect* rect, fx x, fx y)
{
    if (x < rect->minX)
        rect->minX = hal_Rounded(x);
    if (x > rect->maxX)
        rect->maxX = hal_Rounded(x);
    if (y < rect->minY)
        rect->minY = hal_Rounded(y);
    if (y > rect->maxY)
        rect->maxY = hal_Rounded(y);
}

#ifdef RE_FIXES
// The point where an edge from a to b crosses the plane just in front of the camera.
static void ExtendByCrossing(RoomRect* rect, const HalVec3* a, const HalVec3* b)
{
    const fx zNear = 1e-05f;
    fx t = (zNear - a->z) / ((fx)b->z - a->z);
    fx scale = (fx)g_ProjScale / zNear;
    Extend(rect, hal_Rounded((((fx)b->x - a->x) * t + a->x) * g_ProjAspect * scale),
           (((fx)b->y - a->y) * t + a->y) * scale);
}
#endif
// The area of the screen that a portal covers. Returns 0 if it is not on the screen.
u8 __fastcall Portal_Project(u32 unused, const HalMatrix* view, const RoomPortal* portal, RoomRect* out)
{
    (void)unused;
    RoomRect rect = { 1.0f, -1.0f, 1.0f, -1.0f };
    s32 firstInFront = 0, lastInFront = 0;
#ifdef RE_FIXES
    HalVec3 firstPoint = { 0.0f, 0.0f, 0.0f }, lastPoint = { 0.0f, 0.0f, 0.0f };
#endif
    const u16* vert = portal->verts;
    u16 index;
    do {
        index = *vert;
        const s16* source = g_LevelData->verts[index & 0x7fff];
        HalVec3 p, v;
        p.x = source[0] * 0.00390625f;
        p.y = source[1] * 0.00390625f;
        p.z = source[2] * 0.00390625f;
        hal_MtxTransformPoint(view, &p, &v);
        s32 inFront = v.z > 1e-05f;
        if (inFront) {
            fx scale = (fx)g_ProjScale / v.z;
            Extend(&rect, hal_Rounded((fx)g_ProjAspect * v.x * scale), scale * v.y);
        }
        // Quirk: where an edge crosses the plane of the camera, the original forgets to set x and y before it clips the
        // edge, and takes what is on the stack: mostly small integers and pointers, which are almost 0 as a float. So the
        // clipped point is in the middle of the screen. This takes 0.
#ifdef RE_FIXES
        if (vert == portal->verts) {
            firstInFront = inFront;
            firstPoint = v;
        } else if (inFront != lastInFront) {
            ExtendByCrossing(&rect, &lastPoint, &v);
        }
        lastPoint = v;
#else
        if (vert == portal->verts)
            firstInFront = inFront;
        else if (inFront != lastInFront)
            Extend(&rect, 0.0f, 0.0f);
#endif
        lastInFront = inFront;
        vert++;
    } while ((index & 0x8000) == 0);
#ifdef RE_FIXES
    if (firstInFront != lastInFront)
        ExtendByCrossing(&rect, &lastPoint, &firstPoint);
#else
    if (firstInFront != lastInFront)
        Extend(&rect, 0.0f, 0.0f);
#endif
    if (!(rect.maxY > -1.0f) || !(rect.minY < 1.0f) || !(rect.maxX > -1.0f) || !(rect.minX < 1.0f))
        return 0;
    *out = rect;
    return 1;
}
RE_HOOK(0x0043E4F0, Portal_Project);

// The mask of an id, made with a 32 bit shift. Quirk: that leaves 31 ids of the 64, and id 31 also takes all higher ones.
static u64 IdMask(s32 id)
{
#ifdef RE_FIXES
    return 1ull << (id & 63);
#else
    return (s64)(s32)(1u << (id & 31));
#endif
}

// Returns -1 if all are used.
s32 __cdecl Open_AllocId(void)
{
    for (s32 id = 0; id < 64; id++) {
        if ((g_OpenUsed & IdMask(id)) == 0) {
            g_OpenUsed |= IdMask(id);
            return id;
        }
    }
    return -1;
}
RE_HOOK(0x0043E880, Open_AllocId);

// Returns 1 if none is left. id 64: only asks.
s32 __fastcall Open_FreeId(s32 id)
{
    if (id != 64) {
#ifdef RE_FIXES
        u64 mask = ~IdMask(id);
#else
        u64 mask = (s64)(s32)~(1u << (id & 31));
#endif
        g_OpenUsed &= mask;
        if (g_OpenUsed == 0)
            return 1;
        for (s32 i = 0; i < 64; i++) {
            if (g_OpenUsed & (1ull << i)) {
                g_OpenBehind[i] &= mask;
                g_OpenKnown[i] &= mask;
            }
        }
    }
    return g_OpenUsed == 0;
}
RE_HOOK(0x0043E8F0, Open_FreeId);

// Notes the order of the open room "id" and the others, as seen through a portal from it to "other": with the portal in
// front the other room comes later. For all other rooms the distances give a guess.
void __fastcall Open_SortByPortal(u32 other, u32 room, u32 count, u32 id, u32 front)
{
    u64 bit = 1ull << id;
    for (u32 i = 0; i < count; i++) {
        u32 r = g_Open[i] >> 16;
        u32 v = g_Open[i] & 0x3f;
        if (r == room)
            continue;
        u64 mask = IdMask(v);
        if (r != other) {
            if (g_OpenDist[id] < g_OpenDist[v]) {
                if ((g_OpenKnown[v] & bit) == 0)
                    g_OpenBehind[v] |= bit;
                if ((g_OpenKnown[id] & mask) == 0)
                    g_OpenBehind[id] &= ~mask;
            } else {
                if ((g_OpenKnown[id] & mask) == 0)
                    g_OpenBehind[id] |= mask;
                if ((g_OpenKnown[v] & bit) == 0)
                    g_OpenBehind[v] &= ~bit;
            }
            continue;
        }
        g_OpenKnown[id] |= mask;
        g_OpenKnown[v] |= bit;
        if ((u8)front) {
            g_OpenBehind[id] &= ~mask;
            g_OpenBehind[v] |= bit;
            u64 known = ~g_OpenBehind[v] & ~g_OpenKnown[id] & g_OpenKnown[v];
            g_OpenBehind[id] &= ~known;
            g_OpenKnown[id] |= known;
        } else {
            g_OpenBehind[id] |= mask;
            g_OpenBehind[v] &= ~bit;
            u64 known = ~g_OpenKnown[id] & g_OpenBehind[v] & g_OpenKnown[v];
            g_OpenBehind[id] |= known;
            g_OpenKnown[id] |= known;
        }
    }
}
RE_HOOK(0x0043EC10, Open_SortByPortal);

// Finds the portals of a newly opened room that face the camera, and its order to the other open rooms.
void __fastcall Open_AddPortals(RoomLevel* level, u32 firstPortal, const u8* visible, u32 room, u32 count, u32 id)
{
    u64 bit = 1, facing = 0;
    const u32* list = &level->portalList[firstPortal];
    u32 entry;
    do {
        entry = *list++;
        u32 other = (entry >> 16) & 0xfff;
        u8 front = 0;
        if (visible[other >> 3] & (1 << (other & 7))) {
            const RoomPortal* portal = (const RoomPortal*)&level->portals[entry & 0xffff];
            s16* dist = &level->normalDist[portal->normal];
            if (*dist == 0) {
                const s16* n = level->normals[portal->normal];
                *dist = (s32)(((fx)n[2] * g_CameraPos->z + (fx)n[1] * g_CameraPos->y + (fx)n[0] * g_CameraPos->x) * 0.03125f);
            }
            front = entry & PLST_FLIP ? *dist <= portal->dist : *dist >= portal->dist;
            facing |= bit;
        }
        Open_SortByPortal(other, room, count, id, front);
        bit <<= 1;
    } while ((entry & PLST_LAST) == 0);
    g_OpenPortals[id] = facing;
}
RE_HOOK(0x0043EA00, Open_AddPortals);

// Passes what is known about the open room "id" on to the others.
void __fastcall Open_SpreadOrder(u32 room, u32 count, u32 id)
{
    u64 front = g_OpenKnown[id] & ~g_OpenBehind[id];
    u64 behind = g_OpenKnown[id] & g_OpenBehind[id];
    u64 bit = 1ull << id;
    for (u32 i = 0; i < count; i++) {
        u32 v = g_Open[i] & 0x3f;
        if (g_Open[i] >> 16 == room)
            continue;
        u64 mask = 1ull << v;
        if (front & mask) {
            g_OpenBehind[v] |= behind;
            g_OpenKnown[v] |= behind;
        }
        if (behind & mask) {
            g_OpenKnown[v] |= front;
            g_OpenBehind[v] &= ~front;
        }
        if ((g_OpenBehind[id] & mask) && (g_OpenBehind[v] & bit)) {     // each behind the other
            if ((g_OpenKnown[v] & bit) == 0)
                g_OpenBehind[v] &= ~bit;
            if ((g_OpenKnown[id] & mask) == 0)
                g_OpenBehind[id] &= ~mask;
            if ((g_OpenBehind[id] & mask) && (g_OpenBehind[v] & bit)) {
                g_OpenBehind[id] &= ~mask;
                g_OpenBehind[v] &= ~bit;
            }
        }
    }
}
RE_HOOK(0x0043F010, Open_SpreadOrder);

s32 __stdcall CountBits64(u64 bits)
{
    s32 count = 0;
    for (s32 i = 0; i < 64; i++)
        if (bits & (1ull << i))
            count++;
    return count;
}
RE_HOOK(0x0043F3D0, CountBits64);

// The open room to visit next: one with nothing before it, else with the least; those with only guesses first.
u32 __fastcall Open_Choose(u32 count)
{
    u32 best = 0, bestGuess = 0;
    u32 bestCount = 65, guessCount = 65;
    for (u32 i = 0; i < count; i++) {
        u32 id = g_Open[i] & 0x3f;
        u64 behind = g_OpenBehind[id];
        if (behind == 0)
            return i;
        u32 n = CountBits64(behind);
        if (n < bestCount) {
            best = i;
            bestCount = n;
        }
        if ((g_OpenKnown[id] & behind) == 0 && n < guessCount) {
            bestGuess = i;
            guessCount = n;
        }
    }
    return guessCount == 65 ? best : bestGuess;
}
RE_HOOK(0x0043F2E0, Open_Choose);

static void Join(RoomRect* rect, const RoomRect* other)
{
    if (other->minX < rect->minX)
        rect->minX = other->minX;
    if (other->minY < rect->minY)
        rect->minY = other->minY;
    if (other->maxX > rect->maxX)
        rect->maxX = other->maxX;
    if (other->maxY > rect->maxY)
        rect->maxY = other->maxY;
}

static void AddToScene(RoomLevel* level, HalObject* obj, const RoomRect* rect)
{
    obj->unk_18 = (u32)rect;
    obj->next = level->data.objects;
    level->data.objects = obj;
}

// Adds the objects of a visible room to the scene.
static void DrawRoom(RoomCache* cache, u32 room, const RoomDef* def, const RoomRect* rect)
{
    u32 id = g_LevelData->roomObject[room];
    if (id == 0xffff)
        return;
    u8 lit = def->flags & ROOMF_LIT ? 1 : LightSet_ReachesRoom(def);
    RoomLevel* level = g_LevelData;
    HalObject* obj = &level->objects[id];
    obj->lights = *(struct HalLight* P32*)(g_LightSet + 0x1754);
    if (lit)
        obj->renderFlags &= ~8u;
    else
        obj->renderFlags |= 8;
    cache->lastDrawn[room] = cache->clock;
    obj->unk_14 = level->colour[0] | level->colour[1] << 8 | level->colour[2] << 16 | 0xff000000;
    u32 second = (u32)obj->source;
    if (second != 0xffff) {
        HalObject* obj2 = &level->objects[second];
        obj2->unk_14 = obj->unk_14;
        obj2->renderFlags = obj->renderFlags;
        AddToScene(level, obj2, rect);
    }
    AddToScene(level, obj, rect);
}

// Walks through the portals from the room of the camera and puts the rooms that are seen into the scene, with the part of
// the screen that each is seen in.
HalNode* __fastcall Room_FindVisible(DrawView* view)
{
    RoomLevel* level = g_LevelData;
    RoomCache* cache = level->cache;
    const HalView* halView = view->view;
    g_NumStreaming = 0;
    Room_FrameToMatrix(&g_RoomCamera, (const ObjFrame*)view->camera, 1.0f);
    hal_MtxInverse(&g_RoomView, &g_RoomCamera);
    g_CameraPos = &g_RoomCamera.t;
    const HalVec3* origin = &level->header->origin;
    hal_MtxSetTranslation(&level->data.local, -origin->x, -origin->y, -origin->z);
    hal_MtxPreScale(&level->data.local, 10.0f, 10.0f, 10.0f);
    hal_MtxRotateX(&level->data.local, 90.0f);
    u32 room = (u16)Room_Find(g_CameraPos, level->currentRoom);
    const u8* visible = NULL;
    if (room != NO_ROOM)
        visible = PvsCache_Get(level, level->pvs, room);
    level->data.objects = NULL;
    memset(level->normalDist, 0, level->header->numNormals * 2);
    memset(g_RoomSeen, 0, ((level->header->numRooms >> 3) & ~3u) + 4);
    memset(g_RoomOpenId, 0, level->header->numRooms);
    g_VisibleRooms[0] = NO_ROOM;
    fx half = (fx)halView->fovDeg * 0.008726646f;
    g_ProjScale = hal_Rounded(cosl(half) / sinl(half));
    g_ProjAspect = hal_Rounded((fx)(halView->height * g_ScreenWidth)
#ifdef RE_ENHANCEMENTS
                               / ((fx)(g_BorderBottom + g_BorderTop + g_ScreenHeight) * halView->width
                                  * screen_Aspect(g_ScreenWidth, g_ScreenHeight)));
#else
                               / ((fx)(g_BorderBottom + g_BorderTop + g_ScreenHeight) * halView->width * 1.3333334f));
#endif
    g_OpenUsed = 0;
    if (room == NO_ROOM)
        return NULL;

    u32 numPortals = 0;
    if (level->rooms[room].firstPortal != 0xffff) {
        const u32* list = &level->portalList[level->rooms[room].firstPortal];
        do
            numPortals++;
        while ((*list++ & PLST_LAST) == 0);
    }
    u64 portals = (1ull << numPortals) - 1;
    RoomCache_Purge(level, room);
    level->currentRoom = room;
    for (s32 i = 0; i < 3; i++)
        level->colour[i] = level->brightness * level->light[i] >> 8;

    RoomRect rect = { -1.0f, 1.0f, -1.0f, 1.0f };
    u32 numVisible = 0, count = 0;
    s32 id = 64;
    for (;;) {
        RoomDef* def = &level->rooms[room];
        if (rect.minX < rect.maxX && rect.minY < rect.maxY) {
            u32 bit = 1u << (room & 31);
            if (g_RoomSeen[room >> 5] & bit) {
                Join(&g_RoomRects[g_RoomRectIndex[room]], &rect);
            } else {
                g_RoomSeen[room >> 5] |= bit;
                RoomRect* roomRect = &g_RoomRects[numVisible];
                *roomRect = rect;
                g_VisibleRooms[numVisible] = room;
                g_RoomRectIndex[room] = numVisible;
                numVisible++;
                // The original also joins the areas of the rooms with ROOMF_SKY here, but does nothing with the result.
                if ((level->cache->built[room >> 3] & (1 << (room & 7))) == 0) {
                    Room_Build(level, room);
                    cache->lastDrawn[room] = cache->clock;
                    cache->built[room >> 3] |= 1 << (room & 7);
                }
                DrawRoom(cache, room, def, roomRect);

                const u32* list = &level->portalList[def->firstPortal];
                for (; portals != 0; portals >>= 1, list++) {
                    if ((portals & 1) == 0)
                        continue;
                    u32 entry = *list;
                    if (entry & PLST_CLOSED)
                        continue;
                    const RoomPortal* portal = (const RoomPortal*)&level->portals[entry & 0xffff];
                    u32 other = (entry >> 16) & 0xfff;
                    if ((portal->flags & 1) == 0)
                        continue;
                    const s16* n = level->normals[portal->normal];
                    const s16* v = level->verts[portal->verts[0]];
                    fx dist = (g_CameraPos->z - (fx)v[2] * 0.00390625f) * ((fx)n[2] * 6.1035156e-05f)
                            + (g_CameraPos->y - (fx)v[1] * 0.00390625f) * ((fx)n[1] * 6.1035156e-05f)
                            + (g_CameraPos->x - (fx)v[0] * 0.00390625f) * ((fx)n[0] * 6.1035156e-05f);
                    RoomRect seen = { -1.0f, 1.0f, -1.0f, 1.0f };
                    if (!(fabsl(dist) < 1.5f)) {            // not in the portal
                        if (!Portal_Project(0, &g_RoomView, portal, &seen))
                            continue;
                        if (seen.maxX < rect.minX || seen.maxY < rect.minY || seen.minX > rect.maxX || seen.minY > rect.maxY)
                            continue;
                    }
                    if (seen.minX < rect.minX)
                        seen.minX = rect.minX;
                    if (seen.minY < rect.minY)
                        seen.minY = rect.minY;
                    if (seen.maxX > rect.maxX)
                        seen.maxX = rect.maxX;
                    if (seen.maxY > rect.maxY)
                        seen.maxY = rect.maxY;
                    if (g_RoomOpenId[other] != 0) {
                        Join(&g_OpenRects[g_RoomOpenId[other] - 1], &seen);
                        continue;
                    }
                    s32 newId = Open_AllocId();
                    if (newId == -1)
                        continue;
                    g_Open[count++] = other << 16 | newId;
                    g_RoomOpenId[other] = newId + 1;
                    const RoomDef* otherDef = &level->rooms[other];
                    fx x = (fx)otherDef->centre[0] * 0.00390625f - g_CameraPos->x;
                    fx y = (fx)otherDef->centre[1] * 0.00390625f - g_CameraPos->y;
                    fx z = (fx)otherDef->centre[2] * 0.00390625f - g_CameraPos->z;
                    g_OpenKnown[newId] = 0;
                    g_OpenBehind[newId] = 0;
                    g_OpenRects[newId] = seen;
                    g_OpenDist[newId] = hal_Rounded(z * z + y * y + x * x);
                    Open_AddPortals(level, otherDef->firstPortal, visible, other, count, newId);
                    Open_SpreadOrder(other, count, newId);
                }
            }
        }
        if ((u8)Open_FreeId(id))
            break;
        u32 next = Open_Choose(count);
        room = g_Open[next] >> 16;
        id = g_Open[next] & 0x3f;
        portals = g_OpenPortals[id];
        g_Open[next] = g_Open[--count];
        g_RoomOpenId[room] = 0;
        rect = g_OpenRects[id];
    }
    g_VisibleRooms[numVisible] = NO_ROOM;
    return &level->node;
}
RE_HOOK(0x0043D3C0, Room_FindVisible);

// Returns the node with the rooms for the scene.
HalNode* __fastcall Room_Draw(DrawView* view)
{
    g_LastDrawCount = g_DrawCount;
    g_DrawCount++;
    Frame_ToMatrix(&g_RoomCamera, (const ObjFrame*)view->camera, 1.0f);
    hal_MtxInverse(&g_RoomView, &g_RoomCamera);
    g_CameraPos = &g_RoomCamera.t;
    Unk_4E5020(*(const f32*)&view[2]);          // the time step behind the two views; Quirk: wrong for the second one
    HalNode* node = Room_FindVisible(view);
    view->view->lights = LightSet_Collect(g_LightSet, view);
    return node;
}
RE_HOOK(0x0043D240, Room_Draw);
