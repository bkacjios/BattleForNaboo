// The level actor file "<level>/dat": actor tables, the spawn grid around the viewer and the trigger zones.
// ghidra: 91
#pragma once
#include "hal/hal.h"
#include "world/record.h"

typedef u32 ObjId;

// Condition block of the actors that can wait for something (Actor_GetCondition).
typedef struct ActorCondition {
    s32 mode;                   /* +0x00 0: watched from a list wherever it is, else from its grid cell */
    u32 flagRef;                /* +0x04 level flag that must be set (LevelRef), 0 none */
    u32 counterRef;             /* +0x08 level counter that must have reached count, 0 none */
    s32 count;                  /* +0x0c */
    u32 script;                 /* +0x10 offset from the actor of the script run when it is destroyed, 0 none */
    s32 value;                  /* +0x14 returned by Actor_GetValue */
    s32 side;                 /* +0x18 as in Ai_SetSide */
} ActorCondition;

// LevelActor.type: what the record makes (Actor_GetHandler), and the zones.
enum {
    ACTORTYPE_PLAYER = 0x03,
    ACTORTYPE_STATIC = 0x08,
    ACTORTYPE_DSF = 0x09,           // vehicles, by their models
    ACTORTYPE_DBMBR = 0x0a,
    ACTORTYPE_MACHINE = 0x0b,
    ACTORTYPE_ZONE = 0x0c,          // 0x0c to 0x0e: an action when an actor enters or leaves
    ACTORTYPE_ZONE_D = 0x0d,
    ACTORTYPE_ZONE_E = 0x0e,
    ACTORTYPE_BOUNDARY = 0x0f,      // the player's craft is turned back
    ACTORTYPE_BDROID = 0x14,
    ACTORTYPE_WINDMILL = 0x15,
    ACTORTYPE_DROIDEKA = 0x16,
    ACTORTYPE_RADAR = 0x17,         // for the radar's list
    ACTORTYPE_STAP = 0x18,
    ACTORTYPE_TANK = 0x19,
    ACTORTYPE_GROUP = 0x1a,         // up to 20 other actors
    ACTORTYPE_MACHINE_ANIMATED = 0x1b,
    ACTORTYPE_SPAWNER = 0x1c,
    ACTORTYPE_GUN_1E = 0x1e,        // mounted guns
    ACTORTYPE_GUN_1F = 0x1f,
    ACTORTYPE_GUN_20 = 0x20,
    ACTORTYPE_GUN_21 = 0x21,
    ACTORTYPE_GUN_22 = 0x22,
    ACTORTYPE_HANGAR = 0x23,
    ACTORTYPE_DRONE = 0x24,
    ACTORTYPE_FLAPPER = 0x25,
    ACTORTYPE_DSPHERE = 0x27,
    ACTORTYPE_POWERUP = 0x28,
    ACTORTYPE_SCENERY = 0x29,
    ACTORTYPE_CORE_PART = 0x2a,     // a static actor of the reactor core
    ACTORTYPE_GUN_2B = 0x2b,
    ACTORTYPE_PATH_VEHICLE = 0x2c,
    ACTORTYPE_SMG2A = 0x2f,         // a vehicle
    ACTORTYPE_BANNER = 0x30,
    ACTORTYPE_WRECK = 0x32,
    ACTORTYPE_SEARCHLIGHT = 0x33,
    ACTORTYPE_RUIN = 0x34,
};

// Records of the file. Only the fields the level code uses; the types differ in the rest.
typedef struct LevelActor {
    u16 type;                   /* +0x00 ACTORTYPE_ */
    u8 state;                   /* +0x02 non-zero: not despawned; for zones the shape */
    u8 owner;                   /* +0x03 0x80 and more: only in cutscenes (Cutscene_Relocate) */
    u16 id;                     /* +0x04 */
    u16 unk_06;
    u32 unk_08;
    RecordRef name;             /* +0x0c text (Actor_Name) */
    HalVec3 pos;                /* +0x10 */
    HalVec3 euler;              /* +0x1c degrees */
    HalVec3 scale;              /* +0x28 */
    RecordRef watchers;         /* +0x34 (Actor_Watchers) the zones that watch it (Zone_UpdateList) */
    u32 objId;                  /* +0x38 0xffff: none */
    u32 flags;                  /* +0x3c ACTOR_ */
    s32 value;                  /* +0x40 */
    u8 colour[4];               /* +0x44 */
    u8 alert;                  /* +0x48 */
    u8 slot;                    /* +0x49 a static actor: 1 + its place among the drawn ones, 0 none */
    u16 sound;                  /* +0x4a a static actor: its loop */
    RecordRef model;            /* +0x4c its name (Actor_Model) */
    f32 range[5];               /* +0x50 distances, squared when loaded */
    ActorCondition condition;   /* +0x64 for the types Actor_GetCondition lists */
} LevelActor;
RE_LAYOUT(LevelActor, 0x80);
static inline char* Actor_Name(const void* actor) { return Record_At(actor, ((const LevelActor*)actor)->name); }
static inline char* Actor_Model(const LevelActor* actor) { return Record_At(actor, actor->model); }
static inline u32* Actor_Watchers(const LevelActor* actor) { return Record_At(actor, actor->watchers); }

