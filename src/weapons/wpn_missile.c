// Missiles: the handler, warning sounds, targets, splitting into seven and steering.
#include "re/hook.h"
#include "musyx/lib.h"
#include "craft/players.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/random.h"
#include "main/sfx.h"
#include "weapons/explosions.h"
#include "weapons/shot.h"
#include "weapons/weapons.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_Unk_54310c     RE_GLOBAL(0x0054310C, u8)
#define g_WeaponModelNames RE_ARRAY(0x0052BB78, const char* P32)    // 14
#define g_ModelLodDist   RE_ADDR(0x0052BC40)
#define g_ParticlePal    RE_GLOBAL(0x00559B88, u32* P32)
#define g_LaserList      RE_GLOBAL(0x005430D4, ObjId)
#define g_BombList       RE_GLOBAL(0x005430D8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_PlayerHits     RE_GLOBAL(0x00543814, u32)
#define g_PlayerObjIds   RE_ARRAY(0x0054C708, u32)    // 2
#define g_Listener       RE_GLOBAL(0x00549158, HalVec3)
#define g_FlySlotCount   RE_GLOBAL(0x0054CAB0, u8)
#define g_FlySlots       RE_ARRAY(0x0054CBD8, u8)     // 4
#define g_FlyEmitters    RE_ADDR(0x0054CAB8)          // 4 of 0x48 bytes

// The variables of a missile object.
typedef struct MissileVars {
    ModelInst* P32 inst;
    ObjBody body;               /* +0x04 pos, fwd, up, vel */
    HalVec3 size;               /* +0x34 */
    f32 age;                    /* +0x40 seconds; 10000 is added while it waits to be launched */
    u32 ownerId;                /* +0x44 */
    u16 damage;                 /* +0x48 */
    u16 type;                   /* +0x4a the low five bits; MISF_ above them */
    u32 targetId;               /* +0x4c 0xffff = none */
    u8 homing;                  /* +0x50 */
    u8 hasTarget;               /* +0x51 homing starts at armTime */
    u8 expired;                 /* +0x52 */
    u8 avoidGround;             /* +0x53 */
    f32 life;                   /* +0x54 seconds; 0 = explode now */
    f32 speed;                  /* +0x58 */
    f32 accel;                  /* +0x5c */
    f32 steerTimer;             /* +0x60 */
    f32 steerPeriod;            /* +0x64 */
    f32 turnRate;               /* +0x68 degrees per 1/30 s */
    f32 maxSpeed;               /* +0x6c */
    f32 armTime;                /* +0x70 */
    f32 blastRadius;            /* +0x74 */
    f32 beepTimer;              /* +0x78 */
    ObjId trail;                /* +0x7c */
    u8 warn;                    /* +0x80 */
    u8 emitterOn;               /* +0x81 */
    u16 unk_82;
    u8 emitter[0x48];           /* +0x84 SND_EMITTER */
    u8 loopSlot;                /* +0xcc of the flight sound, 0xff = none */
    u8 splits;                  /* +0xcd into seven at the end of its life */
    u8 unk_ce;
    u8 canSplit;                /* +0xcf the seven get targets */
} MissileVars;
_Static_assert(sizeof(MissileVars) == 0xd0, "MissileVars");

enum {
    MISF_HIT     = 0x20,        /* will hit the level */
    MISF_SCENERY = 0x80,
};

// Data of the message 8 sent to a projectile object.
typedef struct WeaponModifyMsg {
    u16 kind;                   /* 0 home on the target, 5 */
    u16 pad_02;
    u32 targetId;               /* +0x04 */
    f32 unk_08;
    f32 unk_0c;
    f32 unk_10;
    f32 unk_14;
    u8 unk_18;
    u8 pad_19[3];
} WeaponModifyMsg;

// The kinds 1, 3, 4 and 6 have a value behind it.
typedef struct WeaponValueMsg {
    WeaponModifyMsg head;
    f32 value;                  /* +0x1c */
} WeaponValueMsg;

static const HalVec3* P32 const kSplitSize = (const HalVec3*)RE_ADDR(0x0052BC58);

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x004438C0, s32, __fastcall, Ai_FindBestTarget, (void* query));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (void* hit, f32 x, f32 z));
RE_FUNC(0x00455B40, void, __fastcall, Sfx_MoveEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x0045A240, void, __fastcall, Scenery_Damage, (DamageMsg* msg));

