// Movement mode 6, an object falling out of the sky, and the small helpers of the movement.
#include "ai/ai_local.h"
#include "main/sfx_emitters.h"
#include "weapons/explosions.h"
#include "ai/ai_move.h"
#include "main/particle.h"
#include "main/sfx.h"
#include "main/frame_step.h"

#define CRASH(ai) (&(ai)->move.crash)

// Keeps the room of the model instance up to date after a move from prevPos.
void __fastcall Ai_TrackRoom(AiRec* ai, const HalVec3* prevPos)
{
    if (!g_LevelHasRooms)
        return;
    GameObj* obj = Obj_Get(ai->objId);
    if (obj == NULL)
        return;
    ModelInst* inst = obj->inst;
    if (inst == NULL || inst->room == 0xffff)
        return;
    HalVec3 from = *prevPos, to = ai->body.frame.pos;
    from.y = hal_Rounded((long double)prevPos->y - 1.0f);
    to.y = hal_Rounded((long double)ai->body.frame.pos.y - 1.0f);
    World_TrackRoom(inst->room, &from, &to, &inst->room, 0, 0, 1);
}
RE_HOOK(0x004483D0, Ai_TrackRoom);

// An explosion at the centre of the instance's bounding sphere, sized by it.
static f32 AiCrash_Sphere(ModelInst* inst, HalVec3* centre)
{
    const f32* sphere = Model_GetBoundingSphere(inst);
    centre->x = sphere[0];
    centre->y = sphere[1];
    centre->z = sphere[2];
    return sphere[3];
}

static f32 AiCrash_Size(f32 radius2, f32 factor)
{
    long double r;
    __asm__("fsqrt" : "=t"(r) : "0"((long double)radius2));
    return hal_Rounded(r * factor);
}

void __fastcall AiMove_StartCrash(AiRec* ai, const ObjId* srcId, u32 spinMask)
{
    AiCrashState* m = CRASH(ai);
    ai->moveMode = AIMOVE_CRASH;
    m->done = 1;
    m->unk_2c = 0xffff;
    m->emitter = 0xffff;
    GameObj* obj = Obj_Get(ai->objId);
    if (obj == NULL || obj->inst == NULL || obj->frame == NULL)
        return;
    u8 behind = 0;
    if (*srcId != 0xffff) {
        ObjFrame* src = Obj_GetFrame(*srcId);
        if (src != NULL && hal_VecDot(&src->fwd, &ai->body.frame.fwd) < -0.9396926f)
            behind = 1;
    }
    const HalVec3* camera = &g_GameConfig->obj->body.frame.pos;
    long double limit = g_LevelHasRooms ? 10.0f : g_HasGround ? 20.0f : 40.0f;
    long double dx = (long double)camera->x - ai->body.frame.pos.x;
    long double dy = (long double)camera->y - ai->body.frame.pos.y;
    long double dz = (long double)camera->z - ai->body.frame.pos.z;
    long double dist;
    __asm__("fsqrt" : "=t"(dist) : "0"(dz * dz + dy * dy + dx * dx));
    u8 nearCamera = limit > dist;

    if (!((long double)hal_VecLength(&ai->body.vel) < 20.0f) && (s16)Random_Next() % 100 >= 40) {
        m->spin = Random_Next() & 0xc & spinMask;
        m->done = 0;
        if (behind && nearCamera) {
            m->emitter = Craft_SpawnSmoke(ai->objId, &ai->body.frame, 0.5f, 50.0f, 1.5f);
            // spiral about the up side turned 30 degrees
            const HalVec3* f = &ai->body.frame.fwd;
            const HalVec3* u = &ai->body.frame.up;
            HalVec3 side;
            side.x = hal_Rounded((long double)f->z * u->y - (long double)u->z * f->y);
            side.y = hal_Rounded((long double)u->z * f->x - (long double)f->z * u->x);
            side.z = hal_Rounded((long double)u->x * f->y - (long double)f->x * u->y);
            HalQuat q;
            hal_QuatFromUnitAxisAngle(&q, f, 30.0f);
            hal_QuatRotateVector(&q, &side, &m->axis);
            m->phase = 2;
        } else {
            m->phase = 0;
        }
        return;
    }
    HalVec3 centre;
#ifdef RE_FIXES
    f32 r2 = AiCrash_Sphere(obj->inst, &centre);
    centre.x = hal_Rounded((long double)centre.x + ai->body.frame.pos.x);
    centre.y = hal_Rounded((long double)centre.y + ai->body.frame.pos.y);
    centre.z = hal_Rounded((long double)centre.z + ai->body.frame.pos.z);
#else
    f32 r2 = AiCrash_Sphere(obj->inst, &centre);
    // Quirk: the explosion is at the sphere's centre in model space.
#endif
    Explosion_SpawnSeries(&centre, 5, AiCrash_Size(r2, 0.5f), 0.1f, 0.05f, 0.1f, -1);
    m->done = 1;
}
RE_HOOK(0x004484A0, AiMove_StartCrash);

