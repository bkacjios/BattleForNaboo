// The AI record of the objects that fly, drive or walk on their own: health, movement, target choice and two guns.
// ghidra: 120
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "weapons/shot.h"
#include "world/l3d.h"
#include "world/spline.h"

struct AiPathDef;
struct AiRoamArea;

enum { AI_MAX_TARGETS = 8 };

// AiRec.flags
enum {
    AIF_OWN_HEALTH  = 0x01,     // the record holds the health; else the level actor's value does
    AIF_RESPAWN     = 0x02,     // the level actor can be made again
    AIF_DELETE      = 0x04,     // goes with the next update
    AIF_DESPAWN     = 0x08,     // goes when it is far from the players
    AIF_DODGES      = 0x10,     // when it is hit on its path
    AIF_ENEMY_SHOTS = 0x20,     // which bolts it fires
};

// AiRec.mode: whose side the object is on. The object lists and the targets depend on it.
enum { SIDE_FRIEND = 0, SIDE_ENEMY = 1, SIDE_NEUTRAL = 2, SIDE_NONE = 3 };

// AiRec.moveMode.
enum {
    AIMOVE_NONE = 0,
    AIMOVE_PATH = 1,
    AIMOVE_ROAM = 2,            // within a radius
    AIMOVE_ROAM_BOX = 3,        // within a box
    AIMOVE_COLLIDE = 4,         // goes on with its speed and slides along what it hits
    AIMOVE_CRASH = 6
};

// AiRec.moveFlags.
enum {
    MOVEF_FOLLOW_GROUND   = 0x4,
    MOVEF_ALIGN           = 0x10,   // with MOVEF_FOLLOW_GROUND: to the slope
    MOVEF_OWN_ORIENTATION = 0x100   // the path does not turn the object
};

// Of a droid that was hit or saw the player to those near it.
enum { MSG_ALARM = 0x1000 };

// ghidra: off
typedef u32 (__fastcall *AiGunCallback)(GameObj* obj, s32 burst);
// ghidra: on

typedef struct AiGun {
    f32   period;               /* +0x00 of a burst: the shot interval is period / shots */
    f32   pause;                /* +0x04 after a burst, 0 = none */
    f32   variance;             /* +0x08 random interval jitter */
    f32   timer;                /* +0x0c to the next shot */
    f32   delay;                /* +0x10 burst delay: the callback once per expiry */
    f32   damageScale;          /* +0x14 of gun 0: the object's damage scale */
    AiGunCallback callback;     /* +0x18 non-zero return detaches it */
    s16   shots;                /* +0x1c per burst, at least 1 */
    s16   shot;                 /* +0x1e */
    f32   fireRange;            /* +0x20 of the last line-of-fire test */
    s16   range;                /* +0x24 line-of-fire range */
    s16   unk_26;               /* +0x26 */
    s8    burst;                /* +0x28 delay expiries since the last shot */
    u8    blocked;              /* +0x29 */
    u8    cone;                 /* +0x2a degrees * 2.8222; also the wobble amplitude of gun 0 */
    u8    armed;                /* +0x2b 0 during the pause */
} AiGun;                        /* 0x2c */

typedef struct AiTarget {
    f32 cosLimit;               /* +0x00 view cone and range */
    f32 range;                  /* +0x04 */
    f32 cosLimit2;              /* +0x08 the second cone and range */
    f32 range2;                 /* +0x0c */
    f32 timer;                  /* +0x10 to the next choice */
    u16 actorId;                /* +0x14 fixed target actor, 0 or 0xffff none */
    u16 firstActorId;                 /* +0x16 */
    u32 id;                     /* +0x18 object id; bit 31: a static actor; 0xffff none */
    u8  active;                 /* +0x1c */
    u8  enabled;                /* +0x1d */
    u8  idleOnly;               /* +0x1e */
    u8  playerLock;             /* +0x1f */
} AiTarget;                     /* 0x20 */