// The warning of an approaching missile: beeps faster the nearer it is, and a steady tone within 6 units.
void __thiscall Missile_UpdateWarning(MissileVars* m, f32 dist, f32 dt)
{
    long double left = (long double)m->beepTimer - dt;
    m->beepTimer = (f32)left;
    if (dist > 6.0f) {
        if (left > 0.0f)
            return;
        if (m->emitterOn == 1) {
            m->emitterOn = 0;
            sndRemoveEmitter((SND_EMITTER*)m->emitter);
        }
        m->beepTimer = (f32)((long double)dist * 0.04f);
        Sfx_PlayAt(&m->body.frame.pos, 0x40);
    } else {
        m->beepTimer = 0.0f;
        if (m->emitterOn == 0) {
            m->emitterOn = 1;
            Sfx_AddEmitter(m->emitter, &m->body.frame.pos, &m->body.vel, 0xd);
        }
    }
}
RE_HOOK(0x0049F940, Missile_UpdateWarning);

typedef struct TargetQuery {
    HalVec3 pos, fwd;
    f32 coneDeg;
    f32 range;
    u32 unk_20;                 /* 0 */
    const u8* P32 lists;
    u32 unk_28;                 /* 0xffff */
    u8 unk_2c;                  /* 1 */
    u8 unk_2d[3];
    u32 found[32];
} TargetQuery;

// Fills out with `count` targets, going round those found if there are fewer. Returns their number (count if it
// filled up). Quirk: with none found, out gets whatever was on the stack.
s32 __fastcall Missile_PickTarget(const ObjBody* from, s32 count, f32 range, f32 coneDeg, u32* out)
{
    u8 lists[4] = { 1, 2, 3, 0xff };
    TargetQuery q;
    q.pos = from->frame.pos;
    q.fwd = from->frame.fwd;
    q.coneDeg = coneDeg;
    q.range = range;
    q.unk_20 = 0;
    q.lists = lists;
    q.unk_28 = 0xffff;
    q.unk_2c = 1;
    s32 n = Ai_FindBestTarget(&q);
#ifdef RE_FIXES
    if (n == 0)
        return 0;
#endif
    if (n > 0 && n < count) {
        for (s32 i = 0; i < count - n; i++)
            q.found[n + i] = q.found[i];
        n = count;
    }
    hal_MemCopy(out, q.found, count * 4);
    return n;
}
RE_HOOK(0x0049FC80, Missile_PickTarget);

// Fires seven missiles of type 11 around this one's direction, each with a target of its own if this one could split.
u8 __fastcall Missile_Split(MissileVars* m)
{
    u32 targets[7];
    if (m->canSplit == 0 || Missile_PickTarget(&m->body, 7, 400.0f, 35.0f, targets) == 0)
        m->canSplit = 0;

    WeaponModifyMsg msg;
    msg.unk_08 = 0.0f;
    msg.unk_18 = g_Unk_54310c != 0;
    msg.unk_0c = 15.0f;
    msg.unk_10 = 150.0f;
    msg.unk_14 = 7.5f;
    ObjBody launch;
    launch.frame.pos = m->body.frame.pos;
    HalQuat tilt;
    for (s32 i = 0; i < 7; i++) {
        if (i == 0) {
            launch.frame.fwd = m->body.frame.fwd;
            launch.frame.up = m->body.frame.up;
            launch.vel = m->body.frame.fwd;
            HalVec3 axis;
            hal_VecCross(&axis, &m->body.frame.up, &m->body.frame.fwd);
            hal_QuatFromUnitAxisAngle(&tilt, &axis, 6.25f);
        } else {
            HalQuat spin, q;
            hal_QuatFromUnitAxisAngle(&spin, &m->body.frame.fwd, (f32)((long double)i * 60.0f));
            hal_QuatMul(&spin, &tilt, &q);
            hal_QuatRotateVector(&q, &m->body.frame.fwd, &launch.frame.fwd);
            hal_QuatRotateVector(&q, &m->body.frame.up, &launch.frame.up);
            launch.vel = launch.frame.fwd;
        }
        u32 id = Weapon_Fire(11, m->ownerId, &launch.frame, kSplitSize, 0, m->speed, 1.0f);
        if (m->canSplit != 0) {
            msg.targetId = targets[i];
            msg.kind = 0;
            msg_SendToList(id, 8, &msg);
        }
        msg.kind = 5;
        msg_SendToList(id, 8, &msg);
    }
    return 1;
}
RE_HOOK(0x0049FA10, Missile_Split);

