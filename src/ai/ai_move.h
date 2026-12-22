// The level file records the AI movement reads.
// ghidra: 121
#pragma once
#include "hal/hal.h"
#include "ai/ai.h"

// An event on a path: an actor id when the object reaches the distance.
typedef struct AiPathEvent {
    f32 at;                     /* +0x00 */
    u32 actorId;                /* +0x04 */
} AiPathEvent;

typedef struct AiPathDef {
    u32 unk_00;
    u16 id;                     /* +0x04 */
    u16 unk_06;
    u8  unk_08[8];
    HalVec3 pos;                /* +0x10 origin of the spline points */
    s32 numPoints;              /* +0x1c */
    u32 unk_20;
    f32* lengths;               /* +0x24 as many floats; [n - 2] the speed, [n - 3] the length */
    s32 numEvents;              /* +0x28 */
    AiPathEvent* events;        /* +0x2c */
    u32 users;                  /* +0x30 head of the list in g_AiPathUsers, 0xffff none */
} AiPathDef;

// The level actor's path block (Actor_GetBlock4822E0).
typedef struct AiPathBlock {
    u32 pathId;                 /* +0x00 */
    f32 speed;                  /* +0x04 */
    u32 counterRef;             /* +0x08 */
    u32 arg_0c;                 /* +0x0c */
    f32 arg_10;                 /* +0x10 */
    f32 arg_14;                 /* +0x14 */
    f32 start;                  /* +0x18 fraction of the length */
    f32 arg_1c;                 /* +0x1c */
    f32 arg_20;                 /* +0x20 */
} AiPathBlock;

// A node of the lists of objects on a path, one per actor of the level.
typedef struct AiPathUser {
    u16 prev;
    u16 next;
    u32 objId;
} AiPathUser;

// ai_sys.c
void __cdecl AiSys_Init(void);
void __cdecl AiSys_Shutdown(void);
void __cdecl Ai_UpdateThreat(void);
u8 __fastcall AiSys_Create(AiRec** out, GameObj* obj, LevelActor* actor, s32 varsSize, void* init, void* param);
AiRec* __fastcall AiSys_AllocRec(s32 size);
u8 __fastcall AiSys_Remove(AiRec** rec);
void __fastcall AiSys_FreeRec(AiRec* ai);
void __fastcall Ai_Destroyed(AiRec* ai);
void __fastcall Ai_UpdateRoom(AiRec* ai);
void __fastcall Ai_DeleteIfMarked(AiRec* ai);
u8 __fastcall Ai_CheckDespawn(AiRec* ai);
void __fastcall AiSpawner_Destroy(void* spawner);
u8 __fastcall AiSpawner_Spawn(void* spawner, s32 which);
void __fastcall Ai_HandleMessage(ObjId id, const u8* msg);
void __cdecl AiPath_InitUsers(void);
void __fastcall AiPath_AddUser(AiPathDef* path, AiRec* ai);
void __fastcall AiPath_RemoveUser(AiPathDef* path, AiRec* ai);
