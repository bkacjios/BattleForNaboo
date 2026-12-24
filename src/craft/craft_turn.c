// The attitude of a player craft: its turn rates applied within the limits of the ground it is over, its contact with
// a floor that is near, and the knock away from a slope it flies into.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/controller.h"
#include "main/frame.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "world/move.h"
#include "main/frame_step.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_Analog         RE_ARRAY(0x0055D888, f32)     // [9]

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (void* owner, s32 sound));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_SurfaceHeight, (void* out, f32 x, f32 z));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));

void __thiscall Players_Turn(Players* p, u32 n, f32 dt);

// `angle` + 180 reduced to one turn, then 180 back.
static f32 Angle_Wrap(long double angle)
{
    long double x = angle + 180.0f, y = 360.0;
    __asm__("1: fprem\n fnstsw %%ax\n sahf\n jp 1b" : "+t"(x) : "u"(y) : "ax", "cc");
    if (!(x >= 0.0f))
        return hal_Rounded(x + 180.0f);
    return hal_Rounded(x - 180.0f);
}

// How far the ground under the craft tilts an axis of the craft out of level, in degrees,
// halved: positive where the tilted axis points down, negative where it points up.
static long double Ground_Tilt(const CraftObj* v, const HalVec3* axis)
{
    long double inv = 1.0f / __builtin_sqrtl((long double)axis->z * axis->z + (long double)axis->x * axis->x);
    f32 x = hal_Rounded(inv * axis->x);
    long double z = inv * axis->z;
    f32 y = 0.0f;
    const HalVec3* normal = &v->floorNormal;
    long double dot = z * normal->z + (long double)y * normal->y + (long double)x * normal->x;
    if (!(__builtin_fabsl(dot) > 0.009999999776482582))
        return 0.0f;
    long double k = -dot;
    f32 px = hal_Rounded(k * normal->x), py = hal_Rounded(k * normal->y);
    px = hal_Rounded((long double)px + x);
    py = hal_Rounded((long double)py + y);
    f32 cosine = hal_Rounded((k * normal->z + z) * z + (long double)px * x + (long double)py * y);
    long double angle = Math_Acos(cosine) * 57.29578f * 0.5f;
    if (!(py >= 0.0f))
        return angle;
    return -angle;
}

// Scales the quaternion to unit length and rebuilds the craft from it, without the test of the other places.
static void Craft_RenormQuat(CraftObj* v)
{
    f32* q = &v->quat.w;
    long double inv = 1.0f / __builtin_sqrtl(Craft_QuatLengthSq(v));
    q[0] = hal_Rounded(inv * q[0]);
    q[1] = hal_Rounded(inv * q[1]);
    q[2] = hal_Rounded(inv * q[2]);
    q[3] = hal_Rounded(inv * q[3]);
    HalMatrix m;
    hal_QuatToMtx((const HalQuat*)q, &m);
    HalVec3* fwd = &v->body.frame.fwd;
    HalVec3* up = &v->body.frame.up;
    HalVec3* right = &v->right;
    fwd->x = m.m[2];
    fwd->y = m.m[5];
    fwd->z = m.m[8];
    hal_VecNormalize(fwd);
    up->x = m.m[1];
    up->y = m.m[4];
    up->z = m.m[7];
    hal_VecNormalize(up);
    hal_VecCross(right, up, fwd);
    hal_VecNormalize(right);
    Mtx_GetAngles(&m, &v->angles);
    ModelInst* inst = v->inst;
    if (inst)
        Frame_ToMatrix(&inst->nodes[0].node.data->local, &v->body.frame, v->scale);
}

static inline u8 Near_Zero(long double x)
{
    return !(__builtin_fabsl(x) >= 9.999999747378752e-05);
}

// Puts the craft at height `floor` when it is not there yet.
static void Craft_ToFloor(CraftObj* v, f32 floor)
{
    long double lift = (long double)floor - v->body.frame.pos.y;
    if (Near_Zero(lift))
        return;
    if (!g_LevelHasRooms) {
        v->body.frame.pos.y = hal_Rounded(lift + v->body.frame.pos.y);
        return;
    }
    HalVec3 to = v->body.frame.pos;
    to.y = hal_Rounded(lift + to.y);
    u16* room = &v->inst->room;
    World_TrackRoom(*room, &v->body.frame.pos, &to, room, 0, 0, 1);
    v->body.frame.pos = to;
}

