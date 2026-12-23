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

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayOnCraft, (void* owner, s32 sound));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));

typedef struct ImpactHit {
    u32 from, to;
    u16 kind;
    u16 damage;
    HalVec3 push;
    const WorldHit* P32 hit;
    s32 sound;                  // set by the receiver, below 0 for none
} ImpactHit;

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

// How far the ground under the craft (+0x120 its normal) tilts an axis of the craft out of level, in degrees,
// halved: positive where the tilted axis points down, negative where it points up.
static long double Ground_Tilt(const u8* v, const HalVec3* axis)
{
    long double inv = 1.0f / __builtin_sqrtl((long double)axis->z * axis->z + (long double)axis->x * axis->x);
    f32 x = hal_Rounded(inv * axis->x);
    long double z = inv * axis->z;
    f32 y = 0.0f;
    const HalVec3* normal = (const HalVec3*)(v + 0x120);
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
static void Craft_RenormQuat(u8* v)
{
    f32* q = (f32*)(v + 0x68);
    long double inv = 1.0f / __builtin_sqrtl(Craft_QuatLengthSq(v));
    q[0] = hal_Rounded(inv * q[0]);
    q[1] = hal_Rounded(inv * q[1]);
    q[2] = hal_Rounded(inv * q[2]);
    q[3] = hal_Rounded(inv * q[3]);
    HalMatrix m;
    hal_QuatToMtx((const HalQuat*)q, &m);
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    HalVec3* right = (HalVec3*)(v + 0x44);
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
    Mtx_GetAngles(&m, (HalVec3*)(v + 0x50));
    u8* inst = RE_AT(v + 0x30, u8* P32);
    if (inst)
        Frame_ToMatrix((HalMatrix*)(RE_AT(inst + 0x1c, u8* P32) + 4), (const ObjFrame*)v, VF(0x30c));
}

static inline u8 Near_Zero(long double x)
{
    return !(__builtin_fabsl(x) >= 9.999999747378752e-05);
}

// Puts the craft at height `floor` when it is not there yet.
static void Craft_ToFloor(u8* v, f32 floor)
{
    long double lift = (long double)floor - VF(4);
    if (Near_Zero(lift))
        return;
    if (!g_LevelHasRooms) {
        VF(4) = hal_Rounded(lift + VF(4));
        return;
    }
    HalVec3 to = V3(0);
    to.y = hal_Rounded(lift + to.y);
    u16* room = (u16*)(RE_AT(v + 0x30, u8* P32) + 0xe);
    World_TrackRoom(*room, (const HalVec3*)v, &to, room, 0, 0, 1);
    V3(0) = to;
}

// A craft that flies down into a slope is damaged, pushed off it and turned away.
static void Craft_HitSlope(Players* p, u32 n, u8* v, f32 dt)
{
    HalVec3* vel = (HalVec3*)(v + 0x24);
    HalVec3 away;
    away.x = hal_Rounded((long double)VF(0x134) * -1.0f);
    away.y = hal_Rounded((long double)VF(0x138) * -1.0f);
    long double az = (long double)VF(0x13c) * -1.0f;
    away.z = hal_Rounded(az);
    long double into = az * vel->z + (long double)away.y * vel->y + (long double)away.x * vel->x;
    f32 intof = hal_Rounded(into);

    if (into < -0.2f) {
        f32 damage = hal_Rounded((long double)intof * 0.006666667f * -400.0f);
        ImpactHit msg;
        WorldHit hit;
        msg.from = 0xffff;
        msg.to = 0xffff;
        if (g_HasGround) {
            Terrain_Height2(&hit, VF(0), VF(8));
            msg.hit = &hit;
            msg.kind = hit.unk_00 == 3 ? 0x11 : 0xf;
        } else {
            msg.kind = 0xf;
            msg.hit = NULL;
        }
        msg.damage = (u16)(s32)damage;
        msg.sound = -2;
        msg.push.x = hal_Rounded((long double)vel->x * -20.0f);
        msg.push.y = hal_Rounded((long double)vel->y * -20.0f);
        msg.push.z = hal_Rounded((long double)vel->z * -20.0f);
        msg_SendToList(p->objId[n], 5, &msg);
        if (msg.sound >= 0)
            Sfx_PlayOnCraft(v, msg.sound);
    }
    if (!(VF(0x158) < 0.0f || VF(0x158) > 0.0f)) {
        u32 kind = intof > -0.5f ? 4 : intof > -0.8f ? 5 : 6;
        Players_Rumble(p, n, kind);
    }
    Vec_Deflect(p, vel, &away, 2.0f);

    HalVec3 frame[3];           // position, forward, up
    HalVec3* dir = &frame[1];
    frame[0] = (HalVec3){ 0.0f, 0.0f, 0.0f };
    *dir = Near_Zero(vel->x) && Near_Zero(vel->y) && Near_Zero(vel->z) ? V3(0xc) : *vel;
    hal_VecNormalize(dir);
    if (!(dir->y < -0.5f))
        dir->y = -0.5f;
    hal_VecNormalize(dir);
    const HalVec3* up = (const HalVec3*)(v + 0x18);
    // Quirk: the last test is against 0, so this never happens.
    if (Near_Zero((long double)up->x - dir->x) && Near_Zero((long double)up->y - dir->y) &&
        !(__builtin_fabsl((long double)up->z - dir->z) >= 0.0))
        *dir = V3(0xc);

    HalVec3 side;
    hal_VecCross(&side, up, dir);
    hal_VecCross(&frame[2], dir, &side);
    hal_VecNormalize(&frame[2]);
    HalMatrix m;
    HalQuat goal;
    Frame_ToMatrix(&m, (const ObjFrame*)frame, 1.0f);
    hal_QuatFromMtx(&m, &goal);
    HalQuat* q = (HalQuat*)(v + 0x68);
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
    RE_AT(v + 0x15c, HalQuat) = goal;
    *q = turned;
    HalMatrix built;
    Craft_ApplyQuat(v, &built, Craft_QuatLengthSq(v));
    VF(0x158) = 0.3f;
}

void __thiscall Players_Turn(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);

    f32 oldPitch = VF(0x50);
    VF(0x50) = Angle_Wrap((long double)dt * VF(0x5c) + VF(0x50));
    f32 pitchHi = CF(0x9c), pitchLo = CF(0x98);
    if ((c->unk_120 & 8) && !(__builtin_fabsl((long double)VF(0x10)) >= 0.949999988079071)) {
        long double tilt = Ground_Tilt(v, (const HalVec3*)(v + 0xc));
        pitchHi = hal_Rounded(tilt + pitchHi);
        pitchLo = hal_Rounded(tilt + pitchLo);
    }
    VF(0x334) = pitchHi;
    VF(0x338) = pitchLo;
    if (VF(0x50) > pitchHi && VF(0x5c) > 0.0f)
        VF(0x5c) = hal_Rounded(((long double)pitchHi - oldPitch) / dt);
    else if (!(VF(0x50) >= pitchLo) && !(VF(0x5c) >= 0.0f))
        VF(0x5c) = hal_Rounded(((long double)pitchLo - oldPitch) / dt);

    VF(0x54) = Angle_Wrap((long double)dt * VF(0x60) + VF(0x54));
    f32 speed = 1.0f;
    if (c->unk_120 & 8)
        speed = hal_Rounded((long double)VF(0x78) / CF(0x74));
    VF(0x58) = Angle_Wrap((long double)dt * VF(0x64) + VF(0x58));

    f32 rollHi = CF(0xb4), rollLo = CF(0xb0);
    if ((c->unk_120 & 8) && !(__builtin_fabsl((long double)VF(0x48)) >= 0.949999988079071)) {
        long double tilt = -Ground_Tilt(v, (const HalVec3*)(v + 0x44));
        rollHi = hal_Rounded(tilt + rollHi);
        rollLo = hal_Rounded(tilt + rollLo);
    }
    if (VF(0x1c) > 0.1f && !Ctrl_IsActionPressed(0, 0x10)) {
        u8 stop = !((long double)rollHi * speed > VF(0x58)) && g_Analog[1] > 0.0f;
        if (!stop)
            stop = (long double)rollLo * speed > VF(0x58) && !(g_Analog[1] >= 0.0f);
        if (stop)
            VU(0x64) = 0;
    }

    HalVec3* vel = (HalVec3*)(v + 0x24);
    if ((c->unk_120 & 0x800) && !(c->unk_120 & 0x10000)) {
        long double level = __builtin_sqrtl((long double)vel->x * vel->x + (long double)vel->z * vel->z);
        if (level > VF(0x78)) {
            vel->x = hal_Rounded(vel->x / level * VF(0x78));
            vel->z = hal_Rounded(vel->z / level * VF(0x78));
        }
    } else {
        if (vel->x > CF(0x74))
            vel->x = CF(0x74);
        else if (-(long double)CF(0x74) > vel->x)
            vel->x = (f32)-(long double)CF(0x74);
        if (!(c->unk_120 & 8)) {
            if (vel->y > CF(0x74))
                vel->y = CF(0x74);
            else if (-(long double)CF(0x74) > vel->y)
                vel->y = (f32)-(long double)CF(0x74);
        }
        if (vel->z > CF(0x74))
            vel->z = CF(0x74);
        else if (-(long double)CF(0x74) > vel->z)
            vel->z = (f32)-(long double)CF(0x74);
    }

    u32 flags = c->unk_120;
    if ((g_LevelHasRooms || g_HasGround) && !(flags & 0x100) && !(flags & 0x20000000)) {
        long double below = (long double)VF(0x130) - VF(4);
        u8 close = (flags & 4) ? !(below >= (long double)CF(0xf8) + 1.0f) : !(below >= CF(0xf8));
        if (close) {
            f32 floor = hal_Rounded((long double)VF(0x130) - CF(0xf8));
            if ((flags & 8) && !(flags & 0x8000)) {
                if ((long double)vel->z * VF(0x13c) + (long double)vel->y * VF(0x138) +
                        (long double)VF(0x134) * vel->x >
                    0.0f)
                    Craft_ToFloor(v, floor);
            } else {
                if ((long double)vel->z * VF(0x13c) + (long double)vel->y * VF(0x138) +
                        (long double)VF(0x134) * vel->x >
                    0.0f)
                    Craft_HitSlope(p, n, v, dt);
                Craft_ToFloor(v, floor);
            }
        }
    }

    HalQuat about, turned;
    HalQuat* q = (HalQuat*)(v + 0x68);
    if (__builtin_fabsl((long double)VF(0x64)) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 2, hal_Rounded((long double)dt * VF(0x64)));
        hal_QuatMul(q, &about, &turned);
        *q = turned;
    }
    if (__builtin_fabsl((long double)VF(0x5c)) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 0, hal_Rounded((long double)dt * VF(0x5c)));
        hal_QuatMul(q, &about, &turned);
        *q = turned;
    }
    if (__builtin_fabsl((long double)VF(0x60)) > 0.0010000000474974513) {
        hal_QuatFromAxisIndex(&about, 1, hal_Rounded((long double)dt * VF(0x60)));
        hal_QuatMul(&about, q, &turned);
        *q = turned;
    }
    Craft_RenormQuat(v);
}
RE_HOOK(0x004954E0, Players_Turn);
