// The level actor file "<level>/dat": loading, lookup and what each actor type does when it appears.
//
// The file starts with a LevelFile whose tables hold offsets. L3d_Load makes them pointers (in place, or where a pointer
// does not fit in the place of an offset, in tables of their own: Level_Build), scales the distances of the
// actors with the detail level, moves the static actors out of the first table, snaps the level's box to the spawn
// grid and loads the model package.
#include "world/l3d_local.h"
#include "ai/ai_move.h"
#include "main/cutscene.h"
#include "main/hal_helper.h"
#include "main/light_set.h"
#include "world/spline.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

RE_VAR_DEF(0x0054C508, 4, void*, g_LevelBuf_54C508);

RE_VAR_DEF(0x0054C4D4, 4, void*, g_LevelBuf_54C4D4);

RE_FUNC(0x004CDF90, void, __cdecl, Radar_ClearList, (void));
RE_FUNC(0x004CDFB0, void, __fastcall, Radar_AddToList, (LevelActor* zone));

#define g_HasGround     RE_GLOBAL(0x0054310C, u8)     // the light direction comes from g_Map
RE_VAR(0x0055B618, LightSet*, g_LightSet);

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

// Makes a pointer of an offset in the file, where the two have the same size: a table's offset from the file ...
static void* FilePointer(void* file, void* offset)
{
    return RECORD_POINTERS ? (u8*)file + (uintptr_t)offset : offset;
}

// ... an entry of a table, relative to the table ...
static void RelocateEntry(void* table, u32 i)
{
    if (RECORD_POINTERS)
        ((u32*)table)[i] += (u32)(uintptr_t)table;
}

// ... and a reference of a record.
static void RelocateRef(void* record, RecordRef* ref)
{
    if (RECORD_POINTERS && *ref != 0)
        *ref += (u32)(uintptr_t)record;
}

// Model names that are not in the file. A RecordRef reaches only what lies behind the record in the same block, so where it is
// an offset, the names are copied to a room behind the file.
enum { MAX_MODEL_NAMES = 16, MODEL_NAME_SIZE = 16 };
static char (*l3d_modelNames)[MODEL_NAME_SIZE];

void Actor_SetModel(LevelActor* actor, const char* name)
{
    if (RECORD_POINTERS || name == NULL) {
        actor->model = (RecordRef)(uintptr_t)name;
        return;
    }
    s32 i = 0;
    while (i < MAX_MODEL_NAMES - 1 && l3d_modelNames[i][0] != 0 && strcmp(l3d_modelNames[i], name) != 0)
        i++;
    strncpy(l3d_modelNames[i], name, MODEL_NAME_SIZE - 1);
    actor->model = Record_RefTo(actor, l3d_modelNames[i]);
}

#if UINTPTR_MAX > 0xffffffffu
// ---- the same with pointers larger than the file's offsets

typedef struct LevelFileTable {
    u32 count;
    u32 offset;
} LevelFileTable;

// The head of the file: LevelFile with offsets. An entry of a table is relative to the table, one of byId to the file.
typedef struct LevelFileHead {
    LevelFileTable actors;      // +0x00
    u32 unk_08[2];
    LevelFileTable points;      // +0x10
    LevelFileTable paths;       // +0x18
    u32 unk_20[4];
    LevelFileTable areas;       // +0x30
    LevelFileTable zones;       // +0x38
    LevelFileTable volumes;     // +0x40 LevelFile.table_44
    u32 unk_48[2];
    LevelFileTable byId;        // +0x50
    LevelFileTable cutscenes;   // +0x58
    u32 songs;                  // +0x60
} LevelFileHead;
RE_LAYOUT(LevelFileHead, 0x64);

// Cutscene and CutsceneEvent in the file. Their offsets are relative to the first Cutscene.
typedef struct CutsceneRecord {
    HalVec3 pos, fwd, up;
    f32 fov;                    // +0x24
    u16 path, target;           // +0x28
    f32 length;                 // +0x2c
    u32 shownA, shownB;         // +0x30
    u16 numA, numB;             // +0x38
    u32 events;                 // +0x3c
    u16 numEvents;              // +0x40
    u8 unk_42[2];
    u16 playerActor;            // +0x44
    u16 numC;                   // +0x46
    u32 wingmen;                // +0x48
    u8 unk_4c[4];
    u32 keys;                   // +0x50
    u16 numKeys;                // +0x54
    u8 unk_56[2];
} CutsceneRecord;
RE_LAYOUT(CutsceneRecord, 0x58);

