// The level actor file "<level>/dat": loading, lookup and what each actor type does when it appears.
//
// The file starts with a LevelFile whose tables hold offsets. L3d_Load makes them pointers, scales the distances of the
// actors with the detail level, moves the static actors out of the first table, snaps the level's box to the spawn
// grid and loads the model package.
#include "world/l3d_local.h"
#include "main/hal_helper.h"
#include "world/spline.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

RE_VAR_DEF(0x0054C4D4, 4, void* P32, g_LevelBuf_54C4D4);
RE_VAR_DEF(0x0054C508, 4, void* P32, g_LevelBuf_54C508);

RE_FUNC(0x00431100, void, __fastcall, Model_LoadPackage,
        (const char* name, void* tint, u32 objFlags, u32 texFlags, u32 a, u32 b, u32 c));
RE_FUNC(0x00431A90, u32, __fastcall, Model_IsLoaded_431A90, (const char* name));
RE_FUNC(0x00443F20, u8, __fastcall, World_Unk_443F20, (s32 flag));
RE_FUNC(0x00449970, void, __fastcall, World_Unk_449970, (LevelActor* zone));
RE_FUNC(0x004CDF90, void, __cdecl, Radar_ClearList, (void));
RE_FUNC(0x004CDFB0, void, __fastcall, Radar_AddToList, (LevelActor* zone));
RE_FUNC(0x004E70B0, u32, __cdecl, World_Unk_4E70B0, (void));

#define g_Unk_54310C     RE_GLOBAL(0x0054310C, u8)     // the light direction comes from g_Unk_543120
#define g_Unk_543120     RE_GLOBAL(0x00543120, u8* P32)
RE_VAR(0x0055B618, u8* P32, g_LightSet);   // light direction at +0x424, light colour at +0x430

typedef struct LevelBounds {
    f32 min[3], max[3];
} LevelBounds;

static void Bounds_Add(LevelBounds* b, const HalVec3* pos)
{
    const f32* p = &pos->x;
    for (int i = 0; i < 3; i++) {
        if (!(p[i] >= b->min[i]))
            b->min[i] = p[i];
        else if (p[i] > b->max[i])
            b->max[i] = p[i];
    }
}

static void Relocate(void* field, const void* base)
{
    if (*(u32*)field != 0)
        *(u32*)field += (u32)base;
}

// Turns the offset of a table into a pointer and then its entries, which are relative to the table.
static void RelocateEntry(void* table, u32 i)
{
    ((u32*)table)[i] += (u32)table;
}

// The distances of an actor, scaled up on the higher detail levels, then squared.
static void Actor_ScaleRanges(LevelActor* a)
{
    if (g_DetailLevel == 1) {
        for (int k = 0; k < 3; k++)
            a->range[k] = F32((long double)a->range[k] * 1.5f);
        if (a->flags & ACTOR_STATIC) {
            a->range[3] = F32((long double)a->range[3] * 1.2f);
            a->range[4] = F32((long double)a->range[4] * 1.2f);
        }
    } else if (g_DetailLevel == 2) {
        for (int k = 0; k < 3; k++)
            a->range[k] = F32((long double)a->range[k] * 3.0f);
        if (a->flags & ACTOR_STATIC) {
            a->range[3] = F32((long double)a->range[3] * 1.3f);
            a->range[4] = F32((long double)a->range[4] * 1.3f);
        }
    }
    for (int k = 0; k < 5; k++)
        a->range[k] *= a->range[k];
}

static f32 CellBelow(f32 v)
{
    double rem = fmod(v, 4.0);
    // Quirk: one cell too far when v is a negative multiple of the cell size.
    return F32(v < 0.0f ? (long double)v - 4.0f - rem : (long double)v - rem);
}

static long double CellAbove(f32 v)
{
    double rem = fmod(v, 4.0);
    return v < 0.0f ? (long double)v - rem : (long double)v + 4.0f - rem;
}

