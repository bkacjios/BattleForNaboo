// MusyX object database: sorted tables of the loaded macros, keymaps, curves and layers, the sample
// directories and the effect groups. Groups add their objects and count references; the synth looks
// them up by id. Insert and remove change the tables with the mixer locked.
#include "musyx/lib.h"

// Quirk: the keymaps are let in up to MAX_REFS too, but their table has NUM_KEYMAPS.
enum { MAX_REFS = 0x800, NUM_KEYMAPS = 0x100, MAX_LAYERS = 0x100, MAX_SDIRS = 8, MAX_FX_GROUPS = 0x80 };

#define g_dataNumLayers   RE_GLOBAL(0x00569B48, s32)
RE_VAR(0x00569B50, DATA_LAYER_REF [MAX_LAYERS], g_dataLayers);
RE_VAR_DEF(0x00569B50, 0xC00, DATA_LAYER_REF [MAX_LAYERS], g_dataLayers);
#define g_dataNumCurves   RE_GLOBAL(0x0056A75C, s32)
RE_VAR(0x0056A760, DATA_REF [MAX_REFS], g_dataCurves);
RE_VAR_DEF(0x0056A760, 0x4000, DATA_REF [MAX_REFS], g_dataCurves);
#define g_dataNumSDirs    RE_GLOBAL(0x0056E764, s32)
#define g_dataNumKeymaps  RE_GLOBAL(0x0056E768, s32)
RE_VAR(0x0056E770, DATA_REF [NUM_KEYMAPS], g_dataKeymaps);
RE_VAR_DEF(0x0056E770, 0x800, DATA_REF [NUM_KEYMAPS], g_dataKeymaps);
#define g_dataNumFxGroups RE_GLOBAL(0x0056EF88, s32)
RE_VAR(0x0056EFB0, FX_GROUP [MAX_FX_GROUPS], g_dataFxGroups);
RE_VAR_DEF(0x0056EFB0, 0x400, FX_GROUP [MAX_FX_GROUPS], g_dataFxGroups);
#define g_dataNumMacros   RE_GLOBAL(0x0056EFA8, s32)
RE_VAR(0x0056F3B0, DATA_REF [MAX_REFS], g_dataMacros);
RE_VAR_DEF(0x0056F3B0, 0x4000, DATA_REF [MAX_REFS], g_dataMacros);
#define g_dataMacroHash   RE_ARRAY(0x00573438, MACRO_BUCKET)   // [0x200]
RE_VAR(0x005733D8, DATA_SDIR [MAX_SDIRS], g_dataSDirs);
RE_VAR_DEF(0x005733D8, 0x60, DATA_SDIR [MAX_SDIRS], g_dataSDirs);

// Search keys and results, static in the library.
RE_VAR(0x0056EF74, DATA_REF, g_dataCurveKey);
RE_VAR_DEF(0x0056EF74, 8, DATA_REF, g_dataCurveKey);
RE_VAR(0x0056EF7C, DATA_LAYER_REF, g_dataLayerKey);
RE_VAR_DEF(0x0056EF7C, 12, DATA_LAYER_REF, g_dataLayerKey);
#define g_dataSampleKey   RE_GLOBAL(0x0056EF8C, SDIR_ENTRY)
RE_VAR(0x0056A754, DATA_REF, g_dataMacroKey);
RE_VAR_DEF(0x0056A754, 8, DATA_REF, g_dataMacroKey);
RE_VAR(0x005733C8, DATA_REF, g_dataKeymapKey);
RE_VAR_DEF(0x005733C8, 8, DATA_REF, g_dataKeymapKey);
#define g_dataFxKey       RE_GLOBAL(0x005733B8, FX_TAB)
#define g_dataMacroBucket RE_GLOBAL(0x005733B0, u32)
#define g_dataMacroStart  RE_GLOBAL(0x0056E760, u32)
RE_VAR(0x0056A750, DATA_REF*, g_dataMacroFound);
RE_VAR_DEF(0x0056A750, 4, DATA_REF*, g_dataMacroFound);
RE_VAR(0x005733C4, DATA_REF*, g_dataKeymapFound);
RE_VAR_DEF(0x005733C4, 4, DATA_REF*, g_dataKeymapFound);
RE_VAR(0x005733B4, DATA_REF*, g_dataCurveFound);
RE_VAR_DEF(0x005733B4, 4, DATA_REF*, g_dataCurveFound);
RE_VAR(0x0056EF70, DATA_LAYER_REF*, g_dataLayerFound);
RE_VAR_DEF(0x0056EF70, 4, DATA_LAYER_REF*, g_dataLayerFound);
RE_VAR(0x005733D4, SDIR_ENTRY*, g_dataSampleFound);
RE_VAR_DEF(0x005733D4, 4, SDIR_ENTRY*, g_dataSampleFound);
RE_VAR(0x005733D0, u32*, g_dataSampleData);
RE_VAR_DEF(0x005733D0, 4, u32*, g_dataSampleData);

