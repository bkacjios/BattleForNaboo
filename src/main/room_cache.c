// Data of rooms that is read when it is needed: which rooms can be seen from a room, and the points of a room.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/room.h"

#include <stdio.h>
#include <string.h>

#define g_LevelResGroup RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId  RE_GLOBAL(0x00543298, u32)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);

enum { POINT_SLOTS = 0x80, SLOT_NONE = 0xff };

PvsCache* __fastcall PvsCache_Create(RoomLevel* level, u8 number, u16 slots)
{
    char name[64];
    PvsCache* cache = gsys_malloc(sizeof(PvsCache), 0);
    cache->numSlots = slots;
    cache->clock = 0;
    cache->rowSize = (level->header->numRooms + 7) >> 3;
    memset(cache->roomSlot, SLOT_NONE, sizeof cache->roomSlot);
    cache->used = 0;
#ifdef RE_FIXES
    memset(cache->stamps, 0, sizeof cache->stamps);
#else
    memset(cache->stamps, 0, 0x40);         // Quirk: into slotRoom
#endif
    sprintf(name, "level/m%02d/pvsd", number);
    cache->res = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    sprintf(name, "level/m%02d/pvsl", number);
    cache->offsets = Data_LoadResourceEx(name, 0);
    cache->rows = gsys_malloc((cache->rowSize + 3) * slots, 0);
    return cache;
}
RE_HOOK(0x0043AF00, PvsCache_Create);

void __fastcall PvsCache_Unload(PvsCache* cache)
{
    gsys_UnloadResource(g_GameThreadId, cache->res);
}
RE_HOOK(0x0043B040, PvsCache_Unload);

// A bit for each room that can be seen from this one.
const u8* __fastcall Room_GetVisible(u32 room)
{
    return PvsCache_Get(g_LevelData, g_LevelData->pvs, room);
}
RE_HOOK(0x0043B070, Room_GetVisible);

u8* __fastcall PvsCache_Get(RoomLevel* level, PvsCache* cache, u16 room)
{
    (void)level;
    u32 slot = cache->roomSlot[room];
    if (slot == SLOT_NONE) {
        u32 lowest = 0x10000, oldest = 0, i;
        for (i = 0; i < cache->numSlots; i++) {
            if ((cache->used & (1u << i)) == 0)
                break;
            if (cache->stamps[i] < lowest) {
                lowest = cache->stamps[i];
                oldest = i;
            }
        }
        if (i == cache->numSlots) {
            slot = oldest;
            cache->roomSlot[cache->slotRoom[slot]] = SLOT_NONE;
        } else {
            slot = i;
            cache->used |= 1u << slot;
        }
        u32 offset = cache->offsets[room] * 2;
        gsys_GetData(g_GameThreadId, NULL, cache->res, offset, cache->offsets[room + 1] * 2 - offset, cache->packed);
        PvsCache_Unpack(cache->packed, cache->rows + cache->rowSize * slot, cache->rows + cache->rowSize * (slot + 1));
        cache->roomSlot[room] = slot;
        cache->slotRoom[slot] = room;
    }
    cache->stamps[slot] = cache->clock++;
    if (cache->clock == 0)
#ifdef RE_FIXES
        memset(cache->stamps, 0, sizeof cache->stamps);
#else
        memset(cache->stamps, 0, 0x40);     // Quirk: into slotRoom
#endif
    return cache->rows + cache->rowSize * slot;
}
RE_HOOK(0x0043B0A0, PvsCache_Get);

// Quirk: unpacks a byte too many, which is why the rows have some more.
void __fastcall PvsCache_Unpack(const u8* in, u8* out, u8* end)
{
    Rle_Unpack(out, in, end - out + 1);
}
RE_HOOK(0x0043D2D0, PvsCache_Unpack);

