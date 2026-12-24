// MusyX sound groups. A group is a record of the project data with lists of the macros, samples,
// tables, keymaps and layers it uses; pushing it registers them with data.c, popping removes them.
//
// An id list ends with 0xffff; an id with bit 15 set starts a range: first | 0x8000, last.
#include "musyx/lib.h"

RE_VAR_DEF(0x0055F860, 0x400, GROUP_STACK_ENTRY [0x80], g_groupStack);

enum { GRP_MACRO = 0, GRP_SAMPLE = 1, GRP_KEYMAP = 2, GRP_LAYER = 3, GRP_CURVE = 4 };

static inline POOL_OBJECT* Section(const void* pool, u32 num)
{
    return (POOL_OBJECT*)((u8*)pool + ((const u32*)pool)[num]);
}

POOL_OBJECT* __fastcall grpFindObject(u16 id, POOL_OBJECT* obj)
{
    while (obj->size != -1) {
        if (obj->id == id) return obj;
        obj = (POOL_OBJECT*)((u8*)obj + obj->size);
    }
    return NULL;
}
RE_HOOK(0x004F5D20, grpFindObject);

POOL_OBJECT* __fastcall grpFindMacro(u16 id, const void* pool) { return grpFindObject(id, Section(pool, 0)); }
RE_HOOK(0x004F5D10, grpFindMacro);
POOL_OBJECT* __fastcall grpFindCurve(u16 id, const void* pool) { return grpFindObject(id, Section(pool, 1)); }
RE_HOOK(0x004F5D40, grpFindCurve);
POOL_OBJECT* __fastcall grpFindKeymap(u16 id, const void* pool) { return grpFindObject(id, Section(pool, 2)); }
RE_HOOK(0x004F5D50, grpFindKeymap);
POOL_OBJECT* __fastcall grpFindLayer(u16 id, const void* pool) { return grpFindObject(id, Section(pool, 3)); }
RE_HOOK(0x004F5D60, grpFindLayer);

// Registers or removes one object. For samples `pool` is the sample directory.
void __fastcall grpObject(u32 id, const void* pool, u8 type, u8 remove)
{
    POOL_OBJECT* o;
    switch (type) {
    case GRP_MACRO:
        if (remove) dataRemoveMacro((u16)id);
        else if ((o = grpFindMacro((u16)id, pool))) dataInsertMacro((u16)id, o + 1);
        break;
    case GRP_SAMPLE:
        if (remove) dataRemoveSampleReference((u16)id);
        else dataAddSampleReference((u16)id, (SDIR_ENTRY*)pool);
        break;
    case GRP_KEYMAP:
        id |= 0x4000;
        if (remove) dataRemoveKeymap((u16)id);
        else if ((o = grpFindKeymap((u16)id, pool))) dataInsertKeymap((u16)id, o + 1);
        break;
    case GRP_LAYER:
        id |= 0x8000;
        if (remove) dataRemoveLayer((u16)id);
        else if ((o = grpFindLayer((u16)id, pool))) dataInsertLayer((u16)id, (u8*)o + 12, *(u16*)(o + 1));
        break;
    case GRP_CURVE:
        if (remove) dataRemoveCurve((u16)id);
        else if ((o = grpFindCurve((u16)id, pool))) dataInsertCurve((u16)id, o + 1);
        break;
    }
}
RE_HOOK(0x004F5C00, grpObject);

void __fastcall grpList(const u16* list, const void* pool, u8 type, u8 remove)
{
    while (*list != 0xffff) {
        if (*list & 0x8000) {
            for (u16 id = *list & 0x3fff; id <= list[1]; id++)
                grpObject(id, pool, type, remove);
            list += 2;
        } else {
            grpObject(*list, pool, type, remove);
            list++;
        }
    }
}
RE_HOOK(0x004F5B90, grpList);

// The same from the back. Quirks: the first entry of a list is never processed, and a range that starts
// at id 0 would never end.
void __fastcall grpListReverse(const u16* list, const void* pool, u8 type, u8 remove)
{
    if (*list == 0xffff) return;
    const u16* e = list;
    do e++;
    while (*e != 0xffff);
    e--;
#ifdef RE_FIXES
    while (e >= list) {
        if (e > list && (e[-1] & 0x8000)) {
            for (s32 id = *e; id >= (e[-1] & 0x3fff); id--)
                grpObject((u16)id, pool, type, remove);
            e -= 2;
        } else {
            grpObject(*e, pool, type, remove);
            e--;
        }
    }
#else
    u32 offset = (u32)((const u8*)e - (const u8*)list);
    while (e != list) {
        if ((s32)(offset & ~1u) > 2 && (e[-1] & 0x8000)) {
            u16 id = *e;
            if (id >= (e[-1] & 0x3fff)) {
                do {
                    grpObject(id, pool, type, remove);
                    id--;
                } while (id >= (e[-1] & 0x3fff));
            }
            e -= 2;
            offset -= 4;
        } else {
            grpObject(*e, pool, type, remove);
            e--;
            offset -= 2;
        }
    }
#endif
}
RE_HOOK(0x004F5EB0, grpListReverse);