// Loads the actor file of a level and its model package.
u32 __fastcall L3d_Load(const char* level)
{
    char name[64];
    sprintf(name, "%s/dat", level);
    LevelFile* f = Data_LoadResourceEx(name, 0);
    g_Level = f;
    LevelBounds b = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    Radar_ClearList();

    if (f->byId != NULL) {
        Relocate(&f->byId, f);
        for (u32 i = 0; i < f->numById; i++)
            ((u32*)f->byId)[i] += (u32)f;
    }

    if (f->numActors > 0) {
        LevelActor* P32* fixed = gsys_malloc(f->numActors * 4, 0);
        f->actors = (LevelActor* P32*)((u8*)f + (u32)f->actors);
        LevelActor* P32* table = f->actors;
        u32 numMoving = 0, numFixed = 0;
        for (u32 i = 0; i < f->numActors; i++) {
            LevelActor* a = (LevelActor*)((u8*)table + ((u32*)table)[i]);
            a->objId = ACTOR_NONE;
            Actor_ScaleRanges(a);
            a->value = Actor_GetValue(a);
            a->unk_48 = 3;
            if (a->flags & ACTOR_STATIC)
                fixed[numFixed++] = a;
            else
                table[numMoving++] = a;
            Relocate(&a->name, a);
            Relocate(&a->data_34, a);
            if (!(a->flags & ACTOR_DATA_4C))
                Relocate(&a->model, a);
            if (g_AppUnk_543418 && g_LevelHasRooms && a->model != NULL && strcmp(a->model, "theedian") == 0)
                a->model = (char*)RE_ADDR(0x0052AE78);     // "theedian_st"
            if (a->type == 0xb && strcmp(a->model, "opee_lod_2") == 0) {
                if (g_AppUnk_543418) {
                    numMoving--;    // Quirk: also when this actor went into the static table.
                    continue;
                }
                a->range[3] = 160000.0f;
                a->range[4] = 160000.0f;
            }
            Bounds_Add(&b, &a->pos);
        }
        // The static actors go behind the others.
        for (u32 i = numMoving; i < f->numActors; i++)
            table[i] = fixed[(s32)(i - numMoving)];
        g_NumStaticActors = numFixed;
        g_StaticActors = &table[numMoving];
        f->numActors = numMoving;
        gsys_free(fixed);
    } else {
        g_NumStaticActors = 0;
        g_StaticActors = NULL;
        f->actors = NULL;
    }

    if (f->numPoints > 0) {
        f->points = (LevelActor* P32*)((u8*)f + (u32)f->points);
        for (u32 i = 0; i < f->numPoints; i++) {
            RelocateEntry(f->points, i);
            LevelActor* a = f->points[i];
            Relocate(&a->name, a);
            Bounds_Add(&b, &a->pos);
        }
    } else {
        f->points = NULL;
    }

    if (f->numPaths > 0) {
        f->paths = (u8* P32*)((u8*)f + (u32)f->paths);
        for (u32 i = 0; i < f->numPaths; i++) {
            RelocateEntry(f->paths, i);
            u8* p = f->paths[i];
            Relocate(p + 0x0c, p);
            Relocate(p + 0x24, p);
            if (*(u32*)(p + 0x28) != 0)
                *(u32*)(p + 0x2c) += (u32)p;
            *(u32*)(p + 0x30) = ACTOR_NONE;
        }
    } else {
        f->paths = NULL;
    }

    if (f->numAreas > 0) {
        f->areas = (LevelActor* P32*)((u8*)f + (u32)f->areas);
        for (u32 i = 0; i < f->numAreas; i++) {
            RelocateEntry(f->areas, i);
            LevelActor* a = f->areas[i];
            if (a->name != NULL) {
                a->name += (u32)a;
                a->unk_06 = ACTOR_NONE;
            }
        }
    } else {
        f->areas = NULL;
    }

    if (f->numZones > 0) {
        f->zones = (LevelActor* P32*)((u8*)f + (u32)f->zones);
        for (u32 i = 0; i < f->numZones; i++) {
            RelocateEntry(f->zones, i);
            LevelActor* a = f->zones[i];
            if (a->name != NULL) {
                a->unk_06 = ACTOR_NONE;
                a->name += (u32)a;
            }
            if (a->type == 0x17)
                Radar_AddToList(a);
            else if (a->type == 0x1c)
                World_Unk_449970(a);
        }
    } else {
        f->zones = NULL;
    }

    if (f->num_40 > 0) {
        f->table_44 = (u8* P32*)((u8*)f + (u32)f->table_44);
        for (u32 i = 0; i < f->num_40; i++) {
            RelocateEntry(f->table_44, i);
            u8* p = f->table_44[i];
            Relocate(p + 0x0c, p);
            *(u32*)(p + 0x1c) += (u32)p;
            *(u32*)(p + 0x24) += (u32)p;
        }
    }

    f32 minX = CellBelow(b.min[0]);
    f32 minZ = CellBelow(b.min[2]);
    f32 maxX = F32(CellAbove(b.max[0]));
    long double maxZ = CellAbove(b.max[2]);
    s32 w = (s32)(((long double)maxX - minX) * 0.25f);
    g_LevelCellsX = w > 0 ? w : 1;
    s32 h = (s32)((maxZ - minZ) * 0.25f);
    g_LevelCellsZ = h > 0 ? h : 1;
    g_LevelMinX = minX;
    g_LevelMinZ = minZ;
    g_LevelMaxX = maxX;
    g_LevelMaxZ = (f32)maxZ;

    Spline_LoadFile(level);
    sprintf(name, "%s/opkg", level);
    if (g_StartLevel == 0x16)
        Model_LoadPackage(name, NULL, 1, 0x160000, 0, 0, 0);
    else if (g_StartLevel == 0x10)
        Model_LoadPackage(name, NULL, 1, 0x100000, 0, 4, 0);
    else
        Model_LoadPackage(name, NULL, g_AppUnk_543418 ? 4 : 1, g_Unk_543419 ? 0x30000000 : 0, 0x100000, 4, 0);
    World_Unk_4E70B0();

    if (g_LightSet != NULL) {
        HalVec3* dir = (HalVec3*)(g_LightSet + 0x424);
        if (g_Unk_54310C && g_StartLevel != 8) {
            *dir = *(HalVec3*)(g_Unk_543120 + 0x34);
        } else {
            if (g_Unk_54310C || g_LevelHasRooms)
                *dir = (HalVec3){1.0f, 1.0f, 1.0f};
            else
                *dir = (HalVec3){1.0f, 0.0f, -1.0f};
            hal_VecNormalize((HalVec3*)(g_LightSet + 0x424));
        }
        *(HalVec3*)(g_LightSet + 0x430) = (HalVec3){1.0f, 1.0f, 1.0f};
    }
    Spawn_Init();
    Spawn_LoadTypes();
    return 0;
}
RE_HOOK(0x004816E0, L3d_Load);

