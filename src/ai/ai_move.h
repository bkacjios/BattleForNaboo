// Movement of the AI objects and the level records it reads.
// ghidra: 121
#pragma once
#include "hal/hal.h"
#include "ai/ai.h"

// An event on a path: an actor id when the object reaches the distance.
typedef struct AiPathEvent {
    f32 at;                     /* +0x00 */
    u32 actorId;                /* +0x04 */
} AiPathEvent;

// A branch taken at the end of a path, when its flag and counter conditions hold.
typedef struct AiPathBranch {
    u32 flagRef;                /* +0x00 level flag, 0 = none */
    u32 counterRef;             /* +0x04 level counter, 0 = none */
    u32 op;                     /* +0x08 0 >=, 1 >, 2 ==, 3 !=, 4 <, 5 <= */
    s32 count;                  /* +0x0c */
    u32 pathId;                 /* +0x10 0 or 0xffff: none */
} AiPathBranch;

typedef struct AiPathDef {
    u32 unk_00;
    u16 id;                     /* +0x04 */
    u16 unk_06;
    u32 unk_08;
    RecordRef name;             /* +0x0c (Actor_Name) */
    HalVec3 pos;                /* +0x10 origin of the spline points */
    s32 numPoints;              /* +0x1c */
    u32 unk_20;
    RecordRef lengths;          /* +0x24 (Path_Lengths) as many floats; [n - 2] the speed, [n - 3] the length */
    s32 numEvents;              /* +0x28 */
    RecordRef events;           /* +0x2c (Path_Events) */
    u32 users;                  /* +0x30 head of the list in g_AiPathUsers, 0xffff none */
    u8  unk_34[0x10];
    u32 endCounterRef;          /* +0x44 counter added to at the end */
    s32 endCounterAdd;          /* +0x48 */
    u32 endFlagRef;             /* +0x4c flag changed at the end */
    u32 endFlagOp;              /* +0x50 0 clear, 1 set, 2 toggle */
    u32 endScript;              /* +0x54 offset from the record, 0 none */
    u32 noBranch;               /* +0x58 */
    AiPathBranch branches[4];   /* +0x5c */
} AiPathDef;
static inline f32* Path_Lengths(const AiPathDef* path) { return Record_At(path, path->lengths); }
static inline AiPathEvent* Path_Events(const AiPathDef* path) { return Record_At(path, path->events); }

// The level actor's path block (Actor_GetBlock4822E0).
typedef struct AiPathBlock {
    u32 pathId;                 /* +0x00 */
    f32 speed;                  /* +0x04 */
    u32 waitRef;                /* +0x08 level flag the object waits for, 0 = none */
    f32 bank;                   /* +0x0c */
    f32 radius;                 /* +0x10 sideways offset from the path */
    f32 angle;                  /* +0x14 of the offset about the direction */
    f32 start;                  /* +0x18 fraction of the length */
    f32 bankArg;                /* +0x1c */
    f32 height;                 /* +0x20 above the ground, 0 = none */
    u32 unk_24;
} AiPathBlock;
RE_LAYOUT(AiPathBlock, 0x28);

// The level actor's block of the moves away from a hit (Actor_GetBlock4823A0).
typedef struct AiDodgeBlock {
    f32 boost;                  /* +0x00 amount */
    f32 boostTime;              /* +0x04 */
    f32 jink;                   /* +0x08 distance */
    f32 jinkTime;               /* +0x0c */
} AiDodgeBlock;

// AiPathState.rotFlags.
enum {
    PATHROT_ACTIVE      = 0x1,
    PATHROT_BY_DISTANCE = 0x2,      // not by time
    PATHROT_FROM_PATH   = 0x10,     // the turn starts at the path's orientation
    PATHROT_TO_PATH     = 0x20,     // the turn ends at it
    PATHROT_HOLD        = 0x40      // the turn is over, its orientation stays
};

// A level actor run when an object reaches its path event. Its types:
enum { PATHEVENT_FLAGS = 0x11 /* flag, counter and script */, PATHEVENT_SPEED = 0x12, PATHEVENT_TURN = 0x13 };
typedef union AiEventArg {
    u32 u;
    f32 f;
} AiEventArg;

typedef struct AiEventActor {
    u16 type;                   /* +0x00 */
    u8  unk_02[0x1a];
    HalVec3 euler;              /* +0x1c */
    u8  unk_28[0x40];
    u32 flagRef;                /* +0x68 condition: level flag, 0 = none */
    u32 counterRef;             /* +0x6c condition: counter >= counterMin */
    s32 counterMin;             /* +0x70 */
    AiEventArg a;               /* +0x74 11: flag; 12: speed; 13: follow the path's own orientation */
    AiEventArg b;               /* +0x78 11: flag op; 12: speed is a factor; 13: must be 0 */
    AiEventArg c;               /* +0x7c 11: counter; 12: blend time; 13: turn time */
    AiEventArg d;               /* +0x80 11: counter add; 12 and 13: actor id of the event to end at */
    AiEventArg e;               /* +0x84 11: script offset */
} AiEventActor;