// AiRec.move in mode 1: follow a path.
typedef struct AiPathState {
    f32 unk_00;
    f32 unk_04;
    f32 weaveScale;             /* +0x008 */
    HalVec3 groundUp;           /* +0x00c smoothed ground normal */
    SplineSet spline;           /* +0x018 of the path */
    SplinePoint point;          /* +0x024 */
    struct AiPathDef* path;     /* +0x06c */
    struct AiPathDef* next;     /* +0x070 */
    f32 speed;                  /* +0x074 */
    f32 dist;                   /* +0x078 along the path */
    f32 speedFrom;              /* +0x07c */
    f32 speedTo;                /* +0x080 */
    f32 blendT;                 /* +0x084 time, or the distance the blend ends at */
    f32 blendRate;              /* +0x088 per second, or the distance the blend spans */
    u8  blending;               /* +0x08c */
    u8  blendByDist;            /* +0x08d */
    u8  unk_8e;
    u8  rotFlags;               /* +0x08f PATHROT_ */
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
    struct AiRoamArea* area;           /* +0x30 */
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

typedef struct AiRec {
    void* page;                 /* +0x000 of the allocator */
    u8    slotCount;            /* +0x004 */
    u8    slot;                 /* +0x005 */
    u8    unk_006[2];
    u32   flags;                /* +0x008 AIF_ */
    union {                     /* +0x00c by moveMode */
        AiPathState path;       /* 1 */
        AiRoamState roam;       /* 2, 3 */
        AiCrashState crash;     /* 6 */
    } move;
    u16   moveFlags;            /* +0x1ac MOVEF_ */
    u8    moveMode;             /* +0x1ae AIMOVE_ */
    u8    lastMoveMode;            /* +0x1af the last movement that was set up */
    AiTarget target;            /* +0x1b0 */
    AiGun guns[2];              /* +0x1d0 */
    s32   health;               /* +0x228 with AIF_OWN_HEALTH */
    u32   objId;                /* +0x22c */
    LevelActor* actor;          /* +0x230 */
    ObjBody body;               /* +0x234 the object's frame */
    f32   threat;               /* +0x264 */
    u16   side;                 /* +0x268 SIDE_, mirrored in GameObj.flags bits 9-10 as 3 - mode */
    u16   unk_26a;
    struct AiSpawner* spawner;              /* +0x26c */
    u8    despawnCount;         /* +0x270 */
    u8    alert;                /* +0x271 */
    u8    unk_272[2];
    void* vars;                 /* +0x274 the object's own variables, right after the record */
} AiRec;                        /* 0x278 */
RE_CHECK_LAYOUT32(sizeof(AiRec) == 0x278, "AiRec");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiRec, move) == 0xc, "AiRec.move");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiRec, target) == 0x1b0, "AiRec.target");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiRec, body) == 0x234, "AiRec.body");

// A queued level script call.
typedef struct AiScriptCall {
    const void* script;         /* +0x00 */
    void* zone;                 /* +0x04 */
    u8 flag;                    /* +0x08 */
    u8 unk_09[3];
} AiScriptCall;                 /* 0x0c */

// The level actor's weapon block (Actor_GetWeaponBlock).
typedef struct AiWeaponDef {
    u32 targetId;               /* +0x00 fixed target actor */
    f32 coneDeg;                /* +0x04 as in Ai_InitTargeting */
    f32 range;                  /* +0x08 */
    f32 coneDeg2;               /* +0x0c */
    f32 range2;                 /* +0x10 */
    f32 period;                 /* +0x14 as in AiGun_Setup */
    s32 shots;                  /* +0x18 */
    f32 variance;               /* +0x1c */
    f32 turnRate;               /* +0x20 of the aim, as in Ai_TurnToTarget; 0 none */
    f32 pause;                  /* +0x24 */
} AiWeaponDef;
RE_LAYOUT(AiWeaponDef, 0x28);

// A level record that spawns actors.
typedef struct AiSpawner {
    u8 unk_00[0x24];
    u32 marked;                 /* +0x24 a bit for each id, set when it is destroyed */
    u32 unk_28;
    u32 script;                 /* +0x2c offset from the record of the script then run, 0 none */
    u32 counterRef;             /* +0x30 level counter of the spawned objects, 0 none */
    u32 ids[5];                 /* +0x34 the actors, 0 or 0xffff none */
} AiSpawner;
RE_LAYOUT(AiSpawner, 0x48);