void __cdecl L3d_Free(void)
{
    Spline_CloseFile();
    gsys_free(g_LevelBuf_54C508);
    g_LevelBuf_54C508 = NULL;
    gsys_free(g_Level);
    gsys_free(g_LevelBuf_54C4D4);
}
RE_HOOK(0x004821D0, L3d_Free);

// The record with this id (1 based), or NULL.
LevelActor* __fastcall L3d_GetById(u16 id)
{
    if (id > 0 && id <= g_Level->numById)
        return g_Level->byId[id - 1];
    return NULL;
}
RE_HOOK(0x00482220, L3d_GetById);

ActorCondition* __fastcall Actor_GetCondition(LevelActor* actor)
{
    switch (actor->type) {
    case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x14: case 0x16: case 0x18: case 0x19: case 0x1b:
    case 0x1e: case 0x1f: case 0x20: case 0x21: case 0x22: case 0x24: case 0x25: case 0x27: case 0x28:
    case 0x2b: case 0x2c: case 0x2f:
        return &actor->condition;
    }
    return NULL;
}
RE_HOOK(0x00482260, Actor_GetCondition);

// Parts of the records whose place depends on the type.
void* __fastcall Actor_GetBlock4822E0(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case 0x09: case 0x0a: case 0x14: case 0x16: case 0x18: case 0x19: case 0x2f: return a + 0x80;
    case 0x0b: return a + 0x8c;
    case 0x1b: return a + 0x98;
    case 0x24: return a + 0xd0;
    case 0x25: return a + 0xb0;
    case 0x2c: return a + 0x88;
    }
    return NULL;
}
RE_HOOK(0x004822E0, Actor_GetBlock4822E0);

void* __fastcall Actor_GetBlock4823A0(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case 0x09: case 0x0a: case 0x18: case 0x2f: return a + 0xa8;
    case 0x0b: return a + 0xb4;
    case 0x1b: return a + 0xc0;
    case 0x2c: return a + 0xb0;
    }
    return NULL;
}
RE_HOOK(0x004823A0, Actor_GetBlock4823A0);

