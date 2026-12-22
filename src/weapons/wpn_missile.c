// Missiles: warning sounds, targets, splitting into seven and steering. The handler is still the original one.
#include "re/hook.h"
#include "musyx/lib.h"
#include "weapons/weapons.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_Unk_54310c     RE_GLOBAL(0x0054310C, u8)

// The variables of a missile object, as far as they are used here.
typedef struct MissileVars {
    u32 unk_00;
    ObjBody body;               /* +0x04 pos, fwd, up, vel */
    u8 unk_34[0x10];
    u32 ownerId;                /* +0x44 */
    u8 unk_48[0xb];
    u8 avoidGround;             /* +0x53 */
    u8 unk_54[4];
    f32 speed;                  /* +0x58 */
    f32 accel;                  /* +0x5c */
    f32 steerTimer;             /* +0x60 */
    f32 steerPeriod;            /* +0x64 */
    f32 turnRate;               /* +0x68 degrees per 1/30 s */
    f32 maxSpeed;               /* +0x6c */
    u8 unk_70[8];
    f32 beepTimer;              /* +0x78 */
    u8 unk_7c[4];
    u8 warn;                    /* +0x80 */
    u8 emitterOn;               /* +0x81 */
    u16 unk_82;
    u8 emitter[0x4b];           /* +0x84 SND_EMITTER */
    u8 canSplit;                /* +0xcf */
} MissileVars;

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

static const HalVec3* const kSplitSize = (const HalVec3*)RE_ADDR(0x0052BC58);

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x004438C0, s32, __fastcall, Ai_FindBestTarget, (void* query));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (void* hit, f32 x, f32 z));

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
    const u8* lists;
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
        m->steerTimer = m->steerPeriod;
        HalVec3 delta = { target->x - f->pos.x, target->y - f->pos.y, target->z - f->pos.z };
        if (m->warn != 0)
            Missile_UpdateWarning(m, (f32)hal_VecLength(&delta), dt);
        if (!(hal_VecLength(&delta) >= 4.0f))
            m->avoidGround = 0;

        HalVec3 dir, axis;
        hal_VecNormalizeTo(&dir, &delta);
        hal_VecCross(&axis, &f->fwd, &dir);
        if (hal_VecLength(&axis) > 1e-05f) {
            f32 maxTurn = hal_Rounded((long double)dt * m->turnRate * 30.0f);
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
            long double step = (long double)dt * 30.0f;
            f32 stored = hal_Rounded(step);
            f32 px = (f32)(step * k * 4.0f + f->pos.x);
            k = m->body.vel.z == 0.0f ? 0.0L : 1.0L / m->body.vel.z;
            f32 pz = (f32)((long double)stored * k * 4.0f + f->pos.z);
            if (!((long double)Terrain_Height(NULL, px, pz) - f->pos.y >= 0.1f)) {
                f32 climb = hal_Rounded(((long double)m->turnRate + 2.0f) * m->speed * stored);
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
                    if (turn) {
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
    long double a = (long double)k * 12.0f + m->accel;
    m->accel = hal_Rounded(a);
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