// 0x80 + n: n + 1 bytes follow; n: n + 3 zeros.
void __fastcall Rle_Unpack(u8* out, const u8* in, s32 size)
{
    for (s32 done = 0; done < size;) {
        s32 code = *in++;
        if (code & 0x80) {
            if ((code & 0x7f) + done + 1 > size)
                code = size - done - 1;
            for (s32 n = (code & 0x7f) + 1; n > 0; n--, done++)
                *out++ = *in++;
        } else {
            if (code + done + 3 > size)
                code = size - done - 3;
            for (s32 n = code + 3; n > 0; n--, done++)
                *out++ = 0;
        }
    }
}
RE_HOOK(0x0043D300, Rle_Unpack);

// Slot numbers, the last used first.
typedef struct LruList {
    s16 count;
    s16 max;
    u8* items;                  // +04 behind this
} LruList;

// Runs of free blocks: the first block in the bits of the mask, the length - 1 above.
typedef struct BlockList {
    s16  count;                 // +00
    s16  max;                   // +02
    u32* items;                 // +04 behind this
    s32  total;                 // +08
    s32  free;                  // +0c
    u32  shift;                 // +10
    u32  mask;                  // +14
} BlockList;                    // 0x18

typedef struct PointCache {
    u32 used[4];                // +000 a bit for each slot
    u16 slotRoom[POINT_SLOTS];  // +010
    u8  roomSlot[MAX_ROOMS];    // +110
    BlockList* blocks;          // +a10 of 16 bytes
    u16 slotStart[POINT_SLOTS]; // +a14
    u16 slotSize[POINT_SLOTS];  // +b14
    u8* data;                   // +c14
    LruList* lru;               // +c18
} PointCache;

RE_VAR(0x00545F88, PointCache*, g_PointCache);
RE_VAR_DEF(0x00545F88, 4, PointCache*, g_PointCache);
RE_CHECK_LAYOUT32(__builtin_offsetof(PointCache, lru) == 0xc18, "PointCache");

LruList* __fastcall LruList_Create(u16 max)
{
    LruList* list = gsys_malloc(max + sizeof(LruList), 0);
    list->count = 0;
    list->max = max;
    list->items = (u8*)(list + 1);
    return list;
}
RE_HOOK(0x0043BF90, LruList_Create);

void __fastcall BlockList_Reset(BlockList* list, u32 blocks)
{
    list->free = blocks;
    list->total = blocks;
    list->items[0] = (blocks - 1) << list->shift;
    list->count = 1;
}
RE_HOOK(0x0043C050, BlockList_Reset);

// max = -1: as many runs as there can be.
BlockList* __fastcall BlockList_Create(u8 shift, u32 blocks, s32 max)
{
    if (max == -1)
        max = (blocks >> 1) + 1;
    BlockList* list = gsys_malloc(max * 4 + sizeof(BlockList), 0);
    list->max = max;
    list->items = (u32*)(list + 1);
    list->shift = shift;
    list->mask = (1u << (shift & 31)) - 1;
    BlockList_Reset(list, blocks);
    return list;
}
RE_HOOK(0x0043BFD0, BlockList_Create);

// The points start at the next 16 bytes after the PointCache.
enum { POINT_CACHE_SIZE = (sizeof(PointCache) + 15) & ~15 };

void __fastcall PointCache_Create(u32 size)
{
    u32 blocks = size >> 4;
    PointCache* cache = gsys_malloc(blocks * 16 + POINT_CACHE_SIZE + 16, 0);
    memset(cache, 0, POINT_CACHE_SIZE);
    cache->data = (u8*)(((uintptr_t)cache + POINT_CACHE_SIZE + 15) & ~(uintptr_t)15);
    cache->lru = LruList_Create(POINT_SLOTS);
    cache->blocks = BlockList_Create(16, blocks, POINT_SLOTS);
    memset(cache->slotRoom, 0xff, sizeof cache->slotRoom);
    memset(cache->roomSlot, 0xff, sizeof cache->roomSlot);
    memset(cache->slotStart, 0xff, sizeof cache->slotStart);
    memset(cache->slotSize, 0xff, sizeof cache->slotSize);
    for (u32 i = 0; i < g_LevelData->header->numSurfaces; i++)
        g_LevelData->surfaces[i].pointSlot = SLOT_NONE;
    g_PointCache = cache;
}
RE_HOOK(0x0043BE80, PointCache_Create);