// A craft that flies down into a slope is damaged, pushed off it and turned away.
static void Craft_HitSlope(Players* p, u32 n, CraftObj* v, f32 dt)
{
    HalVec3* vel = &v->body.vel;
    HalVec3 away;
    away.x = hal_Rounded((long double)v->groundNormal.x * -1.0f);
    away.y = hal_Rounded((long double)v->groundNormal.y * -1.0f);
    long double az = (long double)v->groundNormal.z * -1.0f;
    away.z = hal_Rounded(az);
    long double into = az * vel->z + (long double)away.y * vel->y + (long double)away.x * vel->x;
    f32 intof = hal_Rounded(into);

    if (into < -0.2f) {
        f32 damage = hal_Rounded((long double)intof * 0.006666667f * -400.0f);
        DamageMsg msg;
        CollideHit hit;
        msg.sourceId = 0xffff;
        msg.ownerId = 0xffff;
        if (g_HasGround) {
            Terrain_SurfaceHeight(&hit, v->body.frame.pos.x, v->body.frame.pos.z);
            msg.hit = &hit;
            msg.kind = hit.type == HITTYPE_WATER ? DAMAGE_WATER : DAMAGE_GROUND;
        } else {
            msg.kind = DAMAGE_GROUND;
            msg.hit = NULL;
        }
        msg.damage = (u16)(s32)damage;
        msg.sound = -2;
        msg.force.x = hal_Rounded((long double)vel->x * -20.0f);
        msg.force.y = hal_Rounded((long double)vel->y * -20.0f);
        msg.force.z = hal_Rounded((long double)vel->z * -20.0f);
        msg_SendToList(p->objId[n], MSG_HIT, &msg);
        if (msg.sound >= 0)
            Sfx_PlayAt(v, msg.sound);
    }
    if (!(v->levelTime < 0.0f || v->levelTime > 0.0f)) {
        u32 kind = intof > -0.5f ? 4 : intof > -0.8f ? 5 : 6;
        Players_Rumble(p, n, kind);
    }
    Vec_Deflect(p, vel, &away, 2.0f);

    HalVec3 frame[3];           // position, forward, up
    HalVec3* dir = &frame[1];
    frame[0] = (HalVec3){ 0.0f, 0.0f, 0.0f };
    *dir = Near_Zero(vel->x) && Near_Zero(vel->y) && Near_Zero(vel->z) ? v->body.frame.fwd : *vel;
    hal_VecNormalize(dir);
    if (!(dir->y < -0.5f))
        dir->y = -0.5f;
    hal_VecNormalize(dir);
    const HalVec3* up = &v->body.frame.up;
    // Quirk: the last test is against 0, so this never happens.
    if (Near_Zero((long double)up->x - dir->x) && Near_Zero((long double)up->y - dir->y) &&
        !(__builtin_fabsl((long double)up->z - dir->z) >= 0.0))
        *dir = v->body.frame.fwd;

    HalVec3 side;
    hal_VecCross(&side, up, dir);
    hal_VecCross(&frame[2], dir, &side);
    hal_VecNormalize(&frame[2]);
    HalMatrix m;
    HalQuat goal;
    Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
    hal_QuatFromMtx(&m, &goal);
    HalQuat* q = &v->quat;
    f32 cosine = hal_Rounded((long double)goal.x * q->x + (long double)goal.y * q->y + (long double)goal.w * q->w +
                             (long double)goal.z * q->z);
    long double angle = Math_Acos(cosine) * 57.29578f;
    f32 whole = hal_Rounded(angle);
    // Quirk: when the craft already has the goal's attitude the original takes an unset quaternion.
    HalQuat turned = *q;
    if (__builtin_fabsl(angle) > 9.999999747378752e-05) {
#ifdef RE_ENHANCEMENTS
        long double k = 1.0f;          // what it is up to 45 frames per second
#else
        long double k = (long double)dt * 45.0f;
#endif
        if (k > 1.0f)
            k = 1.0f;
        long double step = angle * k;
        f32 t = 1.0f;
        if (__builtin_fabsl(step) > 9.999999747378752e-05)
            t = hal_Rounded(step / whole);
        hal_QuatSlerp(q, &goal, t, &turned);
    }
    v->levelQuat = goal;
    *q = turned;
    HalMatrix built;
    Craft_ApplyQuat(v, &built, Craft_QuatLengthSq(v));
    v->levelTime = 0.3f;
}