typedef struct CutsceneEventRecord {
    f32 time;
    u32 script;                 // +0x04 an offset with runScript
    f32 speed;                  // +0x08
    u16 target, path;           // +0x0c
    f32 fovFrom, fovTo, fovTime;    // +0x10
    u8 moveCamera, zoom, unk_1e, runScript; // +0x1c
} CutsceneEventRecord;
RE_LAYOUT(CutsceneEventRecord, 0x20);

static size_t Cutscenes_Size(const void* records, u32 count)
{
    const CutsceneRecord* c = records;
    size_t events = 0;
    for (u32 i = 0; i < count; i++)
        events += c[i].numEvents;
    return count * sizeof(Cutscene) + events * sizeof(CutsceneEvent);
}

// Makes the cutscenes and behind them their events, Cutscenes_Size bytes. Lists, keys and scripts stay in the file.
static void Cutscenes_Build(Cutscene* out, void* records, u32 count)
{
    u8* const base = records;
    CutsceneEvent* event = (CutsceneEvent*)(out + count);
    for (u32 i = 0; i < count; i++, out++) {
        const CutsceneRecord* c = (const CutsceneRecord*)records + i;
        out->pos = c->pos;
        out->fwd = c->fwd;
        out->up = c->up;
        out->fov = c->fov;
        out->path = c->path;
        out->target = c->target;
        out->length = c->length;
        out->shownA = (u16*)(base + c->shownA);
        out->shownB = (u16*)(base + c->shownB);
        out->numA = c->numA;
        out->numB = c->numB;
        out->events = event;
        out->numEvents = c->numEvents;
        memcpy(out->unk_42, c->unk_42, sizeof(c->unk_42));
        out->playerActor = c->playerActor;
        out->numC = c->numC;
        out->wingmen = (u16*)(base + c->wingmen);
        memcpy(out->unk_4c, c->unk_4c, sizeof(c->unk_4c));
        out->keys = (CutsceneKey*)(base + c->keys);
        out->numKeys = c->numKeys;
        memcpy(out->unk_56, c->unk_56, sizeof(c->unk_56));
        const CutsceneEventRecord* e = (const CutsceneEventRecord*)(base + c->events);
        for (u32 k = 0; k < c->numEvents; k++, e++, event++) {
            event->time = e->time;
            event->script = e->runScript ? base + e->script : NULL;
            event->speed = e->speed;
            event->target = e->target;
            event->path = e->path;
            event->fovFrom = e->fovFrom;
            event->fovTo = e->fovTo;
            event->fovTime = e->fovTime;
            event->moveCamera = e->moveCamera;
            event->zoom = e->zoom;
            event->unk_1e = e->unk_1e;
            event->runScript = e->runScript;
        }
    }
}

// The pointers of a table, at *next; `base` is what its entries are relative to.
static void* Table_Build(void*** next, u8* file, LevelFileTable table, bool relativeToFile)
{
    if (table.count == 0 || table.offset == 0)
        return NULL;
    void** const out = *next;
    const u32* entry = (const u32*)(file + table.offset);
    u8* const base = relativeToFile ? file : file + table.offset;
    for (u32 i = 0; i < table.count; i++)
        out[i] = base + entry[i];
    *next = out + table.count;
    return out;
}