// ---------------------------------------------------------------- reference tables

// Adds a reference to `id`; 1 if the object is new, 0 if it was there already or the table is full.
static inline u8 InsertRef(DATA_REF* tab, s32* num, u16 id, void* ptr)
{
    s32 i;
    hwDisableIrq();
    for (i = 0; i < *num; i++)
        if (tab[i].id >= id) break;
    if (i < *num && tab[i].id == id) {
        tab[i].refCount++;
    } else if (*num < MAX_REFS) {
        for (s32 k = *num - 1; k >= i; k--)
            tab[k + 1] = tab[k];
        (*num)++;
        tab[i].id = id;
        tab[i].ptr = ptr;
        tab[i].refCount = 1;
        hwEnableIrq();
        return 1;
    }
    hwEnableIrq();
    return 0;
}

// Drops a reference; 1 if the object left the table.
static inline u8 RemoveRef(DATA_REF* tab, s32* num, u16 id)
{
    s32 i;
    hwDisableIrq();
    for (i = 0; i < *num; i++)
        if (tab[i].id == id) break;
    if (i != *num && --tab[i].refCount == 0) {
        for (s32 k = i + 1; k < *num; k++)
            tab[k - 1] = tab[k];
        (*num)--;
        hwEnableIrq();
        return 1;
    }
    hwEnableIrq();
    return 0;
}

u8 __fastcall dataInsertKeymap(u16 id, void* keymap)
{
    return InsertRef(g_dataKeymaps, &g_dataNumKeymaps, id, keymap);
}
RE_HOOK(0x004FAB50, dataInsertKeymap);

u8 __fastcall dataRemoveKeymap(u16 id)
{
    return RemoveRef(g_dataKeymaps, &g_dataNumKeymaps, id);
}
RE_HOOK(0x004FAC10, dataRemoveKeymap);

u8 __fastcall dataInsertLayer(u16 id, void* layer, u16 count)
{
    s32 i;
    hwDisableIrq();
    for (i = 0; i < g_dataNumLayers; i++)
        if (g_dataLayers[i].id >= id) break;
    if (i < g_dataNumLayers && g_dataLayers[i].id == id) {
        g_dataLayers[i].refCount++;
    } else if (g_dataNumLayers < MAX_LAYERS) {
        for (s32 k = g_dataNumLayers - 1; k >= i; k--)
            g_dataLayers[k + 1] = g_dataLayers[k];
        g_dataNumLayers++;
        g_dataLayers[i].id = id;
        g_dataLayers[i].ptr = layer;
        g_dataLayers[i].count = count;
        g_dataLayers[i].refCount = 1;
        hwEnableIrq();
        return 1;
    }
    hwEnableIrq();
    return 0;
}
RE_HOOK(0x004FAC90, dataInsertLayer);

u8 __fastcall dataRemoveLayer(u16 id)
{
    s32 i;
    hwDisableIrq();
    for (i = 0; i < g_dataNumLayers; i++)
        if (g_dataLayers[i].id == id) break;
    if (i != g_dataNumLayers && --g_dataLayers[i].refCount == 0) {
        for (s32 k = i + 1; k < g_dataNumLayers; k++)
            g_dataLayers[k - 1] = g_dataLayers[k];
        g_dataNumLayers--;
        hwEnableIrq();
        return 1;
    }
    hwEnableIrq();
    return 0;
}
RE_HOOK(0x004FAD80, dataRemoveLayer);

u8 __fastcall dataInsertCurve(u16 id, void* curve)
{
    return InsertRef(g_dataCurves, &g_dataNumCurves, id, curve);
}
RE_HOOK(0x004FAE10, dataInsertCurve);