// The points of a path (L3d_GetList).
typedef struct LevelPathList {
    s32 count;
    f32 * lengths;
    f32 speed;                  /* the last entry but one */
} LevelPathList;
RE_LAYOUT32(LevelPathList, 0xc);

// One action set of a zone.
typedef struct ZoneAction {
    u32 flagRef;                // flag to change, 0 none
    u32 flagOp;                 // 0 clear, 1 set, 2 toggle
    u32 counterRef;             // counter to add to
    s32 counterAdd;
    u32 script;                 // offset from the record, 0 none
} ZoneAction;

typedef struct ZoneBlock {
    u32 flagRef;                // only with this flag set
    u32 counterRef;             // and this counter at least count
    s32 count;
    u32 anyHeight;              // spheres and boxes: ignore y
    ZoneAction enter;
    ZoneAction leave;
} ZoneBlock;

// A zone: a record like LevelActor up to pos.
typedef struct LevelZone {
    u16 type;                   /* +0x00 ACTORTYPE_ZONE to _BOUNDARY */
    u8 shape;                   /* +0x02 ZONE_ */
    u8 unk_03;
    u16 id;                     /* +0x04 */
    u16 unk_06;
    u32 unk_08;
    RecordRef name;             /* +0x0c text (Actor_Name) */
    HalVec3 pos;                /* +0x10 centre of a sphere, lowest corner of a box */
    union {
        f32 radius;             /* +0x1c */
        RecordRef planes;       /* normal and distance (Zone_Planes) */
    };
    u32 unk_20;
    RecordRef nodes;            /* +0x24 (Zone_Nodes) the tree of planes; type 0xf: then the outline */
    union {                     /* +0x28 */
        ZoneBlock blockC;       /* type 0xc */
        struct {
            HalVec3 size;
            u32 unk_34[2];
            ZoneBlock block;    /* +0x3c */
        } d;                    /* type 0xd */
        struct {
            union {
                HalVec3 size;
                u32 outline;    /* where it is behind the nodes, in words: a count, then the points */
            };
            ZoneBlock block;    /* +0x34 */
            u32 outside;        /* +0x6c type 0xf: the craft is to stay out, not in */
            u32 flag;           /* +0x70 */
            u32 target;         /* +0x74 id of the actor the craft turns to, 0 or 0xffff none */
        } e;                    /* types 0xe and 0xf */
    };
} LevelZone;
RE_LAYOUT(LevelZone, 0x78);
static inline f32 (*Zone_Planes(const LevelZone* zone))[4] { return Record_At(zone, zone->planes); }
static inline u16* Zone_Nodes(const LevelZone* zone) { return Record_At(zone, zone->nodes); }

enum {
    ACTOR_DATA_4C = 0x002,          // +0x4c is not an offset to a model name
    ACTOR_NO_SPAWN = 0x004,
    ACTOR_STATIC = 0x008,           // in the second table; hidden and shown rather than destroyed
    ACTOR_NOT_DRAWN = 0x200,        // its object gets no message to draw
    ACTOR_NO_RESPAWN = 0x400,       // never spawned again
    ACTOR_DESPAWNED = 0x800,
    ACTOR_WAITING = 0x4000,         // in a spawn cell or the watch list
};

