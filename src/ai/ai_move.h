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
RE_LAYOUT32(AiPathBlock, 0x28);

// The level actor's block of the moves away from a hit (Actor_GetBlock4823A0).
typedef struct AiDodgeBlock {
    f32 boost;                  /* +0x00 amount */
    f32 boostTime;              /* +0x04 */
    f32 jink;                   /* +0x08 distance */
    f32 jinkTime;               /* +0x0c */
} AiDodgeBlock;

// A level actor run when an object reaches its path event: type 0x11 flag, counter and script, 0x12 speed,
// 0x13 orientation.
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

// A point of the path's spline as Spline_Eval (0x480600) writes it; the bank factor is its input.
typedef struct AiSplinePoint {
    HalVec3 pos;                /* +0x00 */
    HalVec3 unk_0c;
    HalVec3 unk_18;
    HalVec3 fwd;                /* +0x24 */
    HalVec3 up;                 /* +0x30 */
    f32 bank;                   /* +0x3c */
} AiSplinePoint;                /* 0x40 */

// AiRec.move in mode 1: follow a path.
typedef struct AiPathState {
    f32 unk_00;
    f32 unk_04;
    f32 weaveScale;             /* +0x008 */
    HalVec3 groundUp;           /* +0x00c smoothed ground normal */
    s32 numPoints;              /* +0x018 the spline: points and lengths */
    f32* lengths;               /* +0x01c */
    f32 pathSpeed;              /* +0x020 */
    AiSplinePoint point;        /* +0x024 */
    u32 unk_64;
    s32 unk_68;                 /* -1 */
    AiPathDef* path;            /* +0x06c */
    AiPathDef* next;            /* +0x070 */
    f32 speed;                  /* +0x074 */
    f32 dist;                   /* +0x078 along the path */
    f32 speedFrom;              /* +0x07c */
    f32 speedTo;                /* +0x080 */
    f32 blendT;                 /* +0x084 time, or the distance the blend ends at */
    f32 blendRate;              /* +0x088 per second, or the distance the blend spans */
    u8  blending;               /* +0x08c */
    u8  blendByDist;            /* +0x08d */
    u8  unk_8e;
    u8  rotFlags;               /* +0x08f 1 active, 2 by distance, 0x10 from the path, 0x20 to it, 0x40 hold */
    HalQuat rotFrom;            /* +0x090 */
    HalQuat rotTo;              /* +0x0a0 */
    f32 rotT;                   /* +0x0b0 */
    f32 rotRate;                /* +0x0b4 */
    u8  boostFlags;             /* +0x0b8 2 active */
    u8  unk_b9[3];
    f32 boostT;                 /* +0x0bc */
    f32 boostRate;              /* +0x0c0 */
    f32 boostWidth;             /* +0x0c4 */
    f32 boostAmount;            /* +0x0c8 */
    u8  waitFlag;               /* +0x0cc */
    u8  unk_cd[3];
    s32 ends;                   /* +0x0d0 paths finished */
    f32 height;                 /* +0x0d4 */
    s32 event;                  /* +0x0d8 next event */
    f32 eventDist;              /* +0x0dc */
    f32 bankArg;                /* +0x0e0 */
    f32 bankTarget;             /* +0x0e4 degrees */
    f32 bankTarget2;            /* +0x0e8 used instead when not 0 */
    f32 bankAngle;              /* +0x0ec */
    f32 bankRate;               /* +0x0f0 */
    f32 bankTime;               /* +0x0f4 2.0 */
    f32 bobStep;                /* +0x0f8 0.05 */
    f32 weaveStep;              /* +0x0fc 0.022 */
    f32 bobScale;               /* +0x100 */
    f32 bob;                    /* +0x104 0..1, angle as half turns */
    f32 bobTo;                  /* +0x108 */
    f32 bobTimer;               /* +0x10c in seconds */
    f32 bobPhase;               /* +0x110 */
    f32 bobDelta;               /* +0x114 */
    f32 bobFrom;                /* +0x118 */
    f32 weave;                  /* +0x11c degrees */
    f32 weaveTo;                /* +0x120 */
    f32 weaveTimer;             /* +0x124 */
    f32 weavePhase;             /* +0x128 */
    f32 weaveDelta;             /* +0x12c */
    f32 weaveFrom;              /* +0x130 */
    HalVec3 lastMove;           /* +0x134 offset and velocity of the last frame */
    HalQuat turn;               /* +0x140 the turn applied to the frame last */
    f32 maxTurn;                /* +0x150 degrees */
    HalVec3 pos;                /* +0x154 point of the path, without the offsets */
    f32 radius;                 /* +0x160 */
    f32 angle;                  /* +0x164 */
    f32 jinkAngle;              /* +0x168 */
    f32 jink;                   /* +0x16c distance, 0 = none */
    f32 jinkT;                  /* +0x170 */
    f32 jinkRate;               /* +0x174 */
    f32 jinkWidth;              /* +0x178 */
    f32 swayAmp;                /* +0x17c vertical sway */
    f32 swayRate;               /* +0x180 */
    f32 swayPhase;              /* +0x184 */
    u8  swayKind;               /* +0x188 0 sine, 1 half sine */
    u8  swaying;                /* +0x189 */
    u8  unk_18a[2];
    f32 rollRate;               /* +0x18c */
    f32 roll;                   /* +0x190 0..1 */
    u8  unk_194;                /* +0x194 set by AiMove_447000 */
    u8  unk_195;
    u8  unk_196;
    u8  unk_197;
    u32 unk_198;
    u32 unk_19c;
} AiPathState;                  /* 0x1a0 */
RE_CHECK_LAYOUT32(sizeof(AiPathState) == 0x1a0, "AiPathState");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiPathState, path) == 0x6c, "AiPathState.path");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiPathState, turn) == 0x140, "AiPathState.turn");

