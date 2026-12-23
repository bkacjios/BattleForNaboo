// The level actor file "<level>/dat": actor tables, the spawn grid around the viewer and the trigger zones.
// ghidra: 91
#pragma once
#include "hal/hal.h"

typedef u32 ObjId;

// Condition block of the actors that can wait for something (Actor_GetCondition).
typedef struct ActorCondition {
    s32 mode;                   /* +0x00 0: watched from a list wherever it is, else from its grid cell */
    u32 flagRef;                /* +0x04 level flag that must be set (LevelRef), 0 none */
    u32 counterRef;             /* +0x08 level counter that must have reached count, 0 none */
    s32 count;                  /* +0x0c */
    u32 script;                 /* +0x10 offset from the actor of the script run when it is destroyed, 0 none */
    s32 value;                  /* +0x14 returned by Actor_GetValue */
    s32 aiMode;                 /* +0x18 as in Ai_SetMode */
} ActorCondition;

// Records of the file. Only the fields the level code uses; the types differ in the rest.
typedef struct LevelActor {
    u16 type;                   /* +0x00 */
    u8 state;                   /* +0x02 non-zero: not despawned; for zones the shape */
    u8 owner;                   /* +0x03 in net games: below 0x80 one player's, else the other's */
    u16 id;                     /* +0x04 */
    u16 unk_06;
    u32 unk_08;
    char * P32 name;                 /* +0x0c */
    HalVec3 pos;                /* +0x10 */
    HalVec3 euler;              /* +0x1c degrees */
    HalVec3 scale;              /* +0x28 */
    char * P32 data_34;              /* +0x34 */
    u32 objId;                  /* +0x38 0xffff: none */
    u32 flags;                  /* +0x3c ACTOR_ */
    s32 value;                  /* +0x40 */
    u8 colour[4];               /* +0x44 */
    u8 unk_48;                  /* +0x48 */
    u8 unk_49[3];
    char * P32 model;                /* +0x4c */
    f32 range[5];               /* +0x50 distances, squared when loaded */
    ActorCondition condition;   /* +0x64 for the types Actor_GetCondition lists */
} LevelActor;

enum {
    ACTOR_DATA_4C = 0x002,          // +0x4c is not an offset to a model name
    ACTOR_NO_SPAWN = 0x004,
    ACTOR_STATIC = 0x008,           // in the second table; hidden and shown rather than destroyed
    ACTOR_UNK_200 = 0x200,          // its object gets flag 0x20
    ACTOR_UNK_400 = 0x400,          // never spawned again
    ACTOR_DESPAWNED = 0x800,
    ACTOR_WAITING = 0x4000,         // in a spawn cell or the watch list
};

// The head of the file. Tables are arrays of offsets (from the table) until L3d_Load makes them pointers.
typedef struct LevelFile {
    u32 numActors;              /* +0x00 without the static ones once loaded */
    LevelActor * P32* P32 actors;        /* +0x04 */
    u32 unk_08[2];
    u32 numPoints;              /* +0x10 */
    LevelActor * P32* P32 points;        /* +0x14 */
    u32 numPaths;               /* +0x18 */
    u8 * P32* P32 paths;                 /* +0x1c */
    u32 unk_20[4];
    u32 numAreas;               /* +0x30 */
    LevelActor * P32* P32 areas;         /* +0x34 */
    u32 numZones;               /* +0x38 */
    LevelActor * P32* P32 zones;         /* +0x3c */
    u32 num_40;                 /* +0x40 */
    u8 * P32* P32 table_44;              /* +0x44 */
    u32 unk_48[2];
    u32 numById;                /* +0x50 */
    LevelActor * P32* P32 byId;          /* +0x54 every record by id - 1; offsets from the file */
    u32 unk_58;
} LevelFile;

// Lists of the records waiting to be spawned.
typedef struct SpawnNode {
    u16 prev, next;             /* 0xffff: none */
    LevelActor * P32 actor;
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
void __cdecl L3d_Free(void);
LevelActor *__fastcall L3d_GetById(u16 id);
LevelActor *__fastcall L3d_FindByName(const char *name);
LevelActor *__fastcall L3d_FindIn(const LevelFile *file, const char *name);
void __fastcall L3d_GetList(const LevelFile *file, u32 *out, const char *name);
ActorCondition *__fastcall Actor_GetCondition(LevelActor *actor);
void *__fastcall Actor_GetBlock4822E0(LevelActor *actor);
void *__fastcall Actor_GetBlock4823A0(LevelActor *actor);
void *__fastcall Actor_GetBlock482440(LevelActor *actor);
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
u32 __fastcall Actor_SceneryHandler(void *obj, u32 msg, LevelActor *actor);
s32 __fastcall Actor_CollectObjects(ObjId *out, s32 max, LevelActor *actor, s32 count);
void __cdecl L3d_Nop_483FC0(void);

// l3d_zones.c
void __fastcall Zone_UpdateList(void *obj, const HalVec3 *pos);
u8 __fastcall Zone_InVolume(const u16 *nodes, const f32 *planes, const HalVec3 *pos);
// ghidra: off
void *__thiscall Players_Get(void *self, u32 index);
// ghidra: on
