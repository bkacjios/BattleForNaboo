// The AI record of the objects that fly, drive or walk on their own: health, movement, target choice and two guns.
// ghidra: 120
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "world/l3d.h"

enum { AI_MAX_TARGETS = 8 };

// AiRec.flags
enum {
    AIF_OWN_HEALTH = 0x01,      // the record holds the health; else the level actor's value does
    AIF_UNK_2      = 0x02,
    AIF_UNK_4      = 0x04,
    AIF_UNK_8      = 0x08,
    AIF_UNK_10     = 0x10,
    AIF_UNK_20     = 0x20,
};

typedef struct AiGun {
    f32   period;               /* +0x00 of a burst: the shot interval is period / shots */
    f32   pause;                /* +0x04 after a burst, 0 = none */
    f32   variance;             /* +0x08 random interval jitter */
    f32   timer;                /* +0x0c to the next shot */
    f32   delay;                /* +0x10 burst delay: the callback once per expiry */
    f32   damageScale;          /* +0x14 of gun 0: the object's damage scale */
    void* P32 callback;             /* +0x18 AiGunCallback; non-zero return detaches it */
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
    u16 unk_16;                 /* +0x16 */
    u32 id;                     /* +0x18 object id; bit 31: a static actor; 0xffff none */
    u8  active;                 /* +0x1c */
    u8  enabled;                /* +0x1d */
    u8  idleOnly;               /* +0x1e */
    u8  playerLock;             /* +0x1f */
} AiTarget;                     /* 0x20 */

typedef struct AiRec {
    void* P32 page;                 /* +0x000 of the allocator */
    u8    slotCount;            /* +0x004 */
    u8    slot;                 /* +0x005 */
    u8    unk_006[2];
    u32   flags;                /* +0x008 AIF_ */
    u8    move[0x1a0];          /* +0x00c by moveMode, see ai_movement.h */
    u16   moveFlags;            /* +0x1ac */
    u8    moveMode;             /* +0x1ae 1 path */
    u8    moveMode2;            /* +0x1af */
    AiTarget target;            /* +0x1b0 */
    AiGun guns[2];              /* +0x1d0 */
    s32   health;               /* +0x228 with AIF_OWN_HEALTH */
    u32   objId;                /* +0x22c */
    LevelActor* P32 actor;          /* +0x230 */
    ObjBody body;               /* +0x234 the object's frame */
    f32   threat;               /* +0x264 */
    u16   mode;                 /* +0x268 0..3, mirrored in GameObj.flags bits 9-10 as 3 - mode */
    u16   unk_26a;
    struct AiSpawner* P32 spawner;              /* +0x26c */
    u8    despawnCount;         /* +0x270 */
    u8    alert;                /* +0x271 */
    u8    unk_272[2];
    void* P32 vars;                 /* +0x274 the object's own variables, right after the record */
} AiRec;                        /* 0x278 */
_Static_assert(sizeof(AiRec) == 0x278, "AiRec");
_Static_assert(__builtin_offsetof(AiRec, target) == 0x1b0, "AiRec.target");
_Static_assert(__builtin_offsetof(AiRec, body) == 0x234, "AiRec.body");

// A queued level script call.
typedef struct AiScriptCall {
    const void* P32 script;         /* +0x00 */
    void* P32 zone;                 /* +0x04 */
    u8 flag;                    /* +0x08 */
    u8 unk_09[3];
} AiScriptCall;                 /* 0x0c */

// The level actor's weapon block (Actor_GetBlock482440).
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

// The hit message as far as Ai_Damage reads it.
typedef struct AiHitMsg {
    u32 unk_00;
    u32 sourceId;               /* +0x04 */
    u16 unk_08;
    u16 damage;                 /* +0x0a */
} AiHitMsg;