void __fastcall grpLoadMacros(const u16* list, const void* pool) { grpList(list, pool, GRP_MACRO, 0); }
RE_HOOK(0x004F5B80, grpLoadMacros);
void __fastcall grpLoadCurves(const u16* list, const void* pool) { grpList(list, pool, GRP_CURVE, 0); }
RE_HOOK(0x004F5D70, grpLoadCurves);
void __fastcall grpLoadKeymaps(const u16* list, const void* pool) { grpList(list, pool, GRP_KEYMAP, 0); }
RE_HOOK(0x004F5D80, grpLoadKeymaps);
void __fastcall grpLoadLayers(const u16* list, const void* pool) { grpList(list, pool, GRP_LAYER, 0); }
RE_HOOK(0x004F5D90, grpLoadLayers);

void __fastcall grpLoadSamples(const u16* list, void* samples, SDIR_ENTRY* sdir)
{
    if (dataInsertSDir(sdir, hwTransAddr(samples)))
        grpList(list, sdir, GRP_SAMPLE, 0);
}
RE_HOOK(0x004F5DA0, grpLoadSamples);

void __fastcall grpLoadFX(u16 groupId, const u16* table)
{
    dataInsertFXGroup(groupId, (FX_TAB*)(table + 2), table[0]);
}
RE_HOOK(0x004F5DD0, grpLoadFX);

void __fastcall grpUnloadMacros(const u16* list) { grpList(list, NULL, GRP_MACRO, 1); }
RE_HOOK(0x004F5E60, grpUnloadMacros);
void __fastcall grpUnloadCurves(const u16* list) { grpList(list, NULL, GRP_CURVE, 1); }
RE_HOOK(0x004F5E70, grpUnloadCurves);
void __fastcall grpUnloadKeymaps(const u16* list) { grpList(list, NULL, GRP_KEYMAP, 1); }
RE_HOOK(0x004F5E80, grpUnloadKeymaps);
void __fastcall grpUnloadLayers(const u16* list) { grpList(list, NULL, GRP_LAYER, 1); }
RE_HOOK(0x004F5E90, grpUnloadLayers);
void __fastcall grpUnloadSamples(const u16* list) { grpListReverse(list, NULL, GRP_SAMPLE, 1); }
RE_HOOK(0x004F5EA0, grpUnloadSamples);
void __fastcall grpUnloadFX(u16 groupId) { dataRemoveFXGroup(groupId); }
RE_HOOK(0x004F5F80, grpUnloadFX);

void __cdecl sndGroupStackReset(void)
{
    g_groupStackDepth = 0;
}
RE_HOOK(0x004F5AB0, sndGroupStackReset);

// The offsets of a group and its "next" offset count from the start of the project data.
u8 __fastcall sndPushGroup(u8* project, u16 groupId, void* samples, SDIR_ENTRY* sdir, const void* pool)
{
    if (!g_sndActive || g_groupStackDepth >= 0x80) return 0;
    MUSYX_GROUP_HEADER* g = (MUSYX_GROUP_HEADER*)project;
    for (;;) {
        if (g->size == 0xffffffff) return 0;
        if (g->groupId == groupId) break;
        g = (MUSYX_GROUP_HEADER*)(project + g->size);
    }
    g_groupStack[g_groupStackDepth].group = g;
    g_groupStack[g_groupStackDepth].base = project;
    grpLoadMacros((u16*)(project + g->macroIdsOff), pool);
    grpLoadSamples((u16*)(project + g->sampleIdsOff), samples, sdir);
    grpLoadCurves((u16*)(project + g->tableIdsOff), pool);
    grpLoadKeymaps((u16*)(project + g->keymapIdsOff), pool);
    grpLoadLayers((u16*)(project + g->layerIdsOff), pool);
    if (g->type == 1) grpLoadFX(groupId, (u16*)(project + g->pageOrFxOff));
    g_groupStackDepth++;
    return 1;
}
RE_HOOK(0x004F5AC0, sndPushGroup);

u8 __cdecl sndPopGroup(void)
{
    if (!g_sndActive || g_groupStackDepth == 0) return 0;
    g_groupStackDepth--;
    MUSYX_GROUP_HEADER* g = g_groupStack[g_groupStackDepth].group;
    u8* base = g_groupStack[g_groupStackDepth].base;
    grpUnloadMacros((u16*)(base + g->macroIdsOff));
    grpUnloadSamples((u16*)(base + g->sampleIdsOff));
    grpUnloadCurves((u16*)(base + g->tableIdsOff));
    grpUnloadKeymaps((u16*)(base + g->keymapIdsOff));
    grpUnloadLayers((u16*)(base + g->layerIdsOff));
    if (g->type == 1) grpUnloadFX(g->groupId);
    return 1;
}
RE_HOOK(0x004F5DE0, sndPopGroup);