void* __fastcall Actor_GetBlock482440(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case 0x09: case 0x0a: case 0x18: case 0x2f: return a + 0xb8;
    case 0x0b: return a + 0xc4;
    case 0x14: return a + 0xbc;
    case 0x16: return a + 0xb0;
    case 0x19: case 0x24: return a + 0xa8;
    case 0x1b: return a + 0xd0;
    case 0x1e: case 0x1f: case 0x20: case 0x21: case 0x22: case 0x2b: return a + 0x80;
    case 0x25: return a + 0x88;
    case 0x2c: return a + 0xc0;
    }
    return NULL;
}
RE_HOOK(0x00482440, Actor_GetBlock482440);

s32 __fastcall Actor_GetValue(LevelActor* actor)
{
    ActorCondition* c = Actor_GetCondition(actor);
    if (c != NULL)
        return c->value;
    switch (actor->type) {
    case 0x03:
        if (actor->objId != ACTOR_NONE && Obj_Get(actor->objId) != NULL)
            return (s32)*(f32*)(g_GameConfig + 0xec);
        break;
    case 0x15: case 0x2a: case 0x32: case 0x33:
        return *(s32*)((u8*)actor + 0x64);
    }
    return -1;
}
RE_HOOK(0x00482520, Actor_GetValue);

// The object handler of an actor type, with the flags and priority for Obj_Create. NULL: no object.
ActorHandlerFn __fastcall Actor_GetHandler(const LevelActor* actor, u32* outFlags, u8* outPriority)
{
    u32 flags = 2;
    u8 priority = 0x55;
    uintptr_t handler = 0;
    switch (actor->type) {
    case 0x08: flags = 0; priority = 0; handler = RE_CODE(0x00401253); break;
    case 0x09: case 0x0a: case 0x2f: handler = RE_CODE(0x00401C44); break;
    case 0x0b: case 0x1b: flags = 4; handler = RE_CODE(0x00401B22); break;
    case 0x14: handler = RE_CODE(0x00401CBC); break;
    case 0x15: priority = 0x28; handler = RE_CODE(0x004029AF); break;
    case 0x16: handler = RE_CODE(0x00401537); break;
    case 0x18: handler = RE_CODE(0x00402DF6); break;
    case 0x19: handler = RE_CODE(0x00401F73); break;
    case 0x1e: case 0x1f: case 0x20: case 0x21: case 0x22: case 0x2b: handler = RE_CODE(0x004023BA); break;
    case 0x24: handler = RE_CODE(0x0040254A); break;
    case 0x25: handler = RE_CODE(0x00401EA6); break;
    case 0x27: flags = 4; handler = RE_CODE(0x00402536); break;
    case 0x28: priority = 0x5a; handler = RE_CODE(0x0040237E); break;
    case 0x29: priority = 0x64; handler = RE_CODE(0x0040117C); break;
    case 0x2a: flags = 0; priority = 0; handler = RE_CODE(0x00402E7D); break;
    case 0x2c: priority = 0x5a; handler = RE_CODE(0x00402AD1); break;
    case 0x30:
        if (g_AppUnk_543418) {
            flags = 0;
            priority = 0;
        } else {
            flags = 1;
            priority = 0x64;
            handler = RE_CODE(0x0040185C);
        }
        break;
    case 0x32: flags = 1; priority = 0x64; handler = RE_CODE(0x00401B1D); break;
    case 0x33: priority = 0x28; handler = RE_CODE(0x0040103C); break;
    case 0x34: flags = 1; priority = 0x64; handler = RE_CODE(0x004023B5); break;
    }
    if (outFlags != NULL)
        *outFlags = flags;
    if (outPriority != NULL)
        *outPriority = priority;
    return (ActorHandlerFn)handler;
}
RE_HOOK(0x004825F0, Actor_GetHandler);

// A LevelRef: 0 or low word 0xFFFF for none, kind 2 in the high word a flag below 0x80, else (flags) one from 0x80 up;
// kind 3 a counter.
u8 __fastcall LevelRef_TestFlag(u32 ref)
{
    if (ref == 0 || (ref & 0xffff) == 0xffff)
        return 1;
    u32 bit = (ref & 0xffff0000) == 0x20000 ? ref & 0x7f : (ref & 0x7f) + 0x80;
    if (bit == 0)
        return 1;
    if (bit < 0x80)
        return (g_LevelFlags[bit >> 5 & 3] & 1u << (bit & 0x1f)) != 0;
    return World_Unk_443F20(bit - 0x80);
}