u8 __fastcall AiMove_CrashDone(AiRec* ai)
{
    return ai->moveMode == AIMOVE_CRASH && CRASH(ai)->done != 0;
}
RE_HOOK(0x004487A0, AiMove_CrashDone);

void __thiscall AiMove_UpdateCrash(AiRec* ai, f32 dt)
{
    AiCrashState* m = CRASH(ai);
    if (m->done != 0)
        return;
    GameObj* obj = Obj_Get(ai->objId);
    if (obj == NULL || obj->inst == NULL || obj->frame == NULL) {
        m->done = 1;
        return;
    }
    ObjBody* body = &ai->body;
    ObjFrame* frame = &body->frame;
    switch (m->phase) {
    case 0: {
        body->vel.y = hal_Rounded((long double)dt * 5.0f + body->vel.y);
        frame->pos.x = hal_Rounded((long double)dt * body->vel.x + frame->pos.x);
        frame->pos.y = hal_Rounded((long double)dt * body->vel.y + frame->pos.y);
        frame->pos.z = hal_Rounded((long double)dt * body->vel.z + frame->pos.z);
        if (Terrain_Height(NULL, frame->pos.x, frame->pos.z) < frame->pos.y) {
            m->phase = 1;
            long double v = (long double)Random_Float() - 0.5f;
            m->slideTime = hal_Rounded(__builtin_fabsl(v + v) + 0.20000000298023224);
            if (m->emitter != 0xffff)
                Particle_DeleteEmitter(m->emitter);
            m->emitter = Sfx_SpawnFireEmitter(&frame->pos, ai->objId, 20.0f, 2.0f, 20.0f, 5.0f);
        } else {
            (void)hal_VecNormalizeTo(&frame->fwd, &body->vel);
            Frame_Orthonormalize(frame);
        }
        break;
    }
    case 1: {
        frame->pos.x = hal_Rounded((long double)dt * body->vel.x + frame->pos.x);
        frame->pos.y = hal_Rounded((long double)dt * body->vel.y + frame->pos.y);
        frame->pos.z = hal_Rounded((long double)dt * body->vel.z + frame->pos.z);
        frame->pos.y = hal_Rounded(Terrain_Height(NULL, frame->pos.x, frame->pos.z));
        long double left = (long double)m->slideTime - dt;
        m->slideTime = hal_Rounded(left);
        if (left <= 0.0f) {
            // one piece of debris, then the explosion where it starts
            HalVec3 pos, vel;
            f32 r2 = AiCrash_Sphere(obj->inst, &pos);
            f32 size = AiCrash_Size(r2, 1.0f);
            Sfx_RandomDownDir(&pos, &vel, hal_Rounded((long double)size * 0.5f), 30, 0, 0);
            pos.x = hal_Rounded((long double)pos.x + frame->pos.x);
            pos.y = hal_Rounded((long double)pos.y + frame->pos.y);
            pos.z = hal_Rounded((long double)pos.z + frame->pos.z);
            Sfx_RandomScale(&vel, 8.0f, 12.0f);
            f32 smokeLife = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 0.4f) + 0.699999988079071);
            f32 pieceSize = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 0.6f) + 0.5);
            f32 smokeRate = hal_Rounded(__builtin_fabsl(((long double)Random_Float() - 0.5f) * 10.0f) + 15.0);
            (void)Sfx_SpawnDebris(&pos, &vel, smokeRate, pieceSize, smokeLife, 0xffff);
            Explosion_SpawnSeries(&pos, 10, size, 0.1f, 0.05f, 0.1f, -1);
            m->done = 1;
            break;
        }
