// What a level machine does each frame by its state, and the effects of its special parts.
// ghidra: 131
#include "ai/level_machine.h"
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "ai/loop_slots.h"
#include "hal/hal.h"
#include "camera/camera_update.h"
#include "main/fx_scroll.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "sound/sound.h"
#include "weapons/explosions.h"

#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_GlowColor2        RE_GLOBAL(0x0054CCE4, u32)         // the first of 16
#define g_MachineDeathSound RE_ARRAY(0x0051AD90, u32)          // by AiMachine.cls, -1 none
#define g_MachineJetName    RE_ARRAY(0x005278C8, char)         // "wkX"
#define g_MachineDown       ((const HalVec3*)0x00527958)
#define g_MachineAxisY      ((const HalVec3*)0x00527940)
#define g_MachineAxisX      ((const HalVec3*)0x0052794C)
#define g_MachineAxisZ      ((const HalVec3*)0x00527934)

// The transform of a model node from its animation flags: 0x468310 and 0x468530.
RE_FUNC(0x00468310, void, __fastcall, ModelNode_Matrix_468310,
        (HalMatrix* m, void* node, const HalVec3* offset, f32 rx, f32 ry, f32 rz));
RE_FUNC(0x00468530, void, __fastcall, ModelNode_Point_468530, (HalVec3* out, void* instNode, void* node));

RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));

// What the glowing streaks of a convoy wheel are made from (0x4DA3A0).
typedef struct MachineSparks {
    const HalVec3* pos;         // +00
    u32 owner;                  // +04
    u32 color;                  // +08
    f32 unk_0c, unk_10, unk_14, unk_18, unk_1c;
    s32 count;                  // +20
    f32 unk_24;
    u32 unk_28, unk_2c;
    f32 unk_30;
} MachineSparks;                // 0x34

static inline u32 Machine_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

static inline void Machine_Sphere(const GameObj* obj, f32 out[4])
{
    const f32* s = Model_GetBoundingSphere(obj->inst);
    out[0] = s[0];
    out[1] = s[1];
    out[2] = s[2];
    out[3] = s[3];
}

static inline s32 Machine_Percent(void)
{
    return (s32)(s16)Random_Next() % 100;
}

static inline void Machine_Sound3d(const HalVec3* pos, u16 fxId)
{
    LoopSound s = { fxId, 0x73, 0x50, 100000.0f, 0.0f };
    Sound_Add3d(pos, &s);
}