static inline void TurnBoth(ObjFrame* f, const HalQuat* q, HalVec3* tmp)
{
    hal_QuatRotateVector(q, &f->fwd, tmp);
    f->fwd = *tmp;
    hal_QuatRotateVector(q, &f->up, tmp);
    f->up = *tmp;
}

// One frame of flight: turns towards the target every steerPeriod, climbs or dives to stay above the ground, speeds up,
// and gives the movement of this frame in `move`.
void __fastcall Missile_Steer(MissileVars* m, const HalVec3* target, HalVec3* move, f32 dt)
{
    ObjFrame* f = &m->body.frame;
    long double left = (long double)m->steerTimer - dt;
    m->steerTimer = (f32)left;
    if (!(left > 0.0f)) {
#ifdef RE_ENHANCEMENTS
        m->steerTimer = Frame_WholeTime(m->steerPeriod);
        // A missile that steers from time to time turns by a whole step then.
        f32 steps = g_FrameSteps;
        if (steps < 1.0f && m->steerTimer > dt)
            steps = 1.0f;
#else
        m->steerTimer = m->steerPeriod;
#endif
        HalVec3 delta = { target->x - f->pos.x, target->y - f->pos.y, target->z - f->pos.z };
        if (m->warn != 0)
#ifdef RE_ENHANCEMENTS
            Missile_UpdateWarning(m, (f32)hal_VecLength(&delta), steps / FRAME_RATE);
#else
            Missile_UpdateWarning(m, (f32)hal_VecLength(&delta), dt);
#endif
        if (!(hal_VecLength(&delta) >= 4.0f))
            m->avoidGround = 0;

        HalVec3 dir, axis;
        hal_VecNormalizeTo(&dir, &delta);
        hal_VecCross(&axis, &f->fwd, &dir);
        if (hal_VecLength(&axis) > 1e-05f) {
#ifdef RE_ENHANCEMENTS
            f32 maxTurn = steps * m->turnRate;
#else
            f32 maxTurn = hal_Rounded((long double)dt * m->turnRate * 30.0f);
#endif
            long double a = Math_Acos((f32)hal_VecDot(&dir, &f->fwd)) * 57.29578f;
            f32 angle = hal_Rounded(a);
            if (!(a <= maxTurn))
                angle = maxTurn;
            else if (!((long double)angle >= -(long double)maxTurn))
                angle = (f32)-(long double)maxTurn;
            HalQuat q;
            hal_QuatFromAxisAngle(&q, &axis, angle);
            TurnBoth(f, &q, &dir);
            hal_VecNormalize(&f->fwd);
            hal_VecNormalize(&f->up);
        }

        if (m->avoidGround == 1) {
            // Where it will be in four steps.
            long double k = m->body.vel.x == 0.0f ? 0.0L : 1.0L / m->body.vel.x;
#ifdef RE_ENHANCEMENTS
            long double step = 1.0f;
#else
            long double step = (long double)dt * 30.0f;
#endif
            f32 stored = hal_Rounded(step);
            f32 px = (f32)(step * k * 4.0f + f->pos.x);
            k = m->body.vel.z == 0.0f ? 0.0L : 1.0L / m->body.vel.z;
            f32 pz = (f32)((long double)stored * k * 4.0f + f->pos.z);
            if (!((long double)Terrain_Height(NULL, px, pz) - f->pos.y >= 0.1f)) {
#ifdef RE_ENHANCEMENTS
                f32 climb = hal_Rounded(((long double)m->turnRate + 2.0f) * m->speed);
#else
                f32 climb = hal_Rounded(((long double)m->turnRate + 2.0f) * m->speed * stored);
#endif
                HalVec3 level = { f->fwd.x, 0.0f, f->fwd.z };
                HalVec3 up = { 0.0f, 1.0f, 0.0f };
                hal_VecNormalize(&level);
                hal_VecCross(&axis, &up, &level);
                if (hal_VecLength(&axis) > 1e-06f) {
                    f32 angle = 0.0f;
                    bool turn = true;
                    if (!(climb >= 0.0f))
                        angle = !(climb >= -15.0f) ? -15.0f : climb;
                    else if (climb > 0.0f)
                        angle = climb > 15.0f ? 15.0f : climb;
                    else
                        turn = false;
#ifdef RE_ENHANCEMENTS
                    angle *= steps;
                    if (turn) {
#else
                    if (turn) {
#endif
                        HalQuat q;
                        hal_QuatFromAxisAngle(&q, &axis, angle);
                        TurnBoth(f, &q, &dir);
                        hal_VecNormalize(&f->fwd);
                        hal_VecNormalize(&f->up);
                    }
                }
            }
        }
    }

    f32 k = g_LevelHasRooms || g_Unk_54310c ? 1.0f : 5.0f;
#ifdef RE_ENHANCEMENTS
    long double a = (long double)k * 12.0f * g_FrameSteps + m->accel;
    m->accel = hal_Rounded(a);
    a *= g_FrameSteps;
#else
    long double a = (long double)k * 12.0f + m->accel;
    m->accel = hal_Rounded(a);
#endif
    a += m->speed;
    m->speed = hal_Rounded(a);
    if (!(a <= m->maxSpeed))
        m->speed = m->maxSpeed;
    m->body.vel.x = hal_Rounded((long double)f->fwd.x * m->speed);
    m->body.vel.y = hal_Rounded((long double)f->fwd.y * m->speed);
    m->body.vel.z = hal_Rounded((long double)f->fwd.z * m->speed);
    *move = m->body.vel;
    move->x = (f32)((long double)dt * move->x);
    move->y = (f32)((long double)dt * move->y);
    move->z = (f32)((long double)dt * move->z);
}
RE_HOOK(0x0049F370, Missile_Steer);

static inline bool IsPlayerId(u32 id)
{
    return g_PlayerObjIds[0] == id || g_PlayerObjIds[1] == id;
}

static inline void* FlyEmitter(u8 slot)
{
    return (u8*)g_FlyEmitters + slot * 0x48;
}

static inline void FlySound_Free(MissileVars* m)
{
    sndRemoveEmitter((SND_EMITTER*)FlyEmitter(m->loopSlot));
    g_FlySlots[g_FlySlotCount] = m->loopSlot;
    g_FlySlotCount++;
}

static void Missile_Create(GameObj* obj, const ProjectileParams* p)
{
    MissileVars* m = gsys_malloc(0xd0, 0);
    obj->mem = m;
    m->inst = Model_CreateInst(g_WeaponModelNames[p->type], NULL);
    m->inst->lodDist = (f32*)g_ModelLodDist;
    obj->frame = &m->body.frame;
    obj->inst = m->inst;
    m->size = p->size;
    const ObjFrame* from = p->frame;
    m->body.frame.fwd = from->fwd;
    m->body.frame.up = from->up;
    m->body.vel.x = hal_Rounded((long double)from->fwd.x * p->speed);
    m->body.vel.y = hal_Rounded((long double)from->fwd.y * p->speed);
    m->body.vel.z = hal_Rounded((long double)from->fwd.z * p->speed);
    // It starts its own length ahead of the launch frame.
    long double off = __builtin_sqrtl(m->inst->def->sphereRadius2) * m->size.z;
    m->body.frame.pos.x = hal_Rounded((off * from->fwd.x + from->pos.x) + (long double)m->body.vel.x * 0.016666668f);
    m->body.frame.pos.y = hal_Rounded((off * from->fwd.y + from->pos.y) + (long double)m->body.vel.y * 0.016666668f);
    m->body.frame.pos.z = hal_Rounded((off * from->fwd.z + from->pos.z) + (long double)m->body.vel.z * 0.016666668f);
    m->speed = hal_Rounded(hal_VecLength(&m->body.vel));
    m->accel = 0.0f;
    m->damage = p->damage;
    m->ownerId = p->ownerId;
    m->age = 10000.0f;
    m->armTime = 0.2f;
    m->hasTarget = 0;
    m->type = (u16)p->type;
    m->homing = 0;
    m->targetId = 0xffff;
    m->expired = 0;
    m->steerTimer = 0.0f;
    m->steerPeriod = 0.0f;
    m->blastRadius = 0.0f;
    m->avoidGround = g_Unk_54310c != 0;
    if (m->type != 12) {
        m->life = 3.0f;
        m->splits = 0;
    } else {
        m->life = 0.2f;
        m->splits = 1;
    }
    m->unk_ce = 0;
    m->canSplit = 0;
    m->turnRate = 5.0f;
    m->maxSpeed = !g_LevelHasRooms && !g_Unk_54310c ? 1200.0f : 300.0f;
    m->warn = 0;
    m->beepTimer = 0.0f;
    m->loopSlot = 0xff;
    m->emitterOn = 0;

    // What lies between the owner and the start is hit at once. With rooms this also finds the room.
    if (g_LevelHasRooms || (p->ownerId != 0xffff && IsPlayerId(p->ownerId) && g_Unk_54310c)) {
        GameObj* owner = Obj_Get(p->ownerId);
        ObjBody b = m->body;
        b.vel.x = hal_Rounded((long double)m->body.frame.pos.x - owner->frame->pos.x);
        b.vel.y = hal_Rounded((long double)m->body.frame.pos.y - owner->frame->pos.y);
        b.vel.z = hal_Rounded((long double)m->body.frame.pos.z - owner->frame->pos.z);
        b.frame.pos = owner->frame->pos;
        const ModelInst* ownerInst = owner->inst;
        m->inst->unk_0e = ownerInst->unk_0e;
        ShotHit hit;
        u32 hitId;
        if (Shot_Sweep(ownerInst->unk_0e, &b, 1.0f, obj->id, m->ownerId, g_HitList, &hitId, 0xff, &hit)) {
            m->inst->unk_0e = hit.room;
            m->type &= 0xff1f;
            m->life = 0.0f;
            m->age = 0.0f;
            HalVec3 back = b.vel;
            hal_VecNormalize(&back);
            back.x = hal_Rounded((long double)back.x * -0.1f);
            back.y = hal_Rounded((long double)back.y * -0.1f);
            back.z = hal_Rounded((long double)back.z * -0.1f);
            m->body.frame.pos.x = hal_Rounded((long double)back.x + m->body.frame.pos.x);
            m->body.frame.pos.y = hal_Rounded((long double)back.y + m->body.frame.pos.y);
            m->body.frame.pos.z = hal_Rounded((long double)back.z + m->body.frame.pos.z);
            if (hit.kind != SHOTHIT_SCENERY && hit.kind != SHOTHIT_OBJECT) {
                m->type |= MISF_HIT;
                Explosion_Spawn(&m->body.frame.pos, 1, 0.01f, 0, 0xffffffff);
                return;
            }
            DamageMsg msg;
            msg.sound = -1;
            msg.sourceId = obj->id;
            msg.ownerId = m->ownerId;
            msg.kind = m->type & 0x1f;
            msg.damage = m->damage;
            msg.force = m->body.vel;
            msg.hit = &hit;
            if (hit.kind == SHOTHIT_SCENERY) {
                Scenery_Damage(&msg);
                m->type |= MISF_SCENERY;
            } else if (hitId != 0xffff) {
                msg_SendToList(hitId, 5, &msg);
            }
            return;
        }
        m->inst->unk_0e = hit.room;
    }

    s32 type = (s16)m->type;
    if (type == 9)
        List_Insert(g_LaserList, obj);
    else if (type > 10 && type <= 12)
        List_Insert(g_LaserList, obj);
    else
        List_Insert(g_BombList, obj);
    const u32* color = g_ParticlePal + (type == 9 ? 80 : type > 10 && type <= 12 ? 104 : 88);
    HalVec3 dir = { 0.0f, 0.0f, -1.0f };
    m->trail = Sfx_CreateTrail(obj->id, 0x78, 0x3f000000 /* 0.5f */, (u32)&dir, (u32)color, 0, 1);
}

static void Missile_Explode(GameObj* obj, MissileVars* m)
{
    HalVec3* pos = &m->body.frame.pos;
    Explosion_Spawn(pos, 1, 0.05f, 0, 0xffffffff);
    Sfx_PlayAt(pos, 0x3f);
    f32 radius = m->blastRadius;
    if (radius > 0.0f) {
        Weapon_Blast(pos, m->damage, radius, obj->id, m->ownerId, 0xffff);
        const HalVec3* up = &m->body.frame.up;
        Sfx_SpawnExplosionFlash(2, pos, up, NULL, 0.0f, radius, 0.5f, 1.75f);
        Sfx_SpawnExplosionFlash(1, pos, up, NULL, 0.0f, hal_Rounded((long double)m->blastRadius * 1.25f), 1.0f,
                                1.75f);
        // Debris thrown back and up.
        HalVec3 back;
        back.x = hal_Rounded((long double)m->body.frame.fwd.x * -1.0f);
        long double by = (long double)m->body.frame.fwd.y * -1.0f;
        back.z = hal_Rounded((long double)m->body.frame.fwd.z * -1.0f);
        back.y = hal_Rounded(by - 0.5f);
        for (s32 i = 0; i < 4; i++) {
            HalVec3 vel;
            Sfx_ScatterVector(&vel, &back, 0x2d, 12.0f, 15.0f);
            u16 room = m->inst->unk_0e;
            f32 life = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 0.4f) +
                                   0.699999988079071);
            f32 size = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 0.6f) + 0.5);
            f32 smoke = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 10.0f) + 15.0);
            Sfx_SpawnDebris(pos, &vel, smoke, size, life, room);
        }
    }
    Obj_Delete(obj->id);
}

