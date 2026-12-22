// The splines of a level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "world/spline.h"

#include <stdio.h>
#include <string.h>

#define g_LevelResGroup RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId  RE_GLOBAL(0x00543298, u32)
#define g_AppUnk_543418 RE_GLOBAL(0x00543418, u8)     // set: the file is not kept in memory

#define g_SplineSlot    RE_GLOBAL(0x0054A1C8, s32)
#define g_SplineNext    RE_GLOBAL(0x0054A1CC, u16)    // next cache entry to overwrite
#define g_SplineLength  RE_GLOBAL(0x0054A1D0, u32)
#define g_SplineCache   RE_ARRAY(0x0054A1D8, SplineRecord)   // [64]
#define g_SplineData    RE_GLOBAL(0x0054BDD8, u8*)
#define g_SplineTags    RE_ARRAY(0x0054BDDC, u32)            // [64] handle of each cache entry

// An empty function in this build: the read of a record that is not in memory.
RE_FUNC(0x004290F0, void, __fastcall, Spline_ReadRecord_4290F0, (s32 slot, u32 offset, u32 length, void* dest));

// Record `index` of a set (its records start at the offset in set +8). user +0x44 keeps the handle of its cache entry.
// Without the file in memory nothing ever fills the entries.
void* __fastcall Spline_Get(const void* set, void* user, s32 index)
{
    u32 offset = *(const u32*)((const u8*)set + 8) + index * 0x6c;
    if (g_SplineData != NULL)
        return g_SplineData + offset;

    u32* handle = (u32*)((u8*)user + 0x44);
    u32 slot = *handle & 0x3f;
    if (g_SplineTags[slot] == *handle && g_SplineCache[slot].offset == offset)
        return &g_SplineCache[slot];

    for (s32 i = 0; i < 64; i++) {
        if (g_SplineCache[i].offset == offset) {
            *handle = g_SplineTags[64 - i];    // Quirk: the tag of another entry, or what follows the table.
            return &g_SplineCache[i];
        }
    }

    u32 n = g_SplineNext;
    u32 tag = ((g_SplineTags[n] + 0x40) & ~0x3fu) | n;
    *handle = tag;
    g_SplineTags[n] = tag;
    g_SplineNext = (u16)((n + 1) & 0x3f);
    SplineRecord* rec = &g_SplineCache[n];
    rec->offset = offset;
    Spline_ReadRecord_4290F0(g_SplineSlot, offset, 0x6c, rec);
    return rec;
}
RE_HOOK(0x00481480, Spline_Get);

void __fastcall Spline_LoadFile(const char* level)
{
    memset(g_SplineTags, 0x1f, 64 * sizeof(u32));
    memset(g_SplineCache, 0x1f, 64 * sizeof(SplineRecord));
    g_SplineNext = 0;
    char path[80];
    sprintf(path, "%s/spl", level);
    g_SplineLength = gsys_GetResourceLength(g_LevelResGroup, path);
    g_SplineSlot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, path, 0);
    if (g_AppUnk_543418) {
        g_SplineData = NULL;
    } else {
        g_SplineData = gsys_malloc(g_SplineLength, 0);
        gsys_GetData(g_GameThreadId, NULL, g_SplineSlot, 0, g_SplineLength, g_SplineData);
    }
}
RE_HOOK(0x004815A0, Spline_LoadFile);

void __cdecl Spline_CloseFile(void)
{
    gsys_UnloadResource(g_GameThreadId, g_SplineSlot);
}
RE_HOOK(0x004816B0, Spline_CloseFile);