// Makes the level of the file: one block with the LevelFile, its tables, the cutscenes, then the file, whose records are used
// where they are, and the room for model names. Frees `data`.
static LevelFile* Level_Build(void* data, u32 size)
{
    const LevelFileHead* h = data;
    const size_t numRefs = (size_t)h->actors.count + h->points.count + h->paths.count + h->areas.count + h->zones.count
                         + h->volumes.count + h->byId.count;
    const size_t head = sizeof(LevelFile) + numRefs * sizeof(void*)
                      + Cutscenes_Size((const u8*)data + h->cutscenes.offset, h->cutscenes.count);
    LevelFile* f = gsys_malloc((u32)(head + size) + MAX_MODEL_NAMES * MODEL_NAME_SIZE, 0);
    memset(f, 0, sizeof(*f));
    u8* const file = (u8*)f + head;
    memcpy(file, data, size);
    gsys_free(data);
    h = (const LevelFileHead*)file;
    l3d_modelNames = (char (*)[MODEL_NAME_SIZE])(file + size);
    memset(l3d_modelNames, 0, MAX_MODEL_NAMES * MODEL_NAME_SIZE);

    void** next = (void**)(f + 1);
    f->numActors = h->actors.count;
    f->actors = Table_Build(&next, file, h->actors, false);
    f->numPoints = h->points.count;
    f->points = Table_Build(&next, file, h->points, false);
    f->numPaths = h->paths.count;
    f->paths = Table_Build(&next, file, h->paths, false);
    f->numAreas = h->areas.count;
    f->areas = Table_Build(&next, file, h->areas, false);
    f->numZones = h->zones.count;
    f->zones = Table_Build(&next, file, h->zones, false);
    f->numVolumes = h->volumes.count;
    f->volumes = Table_Build(&next, file, h->volumes, false);
    f->byId = Table_Build(&next, file, h->byId, true);
    f->numById = f->byId != NULL ? h->byId.count : 0;
    f->numCutscenes = h->cutscenes.count;
    if (f->numCutscenes != 0) {
        f->cutscenes = (Cutscene*)next;
        Cutscenes_Build(f->cutscenes, file + h->cutscenes.offset, f->numCutscenes);
    }
    f->songs = h->songs;
    f->file = file;
    return f;
}
#endif

// Loads "<level>/dat"; its tables still hold offsets where they are pointers' size.
static LevelFile* Level_LoadFile(const char* name)
{
    LevelFile* f = Data_LoadResourceEx(name, 0);
#if UINTPTR_MAX > 0xffffffffu
    f = Level_Build(f, gsys_GetResourceLength(g_LevelResGroup, name));
#endif
    return f;
}