void __fastcall LruList_Add(LruList* list, u8 slot)
{
    for (s32 i = list->count; i > 0; i--)
        list->items[i] = list->items[i - 1];
    list->items[0] = slot;
    list->count++;
}
RE_HOOK(0x0043C460, LruList_Add);

// Moves the slot to the front.
void __fastcall LruList_Touch(LruList* list, u8 slot)
{
    if (list->count <= 1)
        return;
    s32 i = 0;
    while (i < list->count && list->items[i] != slot)
        i++;
    if (i == 0)
        return;
    for (; i > 0; i--)
        list->items[i] = list->items[i - 1];
    list->items[0] = slot;
}
RE_HOOK(0x0043C4A0, LruList_Touch);

// Returns the first block of a run, or -1.
s32 __fastcall BlockList_Alloc(BlockList* list, s32 blocks)
{
    if (list->count == 0 || list->free < blocks)
        return -1;
    for (s32 i = 0; i < list->count; i++) {
        s32 size = (list->items[i] >> list->shift) + 1;
        if (size < blocks)
            continue;
        s32 start = list->items[i] & list->mask;
        size -= blocks;
        if (size > 0)
            list->items[i] = (u32)(size - 1) << list->shift | (start + blocks);
        else
            list->items[i] = list->items[--list->count];
        list->free -= blocks;
        return start;
    }
    return -1;
}
RE_HOOK(0x0043C510, BlockList_Alloc);

u8 __fastcall BlockList_HasRun(const BlockList* list, u32 blocks)
{
    for (s32 i = 0; i < list->count; i++)
        if ((list->items[i] >> list->shift) + 1 >= blocks)
            return 1;
    return 0;
}
RE_HOOK(0x0043C5D0, BlockList_HasRun);

// Gives a run back, joined with the free runs before and behind it.
void __fastcall BlockList_Free(BlockList* list, s32 start, s32 blocks)
{
    if (blocks == 0)
        return;
    s32 before = -1, behind = -1;
    s32 beforeSize = 0, beforeStart = 0, behindSize = 0;
    for (s32 i = 0; i < list->count; i++) {
        s32 size = (list->items[i] >> list->shift) + 1;
        s32 first = list->items[i] & list->mask;
        if (first + size == start) {
            before = i;
            beforeSize = size;
            beforeStart = first;
            if (behind != -1)
                break;
        }
        if (first == start + blocks) {
            behind = i;
            behindSize = size;
            if (before != -1)
                break;
        }
    }
    if (before == -1 && behind == -1) {
        list->items[list->count++] = (u32)(blocks - 1) << list->shift | start;
    } else if (before == -1) {
        list->items[behind] = (u32)(behindSize + blocks - 1) << list->shift | start;
    } else if (behind == -1) {
        list->items[before] = (u32)(beforeSize + blocks - 1) << list->shift | beforeStart;
    } else {
        list->items[before] = (u32)(beforeSize + behindSize + blocks - 1) << list->shift | beforeStart;
        list->count--;
        list->items[behind] = list->items[list->count];
    }
    list->free += blocks;
}
RE_HOOK(0x0043C620, BlockList_Free);

void __fastcall Room_SetPointSlot(const RoomDef* room, u8 slot)
{
    RoomSurface* surface = &g_LevelData->surfaces[room->firstSurface];
    for (u32 i = 0; i < room->numSurfaces; i++)
        surface[i].pointSlot = slot;
}
RE_HOOK(0x0043C8F0, Room_SetPointSlot);