// A level record that spawns actors.
typedef struct AiSpawner {
    u8 unk_00[0x24];
    u32 marked;                 /* +0x24 a bit for each id, set when it is destroyed */
    u32 unk_28;
    u32 script;                 /* +0x2c offset from the record of the script then run, 0 none */
    u32 counterRef;             /* +0x30 level counter of the spawned objects, 0 none */
    u32 ids[5];                 /* +0x34 the actors, 0 or 0xffff none */
} AiSpawner;
RE_LAYOUT32(AiSpawner, 0x48);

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
    const u8* P32 command;      /* +0x04 of the script, for kind 2 */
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
_Static_assert(sizeof(AiRayQuery) == 0x6c, "AiRayQuery");

// Cone query of Ai_FindBestTarget.
typedef struct AiConeQuery {
    HalVec3 pos;                /* +0x00 */
    HalVec3 dir;                /* +0x0c */
    f32 coneDeg;                /* +0x18 half angle */
    f32 maxRange;               /* +0x1c */
    f32 minRange;               /* +0x20 */
    const u8* P32 lists;            /* +0x24 indices of g_ObjLists, ended by 0xff */
    u32 ignoreId;               /* +0x28 */
    u8 skipFlag800;             /* +0x2c */
    u8 unk_2d[3];
    u32 ids[32];                /* +0x30 best first, ids[0] = 0xffff: none */
} AiConeQuery;                  /* 0xb0 */
_Static_assert(sizeof(AiConeQuery) == 0xb0, "AiConeQuery");

// ghidra: off
typedef u32 (__fastcall *AiGunCallback)(GameObj* obj, s32 burst);
// ghidra: on

// ai.c
u8 __fastcall Ai_QueueScript(const void* script, u8 flag, void* zone);
void __cdecl Ai_RunScripts(void);
void __cdecl Ai_ClearScripts(void);
s32 __fastcall Ai_CollectGroup(LevelActor* P32* out, s32 max, LevelActor* actor, s32 count);
s32 __fastcall Ai_GetHealth(AiRec* ai);
s32 __fastcall Ai_SubHealth(AiRec* ai, s32 damage);
s32 __fastcall Ai_GetDamageTaken(AiRec* ai);
x87_ret __fastcall Ai_GetHealthPercent(AiRec* ai);
u8 __fastcall Ai_Damage(AiRec* ai, const AiHitMsg* msg);
u8 __fastcall Ai_InRange(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit);
u8 __fastcall Ai_InRangeDist(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32* outDist);
u8 __fastcall Ai_InViewCone(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32 unused,
                            HalVec3* outAxis);
x87_ret __fastcall Ai_AngleTo(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis);
x87_ret __fastcall Ai_AngleToDist(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis, f32* outDist);
s32 __fastcall Ai_FindSameNear(ObjId* out, s32 max, GameObj* obj, f32 radius, ObjId list);
void __fastcall Ai_SetMode(AiRec* ai, s32 mode);
void __fastcall Obj_SetAiMode(GameObj* obj, s32 mode);
s32 __fastcall Ai_GetMode(AiRec* ai);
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
s32 __fastcall Obj_GetAiMode(ObjId id);
u8 __fastcall Ai_CheckLineOfFire(AiRec* ai, const ObjFrame* ray, s32 which, f32* out);
u8 __fastcall Ai_CheckLineOfFireAhead(AiRec* ai, const ObjBody* from, f32 dist, s32 which, f32* out);
void __fastcall Ai_LeadTarget(const ObjFrame* from, const ObjBody* target, f32 shotSpeed, HalVec3* out);
void __cdecl Ai_Nop_443F00(void);
u8 __fastcall Ai_IsTwo(s32 n);
ObjFrame* __fastcall Ai_GetTargetCentre(AiRec* ai, ObjBody* out, const HalVec3* offsetDir);
void __fastcall Ai_OffsetByRadius(HalVec3* pos, u32 id, const HalVec3* dir);
u8 __fastcall Ai_GetLeadDir(AiRec* ai, const HalVec3* from, HalVec3* out, f32 shotSpeed, const HalVec3* offsetDir);
s32 __fastcall Ai_AimAtTarget(AiRec* ai, ObjFrame* frame, f32 maxAngle, f32 spread, f32 shotSpeed);
x87_ret __fastcall Ai_GetTargetAngle(AiRec* ai);
void __fastcall Ai_SetAlert(AiRec* ai, u32 level);