// The level actor of type 0x1a: a group of others.
typedef struct AiGroupActor {
    u8 unk_00[0x64];
    u32 ids[20];                /* +0x64 0 none */
} AiGroupActor;

// Data of message 7: an order of a level script.
typedef struct AiOrderMsg {
    u8 kind;                    /* +0x00 0: arg says what to do; 2: a script command */
    u8 arg;                     /* +0x01 */
    u8 unk_02[2];
    const u8* command;      /* +0x04 of the script, for kind 2 */
} AiOrderMsg;

// Result of Ai_CollectTargets: what a ray hits, at most 8. The caller sets range.
typedef struct AiRayQuery {
    s16 count;                  /* +0x00 */
    u32 ids[AI_MAX_TARGETS];    /* +0x04 nearest first */
    f32 range;                  /* +0x24 */
    s16 done;                   /* +0x28 */
    f32 hitT;                   /* +0x2c of the last hit, along the ray */
    f32 dists[AI_MAX_TARGETS];  /* +0x30 */
    u32 iter;                   /* +0x50 */
    HalVec3 delta;              /* +0x54 */
    HalVec3 origin;             /* +0x60 */
} AiRayQuery;                   /* 0x6c */
RE_LAYOUT(AiRayQuery, 0x6c);

// Cone query of Ai_FindBestTarget.
typedef struct AiConeQuery {
    HalVec3 pos;                /* +0x00 */
    HalVec3 dir;                /* +0x0c */
    f32 coneDeg;                /* +0x18 half angle */
    f32 maxRange;               /* +0x1c */
    f32 minRange;               /* +0x20 */
    const u8* lists;            /* +0x24 indices of g_ObjLists, ended by 0xff */
    u32 ignoreId;               /* +0x28 */
    u8 skipFlag800;             /* +0x2c */
    u8 unk_2d[3];
    u32 ids[32];                /* +0x30 best first, ids[0] = 0xffff: none */
} AiConeQuery;                  /* 0xb0 */
RE_CHECK_LAYOUT32(sizeof(AiConeQuery) == 0xb0, "AiConeQuery");

// ai.c
u8 __fastcall Ai_QueueScript(const void* script, u8 flag, void* zone);
void __cdecl Ai_RunScripts(void);
void __cdecl Ai_ClearScripts(void);
s32 __fastcall Ai_CollectGroup(LevelActor** out, s32 max, LevelActor* actor, s32 count);
s32 __fastcall Ai_GetHealth(AiRec* ai);
s32 __fastcall Ai_SubHealth(AiRec* ai, s32 damage);
s32 __fastcall Ai_GetDamageTaken(AiRec* ai);
x87_ret __fastcall Ai_GetHealthPercent(AiRec* ai);
u8 __fastcall Ai_Damage(AiRec* ai, const DamageMsg* msg);
u8 __fastcall Ai_InRange(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit);
u8 __fastcall Ai_InRangeDist(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32* outDist);
u8 __fastcall Ai_InViewCone(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32 unused,
                            HalVec3* outAxis);