// Takes the points of the room in this slot out of the cache.
static void Evict(PointCache* cache, u8 slot)
{
    u32 room = cache->slotRoom[slot];
    BlockList_Free(cache->blocks, cache->slotStart[slot], cache->slotSize[slot]);
    Room_SetPointSlot(&g_LevelData->rooms[room], SLOT_NONE);
    cache->roomSlot[room] = SLOT_NONE;
}

// The vertices of the points of a room, with 0x8000 as in the file. Good until the next call.
u16* __fastcall PointCache_Get(void* cache_, u32 room)
{
    PointCache* cache = cache_;
    u8 slot = cache->roomSlot[room];
    if (slot != SLOT_NONE) {
        LruList_Touch(cache->lru, slot);
        return (u16*)(cache->data + cache->slotStart[slot] * 16);
    }
    const RoomDef* def = &g_LevelData->rooms[room];
    u32 numPoints = def->numPoints & 0x1fff;
    u32 blocks = (numPoints * 2 + 14) >> 4;
    u32 word = 0;
    for (slot = 0; slot < POINT_SLOTS; slot++) {
        if ((slot & 31) == 0) {
            word = cache->used[slot >> 5];
            if (word == 0xffffffff) {
                slot += 31;
                continue;
            }
        }
        if ((word & (1u << (slot & 31))) == 0)
            break;
    }
    u8 reused = 0;
    s32 start = slot != POINT_SLOTS ? BlockList_Alloc(cache->blocks, blocks) : -1;
    while (start == -1) {
        slot = cache->lru->items[cache->lru->count - 1];
        Evict(cache, slot);
        while (!BlockList_HasRun(cache->blocks, blocks)) {
            cache->used[slot >> 5] ^= 1u << (slot & 31);
            cache->slotRoom[slot] = 0xffff;
            cache->slotStart[slot] = 0xffff;
            cache->lru->count--;
            slot = cache->lru->items[cache->lru->count - 1];
            Evict(cache, slot);
        }
        LruList_Touch(cache->lru, slot);
        reused = 1;
        start = BlockList_Alloc(cache->blocks, blocks);
    }
    cache->slotRoom[slot] = room;
    cache->roomSlot[room] = slot;
    cache->slotStart[slot] = start;
    cache->slotSize[slot] = blocks;
    if (!reused) {
        cache->used[slot >> 5] |= 1u << (slot & 31);
        LruList_Add(cache->lru, slot);
    }
    u16* points = (u16*)(cache->data + start * 16);
    u32 offset = def->points | (u32)(def->numPoints & 0x8000) << 1;
    gsys_GetData(g_GameThreadId, NULL, g_LevelData->cache->pointsRes, offset * 2, numPoints * 2, points);
    for (u32 i = 0; i < numPoints; i++)
        points[i] = ((points[i] & 0x7fff) + def->firstVert) | (points[i] & 0x8000);
    Room_SetPointSlot(def, slot);
    return points;
}
RE_HOOK(0x0043C080, PointCache_Get);

// The vertices of the points of a surface.
u16* __fastcall RoomSurface_GetPoints(const RoomSurface* surface)
{
    u32 offset = ((surface->normal >> 6) & 0x300) | surface->pointOffset;
    if (surface->pointSlot != SLOT_NONE)
        return (u16*)g_PointCache->data + g_PointCache->slotStart[surface->pointSlot] * 8 + offset;
    u32 index = surface - g_LevelData->surfaces;
    u32 low = 0, high = g_LevelData->header->numRooms - 1, room = 0xffffffff;
    for (;;) {
        u32 middle = (low + high) >> 1;
        room = middle == room ? room + 1 : middle;
        const RoomDef* def = &g_LevelData->rooms[room];
        if (index < def->firstSurface)
            high = room;
        else if (index < (u32)def->firstSurface + def->numSurfaces)
            break;
        else
            low = room;
    }
    return PointCache_Get(g_PointCache, room) + offset;
}
RE_HOOK(0x0043C7E0, RoomSurface_GetPoints);