static void Missile_Update(GameObj* obj, MissileVars* m, f32 dt)
{
    if (!(m->age < 10000.0f)) {
        m->age = hal_Rounded((long double)m->age - 10000.0f);
        return;
    }
    long double age = (long double)dt + m->age;
    m->age = hal_Rounded(age);
    if (!(age < m->armTime) && m->hasTarget == 1)
        m->homing = 1;

    if (m->life != 0.0f && m->expired == 0) {
        if (!(age < m->life)) {
            m->expired = 1;
            m->accel = 0.0f;
            if (m->emitterOn == 1) {
                m->emitterOn = 0;
                sndRemoveEmitter((SND_EMITTER*)m->emitter);
            }
            if (m->splits) {
                Missile_Split(m);
                Obj_Delete(obj->id);
                return;
            }
        }
    } else {
        Missile_Explode(obj, m);
        return;
    }

    HalVec3 move;
    GameObj* target = NULL;
    if (m->homing && m->targetId != 0xffff) {
        target = Obj_Get(m->targetId);
        if (target == NULL)
            m->homing = 0;
    }
    if (target != NULL) {
        if (target->inst != NULL) {
            HalVec3 at = *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)target->inst);
            Missile_Steer(m, &at, &move, dt);
        } else {
            Missile_Steer(m, &target->frame->pos, &move, dt);
        }
    }

    ShotHit hit;
    u32 hitId;
    HalVec3* pos = &m->body.frame.pos;
    if (Shot_Sweep(m->inst->unk_0e, &m->body, dt, obj->id, m->ownerId, g_HitList, &hitId, 0xff, &hit)) {
        if (hit.kind == SHOTHIT_SCENERY || hit.kind == SHOTHIT_OBJECT) {
            if (m->ownerId != 0xffff && IsPlayerId(m->ownerId))
                g_PlayerHits++;
            *pos = hit.pos;
            DamageMsg msg;
            msg.sound = -1;
            msg.sourceId = obj->id;
            msg.ownerId = m->ownerId;
            msg.kind = m->type & 0x1f;
            msg.damage = m->damage;
            msg.hit = &hit;
            msg.force.x = hal_Rounded((long double)m->body.vel.x + m->body.vel.x);
            msg.force.y = hal_Rounded((long double)m->body.vel.y + m->body.vel.y);
            msg.force.z = hal_Rounded((long double)m->body.vel.z + m->body.vel.z);
            if (hit.kind != SHOTHIT_OBJECT)
                Scenery_Damage(&msg);
            else if (hitId != 0xffff)
                msg_SendToList(hitId, 5, &msg);
        }
        // Half a unit short of what was hit.
        HalVec3 d = { hal_Rounded((long double)hit.pos.x - pos->x), hal_Rounded((long double)hit.pos.y - pos->y),
                      hal_Rounded((long double)hit.pos.z - pos->z) };
        long double k = (long double)hal_VecNormalize(&d) - 0.5f;
        d.x = hal_Rounded(d.x * k);
        d.y = hal_Rounded(d.y * k);
        long double dz = k * d.z;
        d.x = hal_Rounded((long double)d.x + pos->x);
        d.y = hal_Rounded((long double)d.y + pos->y);
        d.z = hal_Rounded(dz + pos->z);
        *pos = d;
        Missile_Explode(obj, m);
        return;
    }

    pos->x = hal_Rounded((long double)dt * m->body.vel.x + pos->x);
    pos->y = hal_Rounded((long double)dt * m->body.vel.y + pos->y);
    pos->z = hal_Rounded((long double)dt * m->body.vel.z + pos->z);
    m->inst->unk_0e = hit.room;
    if (g_Unk_54310c) {
        long double h = Ground_Height(pos, m->inst->unk_0e, 0);
        if (!(h > pos->y)) {
            pos->y = hal_Rounded(h);
            Missile_Explode(obj, m);
            return;
        }
    }

    // The flight sound plays while the listener is within 1.5 units and one of the four emitters is free.
    long double dx = (long double)pos->x - g_Listener.x;
    long double dy = (long double)pos->y - g_Listener.y;
    long double dz = (long double)pos->z - g_Listener.z;
    long double dist2 = dx * dx + dy * dy + dz * dz;
    if (m->loopSlot != 0xff) {
        if (dist2 > 2.25f) {
            FlySound_Free(m);
            m->loopSlot = 0xff;
            return;
        }
        Sfx_MoveEmitter(FlyEmitter(m->loopSlot), pos, &m->body.vel, 0xe);
    } else if (g_FlySlotCount > 0 && dist2 < 2.25f) {
        g_FlySlotCount--;
        m->loopSlot = g_FlySlots[g_FlySlotCount];
        Sfx_AddEmitter(FlyEmitter(m->loopSlot), pos, &m->body.vel, 0xe);
    }
}