u8 __fastcall dataRemoveCurve(u16 id)
{
    return RemoveRef(g_dataCurves, &g_dataNumCurves, id);
}
RE_HOOK(0x004FAED0, dataRemoveCurve);

// ---------------------------------------------------------------- sample directories

u8 __fastcall dataInsertSDir(SDIR_ENTRY* sdir, void* samples)
{
    s32 i;
    for (i = 0; i < g_dataNumSDirs; i++)
        if (g_dataSDirs[i].entries == sdir) break;
    if (i == g_dataNumSDirs) {
        if (g_dataNumSDirs >= MAX_SDIRS) return 0;
        u32 n = 0;
        for (SDIR_ENTRY* e = sdir; e->id != 0xffff; e++) n++;
        hwDisableIrq();
        g_dataSDirs[g_dataNumSDirs].entries = sdir;
        g_dataSDirs[g_dataNumSDirs].count = (u16)n;
        g_dataSDirs[g_dataNumSDirs].samples = samples;
        for (u32 k = 0; k < (u16)n; k++)
            sdir[k].refCount = 0;
        g_dataNumSDirs++;
        hwEnableIrq();
    }
    return 1;
}
RE_HOOK(0x004FAF50, dataInsertSDir);

u8 __fastcall dataRemoveSDir(SDIR_ENTRY* sdir)
{
    s32 i;
    for (i = 0; i < g_dataNumSDirs; i++)
        if (g_dataSDirs[i].entries == sdir) break;
    if (i == g_dataNumSDirs) return 0;
    hwDisableIrq();
    for (s32 k = i + 1; k < g_dataNumSDirs; k++)
        g_dataSDirs[k - 1] = g_dataSDirs[k];
    g_dataNumSDirs--;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004FAFF0, dataRemoveSDir);

// Loads one sample of a registered directory. Quirk: an unregistered directory reads past the table.
u8 __fastcall dataAddSampleReference(u16 id, SDIR_ENTRY* sdir)
{
    u32 i;
    for (i = 0; i < (u32)g_dataNumSDirs; i++)
        if (g_dataSDirs[i].entries == sdir) break;
#ifdef RE_FIXES
    if (i == (u32)g_dataNumSDirs)
        return 0;
#endif
    for (SDIR_ENTRY* e = sdir; e->id != 0xffff; e++) {
        if (e->id != id) continue;
        if (e->refCount == 0) {
            void* header = &e->info;
#if UINTPTR_MAX > 0xffffffffu
            void* addr = g_dataSDirs[i].samples + e->offset;
            hwSaveSample(&header, &addr);
#else
            e->addr = g_dataSDirs[i].samples + e->offset;
            hwSaveSample(&header, &e->addr);
#endif
        }
        e->refCount++;
        break;
    }
    return 1;
}
RE_HOOK(0x004FB060, dataAddSampleReference);