u8 __fastcall LevelRef_TestCounter(u32 ref, s32 count)
{
    if (ref == 0 || (ref & 0xffff) == 0xffff || (ref & 0xffff0000) != 0x30000 || (ref & 0x7f) == 0)
        return 1;
    return g_LevelCounters[ref & 0x7f] >= count;
}

u8 __fastcall Actor_CheckCondition(LevelActor* actor)
{
    ActorCondition* c = Actor_GetCondition(actor);
    if (c == NULL)
        return 1;
    return LevelRef_TestFlag(c->flagRef) && LevelRef_TestCounter(c->counterRef, c->count);
}
RE_HOOK(0x00482890, Actor_CheckCondition);

// The first record by id with this name.
LevelActor* __fastcall L3d_FindIn(const LevelFile* file, const char* name)
{
    for (u32 i = 0; i < file->numById; i++) {
        LevelActor* a = file->byId[i];
        if (a->name != NULL && strcmp(name, a->name) == 0)
            return a;
    }
    return NULL;
}
RE_HOOK(0x004829C0, L3d_FindIn);

LevelActor* __fastcall L3d_FindByName(const char* name)
{
    return L3d_FindIn(g_Level, name);
}
RE_HOOK(0x004829A0, L3d_FindByName);

// Of a record that holds a list (count at +0x1c, entries at +0x24): count, entries and the last entry but one.
void __fastcall L3d_GetList(const LevelFile* file, u32* out, const char* name)
{
    u8* a = (u8*)L3d_FindIn(file, name);
    if (a != NULL && out != NULL) {
        out[0] = *(u32*)(a + 0x1c);
        out[1] = *(u32*)(a + 0x24);
        out[2] = (*(u32* P32*)(a + 0x24))[(s32)(*(u32*)(a + 0x1c) - 2)];
    }
}
RE_HOOK(0x00482A60, L3d_GetList);

// Creates the object of an actor. Returns its id, 0xFFFF for types without one.
ObjId __fastcall Actor_Spawn(LevelActor* actor)
{
    u32 flags;
    u8 priority;
    ObjId id = ACTOR_NONE;
    ActorHandlerFn handler = Actor_GetHandler(actor, &flags, &priority);
    if (handler != NULL) {
        id = Obj_Create(handler, actor, (u16)flags, priority);
        actor->objId = id;
        if (actor->flags & ACTOR_UNK_200)
            Obj_Get(id)[0x18] |= 0x20;
    }
    return id;
}
RE_HOOK(0x00482AA0, Actor_Spawn);

// Variants of the craft models, by name.
typedef struct CraftModel {
    const char* P32 name;           // +0x00 NULL ends the table
    const char* P32 file;
    u32 objFlags;
    u32 texFlags;
    u32 unk_10, unk_14, unk_18;
} CraftModel;

#define g_CraftModels RE_ARRAY(0x00528BF0, CraftModel)

// Loads the model package of a craft. Returns 1, 0 when it is loaded already, -1 for an unknown name.
u32 __fastcall Actor_LoadCraftModel(const char* name)
{
    if (Model_IsLoaded_431A90(name) != 0)
        return 0;
    s32 i = 0;
    while (g_CraftModels[i].name != NULL && strcmp(g_CraftModels[i].name, name) != 0)
        i++;
    if (g_CraftModels[i].name == NULL)
        return 0xffffffff;
    const CraftModel* m = &g_CraftModels[i];
    char path[64];
    strcpy(path, m->file);
    if (g_AppUnk_543418) {
        sprintf(path, "%slo_HOB", m->file);
        if (gsys_ResourceExists(g_LevelResGroup, path))
            sprintf(path, "%slo", m->file);
        else
            strcpy(path, m->file);
    }
    u32 objFlags = m->objFlags;
    if (!g_AppUnk_543418 && (objFlags & 0x14) == 4)
        objFlags = (objFlags & ~4u) | 1;
    objFlags &= ~0x10u;
    u32 unk10 = m->unk_10;
    if (g_StartLevel == 0x15)
        unk10 |= 0x2000;
    Model_LoadPackage(path, NULL, objFlags, m->texFlags | (g_Unk_543419 ? 0x30000000 : 0), unk10, m->unk_14,
                      m->unk_18);
    return 1;
}
RE_HOOK(0x00482B20, Actor_LoadCraftModel);