// The message 8: what is given to a missile after it was fired.
static void Missile_Modify(MissileVars* m, const void* data)
{
    const WeaponModifyMsg* msg = data;
    const WeaponValueMsg* change = data;
    switch ((s16)msg->kind) {
    case 0:
        if (m->type == 12) {
            m->canSplit = 1;
            return;
        }
        if (msg->targetId == 0xffff)
            return;
        m->targetId = msg->targetId;
        m->hasTarget = 1;
        m->steerPeriod = msg->unk_08;
        m->life = msg->unk_0c != 0.0f ? msg->unk_0c : 12.0f;
        m->avoidGround = msg->unk_18 == 0 || msg->unk_18 == 1 ? msg->unk_18 : 1;
        if (msg->unk_10 > 0.0f)
            m->maxSpeed = msg->unk_10;
        if (msg->unk_14 >= 0.0f)
            m->turnRate = msg->unk_14;
        if (msg->targetId != 0xffff && IsPlayerId(msg->targetId))
            m->warn = 1;
        if (!g_Unk_54310c)
            m->avoidGround = 0;
        break;
    case 3:
        m->maxSpeed = change->value;
        // fall through: the same value is also used as a factor on the damage
    case 1: {
        long double damage = (long double)m->damage * change->value;
        if (damage > 65535.0f)
            damage = 65535.0f;
        m->damage = (u16)(s32)damage;
        break;
    }
    case 4:
        m->armTime = change->value;
        break;
    case 5:
        m->unk_ce = 1;
        break;
    case 6:
        m->blastRadius = change->value;
        break;
    }
}