// The object's frame by its state. 0: it is to go.
u8 __fastcall AiMachine_Update(AiMachine* m, const FxUpdate* u)
{
    ObjBody* body = &m->ai->body;
    HalVec3* pos = &body->frame.pos;
    GameObj* obj = Obj_Get(m->ai->objId);
    HalVec3* axis = (HalVec3*)(void*)(m->u.bytes + 0x18);

    switch (m->state) {
    case 1:
        Ai_SelectTarget(m->ai, 5, 0, u->seconds);
        if (Ai_TargetInRange2(m->ai, NULL))
            Ai_UpdateGun(m->ai, 0, u->seconds, 0);
        AiMachine_Effects(obj, m, u->seconds);
        return 1;
    case 4:
    case 5:
        AiMachine_Effects(obj, m, u->seconds);
        return 1;
    case 3: {                                       // spins down until it hits the ground
        f32* spun = (f32*)(void*)(m->u.bytes + 0x10);
        f32* spark = (f32*)(void*)(m->u.bytes + 0x14);
        if (!(*spun >= 30.0f)) {
            *spun = (f32)((long double)u->seconds * 10.0f + *spun);
            Frame_Rotate(&body->frame, axis, (f32)((long double)u->seconds * 10.0f), 0);
            long double left = (long double)*spark - u->seconds;
            *spark = (f32)left;
            if (!(left > 0.0f)) {
                *spark = 1.0f / 30.0f;
                HalVec3 corner, a, b, at;
                Sfx_GetTopFace(obj->id, &corner, &a, &b, 0.8f);
                f32 r1 = (f32)Random_Float();
                long double r2 = Random_Float();
                at.x = (f32)((long double)b.x * r2 + (long double)a.x * r1 + corner.x);
                at.y = (f32)((long double)b.y * r2 + (long double)a.y * r1 + corner.y);
                at.z = (f32)((long double)b.z * r2 + (long double)a.z * r1 + corner.z);
                Ai_SpawnDust(&at);
            }
        }
        AiMachine_Brake(body, (f32)((long double)u->seconds * 40.0f));
        body->vel.y = (f32)((long double)u->seconds + u->seconds + body->vel.y);
        Obj_MoveByVelocity(obj, 0, u->seconds);
        long double ground = Sfx_SurfaceHeightAt(obj, 0);
        if (!(ground > pos->y)) {
            pos->y = (f32)ground;
            Obj_Delete(obj->id);
        }
        return 1;
    }
    case 2: {                                       // sinks, then blows up
        pos->x = (f32)((long double)body->vel.x * u->seconds + pos->x);
        pos->z = (f32)((long double)body->vel.z * u->seconds + pos->z);
        pos->y = (f32)((long double)u->seconds * 20.0f + pos->y);
        f32 sphere[4];
        Machine_Sphere(obj, sphere);
        long double left = (long double)m->unk_6c - u->seconds;
        m->unk_6c = (f32)left;
        if (left >= 0.0f && !(g_HasGround && Terrain_Height(0, pos->x, pos->z) < pos->y)) {
            u32 count = (Random_Next() + 1) & 3;
            f32 spread = (f32)__builtin_sqrtl((long double)sphere[3] * 0.5f);
            Explosion_SpawnSeries((const HalVec3*)(const void*)sphere, count, spread, 0.1f, 0.05f, 0.1f, 0xffffffff);
            Sfx_PlayAt((const HalVec3*)(const void*)sphere, 0x62);
            return 1;
        }
        f32 spread = (f32)__builtin_sqrtl(sphere[3]);
        Explosion_SpawnSeries((const HalVec3*)(const void*)sphere, 10, spread, 0.1f, 0.05f, 0.1f, 0xffffffff);
        if (g_MachineDeathSound[m->cls] != 0xffffffff)
            Sfx_PlayAt((const HalVec3*)(const void*)sphere, g_MachineDeathSound[m->cls]);
        return 0;
    }
    case 6: {                                       // bursts along its hull
        long double left = (long double)m->u.seconds - u->seconds;
        m->u.seconds = (f32)left;
        if (left >= 0.0f)
            return 1;
        const ObjFrame* cam = (const ObjFrame*)(const void*)Camera_Get(0);
        m->u.seconds = 0.05f;
        f32 sphere[4];
        Machine_Sphere(obj, sphere);
        const HalVec3* centre = (const HalVec3*)(const void*)sphere;
        HalVec3 at;
        Sfx_RandomSurfacePoint(obj->id, &at, 0.7f);
        Explosion_Spawn(&at, (m->u.bytes[4] & 3) == 0, 0.2f, 0, 0xffffffff);
        u8 count = (u8)(m->u.bytes[4] - 1);
        m->u.bytes[4] = count;
        if (count == 0)
            return 0;
        if (g_MachineDeathSound[m->cls] != 0xffffffff && (count & 1))
            Sfx_PlayAt(centre, g_MachineDeathSound[m->cls]);
        count = m->u.bytes[4];
        if (count == 0x5c)
            return 0;
        if (count == 0x64) {
            ObjBody wave;
            hal_MemCopy(&wave, obj->frame, sizeof wave);
            wave.frame.pos = *centre;
            wave.vel = (HalVec3){ 1.0f, 0.4f, 1.0f };
            Sfx_SpawnShockwave(3, (const SfxTransform*)(const void*)&wave, NULL, 30.0f, 60.0f, 0.5f);
        } else if (count == 0x60) {
            HalVec3 up;
            if (g_InCutscene) {
                HalVec3 side;
                hal_VecCross(&side, &cam->up, &cam->fwd);
                HalQuat q;
                hal_QuatFromAxisAngle(&q, &side, 15.0f);
                hal_QuatRotateVector(&q, &cam->up, &up);
                const HalVec3* by = &obj->frame->up;
                HalVec3* from = (HalVec3*)(void*)sphere;    // the blast moves, not its direction
                from->x = (f32)((long double)from->x - (long double)by->x * 3.0f);
                from->y = (f32)((long double)from->y - (long double)by->y * 3.0f);
                from->z = (f32)((long double)from->z - (long double)by->z * 3.0f);
            } else {
                up = obj->frame->up;
            }
            Sfx_SpawnExplosionFlash(1, centre, &up, NULL, 30.0f, 120.0f, 0.8f, 1.0f);
        }
        return 1;
    }
    case 7: {                                       // one blast and gone
        long double left = (long double)m->u.seconds - u->seconds;
        m->u.seconds = (f32)left;
        if (left > 0.0f)
            return 1;
        const HalVec3* at = &obj->frame->pos;
        Explosion_Spawn(at, 1, 0.1f, 0, 0xffffffff);
        Sfx_Unk_4DAA00(&obj->frame->pos, 5, 1.0f, 8, 8.0f, 1.0f, 1.0f, 0.4f, 1.0f, 0.3f, 10.0f, 5.0f, 0xa, 0x28,
                       0xffff);
        if (g_MachineDeathSound[m->cls] != 0xffffffff)
            Sfx_PlayAt(pos, g_MachineDeathSound[m->cls]);
        Obj_Delete(obj->id);
        return 1;
    }
    case 8: {                                       // a satellite's chain of blasts
        f32* age = (f32*)(void*)(m->u.bytes + 4);
        *age = (f32)((long double)*age + u->seconds);
        long double left = (long double)m->u.seconds - u->seconds;
        m->u.seconds = (f32)left;
        if (left > 0.0f)
            return 1;
        m->u.seconds = 0.3f;
        for (s32 i = 0; i < 20; i++) {
            long double r = ((long double)Random_Float() - 0.5f) * 180.0f;
            f32 angle = (f32)((long double)(!(r >= 0.0f) ? -1.0f : 1.0f) * 12.0f + r);
            HalQuat q1, q2, q3;
            hal_QuatFromUnitAxisAngle(&q1, &body->frame.fwd, angle);
            hal_QuatFromUnitAxisAngle(&q2, &body->frame.up, (f32)(((long double)Random_Float() - 0.5f) * 360.0f));
            hal_QuatMul(&q2, &q1, &q3);
            HalVec3 dir, at;
            hal_QuatRotateVector(&q3, g_MachineDown, &dir);
            long double far = __builtin_fabsl((long double)angle) < 87.0 ? 105.0f : 98.0f;
            at.x = (f32)((long double)dir.x * far + pos->x);
            at.y = (f32)((long double)dir.y * far + pos->y);
            at.z = (f32)((long double)dir.z * far + pos->z);

            s32 kind;
            if (*age < 4.0f) {
                kind = 0;
            } else if (*age < 7.0f) {
                kind = Machine_Percent() <= 10;
            } else if (Machine_Percent() < 20) {
                kind = 2;
            } else {
                kind = Machine_Percent() < 40;
            }
            if (kind == 1) {
                f32 size = (f32)((long double)Random_Float() * 0.05f + 0.1f);
                Explosion_SpawnPair(&at, 0, 0.05f, size);
            } else if (kind == 2) {
                Explosion_SpawnDouble(&at, 0, 0.03f);
            } else {
                f32 a = (f32)((long double)Random_Float() * 0.4f);
                f32 size = (f32)((long double)Random_Float() * 0.2f + 0.1f);
                Explosion_Spawn(&at, (i & 3) == 0, size, Machine_Bits(a), 0xffffffff);
            }
        }
        if (*age > 8.0f && m->u.bytes[8] == 0) {
            u8 color[4] = { 0xdc, 0xdc, 0xff, 0xc8 };
            m->u.bytes[8] = 1;
            HalVec3 up;
            Sfx_RandomUnitVector(&up);
            Sfx_SpawnExplosionFlash(0x8001, pos, &up, color, 80.0f, 140.0f, 3.0f, 0.6f);
            Sfx_SpawnExplosionFlash(1, pos, NULL, NULL, 80.0f, 400.0f, 2.0f, 1.0f);
            Machine_Sound3d(pos, 0x88);
        }
        if (*age > 11.0f && m->u.bytes[9] == 0) {
            m->u.bytes[9] = 1;
            Sfx_SpawnExplosionFlash(2, pos, NULL, NULL, 80.0f, 200.0f, 1.0f, 1.0f);
            const u8* cam = (const u8*)Camera_Get(0);
            HalVec3 at;
            at.x = (f32)((long double)pos->x - (long double)RE_AT(cam + 0xc, f32) * 100.0f);
            at.y = (f32)((long double)pos->y - (long double)RE_AT(cam + 0x10, f32) * 100.0f);
            at.z = (f32)((long double)pos->z - (long double)RE_AT(cam + 0x14, f32) * 100.0f);
            Explosion_Spawn(&at, 1, 2.0f, 0, 0xffffffff);
        }
        Machine_Sound3d(pos, 3);
        return 1;
    }
    case 9: {                                       // falls into the water
        body->vel.y = (f32)((long double)u->seconds * 30.0f + body->vel.y);
        Obj_MoveByVelocity(obj, 0, u->seconds);
        long double scale = (long double)m->scale - (long double)u->seconds * 10.0f;
        m->scale = (f32)scale;
        if (!(scale > 1.0f))
            m->scale = 1.0f;
        Frame_Rotate(&body->frame, axis, (f32)((long double)u->seconds * 5.0f), 0);
        if (pos->y > 750.0f) {
            pos->y = 750.0f;
            Sfx_SpawnFlashDefault(pos, NULL, NULL, 100.0f, 1.0f);
            Sfx_SpawnExplosionFlash(0x8002, pos, NULL, NULL, 10.0f, 40.0f, 1.0f, 1.0f);
            return 0;
        }
        long double left = (long double)m->u.seconds - u->seconds;
        m->u.seconds = (f32)left;
        if (!(left > 0.0f)) {
            m->u.seconds = 0.02f;
            HalVec3 at;
            Sfx_RandomSurfacePoint(obj->id, &at, 0.75f);
            Explosion_Spawn(&at, 1, 0.1f, 0, 0xffffffff);
        }
        Frame_Orthonormalize(&body->frame);
        return 1;
    }
    case 10: {                                      // tumbles away
        body->vel.y = (f32)((long double)u->seconds * 30.0f + body->vel.y);
        Obj_MoveByVelocity(obj, 0, u->seconds);
        Frame_Rotate(&body->frame, axis, (f32)((long double)u->seconds * 400.0f), 0);
        long double scale = (long double)m->scale - (long double)u->seconds * 30.0f;
        m->scale = (f32)scale;
        if (!(scale > 1.0f))
            m->scale = 1.0f;
        f32* age = (f32*)(void*)(m->u.bytes + 0xc);
        long double older = (long double)*age + u->seconds;
        *age = (f32)older;
        return !(older > 2.5f);
    }
    }
    return 1;
}
RE_HOOK(0x00461190, AiMachine_Update);