// The level record of the area of modes 2 and 3.
typedef struct AiRoamArea {
    u8  unk_00[0x10];
    HalVec3 pos;                /* +0x10 centre (mode 2), corner (mode 3) */
    f32 radius;                 /* +0x1c mode 2 */
    u8  unk_20[8];
    HalVec3 size;               /* +0x28 mode 3 */
} AiRoamArea;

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
// ghidra: off
typedef void (__fastcall *AiInitFn)(GameObj* obj, void* vars, void* param);
// ghidra: on
u8 __fastcall AiSys_Create(AiRec** out, GameObj* obj, LevelActor* actor, s32 varsSize, AiInitFn init, void* param);
AiRec* __fastcall AiSys_AllocRec(s32 size);
u8 __fastcall AiSys_Remove(AiRec** rec);
void __fastcall AiSys_FreeRec(AiRec* ai);
void __fastcall Ai_Destroyed(AiRec* ai);
void __fastcall Ai_UpdateRoom(AiRec* ai);
void __fastcall Ai_DeleteIfMarked(AiRec* ai);
u8 __fastcall Ai_CheckDespawn(AiRec* ai);
void __fastcall AiSpawner_Destroy(AiSpawner* spawner);
u8 __fastcall AiSpawner_Spawn(AiSpawner* spawner, s32 which);
void __fastcall Ai_HandleMessage(ObjId id, const u8* msg);
void __cdecl AiPath_InitUsers(void);
void __fastcall AiPath_AddUser(AiPathDef* path, AiRec* ai);
void __fastcall AiPath_RemoveUser(AiPathDef* path, AiRec* ai);

// ai_move.c
u8 __fastcall AiMove_StartFromActor(AiRec* ai, LevelActor* actor);
u8 __fastcall AiMove_StartPathById(AiRec* ai, u32 pathId, f32 speed, f32 start, f32 radius, f32 angle, f32 bankArg);
u8 __fastcall AiMove_StartPath(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle, f32 bankArg,
                               u8 reset);
u8 __fastcall AiMove_StartPathReset(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle,
                                    f32 bankArg);
u8 __fastcall AiMove_StartPathKeep(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle,
                                   f32 bankArg);
u8 __thiscall AiMove_SetBank(AiRec* ai, f32 target, f32 bobScale, f32 maxTurn);
void __fastcall AiMove_RandomOffset(AiRec* ai, const HalVec3* offset);
void __fastcall AiMove_Hit(AiRec* ai, const DamageMsg* msg);
void __thiscall AiMove_Update(AiRec* ai, f32 dt);
u8 __fastcall AiMove_447000(AiRec* ai, u8 a, u32 b, u32 c, u32 d, u32 e);
void __fastcall AiMove_ChangeFlags(AiRec* ai, u16 set, u32 clear);
void __fastcall AiMove_FullRoll(AiRec* ai);
u8 __fastcall AiMove_SetMode(AiRec* ai, u8 mode);
void __fastcall AiMove_SetSpeed(AiRec* ai, u8 byDist, f32 speed, f32 arg);
x87_ret __fastcall AiMove_GetSpeed(AiRec* ai);
void __fastcall AiMove_Stop(AiRec* ai);
x87_ret __thiscall AiMove_SetHeight(AiRec* ai, f32 height);
u8 __fastcall AiMove_SetSway(AiRec* ai, u32 kind, f32 amp, f32 period, f32 phase);

// ai_path.c
void __fastcall AiPath_RunEvent(AiRec* ai, u16 actorId);
u8 __thiscall AiMove_UpdatePath(AiRec* ai, f32 dt);
u8 __fastcall AiPath_ChooseNext(AiRec* ai, AiPathState* m);
void __fastcall AiMove_PathSpline(AiRec* ai, AiPathState* m, ObjFrame* frame, f32 dt);
x87_ret __stdcall AiMove_EaseCurve(f32 t, f32 width);

// ai_roam.c
u8 __fastcall AiMove_StartRoam(AiRec* ai, AiRoamArea* area, f32 speed, f32 turnRate);
u8 __fastcall AiMove_SetRoamTurns(AiRec* ai, u32 unused, f32 period, f32 periodVar, f32 angle, f32 angleVar,
                                  f32 rate);
void __thiscall AiMove_UpdateRoam(AiRec* ai, f32 dt);
u8 __fastcall AiMove_StartRoamBox(AiRec* ai, AiRoamArea* area, f32 speed, f32 turnRate);
u8 __fastcall AiMove_SetRoamBoxTurns(AiRec* ai, u32 unused, f32 period, f32 periodVar, f32 angle, f32 angleVar,
                                     f32 rate);
void __thiscall AiMove_UpdateRoamBox(AiRec* ai, f32 dt);

// ai_crash.c
void __fastcall Ai_TrackRoom(AiRec* ai, const HalVec3* prevPos);
void __fastcall AiMove_StartCrash(AiRec* ai, const ObjId* srcId, u32 spinMask);
u8 __fastcall AiMove_CrashDone(AiRec* ai);
void __thiscall AiMove_UpdateCrash(AiRec* ai, f32 dt);
void __fastcall Frame_SetQuat(ObjFrame* f, const HalQuat* q);
void __fastcall AiQuat_FromDirUp(HalQuat* out, const HalVec3* fwd, const HalVec3* up);