// The head of the file. Tables are arrays of offsets (from the table) until L3d_Load makes them pointers; with larger pointers
// it is a structure of its own (Level_Build).
typedef struct LevelFile {
    u32 numActors;              /* +0x00 without the static ones once loaded */
    LevelActor ** actors;        /* +0x04 */
    u32 unk_08[2];
    u32 numPoints;              /* +0x10 */
    LevelActor ** points;        /* +0x14 */
    u32 numPaths;               /* +0x18 */
    struct AiPathDef ** paths;                 /* +0x1c */
    u32 unk_20[4];
    u32 numAreas;               /* +0x30 */
    LevelActor ** areas;         /* +0x34 */
    u32 numZones;               /* +0x38 */
    LevelActor ** zones;         /* +0x3c */
    u32 numVolumes;                 /* +0x40 */
    LevelZone ** volumes;              /* +0x44 */
    u32 unk_48[2];
    u32 numById;                /* +0x50 */
    LevelActor ** byId;          /* +0x54 every record by id - 1; offsets from the file */
    u32 numCutscenes;           /* +0x58 */
    struct Cutscene * cutscenes; /* +0x5c */
    u32 songs;                  /* +0x60 offset in the file of the songs to load (Level_Songs) */
#if UINTPTR_MAX > 0xffffffffu
    u8 * file;                  /* the file, whose records are in use */
#endif
} LevelFile;
RE_LAYOUT32(LevelFile, 0x64);

// Lists of the records waiting to be spawned.
typedef struct SpawnNode {
    u16 prev, next;             /* 0xffff: none */
    LevelActor * actor;
} SpawnNode;

typedef struct SpawnGrid {
    u16 width, height;          /* +0x00 */
    f32 minX, maxX;             /* +0x04 */
    f32 minZ, maxZ;             /* +0x0c */
    f32 cellsPerUnit;           /* +0x14 */
    u16 cells[1];               /* +0x18 first node of each cell */
} SpawnGrid;

// Object handlers as the level code calls them.
typedef u32 (__fastcall *ActorHandlerFn)(void *obj, u32 msg, void *data);

u32 __fastcall L3d_Load(const char *level);
const u16 *Level_Songs(void);       // to load for the level, 0xffff ends them; NULL: none
void Actor_SetModel(LevelActor *actor, const char *name);   // a name that is not in the level file
void __cdecl L3d_Free(void);
LevelActor *__fastcall L3d_GetById(u16 id);
LevelActor *__fastcall L3d_FindByName(const char *name);
LevelActor *__fastcall L3d_FindIn(const LevelFile *file, const char *name);
void __fastcall L3d_GetList(const LevelFile *file, LevelPathList *out, const char *name);
ActorCondition *__fastcall Actor_GetCondition(LevelActor *actor);
void *__fastcall Actor_GetPathBlock(LevelActor *actor);
void *__fastcall Actor_GetDodgeBlock(LevelActor *actor);
void *__fastcall Actor_GetWeaponBlock(LevelActor *actor);
s32 __fastcall Actor_GetValue(LevelActor *actor);
ActorHandlerFn __fastcall Actor_GetHandler(const LevelActor *actor, u32 *outFlags, u8 *outPriority);
u8 __fastcall Actor_CheckCondition(LevelActor *actor);
u8 __fastcall LevelRef_TestFlag(u32 ref);
u8 __fastcall LevelRef_TestCounter(u32 ref, s32 count);
ObjId __fastcall Actor_Spawn(LevelActor *actor);
u32 __fastcall Actor_LoadCraftModel(const char *name);

// l3d_spawn.c
void __fastcall Spawn_AddToGrid(LevelActor *actor);
void __cdecl Spawn_Init(void);
void __cdecl Spawn_LoadTypes(void);
void __cdecl Spawn_Update(void);
u8 __fastcall Actor_Despawn(LevelActor *actor);
u8 __fastcall Actor_Requeue(LevelActor *actor);
u8 __fastcall Spawn_IsNear(const HalVec3 *pos);
struct GameObj;
u32 __fastcall Actor_SceneryHandler(struct GameObj *obj, u32 msg, LevelActor *actor);
s32 __fastcall Actor_CollectObjects(ObjId *out, s32 max, LevelActor *actor, s32 count);
void __cdecl L3d_Nop_483FC0(void);

// l3d_zones.c
void __fastcall Zone_UpdateList(void *actor, const HalVec3 *pos);
u8 __fastcall Zone_InVolume(const u16 *nodes, const f32 (*planes)[4], const HalVec3 *pos);
// ghidra: off
struct Players;
struct CraftVars *__thiscall Players_Get(struct Players *self, u32 index);
// ghidra: on