const u16* Level_Songs(void)
{
    const LevelFile* f = g_Level;
    if (f->songs == 0)
        return NULL;
#if UINTPTR_MAX > 0xffffffffu
    return (const u16*)(f->file + f->songs);
#else
    return (const u16*)((const u8*)f + f->songs);
#endif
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
    LevelFile* f = Level_LoadFile(name);
    g_Level = f;
    LevelBounds b = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    Radar_ClearList();

    if (RECORD_POINTERS && f->byId != NULL) {
        f->byId = FilePointer(f, f->byId);
        for (u32 i = 0; i < f->numById; i++)
            ((u32*)f->byId)[i] += (u32)(uintptr_t)f;
    }

    if (f->numActors > 0) {
        LevelActor** fixed = gsys_malloc(f->numActors * sizeof(LevelActor*), 0);
        f->actors = FilePointer(f, f->actors);
        LevelActor** table = f->actors;
        u32 numMoving = 0, numFixed = 0;
        for (u32 i = 0; i < f->numActors; i++) {
            RelocateEntry(table, i);
            LevelActor* a = table[i];
            a->objId = ACTOR_NONE;
            Actor_ScaleRanges(a);
            a->value = Actor_GetValue(a);
            a->alert = 3;
            if (a->flags & ACTOR_STATIC)
                fixed[numFixed++] = a;
            else
                table[numMoving++] = a;
            RelocateRef(a, &a->name);
            RelocateRef(a, &a->watchers);
            if (!(a->flags & ACTOR_DATA_4C))
                RelocateRef(a, &a->model);
            if (g_LowMemory && g_LevelHasRooms && a->model != 0 && strcmp(Actor_Model(a), "theedian") == 0)
                Actor_SetModel(a, (const char*)RE_ADDR(0x0052AE78));     // "theedian_st"
            if (a->type == ACTORTYPE_MACHINE && strcmp(Actor_Model(a), "opee_lod_2") == 0) {
                if (g_LowMemory) {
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
        f->points = FilePointer(f, f->points);
        for (u32 i = 0; i < f->numPoints; i++) {
            RelocateEntry(f->points, i);
            LevelActor* a = f->points[i];
            RelocateRef(a, &a->name);
            Bounds_Add(&b, &a->pos);
        }
    } else {
        f->points = NULL;
    }

    if (f->numPaths > 0) {
        f->paths = FilePointer(f, f->paths);
        for (u32 i = 0; i < f->numPaths; i++) {
            RelocateEntry(f->paths, i);
            AiPathDef* p = f->paths[i];
            RelocateRef(p, &p->name);
            RelocateRef(p, &p->lengths);
            if (RECORD_POINTERS && p->numEvents != 0)
                p->events += (u32)(uintptr_t)p;
            p->users = ACTOR_NONE;
        }
    } else {
        f->paths = NULL;
    }

    if (f->numAreas > 0) {
        f->areas = FilePointer(f, f->areas);
        for (u32 i = 0; i < f->numAreas; i++) {
            RelocateEntry(f->areas, i);
            LevelActor* a = f->areas[i];
            if (a->name != 0) {
                RelocateRef(a, &a->name);
                a->unk_06 = ACTOR_NONE;
            }
        }
    } else {
        f->areas = NULL;
    }

    if (f->numZones > 0) {
        f->zones = FilePointer(f, f->zones);
        for (u32 i = 0; i < f->numZones; i++) {
            RelocateEntry(f->zones, i);
            LevelActor* a = f->zones[i];
            if (a->name != 0) {
                a->unk_06 = ACTOR_NONE;
                RelocateRef(a, &a->name);
            }
            if (a->type == ACTORTYPE_RADAR)
                Radar_AddToList(a);
            else if (a->type == ACTORTYPE_SPAWNER)
                AiSpawner_Destroy((AiSpawner*)a);
        }
    } else {
        f->zones = NULL;
    }

    if (f->numVolumes > 0) {
        f->volumes = FilePointer(f, f->volumes);
        for (u32 i = 0; i < f->numVolumes; i++) {
            RelocateEntry(f->volumes, i);
            LevelZone* p = f->volumes[i];
            RelocateRef(p, &p->name);
            if (RECORD_POINTERS) {
                p->planes += (u32)(uintptr_t)p;
                p->nodes += (u32)(uintptr_t)p;
            }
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
        Model_LoadPackage(name, NULL, g_LowMemory ? 4 : 1, g_SingleLevelTextures ? 0x30000000 : 0, 0x100000, 4, 0);
    Cutscene_Relocate();

    if (g_LightSet != NULL) {
        HalVec3* dir = &g_LightSet->sun.dir;
        if (g_HasGround && g_StartLevel != 8) {
            *dir = g_Map->lightDir;
        } else {
            if (g_HasGround || g_LevelHasRooms)
                *dir = (HalVec3){1.0f, 1.0f, 1.0f};
            else
                *dir = (HalVec3){1.0f, 0.0f, -1.0f};
            hal_VecNormalize(&g_LightSet->sun.dir);
        }
        g_LightSet->sun.color = (HalVec3){1.0f, 1.0f, 1.0f};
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
    case ACTORTYPE_STATIC: case ACTORTYPE_DSF: case ACTORTYPE_DBMBR: case ACTORTYPE_MACHINE: case ACTORTYPE_BDROID:
    case ACTORTYPE_DROIDEKA: case ACTORTYPE_STAP: case ACTORTYPE_TANK: case ACTORTYPE_MACHINE_ANIMATED:
    case ACTORTYPE_GUN_1E: case ACTORTYPE_GUN_1F: case ACTORTYPE_GUN_20: case ACTORTYPE_GUN_21:
    case ACTORTYPE_GUN_22: case ACTORTYPE_DRONE: case ACTORTYPE_FLAPPER: case ACTORTYPE_DSPHERE:
    case ACTORTYPE_POWERUP:
    case ACTORTYPE_GUN_2B: case ACTORTYPE_PATH_VEHICLE: case ACTORTYPE_SMG2A:
        return &actor->condition;
    }
    return NULL;
}
RE_HOOK(0x00482260, Actor_GetCondition);

// Parts of the records whose place depends on the type.
void* __fastcall Actor_GetPathBlock(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case ACTORTYPE_DSF: case ACTORTYPE_DBMBR: case ACTORTYPE_BDROID: case ACTORTYPE_DROIDEKA: case ACTORTYPE_STAP:
    case ACTORTYPE_TANK: case ACTORTYPE_SMG2A: return a + 0x80;
    case ACTORTYPE_MACHINE: return a + 0x8c;
    case ACTORTYPE_MACHINE_ANIMATED: return a + 0x98;
    case ACTORTYPE_DRONE: return a + 0xd0;
    case ACTORTYPE_FLAPPER: return a + 0xb0;
    case ACTORTYPE_PATH_VEHICLE: return a + 0x88;
    }
    return NULL;
}
RE_HOOK(0x004822E0, Actor_GetPathBlock);

void* __fastcall Actor_GetDodgeBlock(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case ACTORTYPE_DSF: case ACTORTYPE_DBMBR: case ACTORTYPE_STAP: case ACTORTYPE_SMG2A: return a + 0xa8;
    case ACTORTYPE_MACHINE: return a + 0xb4;
    case ACTORTYPE_MACHINE_ANIMATED: return a + 0xc0;
    case ACTORTYPE_PATH_VEHICLE: return a + 0xb0;
    }
    return NULL;
}
RE_HOOK(0x004823A0, Actor_GetDodgeBlock);

void* __fastcall Actor_GetWeaponBlock(LevelActor* actor)
{
    u8* a = (u8*)actor;
    switch (actor->type) {
    case ACTORTYPE_DSF: case ACTORTYPE_DBMBR: case ACTORTYPE_STAP: case ACTORTYPE_SMG2A: return a + 0xb8;
    case ACTORTYPE_MACHINE: return a + 0xc4;
    case ACTORTYPE_BDROID: return a + 0xbc;
    case ACTORTYPE_DROIDEKA: return a + 0xb0;
    case ACTORTYPE_TANK: case ACTORTYPE_DRONE: return a + 0xa8;
    case ACTORTYPE_MACHINE_ANIMATED: return a + 0xd0;
    case ACTORTYPE_GUN_1E: case ACTORTYPE_GUN_1F: case ACTORTYPE_GUN_20: case ACTORTYPE_GUN_21:
    case ACTORTYPE_GUN_22: case ACTORTYPE_GUN_2B: return a + 0x80;
    case ACTORTYPE_FLAPPER: return a + 0x88;
    case ACTORTYPE_PATH_VEHICLE: return a + 0xc0;
    }
    return NULL;
}
RE_HOOK(0x00482440, Actor_GetWeaponBlock);

s32 __fastcall Actor_GetValue(LevelActor* actor)
{
    ActorCondition* c = Actor_GetCondition(actor);
    if (c != NULL)
        return c->value;
    switch (actor->type) {
    case ACTORTYPE_PLAYER:
        if (actor->objId != ACTOR_NONE && Obj_Get(actor->objId) != NULL)
            return (s32)g_PlayerCraft->maxShield;
        break;
    case ACTORTYPE_WINDMILL: case ACTORTYPE_CORE_PART: case ACTORTYPE_WRECK: case ACTORTYPE_SEARCHLIGHT:
        return *(const s32*)&actor->condition;     // another block, for these types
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
    case ACTORTYPE_STATIC: flags = 0; priority = 0; handler = RE_CODE(0x00401253); break;
    case ACTORTYPE_DSF: case ACTORTYPE_DBMBR: case ACTORTYPE_SMG2A: handler = RE_CODE(0x00401C44); break;
    case ACTORTYPE_MACHINE: case ACTORTYPE_MACHINE_ANIMATED: flags = 4; handler = RE_CODE(0x00401B22); break;
    case ACTORTYPE_BDROID: handler = RE_CODE(0x00401CBC); break;
    case ACTORTYPE_WINDMILL: priority = 0x28; handler = RE_CODE(0x004029AF); break;
    case ACTORTYPE_DROIDEKA: handler = RE_CODE(0x00401537); break;
    case ACTORTYPE_STAP: handler = RE_CODE(0x00402DF6); break;
    case ACTORTYPE_TANK: handler = RE_CODE(0x00401F73); break;
    case ACTORTYPE_GUN_1E: case ACTORTYPE_GUN_1F: case ACTORTYPE_GUN_20: case ACTORTYPE_GUN_21:
    case ACTORTYPE_GUN_22: case ACTORTYPE_GUN_2B: handler = RE_CODE(0x004023BA); break;
    case ACTORTYPE_DRONE: handler = RE_CODE(0x0040254A); break;
    case ACTORTYPE_FLAPPER: handler = RE_CODE(0x00401EA6); break;
    case ACTORTYPE_DSPHERE: flags = 4; handler = RE_CODE(0x00402536); break;
    case ACTORTYPE_POWERUP: priority = 0x5a; handler = RE_CODE(0x0040237E); break;
    case ACTORTYPE_SCENERY: priority = 0x64; handler = RE_CODE(0x0040117C); break;
    case ACTORTYPE_CORE_PART: flags = 0; priority = 0; handler = RE_CODE(0x00402E7D); break;
    case ACTORTYPE_PATH_VEHICLE: priority = 0x5a; handler = RE_CODE(0x00402AD1); break;
    case ACTORTYPE_BANNER:
        if (g_LowMemory) {
            flags = 0;
            priority = 0;
        } else {
            flags = 1;
            priority = 0x64;
            handler = RE_CODE(0x0040185C);
        }
        break;
    case ACTORTYPE_WRECK: flags = 1; priority = 0x64; handler = RE_CODE(0x00401B1D); break;
    case ACTORTYPE_SEARCHLIGHT: priority = 0x28; handler = RE_CODE(0x0040103C); break;
    case ACTORTYPE_RUIN: flags = 1; priority = 0x64; handler = RE_CODE(0x004023B5); break;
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
    return Ai_IsTwo(bit - 0x80);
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
        if (a->name != 0 && strcmp(name, Actor_Name(a)) == 0)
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

// Of a path: the count, the lengths and the last of them but one.
void __fastcall L3d_GetList(const LevelFile* file, LevelPathList* out, const char* name)
{
    const AiPathDef* a = (const AiPathDef*)L3d_FindIn(file, name);
    if (a != NULL && out != NULL) {
        out->count = a->numPoints;
        out->lengths = Path_Lengths(a);
        out->speed = out->lengths[a->numPoints - 2];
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
        if (actor->flags & ACTOR_NOT_DRAWN)
            Obj_Get(id)->flags |= OBJF_NOT_DRAWN;
    }
    return id;
}
RE_HOOK(0x00482AA0, Actor_Spawn);

// Variants of the craft models, by name: a table of the original's data.
typedef struct CraftModel {
    u32 name;                   // +0x00 0 ends the table (RE_IMAGE_PTR)
    u32 file;
    u32 objFlags;
    u32 texFlags;
    u32 clearFlags, setFlags2, clearFlags2;
} CraftModel;
RE_LAYOUT(CraftModel, 0x1c);

#define g_CraftModels RE_IMAGE(0x00528BF0, CraftModel)

// Loads the model package of a craft. Returns 1, 0 when it is loaded already, -1 for an unknown name.
u32 __fastcall Actor_LoadCraftModel(const char* name)
{
    if (Model_Find(name) != NULL)
        return 0;
    s32 i = 0;
    while (g_CraftModels[i].name != 0 && strcmp(RE_IMAGE_PTR(g_CraftModels[i].name), name) != 0)
        i++;
    if (g_CraftModels[i].name == 0)
        return 0xffffffff;
    const CraftModel* m = &g_CraftModels[i];
    const char* file = RE_IMAGE_PTR(m->file);
    char path[64];
    strcpy(path, file);
    if (g_LowMemory) {
        sprintf(path, "%slo_HOB", file);
        if (gsys_ResourceExists(g_LevelResGroup, path))
            sprintf(path, "%slo", file);
        else
            strcpy(path, file);
    }
    u32 objFlags = m->objFlags;
    if (!g_LowMemory && (objFlags & 0x14) == 4)
        objFlags = (objFlags & ~4u) | 1;
    objFlags &= ~0x10u;
    u32 clear = m->clearFlags;
    if (g_StartLevel == 0x15)
        clear |= 0x2000;
    Model_LoadPackage(path, NULL, objFlags, m->texFlags | (g_SingleLevelTextures ? 0x30000000 : 0), clear, m->setFlags2,
                      m->clearFlags2);
    return 1;
}
RE_HOOK(0x00482B20, Actor_LoadCraftModel);