// The directory is dropped with its last loaded sample.
u8 __fastcall dataRemoveSampleReference(u16 id)
{
    u8 found = 0;
    for (u32 i = 0; i < (u32)g_dataNumSDirs; i++) {
        u8 used = 0;
        for (SDIR_ENTRY* e = g_dataSDirs[i].entries; e->id != 0xffff; e++) {
            if (e->id == id) {
                if (--e->refCount == 0)
                    hwRemoveSample(&e->info, (void*)(uintptr_t)e->offset);    // the offset, not the address
                found = 1;
            }
            if (e->refCount != 0) used = 1;
        }
        if (found) {
            if (!used) dataRemoveSDir(g_dataSDirs[i].entries);
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x004FB0E0, dataRemoveSampleReference);

// ---------------------------------------------------------------- effect groups

u8 __fastcall dataInsertFXGroup(u16 id, FX_TAB* table, u16 count)
{
    s32 i;
    for (i = 0; i < g_dataNumFxGroups; i++)
        if (g_dataFxGroups[i].id == id) break;
    if (i != g_dataNumFxGroups || g_dataNumFxGroups >= MAX_FX_GROUPS) return 0;
    hwDisableIrq();
    g_dataFxGroups[g_dataNumFxGroups].id = id;
    g_dataFxGroups[g_dataNumFxGroups].count = count;
    g_dataFxGroups[g_dataNumFxGroups].table = table;
    for (s32 k = 0; k < (s32)count; k++)
        table[k].vGroup = 0x1f;
    g_dataNumFxGroups++;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004FB180, dataInsertFXGroup);

u8 __fastcall dataRemoveFXGroup(u16 id)
{
    s32 i;
    for (i = 0; i < g_dataNumFxGroups; i++)
        if (g_dataFxGroups[i].id == id) break;
    if (i == g_dataNumFxGroups) return 0;
    hwDisableIrq();
    for (s32 k = i + 1; k < g_dataNumFxGroups; k++)
        g_dataFxGroups[k - 1] = g_dataFxGroups[k];
    g_dataNumFxGroups--;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004FB210, dataRemoveFXGroup);

// ---------------------------------------------------------------- macros
// One table sorted by id within buckets of 64 ids; a new bucket is appended at the end.

u8 __fastcall dataInsertMacro(u16 id, void* macro)
{
    hwDisableIrq();
    MACRO_BUCKET* b = &g_dataMacroHash[id >> 6];
    u32 start, pos;
    if (b->num == 0) {
        b->start = (u16)g_dataNumMacros;
        start = pos = (u16)g_dataNumMacros;
    } else {
        start = b->start;
        s32 i;
        for (i = 0; i < (s32)b->num; i++)
            if (g_dataMacros[start + i].id >= id) break;
        pos = start + i;
        if (i < (s32)b->num && g_dataMacros[pos].id == id) {
            g_dataMacros[pos].refCount++;
            hwEnableIrq();
            return 0;
        }
    }
    if (g_dataNumMacros >= MAX_REFS) {
        hwEnableIrq();
        return 0;
    }
    for (u32 k = 0; k < 0x200; k++)
        if ((s32)g_dataMacroHash[k].start > (s32)start) g_dataMacroHash[k].start++;
    for (s32 k = g_dataNumMacros - 1; k >= (s32)pos; k--)
        g_dataMacros[k + 1] = g_dataMacros[k];
    b->num++;
    g_dataMacros[pos].id = id;
    g_dataMacros[pos].ptr = macro;
    g_dataMacros[pos].refCount = 1;
    g_dataNumMacros++;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004FB270, dataInsertMacro);

// Quirk: returns 0 also when the macro was removed.
u8 __fastcall dataRemoveMacro(u16 id)
{
    hwDisableIrq();
    MACRO_BUCKET* b = &g_dataMacroHash[id >> 6];
    if (b->num != 0) {
        s32 start = b->start;
        s32 i;
        for (i = 0; i < (s32)b->num; i++)
            if (g_dataMacros[start + i].id == id) break;
        if (i < (s32)b->num && --g_dataMacros[start + i].refCount == 0) {
            for (s32 k = start + i + 1; k < g_dataNumMacros; k++)
                g_dataMacros[k - 1] = g_dataMacros[k];
            for (u32 k = 0; k < 0x200; k++)
                if ((s32)g_dataMacroHash[k].start > start) g_dataMacroHash[k].start--;
            b->num--;
            g_dataNumMacros--;
        }
    }
    hwEnableIrq();
    return 0;
}
RE_HOOK(0x004FB3A0, dataRemoveMacro);

// ---------------------------------------------------------------- lookups

s32 __cdecl dataMacroCmp(const void* a, const void* b) { return ((const DATA_REF*)a)->id - ((const DATA_REF*)b)->id; }
RE_HOOK(0x004FB4E0, dataMacroCmp);
s32 __cdecl dataSampleCmp(const void* a, const void* b) { return ((const SDIR_ENTRY*)a)->id - ((const SDIR_ENTRY*)b)->id; }
RE_HOOK(0x004FB5B0, dataSampleCmp);
s32 __cdecl dataCurveCmp(const void* a, const void* b) { return ((const DATA_REF*)a)->id - ((const DATA_REF*)b)->id; }
RE_HOOK(0x004FB610, dataCurveCmp);
s32 __cdecl dataLayerCmp(const void* a, const void* b) { return ((const DATA_LAYER_REF*)a)->id - ((const DATA_LAYER_REF*)b)->id; }
RE_HOOK(0x004FB6C0, dataLayerCmp);
s32 __cdecl dataFxCmp(const void* a, const void* b) { return ((const FX_TAB*)a)->id - ((const FX_TAB*)b)->id; }
RE_HOOK(0x004FB730, dataFxCmp);

void* __fastcall dataGetMacro(u16 id)
{
    g_dataMacroBucket = id >> 6;
    MACRO_BUCKET* b = &g_dataMacroHash[id >> 6];
    if (b->num == 0) return NULL;
    g_dataMacroKey.id = id;
    g_dataMacroStart = b->start;
    g_dataMacroFound = sndBSearch(&g_dataMacroKey, &g_dataMacros[b->start], b->num, sizeof(DATA_REF), dataMacroCmp);
    return g_dataMacroFound ? g_dataMacroFound->ptr : NULL;
}
RE_HOOK(0x004FB470, dataGetMacro);

// 0 and the sample in `out`, or -1.
s32 __fastcall dataGetSample(u16 id, SND_SAMPLE_INFO* out)
{
    g_dataSampleKey.id = id;
    for (s32 i = 0; i < g_dataNumSDirs; i++) {
        SDIR_ENTRY* e = sndBSearch(&g_dataSampleKey, g_dataSDirs[i].entries, g_dataSDirs[i].count,
                                   sizeof(SDIR_ENTRY), dataSampleCmp);
        g_dataSampleFound = e;
        if (!e) continue;
        g_dataSampleData = &e->info;
        out->info = e->info;
#if UINTPTR_MAX > 0xffffffffu
        out->addr = g_dataSDirs[i].samples + e->offset;
#else
        out->addr = g_dataSampleFound->addr;
#endif
        out->extraData = 0;
        out->loop = g_dataSampleData[2];
        out->length = g_dataSampleData[1] & 0xffffff;
        out->loopLength = g_dataSampleData[3];
        out->compType = (u8)(g_dataSampleData[1] >> 24);
        return 0;
    }
    return -1;
}
RE_HOOK(0x004FB500, dataGetSample);

void* __fastcall dataGetCurve(u16 id)
{
    g_dataCurveKey.id = id;
    g_dataCurveFound = sndBSearch(&g_dataCurveKey, g_dataCurves, g_dataNumCurves, sizeof(DATA_REF), dataCurveCmp);
    return g_dataCurveFound ? g_dataCurveFound->ptr : NULL;
}
RE_HOOK(0x004FB5D0, dataGetCurve);

void* __fastcall dataGetKeymap(u16 id)
{
    g_dataKeymapKey.id = id;
    g_dataKeymapFound = sndBSearch(&g_dataKeymapKey, g_dataKeymaps, g_dataNumKeymaps, sizeof(DATA_REF),
                                   dataCurveCmp);
    return g_dataKeymapFound ? g_dataKeymapFound->ptr : NULL;
}
RE_HOOK(0x004FB630, dataGetKeymap);

void* __fastcall dataGetLayer(u16 id, u16* count)
{
    g_dataLayerKey.id = id;
    g_dataLayerFound = sndBSearch(&g_dataLayerKey, g_dataLayers, g_dataNumLayers, sizeof(DATA_LAYER_REF),
                                  dataLayerCmp);
    if (!g_dataLayerFound) return NULL;
    *count = g_dataLayerFound->count;
    return g_dataLayerFound->ptr;
}
RE_HOOK(0x004FB670, dataGetLayer);

FX_TAB* __fastcall dataGetFX(u16 fxId)
{
    g_dataFxKey.id = fxId;
    for (s32 i = 0; i < g_dataNumFxGroups; i++) {
        FX_TAB* fx = sndBSearch(&g_dataFxKey, g_dataFxGroups[i].table, g_dataFxGroups[i].count, sizeof(FX_TAB),
                                dataFxCmp);
        if (fx) return fx;
    }
    return NULL;
}
RE_HOOK(0x004FB6E0, dataGetFX);

// Empties all tables.
void __cdecl dataInit(void)
{
    g_dataNumSDirs = 0;
    g_dataNumCurves = 0;
    g_dataNumKeymaps = 0;
    g_dataNumLayers = 0;
    g_dataNumFxGroups = 0;
    g_dataNumMacros = 0;
    for (u32 i = 0; i < 0x200; i++) {
        g_dataMacroHash[i].num = 0;
        g_dataMacroHash[i].start = 0;
    }
    hwSyncSampleMemory();
}
RE_HOOK(0x004FB750, dataInit);