void __thiscall Players_Turn(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;

    f32 oldPitch = v->angles.x;
    v->angles.x = Angle_Wrap((long double)dt * v->turnRate.x + v->angles.x);
    f32 pitchHi = c->maxPitch, pitchLo = c->minPitch;
    if ((c->statusFlags & CRAFTST_GROUND) && !(__builtin_fabsl((long double)v->body.frame.fwd.y) >= 0.949999988079071)) {
        long double tilt = Ground_Tilt(v, &v->body.frame.fwd);
        pitchHi = hal_Rounded(tilt + pitchHi);
        pitchLo = hal_Rounded(tilt + pitchLo);
    }
    v->maxPitch = pitchHi;
    v->minPitch = pitchLo;
    if (v->angles.x > pitchHi && v->turnRate.x > 0.0f)
        v->turnRate.x = hal_Rounded(((long double)pitchHi - oldPitch) / dt);
    else if (!(v->angles.x >= pitchLo) && !(v->turnRate.x >= 0.0f))
        v->turnRate.x = hal_Rounded(((long double)pitchLo - oldPitch) / dt);

    v->angles.y = Angle_Wrap((long double)dt * v->turnRate.y + v->angles.y);
    f32 speed = 1.0f;
    if (c->statusFlags & CRAFTST_GROUND)
        speed = hal_Rounded((long double)v->speed / c->maxSpeed);
    v->angles.z = Angle_Wrap((long double)dt * v->turnRate.z + v->angles.z);

    f32 rollHi = c->maxRoll, rollLo = c->minRoll;
    if ((c->statusFlags & CRAFTST_GROUND) && !(__builtin_fabsl((long double)v->right.y) >= 0.949999988079071)) {
        long double tilt = -Ground_Tilt(v, &v->right);
        rollHi = hal_Rounded(tilt + rollHi);
        rollLo = hal_Rounded(tilt + rollLo);
    }
    if (v->body.frame.up.y > 0.1f && !Ctrl_IsActionPressed(0, ACT_VIEW)) {
        u8 stop = !((long double)rollHi * speed > v->angles.z) && g_Analog[1] > 0.0f;
        if (!stop)
            stop = (long double)rollLo * speed > v->angles.z && !(g_Analog[1] >= 0.0f);
        if (stop)
            v->turnRate.z = 0.0f;
    }

    HalVec3* vel = &v->body.vel;
    if ((c->statusFlags & CRAFTST_SLIDES) && !(c->statusFlags & CRAFTST_OUT_OF_BOUNDS)) {
        long double level = __builtin_sqrtl((long double)vel->x * vel->x + (long double)vel->z * vel->z);
        if (level > v->speed) {
            vel->x = hal_Rounded(vel->x / level * v->speed);
            vel->z = hal_Rounded(vel->z / level * v->speed);
        }
    } else {
        if (vel->x > c->maxSpeed)
            vel->x = c->maxSpeed;
        else if (-(long double)c->maxSpeed > vel->x)
            vel->x = (f32)-(long double)c->maxSpeed;
        if (!(c->statusFlags & CRAFTST_GROUND)) {
            if (vel->y > c->maxSpeed)
                vel->y = c->maxSpeed;
            else if (-(long double)c->maxSpeed > vel->y)
                vel->y = (f32)-(long double)c->maxSpeed;
        }
        if (vel->z > c->maxSpeed)
            vel->z = c->maxSpeed;
        else if (-(long double)c->maxSpeed > vel->z)
            vel->z = (f32)-(long double)c->maxSpeed;
    }

    u32 flags = c->statusFlags;
    if ((g_LevelHasRooms || g_HasGround) && !(flags & CRAFTST_WATER) && !(flags & CRAFTST_ON_WATER)) {
        long double below = (long double)v->ground - v->body.frame.pos.y;
        u8 close = (flags & CRAFTST_FLIES) ? !(below >= (long double)c->minHeight + 1.0f) : !(below >= c->minHeight);
        if (close) {
            f32 floor = hal_Rounded((long double)v->ground - c->minHeight);
            if ((flags & CRAFTST_GROUND) && !(flags & CRAFTST_FREE_PITCH)) {
                if ((long double)vel->z * v->groundNormal.z + (long double)vel->y * v->groundNormal.y +
                        (long double)v->groundNormal.x * vel->x >
                    0.0f)
                    Craft_ToFloor(v, floor);
            } else {
                if ((long double)vel->z * v->groundNormal.z + (long double)vel->y * v->groundNormal.y +
                        (long double)v->groundNormal.x * vel->x >
                    0.0f)
                    Craft_HitSlope(p, n, v, dt);
                Craft_ToFloor(v, floor);
            }
        }
    }

    HalQuat about, turned;
    HalQuat* q = &v->quat;
    if (__builtin_fabsl((long double)v->turnRate.z) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 2, hal_Rounded((long double)dt * v->turnRate.z));
        hal_QuatMul(q, &about, &turned);
        *q = turned;
    }
    if (__builtin_fabsl((long double)v->turnRate.x) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 0, hal_Rounded((long double)dt * v->turnRate.x));
        hal_QuatMul(q, &about, &turned);
        *q = turned;
    }
    if (__builtin_fabsl((long double)v->turnRate.y) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 1, hal_Rounded((long double)dt * v->turnRate.y));
        hal_QuatMul(&about, q, &turned);
        *q = turned;
    }
    Craft_RenormQuat(v);
}
RE_HOOK(0x004954E0, Players_Turn);