// The effects of a machine that was drawn: smoke, jets, the wheel, the lightning, the fade of the beam.
void __fastcall AiMachine_Effects(GameObj* obj, AiMachine* m, f32 seconds)
{
    if (!m->drawn)
        return;
    if (m->special == AIMACHINE_NONE) {
        if (m->cls == 6) {
            if (RE_AT(m->u.bytes + 4, u32) == 0xffff)
                return;
            long double left = (long double)m->u.seconds - seconds;
            m->u.seconds = (f32)left;
            if (left > 0.0f)
                return;
            m->u.seconds = (f32)((long double)Random_Float() * 0.04 + 0.009999999776482582);
            long double a = ((long double)Random_Float() - 0.5f) * 360.0f * 0.017453292f;
            HalVec3 at;
            at.x = (f32)Ai_Fsin(a);
            at.y = 0.0f;
            at.z = (f32)Ai_Fcos(a);
            long double r = (long double)Random_Float() * 1.4f + 0.7f;
            const HalVec3* from = &obj->frame->pos;
            at.x = (f32)(r * at.x);
            at.y = (f32)(r * at.y);
            at.z = (f32)(r * at.z);
            at.x = (f32)((long double)at.x + from->x);
            at.y = (f32)((long double)at.y + from->y);
            at.z = (f32)((long double)at.z + from->z);
            at.y = (f32)((long double)at.y - 1.3f);
            f32 duration = (f32)((long double)Random_Float() * 0.6f + 0.6f);
            f32 end = (f32)((long double)Random_Float() * 0.2f + 0.3f);
            Sfx_SpawnFlashDefault(&at, NULL, NULL, end, duration);
        } else if (m->cls == 3) {
            long double left = (long double)m->u.seconds - seconds;
            m->u.seconds = (f32)left;
            if (left > 0.0f)
                return;
            char name[4];
            *(u32*)(void*)name = RE_AT(g_MachineJetName, u32);
            m->u.seconds = 0.1f;
            const HalVec3* v = &((const ObjBody*)obj->frame)->vel;
            long double speed = __builtin_sqrtl((long double)v->x * v->x + (long double)v->z * v->z) * 0.2f;
            f32 size = (f32)speed;
            if (!(speed < 1.0f))
                size = 1.0f;
            else if (!(size > 0.0f))
                return;
            for (s32 i = 0; i < 2; i++) {
                name[2] = (char)('1' + i);
                ObjBody jet;
                Model_GetLocatorFrame(obj->inst, name, 0, &jet.frame, NULL, 0);
                jet.frame.fwd.x = -jet.frame.fwd.x;
                jet.frame.fwd.y = -jet.frame.fwd.y;
                jet.frame.fwd.z = -jet.frame.fwd.z;
                jet.frame.pos.x = (f32)((long double)jet.frame.fwd.x * 0.1f + jet.frame.pos.x);
                jet.frame.pos.y = (f32)((long double)jet.frame.fwd.y * 0.1f + jet.frame.pos.y);
                jet.frame.pos.z = (f32)((long double)jet.frame.fwd.z * 0.1f + jet.frame.pos.z);
                jet.vel = ((const ObjBody*)obj->frame)->vel;
                f32 length = (f32)(((long double)Random_Float() * 0.4f + 1.6f) * size);
                Sfx_SpawnJet(obj->id, &jet, -0.1f, Machine_Bits(4.0f), Machine_Bits(100.0f), length, 0.2f, 0,
                             Machine_Bits(1.0f));
            }
        }
        return;
    }

    switch (m->special) {
    case AIMACHINE_CONVOY: {
        const HalVec3* v = &((const ObjBody*)obj->frame)->vel;
        f32 speed = (f32)__builtin_sqrtl((long double)v->x * v->x + (long double)v->z * v->z);
        f32* turned = (f32*)(void*)(m->u.bytes + 0xc);
        long double angle = Ai_Fmod((long double)speed * 20.0f * seconds + *turned, 360.0);
        *turned = (f32)angle;
        u8* wheel = RE_AT(m->u.bytes + 4, u8*);
        void* node = RE_AT(m->u.bytes + 8, void*);
        ModelNode_Matrix_468310((HalMatrix*)(void*)(wheel + 0x14), node, NULL, (f32)-angle, 0.0f, 0.0f);
        long double left = (long double)m->u.seconds - seconds;
        m->u.seconds = (f32)left;
        if (left > 0.0f)
            return;
        long double part = (long double)speed * 0.2f;
        m->u.seconds = 0.1f;
        f32 s = (f32)part;
        if (part > 1.0f)
            s = 1.0f;
        HalVec3 at;
        ModelNode_Point_468530(&at, RE_AT(m->u.bytes + 4, void*), RE_AT(m->u.bytes + 8, void*));
        ObjBody body;
        hal_MemCopy(&body, obj->frame, sizeof body);
        HalVec3 side;
        hal_VecCross(&side, &body.frame.up, &body.frame.fwd);
        long double r = (long double)Random_Float() - 0.5f;
        MachineSparks k;
        k.pos = &at;
        k.owner = obj->id;
        k.color = g_GlowColor2;
        at.x = (f32)((long double)side.x * r + at.x);
        at.y = (f32)((long double)side.y * r + at.y);
        long double z = (long double)side.z * r + at.z;
        at.x = (f32)((long double)body.frame.up.x * 0.8f + at.x);
        at.y = (f32)((long double)body.frame.up.y * 0.8f + at.y);
        z = (long double)body.frame.up.z * 0.8f + z;
        at.x = (f32)((long double)body.frame.fwd.x * 1.6f + at.x);
        at.y = (f32)((long double)body.frame.fwd.y * 1.6f + at.y);
        at.z = (f32)((long double)body.frame.fwd.z * 1.6f + z);
        k.unk_0c = (f32)((long double)s * 0.8f + 0.1f);
        k.unk_10 = (f32)((long double)s * 6.0f + 14.0f);
        k.unk_14 = 2.0f;
        k.unk_18 = (f32)((s > 0.6f ? (long double)s * 0.02f : 0.0L) + 0.05f);
        k.unk_1c = (f32)((long double)s * 0.2f + 0.4f);
        s32 count = (s32)(((long double)s + 0.5f) * 0.5f + 2.0f);
        k.count = count > 4 ? 4 : count;
        k.unk_24 = (f32)((long double)s + s + 4.0f);
        k.unk_28 = 0;
        k.unk_2c = 0;
        k.unk_30 = (f32)(-5.0f - (long double)s * 10.0f);
        Sfx_Spawn_4DA3A0((u32)(uintptr_t)&k, ((const ModelInst*)obj->inst)->unk_0e);
        break;
    }
    case AIMACHINE_SPHERE: {                        // lightning from a turning point to what it caught
        u8* p = (u8*)(uintptr_t)m->u.word;
        HalVec3* tip = (HalVec3*)(void*)(p + 0x80);
        HalVec3 was = *tip;
        u32 offX;
        union { u32 u; f32 f; } offY;
        FxScroll_GetOffset(&offX, &offY.u);
        f32* spin = (f32*)(void*)(p + 0x90);
        *spin = (f32)Ai_Fmod((long double)seconds * 21.3312f + *spin, 360.0);
        f32 tilt = (f32)(Ai_Fsin((long double)offY.f * 6.2831854820251465) * 20.0f);
        HalQuat q1, q2, q3;
        hal_QuatFromUnitAxisAngle(&q1, g_MachineAxisY, -*spin);
        hal_QuatFromUnitAxisAngle(&q2, g_MachineAxisX, tilt);
        hal_QuatMul(&q2, &q1, &q3);
        hal_QuatRotateVector(&q3, g_MachineAxisZ, tip);
        HalVec3 axis;
        hal_VecCross(&axis, &was, tip);
        long double len2 = (long double)axis.z * axis.z + (long double)axis.y * axis.y
            + (long double)axis.x * axis.x;
        f32 len2f = (f32)len2;
        if (len2 > 0.0001f) {
            f32 k = (f32)(1.0f / __builtin_sqrtl(len2f));
            axis.x = (f32)((long double)axis.x * k);
            axis.y = (f32)((long double)axis.y * k);
            axis.z = (f32)((long double)axis.z * k);
            f32 dot = (f32)hal_VecDot(&was, tip);
            f32 angle = (f32)((long double)Math_Acos(dot) * 57.29578f);
            HalQuat q;
            hal_QuatFromUnitAxisAngle(&q, &axis, angle);
            u32* ids = (u32*)(void*)p;
            HalVec3* points = (HalVec3*)(void*)(p + 0x20);
            for (s32 i = 0; i < 8; i++) {
                if (ids[i] == 0xffff)
                    continue;
                if (!Obj_Get((ObjId)ids[i])) {
                    ids[i] = 0xffff;
                    continue;
                }
                hal_QuatRotateVector(&q, &points[i], &points[i]);
                const HalVec3* from = &obj->frame->pos;
                HalVec3 to;
                to.x = (f32)((long double)from->x + points[i].x);
                to.y = (f32)((long double)from->y + points[i].y);
                to.z = (f32)((long double)from->z + points[i].z);
                msg_SendToList((ObjId)ids[i], 8, &to);
            }
        }
        f32* wait = (f32*)(void*)(p + 0x8c);
        long double left = (long double)*wait - seconds;
        *wait = (f32)left;
        if (left > 0.0f)
            return;
        u8 color[4] = { 0xff, 0xff, 0xff, 0xff };
        *wait = (f32)((long double)Random_Float() * 0.15f + 0.1f);
        u32* ids = (u32*)(void*)p;
        u32 i = 0;
        while (ids[i] != 0xffff)
            if (++i >= 8)
                return;
        HalVec3 at;
        Sfx_RandomUnitVector(&at);
        long double reach = (long double)m->scale * 0.92f;
        HalVec3* point = (HalVec3*)(void*)(p + 0x20) + i;
        at.x = (f32)((long double)at.x * reach);
        at.y = (f32)((long double)at.y * reach);
        at.z = (f32)((long double)at.z * reach);
        *point = at;
        const HalVec3* from = &obj->frame->pos;
        at.x = (f32)((long double)at.x + from->x);
        at.y = (f32)((long double)at.y + from->y);
        at.z = (f32)((long double)at.z + from->z);
        ids[i] = Explosion_SpawnPair(&at, (u32)(uintptr_t)color, 0.02f, 0.06f);
        break;
    }
    case AIMACHINE_BEAM: {                          // fades out once its level flag says so
        m->u.bytes[2] = (u8)g_LevelCounters[m->u.bytes[0] & 0x7f];
        s32 step = 1;
        u8 target;
        switch (m->u.bytes[2]) {
        case 1: target = 0x60; break;
        case 2: target = 0x40; break;
        case 3: target = 0; step = 3; break;
        default: target = 0x80; break;
        }
        s32 alpha = m->u.bytes[1];
        if (alpha == target)
            return;
        if (alpha - step >= 0)
            target = (u8)(alpha - step);
        m->u.bytes[1] = target;
        FxScroll_SetAlpha(target);
        if (m->u.bytes[1] == 0) {
            Ai_Destroyed(m->ai);
            Obj_Delete(obj->id);
        }
        break;
    }
    case AIMACHINE_SATROT: {
        f32 turn = (f32)((long double)seconds * 90.0f);
        f32* turned = (f32*)(void*)(m->u.bytes + 0xc);
        *turned = (f32)Ai_Fmod((long double)seconds * 90.0f + *turned, 360.0);
        ObjFrame* f = obj->frame;
        Frame_Rotate(f, &f->up, turn, 0);
        break;
    }
    }
}
RE_HOOK(0x00461F70, AiMachine_Effects);