// The level record of the area of modes 2 and 3.
typedef struct AiRoamArea {
    u8  unk_00[0x10];
    HalVec3 pos;                /* +0x10 centre (mode 2), corner (mode 3) */
    f32 radius;                 /* +0x1c mode 2 */
    u8  unk_20[8];
    HalVec3 size;               /* +0x28 mode 3 */
} AiRoamArea;

// AiRec.move in modes 2 (within a radius) and 3 (within a box).
typedef struct AiRoamState {
    HalVec3 dir;                /* +0x00 wanted direction */
    f32 turnBase;               /* +0x0c */
    f32 turnRate;               /* +0x10 */
    f32 speed;                  /* +0x14 */
    f32 timer;                  /* +0x18 to the next random turn */
    f32 angle;                  /* +0x1c */
    f32 angleVar;               /* +0x20 */
    f32 period;                 /* +0x24 0 = no random turns */
    f32 periodVar;              /* +0x28 */
    f32 randomRate;             /* +0x2c turn rate of a random turn */
    AiRoamArea* area;           /* +0x30 */
    u8  turning;                /* +0x34 */
    u8  turned;                 /* +0x35 */
} AiRoamState;

// AiRec.move in mode 6: the object is falling.
typedef struct AiCrashState {
    u8  done;                   /* +0x00 */
    u8  phase;                  /* +0x01 0 falling, 1 sliding, 2 spiralling */
    u8  unk_02[2];
    u32 spin;                   /* +0x04 4 about fwd, 8 about the side axis */
    f32 slideTime;              /* +0x08 */
    u8  unk_0c[0x10];
    HalVec3 axis;               /* +0x1c of the spiral */
    u32 emitter;                /* +0x28 0xffff none */
    u32 unk_2c;                 /* 0xffff */
} AiCrashState;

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
void __fastcall AiMove_Hit(AiRec* ai, const AiHitMsg* msg);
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