s32 __fastcall Missile_Handler(GameObj* obj, s32 msg, void* data)
{
    MissileVars* m = obj->mem;
    switch ((u16)msg) {
    case 1:
        Missile_Create(obj, data);
        break;
    case 2:
        if (m->emitterOn == 1) {
            m->emitterOn = 0;
            sndRemoveEmitter((SND_EMITTER*)m->emitter);
        }
        if (m->loopSlot != 0xff)
            FlySound_Free(m);
        Model_FreeInst(m->inst);
        break;
    case 3:
        Missile_Update(obj, m, *(const f32*)data);
        break;
    case 4:
        Frame_ToMatrixScaled(&m->inst->nodes[0].draw.local, &m->body.frame, &m->size);
        Model_Draw((ModelView*)data, m->inst, NULL, 1.0f, 3);
        if (m->emitterOn)
            Sfx_MoveEmitter(m->emitter, &m->body.frame.pos, &m->body.vel, 0xd);
        break;
    case 5:
        if (m->type == 10) {
            const DamageMsg* hit = data;
            if (hit->hit != NULL)
                Explosion_Spawn(&((const ShotHit*)hit->hit)->pos, 1, 0.4f, 0, 0xffffffff);
            Sfx_PlayAt(&m->body.frame.pos, 0x3e);
            if (hit->sourceId != 0xffff)
                Obj_Delete(hit->sourceId);
            Obj_Delete(obj->id);
        }
        break;
    case 8:
        if (m->life != 0.0f || !(m->age > 0.0f))
            Missile_Modify(m, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0049DF20, Missile_Handler);