#ifdef RE_ENHANCEMENTS
        frame->fwd.y += 0.5f * g_FrameSteps;
#else
        frame->fwd.y = hal_Rounded((long double)frame->fwd.y + 0.5f);
#endif
        Frame_Orthonormalize(frame);
        break;
    }
    case 2: {
        HalQuat q;
        HalVec3 v;
        hal_QuatFromUnitAxisAngle(&q, &m->axis, hal_Rounded((long double)dt * 60.0f));
        hal_QuatRotateVector(&q, &body->vel, &v);
        body->vel = v;
        (void)hal_VecNormalizeTo(&frame->fwd, &v);
        Frame_Orthonormalize(frame);
        if (frame->fwd.y < -0.7f) {
            HalVec3 centre;
            f32 r2 = AiCrash_Sphere(obj->inst, &centre);
#ifdef RE_FIXES
            centre.x = hal_Rounded((long double)centre.x + frame->pos.x);
            centre.y = hal_Rounded((long double)centre.y + frame->pos.y);
            centre.z = hal_Rounded((long double)centre.z + frame->pos.z);
#endif
            Explosion_SpawnSeries(&centre, 5, AiCrash_Size(r2, 0.5f), 0.1f, 0.05f, 0.1f, -1);
            m->done = 1;
        } else {
            frame->pos.x = hal_Rounded((long double)dt * body->vel.x + frame->pos.x);
            frame->pos.y = hal_Rounded((long double)dt * body->vel.y + frame->pos.y);
            frame->pos.z = hal_Rounded((long double)dt * body->vel.z + frame->pos.z);
        }
        break;
    }
    }
    if (m->spin & 4) {
        HalQuat q;
        HalVec3 v;
        hal_QuatFromUnitAxisAngle(&q, &frame->fwd, hal_Rounded((long double)dt * 320.0f));
        hal_QuatRotateVector(&q, &frame->up, &v);
        frame->up = v;
        (void)hal_VecNormalize(&frame->up);
    }
    if (m->spin & 8) {
        const HalVec3* f = &frame->fwd;
        const HalVec3* u = &frame->up;
        HalVec3 side;
        side.x = hal_Rounded((long double)f->z * u->y - (long double)u->z * f->y);
        side.y = hal_Rounded((long double)u->z * f->x - (long double)f->z * u->x);
        side.z = hal_Rounded((long double)u->x * f->y - (long double)f->x * u->y);
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &side, hal_Rounded((long double)dt * 480.0f));
        // Quirk: fwd becomes the turned up vector.
        hal_QuatRotateVector(&q, &frame->up, &frame->fwd);
        (void)hal_VecNormalize(&frame->fwd);
    }
}
RE_HOOK(0x004487D0, AiMove_UpdateCrash);

void __fastcall Frame_SetQuat(ObjFrame* f, const HalQuat* q)
{
    HalMatrix m;
    hal_QuatToMtx(q, &m);
    Frame_FromMatrix(f, &m);
}
RE_HOOK(0x00448D70, Frame_SetQuat);

// The quaternion of the basis with the given direction and up vector.
void __fastcall AiQuat_FromDirUp(HalQuat* out, const HalVec3* a, const HalVec3* b)
{
    f32* q = (f32*)out;
    long double cx = (long double)b->z * a->y - (long double)a->z * b->y;
    long double cz = (long double)a->x * b->y - (long double)b->x * a->y;
    long double cy = (long double)a->z * b->x - (long double)b->z * a->x;
    long double s;
    __asm__("fsqrt" : "=t"(s) : "0"(cy + a->z + b->x + 1.0f));
    q[0] = hal_Rounded(s * 0.5f);
    f32 k = hal_Rounded(0.5f / s);
    q[1] = hal_Rounded((cz - a->y) * k);
    q[2] = hal_Rounded(((long double)a->x - b->z) * k);
    q[3] = hal_Rounded(((long double)b->y - cx) * k);
}
RE_HOOK(0x00448DB0, AiQuat_FromDirUp);