x87_ret __fastcall Ai_AngleTo(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis);
x87_ret __fastcall Ai_AngleToDist(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis, f32* outDist);
s32 __fastcall Ai_FindSameNear(ObjId* out, s32 max, GameObj* obj, f32 radius, ObjId list);
void __fastcall Ai_SetSide(AiRec* ai, s32 mode);
void __fastcall Obj_SetSide(GameObj* obj, s32 mode);
s32 __fastcall Ai_GetSide(AiRec* ai);
void __fastcall Ai_InitTargeting(AiRec* ai, f32 coneDeg, f32 range, f32 coneDeg2, f32 range2);
void __fastcall Ai_InitFromActor(AiRec* ai, AiGunCallback callback, s32 which, f32 a, f32 b, f32 cone);
void __fastcall Ai_SetFixedTarget(AiRec* ai, s32 actorId, s32 which);
u8 __fastcall Ai_SelectTarget(AiRec* ai, s32 cls, s32 cls2, f32 dt);
void __fastcall AiTarget_Clear(AiTarget* t);
u8 __fastcall AiTarget_Set(AiTarget* t, u32 id);
u32 __fastcall Ai_PickFromGroup(AiRec* ai, u32 actorId);
u8 __fastcall Ai_HasTarget(AiRec* ai);
u8 __fastcall Ai_TargetInRange2(AiRec* ai, const ObjFrame* frame);
u8 __fastcall Ai_TargetInRange(AiRec* ai, const ObjFrame* frame);
ObjFrame* __fastcall Ai_GetTargetFrame(AiRec* ai, ObjBody* out);
u32 __fastcall Ai_GetTargetId(AiRec* ai);
void __fastcall Ai_ClearTarget(AiRec* ai);
void __fastcall Obj_SetFlag40(GameObj* obj);
void __fastcall Obj_ClearFlag40(GameObj* obj);
void __fastcall AiGun_Setup(AiGun* gun, AiGunCallback callback, f32 period, f32 pause, f32 shots, f32 variance,
                            f32 a, f32 b, f32 cone);
void __fastcall Ai_SetupGun(AiRec* ai, AiGunCallback callback, f32 period, f32 pause, f32 shots, f32 variance,
                            s32 which, f32 a, f32 b, f32 cone);
void __fastcall AiGun_Update(AiRec* ai, AiGun* gun, f32 dt, u32 unused);
void __fastcall Ai_UpdateGun(AiRec* ai, s32 which, f32 dt, u32 unused);
u32 __fastcall Ai_FireWeapon(AiRec* ai, u32 type, const ObjFrame* frame, const HalVec3* size, u32 unused, f32 speed);
void __thiscall AiGun_SetDelay(AiGun* gun, f32 delay);
void __fastcall Ai_SetGunDelay(AiRec* ai, s32 which, f32 delay);
x87_ret __fastcall Ai_GetDamageScale(AiRec* ai);
u8 __thiscall Ai_SetDamageScale(AiRec* ai, f32 scale);
void __fastcall Ai_TurnToTarget(AiRec* ai, ObjFrame* frame, f32 shotSpeed, f32 rate);
void __fastcall Ai_Wobble(AiRec* ai, ObjFrame* frame, u8 keep);
s32 __fastcall Ai_CollectTargets(const ObjFrame* ray, ObjId list, AiRayQuery* q);
void __fastcall Ai_SortTargets(f32* keys, u32* ids, s32 lo, s32 hi);
s32 __fastcall Ai_FindBestTarget(AiConeQuery* q);
s32 __fastcall Obj_GetSide(ObjId id);
u8 __fastcall Ai_CheckLineOfFire(AiRec* ai, const ObjFrame* ray, uintptr_t which, f32* out);
u8 __fastcall Ai_CheckLineOfFireAhead(AiRec* ai, const ObjBody* from, f32 dist, uintptr_t which, f32* out);
void __fastcall Ai_LeadTarget(const ObjFrame* from, const ObjBody* target, f32 shotSpeed, HalVec3* out);
void __cdecl Ai_Nop_443F00(void);
u8 __fastcall Ai_IsTwo(s32 n);
ObjFrame* __fastcall Ai_GetTargetCentre(AiRec* ai, ObjBody* out, const HalVec3* offsetDir);
void __fastcall Ai_OffsetByRadius(HalVec3* pos, u32 id, const HalVec3* dir);
u8 __fastcall Ai_GetLeadDir(AiRec* ai, const HalVec3* from, HalVec3* out, f32 shotSpeed, const HalVec3* offsetDir);
s32 __fastcall Ai_AimAtTarget(AiRec* ai, ObjFrame* frame, f32 maxAngle, f32 spread, f32 shotSpeed);
x87_ret __fastcall Ai_GetTargetAngle(AiRec* ai);
void __fastcall Ai_SetAlert(AiRec* ai, u32 level);
