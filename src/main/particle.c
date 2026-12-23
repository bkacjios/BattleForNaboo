// Particles and their emitters. An emitter is a game object: the update message counts the particles due, the draw
// message spawns them and moves and animates all of them.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "main/particle.h"
#include "main/object.h"
#include "main/frame.h"
#include "main/random.h"
#include "main/frame_step.h"

RE_VAR(0x00559BB4, Particle* P32, g_Particles);   // [128]
RE_VAR_DEF(0x00559BB4, 4, Particle* P32, g_Particles);
#define g_ParticleFree   RE_GLOBAL(0x00559B80, u16)
RE_VAR(0x00559B84, u16* P32, g_ParticleTex);
RE_VAR(0x00559B88, u8* P32, g_ParticlePal);
#define g_FadingList     RE_GLOBAL(0x005430D0, ObjId)
#define g_ObjFreeTop     RE_GLOBAL(0x00543C68, s32)
#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_Player         RE_GLOBAL(0x0054C708, ObjId)
#define g_TestForce      RE_GLOBAL(0x00559B90, ParticleForce)

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));

enum { MSG_EMITTER_GET = 0x1000, PARTICLES = 128, NO_PARTICLE = 0xFFFF };

// A value as the original stores it before reading it again.
static f32 Stored(double value)
{
    volatile f32 f = (f32)value;
    return f;
}

// An emitter answers this message with a pointer to its variables.
ParticleEmitter* __fastcall Particle_GetEmitter(u32 emitter)
{
    ParticleEmitter* P32 e = NULL;
    if (emitter != 0xFFFF)
        msg_SendToList(emitter, MSG_EMITTER_GET, &e);
    return e;
}
RE_HOOK(0x004DFC20, Particle_GetEmitter);

void __fastcall Particle_AddForce(u32 emitter, const ParticleForce* force)
{
    ParticleEmitter* e = Particle_GetEmitter(emitter);
    if (e == NULL)
        return;
    for (int i = 0; i < 2; i++) {
        if (e->forces[i] == NULL) {
            e->forces[i] = force;
            e->forces[i + 1] = NULL;
            return;
        }
    }
}
RE_HOOK(0x004DFAA0, Particle_AddForce);

void __fastcall Particle_AttachEmitter(u32 emitter, u32 parent, const HalVec3* offset, f32 velInherit)
{
    if (emitter == 0xFFFF || parent == 0xFFFF)
        return;
    ParticleEmitter* P32 e = NULL;
    msg_SendToList(emitter, MSG_EMITTER_GET, &e);
    if (e == NULL)
        return;
    e->parent = parent;
    if (offset != NULL)
        e->offset = *offset;
    e->velInherit = velInherit;
}
RE_HOOK(0x004DFB20, Particle_AttachEmitter);

void __fastcall Particle_SetEmitterPos(u32 emitter, const HalVec3* pos)
{
    ParticleEmitter* e = Particle_GetEmitter(emitter);
    if (e != NULL)
        e->p.pos = *pos;
}
RE_HOOK(0x004DFBB0, Particle_SetEmitterPos);

ObjId __fastcall Particle_CreateEmitter(ParticleParams* params)
{
    return Obj_Create((void*)RE_CODE(0x004DFC60), params, 4, 15);
}
RE_HOOK(0x004DFA50, Particle_CreateEmitter);

void __fastcall Particle_DeleteEmitter(u32 emitter)
{
    Obj_Delete(emitter);
}
RE_HOOK(0x004DFA80, Particle_DeleteEmitter);

// The particle records, linked into the free list, and their texture and palette.
void __cdecl Particle_InitPool(void)
{
    g_Particles = gsys_malloc(PARTICLES * sizeof(Particle), 0);
    for (int i = 0; i < PARTICLES; i++) {
        g_Particles[i].prev = i != 0 ? (u16)(i - 1) : 0xFFFF;
        g_Particles[i].next = i < PARTICLES - 1 ? (u16)(i + 1) : 0xFFFF;
    }
    g_ParticleFree = 0;
    g_ParticleTex = Texture_LoadSet("genrc/part", NULL, NULL, 0, 0, NULL);
    g_ParticlePal = Data_LoadResourceEx("genrc/part_pal", 0);
    // The alpha of the first 128 colours is the red of the second 128.
    for (int i = 0; i < 0x200; i += 4)
        g_ParticlePal[i + 3] = g_ParticlePal[i + 0x200];
}
RE_HOOK(0x004DF930, Particle_InitPool);

void __cdecl Particle_FreePool(void)
{
    gsys_free(g_Particles);
    gsys_free(g_ParticleTex);
    gsys_free(g_ParticlePal);
}
RE_HOOK(0x004DFA10, Particle_FreePool);

s32 __fastcall Particle_EmitterHandler(GameObj* obj, s32 msg, void* data)
{
    ParticleEmitter* e = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        e = gsys_malloc(sizeof(ParticleEmitter), 0);
        obj->mem = e;
        e->p = *(const ParticleParams*)data;
        e->unk_90 = &e->object;
        e->unk_8c = 0;
        e->unk_88 = 0;
        e->next = NULL;
        e->object = &e->obj;
        e->particles = NO_PARTICLE;
        e->spawnAccum = 0.0f;
        e->time = 0.0f;
        e->forces[0] = NULL;
        e->parent = 0xFFFF;
        e->offset = (HalVec3){0.0f, 0.0f, 0.0f};
        e->parentVel = (HalVec3){0.0f, 0.0f, 0.0f};
        e->dead = 0;
        e->obj.next = NULL;
        e->obj.source = NULL;
        e->obj.flags = e->p.objFlags | 0x40000000;
        e->obj.renderFlags = 0;
        e->obj.lights = NULL;
        e->obj.unk_18 = 0;
        e->obj.prims = NULL;
        hal_ClearObjectViewFlags(&e->obj);
        List_Insert(g_FadingList, obj);
        break;
    case MSG_DESTROY:
        if (e->particles != NO_PARTICLE) {
            HalVec3 still = {0.0f, 0.0f, 0.0f};
            Particle_UpdateList(e, &still, 10000.0f, NULL, NULL);
        }
        break;
    case MSG_UPDATE: {
        f32 seconds = *(const f32*)data;
        if (e->dead) {
            e->spawnAccum = 0.0f;
            if (e->particles == NO_PARTICLE)
                Obj_Delete(obj->id);
        } else {
            s32 r = (s16)Random_Next() % 100;
            e->spawnAccum = (f32)(((double)r * e->p.rateVar * 0.01f + e->p.rate) * *(const f32*)data + e->spawnAccum);
        }
        e->time = (f32)((double)seconds + e->time);
        break;
    }
    case MSG_4: {
        FxView* view = data;
        HalVec3 move = {0.0f, 0.0f, 0.0f};
        if (e->parent != 0xFFFF && e->time > 0.0f) {
            const ObjFrame* frame = Obj_GetFrame(e->parent);
            if (frame != NULL) {
                HalMatrix m;
                Frame_ToMatrix(&m, frame, 1.0f);
                hal_MtxTransformPoint(&m, &e->offset, &move);
                double x = (double)move.x - e->p.pos.x, y = (double)move.y - e->p.pos.y;
                double z = (double)move.z - e->p.pos.z;
                move.x = Stored(x);
                e->p.pos.x = (f32)(x + e->p.pos.x);
                move.y = Stored(y);
                e->p.pos.y = (f32)(y + e->p.pos.y);
                move.z = Stored(z);
                e->p.pos.z = (f32)(z + e->p.pos.z);
                e->parentVel.x = (f32)((double)move.x / e->time * e->velInherit);
                e->parentVel.y = (f32)((double)move.y / e->time * e->velInherit);
                e->parentVel.z = (f32)((double)move.z / e->time * e->velInherit);
                if ((e->p.flags & PF_FOLLOW) && e->spawnAccum > 1.0f) {
                    e->p.dir = frame->fwd;
                    hal_VecCross(&e->p.side, &frame->fwd, &frame->up);
                }
            } else {
                e->dead = 1;
            }
        }
        move.x = -move.x;
        move.y = -move.y;
        move.z = -move.z;
        if (e->spawnAccum >= 1.0f) {
            // Particles due at once are spread along the way the emitter moved.
            f32 n = 1.0f;
            do {
                double back = (double)n / e->spawnAccum - 1.0;
                HalVec3 at = {(f32)(back * move.x), (f32)(back * move.y), (f32)(back * move.z)};
                Particle_Spawn(e, &e->parentVel, &e->particles, &at);
                if (e->p.maxParticles > 0 && --e->p.maxParticles == 0) {
                    e->dead = 1;
                    break;
                }
                n = Stored((double)n + 1.0);
            } while (e->spawnAccum >= n);
            e->spawnAccum = (f32)(e->spawnAccum - ((double)n - 1.0));
        }
        f32 time = e->time;
        double rate = e->p.rate - (double)time * e->p.rateDecay;
        e->p.rate = (f32)rate;
        if (!(rate >= 0.0))
            e->dead = 1;
        e->obj.prims = NULL;
        Particle_UpdateList(e, &move, time, (HalSprite* P32*)&e->obj.prims, view);
        e->time = 0.0f;
        if (e->obj.prims != NULL) {
            hal_MtxSetTranslation(&e->matrix, e->p.pos.x, e->p.pos.y, e->p.pos.z);
            if (Model_SphereVisibleViews((ModelView*)view, &e->p.pos, e->p.radius)) {
                e->next = view->instances;
                view->instances = &e->next;
            }
        }
        break;
    }
    case MSG_EMITTER_GET:
        *(ParticleEmitter* P32*)data = e;
        break;
    }
    return 1;
}
RE_HOOK(0x004DFC60, Particle_EmitterHandler);

// A rotation by a random angle within [-spread/2, spread/2) degrees about axis.
static void SpreadQuat(HalQuat* q, s16 spread, const HalVec3* axis)
{
    if (spread != 0) {
        s32 r = (s16)((s32)(u16)Random_Next() % spread);
        hal_QuatFromUnitAxisAngle(q, axis, (f32)(r - spread / 2));
    } else {
        hal_QuatFromAxisIndex(q, 0, 0.0f);
    }
}

// Takes a particle from the free list, puts it at the head of list and sets it up from the emitter. vel is added to
// its velocity, offset is where it starts. Returns its index, 0xffff without one.
// Quirk: vel may be NULL for the x component only.
u16 __fastcall Particle_Spawn(ParticleEmitter* e, const HalVec3* vel, u16* list, const HalVec3* offset)
{
    u16 index = g_ParticleFree;
    if (index == NO_PARTICLE)
        return NO_PARTICLE;
    if ((e->p.flags & PF_CHILD_OBJECT) && g_ObjFreeTop < 4)
        return NO_PARTICLE;
    Particle* p = &g_Particles[index];
    g_ParticleFree = p->next;
    if (g_ParticleFree != NO_PARTICLE)
        g_Particles[g_ParticleFree].prev = NO_PARTICLE;
    if (list != NULL) {
        p->next = *list;
        if (p->next != NO_PARTICLE)
            g_Particles[p->next].prev = index;
        p->prev = NO_PARTICLE;
        *list = index;
    }
    p->flags = e->p.flags;

    if (e->p.spawnRadius > 0.0f || e->p.spawnRadius < 0.0f) {
        HalVec3 across, out;
        HalQuat turn;
        hal_VecCross(&across, &e->p.dir, &e->p.side);
        s32 angle = (s16)Random_Next() % 360;
        hal_QuatFromAxisAngle(&turn, &across, (f32)angle);
        hal_QuatRotateVector(&turn, &e->p.dir, &out);
        s32 r = (s16)Random_Next() % 100;
        double radius = (double)r * e->p.spawnRadius * 0.01f;
        p->pos.x = (f32)(out.x * radius + offset->x);
        p->pos.y = (f32)(out.y * radius + offset->y);
        p->pos.z = (f32)(out.z * radius + offset->z);
    } else {
        p->pos = *offset;
    }

    HalQuat aboutDir, aboutSide, turn;
    SpreadQuat(&aboutDir, e->p.spreadDir, &e->p.dir);
    SpreadQuat(&aboutSide, e->p.spreadSide, &e->p.side);
    hal_QuatMul(&aboutDir, &aboutSide, &turn);
    if (e->p.speedVar > 0.0f || e->p.speedVar < 0.0f) {
        s32 r = (s16)Random_Next() % 100;
        f32 scale = Stored((double)r * e->p.speedVar * 0.01f + 1.0 - (double)e->p.speedVar * 0.5f);
        HalVec3 v;
        hal_QuatRotateVector(&turn, &e->p.vel, &v);
        p->vel.x = hal_Rounded((double)scale * v.x);
        p->vel.y = hal_Rounded((double)scale * v.y);
        p->vel.z = hal_Rounded((double)scale * v.z);
    } else {
        hal_QuatRotateVector(&turn, &e->p.vel, &p->vel);
    }
#ifdef RE_FIXES
    if (vel != NULL) {
        p->vel.x = hal_Rounded((double)p->vel.x + vel->x);
        p->vel.y = (f32)((double)vel->y + p->vel.y);
        p->vel.z = (f32)((double)vel->z + p->vel.z);
    }
#else
    if (vel != NULL)
        p->vel.x = hal_Rounded((double)p->vel.x + vel->x);
    p->vel.y = (f32)((double)vel->y + p->vel.y);
    p->vel.z = (f32)((double)vel->z + p->vel.z);
#endif

    s32 r = (s16)Random_Next() % 100;
    double life = (double)r * e->p.lifeVar * 0.01f + e->p.life;
    p->life = hal_Rounded(life);

    if (e->p.flags & PF_CHILD_OBJECT) {
        *(f32*)&p->childLife = (f32)life;
        struct {
            ParticleEmitter* P32 e;
            Particle* P32 p;
            u32 unk_8, unk_c;
        } params = {e, p, 0, 0};
        p->child = Obj_Create(e->p.childHandler, &params, (e->p.flags & PF_CHILD_MODE2) ? 2 : 1, 15);
        return index;
    }

    p->sprite.flags = 0;
    if (e->p.flags & PF_RANDOM_FLIP)
        p->sprite.flags |= (u16)(Random_Next() & 0x1C00);
    p->frames = e->p.frames;
    u16* anim = (u16*)&p->child;            // frameCount, framePos, frameSpeed, colorCount
    if (e->p.numFrames > 1) {
        anim[0] = (u16)(e->p.numFrames << 8);
        if (e->p.flags & (PF_CLAMP_ANIM | PF_FIXED_RATE))
            anim[2] = e->p.frameRate;
        else
            anim[2] = (u16)(s32)((double)anim[0] / p->life);
    } else {
        anim[0] = 0x100;
        anim[2] = 0;
    }
    anim[1] = 0;
    p->sprite.material = p->frames[0];

    p->colors = e->p.colors;
    if (e->p.numColors > 0) {
        anim[3] = (u16)(e->p.numColors << 8);
        p->colorSpeed = (u16)(s32)((double)anim[3] / p->life);
        p->sprite.flags |= HALSPR_OWNCOLOUR;
        p->sprite.rgba = p->colors[0];
    } else {
        anim[3] = 0x100;
        p->colorSpeed = 0;
    }
    p->colorPos = 0;

    p->sprite.height = e->p.sizeStart;
    p->sprite.width = e->p.sizeStart;
    if ((e->p.sizeEnd > 0.0f || e->p.sizeEnd < 0.0f) && (e->p.sizeEnd > e->p.sizeStart || e->p.sizeEnd < e->p.sizeStart))
        p->sizeSpeed = hal_Rounded(((double)e->p.sizeEnd - e->p.sizeStart) / p->life);
    else
        p->sizeSpeed = 0.0f;
    if (g_LevelHasRooms) {
        p->sprite.width = (f32)((double)p->sprite.width * 4.0f);
        p->sprite.height = (f32)((double)p->sprite.height * 4.0f);
        p->sizeSpeed = (f32)((double)p->sizeSpeed * 4.0f);
    }
    if (e->p.flags & PF_TRANSLUCENT)
        p->sprite.flags |= 0x100;
    return index;
}
RE_HOOK(0x004E0230, Particle_Spawn);

static void Unlink(ParticleEmitter* e, Particle* p, u16 index)
{
    u16 next = p->next;
    if (p->prev != NO_PARTICLE) {
        g_Particles[p->prev].next = next;
        if (next != NO_PARTICLE)
            g_Particles[next].prev = p->prev;
    } else {
        e->particles = next;
        if (next != NO_PARTICLE)
            g_Particles[next].prev = NO_PARTICLE;
    }
    p->next = g_ParticleFree;
    if (g_ParticleFree != NO_PARTICLE)
        g_Particles[g_ParticleFree].prev = index;
    p->prev = NO_PARTICLE;
    g_ParticleFree = index;
}

// Ages the particles by seconds, frees the dead ones and moves the others: the forces, drag, their velocity and the
// emitter's move. Plain particles are animated and linked into sprites (if not NULL); game objects get message 4.
void __fastcall Particle_UpdateList(ParticleEmitter* e, const HalVec3* move, f32 seconds, HalSprite* P32* sprites,
                                    FxView* view)
{
    f32 drag = e->p.drag;
    const ParticleForce* P32 const* forces = e->forces;
    double gx = 0.0, gy = 0.0, gz = 0.0;
    u16 points = 0;
    for (u16 i = 0; forces[i] != NULL; i++) {
        if (!forces[i]->isPoint) {
            gx += forces[i]->accel.x;
            gy += forces[i]->accel.y;
            gz += forces[i]->accel.z;
        } else {
            points++;
        }
    }
    f32 dgx = Stored(gx * seconds), dgy = Stored(gy * seconds), dgz = Stored(gz * seconds);
    if (points == 0)
        forces = NULL;

    u16 next;
    for (u16 index = e->particles; index != NO_PARTICLE; index = next) {
        Particle* p = &g_Particles[index];
        double life = (double)p->life - seconds;
        next = p->next;
        p->life = (f32)life;
        if (!(life >= 0.0) || ((p->flags & PF_CHILD_OBJECT) && Obj_Get(p->child) == NULL)) {
            if ((p->flags & PF_CHILD_OBJECT) && Obj_Get(p->child) != NULL)
                Obj_Delete(p->child);
            Unlink(e, p, index);
            continue;
        }

        double ax = dgx, ay = dgy, az = dgz;
        if (forces != NULL) {
            for (u16 i = 0; forces[i] != NULL; i++) {
                const ParticleForce* f = forces[i];
                if (!f->isPoint)
                    continue;
                // Quirk: the distance is taken along z only.
                double dz = (double)e->p.pos.z + p->pos.z - f->pos.z;
                double d = dz * dz * 3.0f;
                if (!(d >= f->radius2)) {
                    double s = __builtin_sqrt(d);
                    double w = (1.0 - d / f->radius2) * seconds;
                    f32 wf = Stored(w);
                    double pull = w * f->strength / s;
                    if (pull > 0.0 || pull < 0.0) {
                        ax += ((double)f->pos.x - p->pos.x - e->p.pos.x) * pull;
                        ay += ((double)f->pos.y - p->pos.y - e->p.pos.y) * pull;
                        az += ((double)f->pos.z - p->pos.z - e->p.pos.z) * pull;
                    }
                    ax += (double)wf * f->accel.x;
                    ay += (double)wf * f->accel.y;
                    az += (double)wf * f->accel.z;
                }
            }
        }
        f32 vy = Stored(ay), vz = Stored(az);
        double vx = ax + p->vel.x;
        p->vel.x = (f32)vx;
        double dx = vx * seconds;
        double sum = (double)vy + p->vel.y;
        p->vel.y = (f32)sum;
        f32 dy = Stored(sum * seconds);
        sum = (double)vz + p->vel.z;
        p->vel.z = (f32)sum;
        f32 dz = Stored(sum * seconds);
        if (drag > 0.0f || drag < 0.0f) {
            dx -= dx * drag;
            dy = Stored(dy - (double)dy * drag);
            dz = Stored(dz - (double)dz * drag);
        }
        u16 flags = p->flags;
        p->pos.x = (f32)((double)p->pos.x + move->x + dx);
        p->pos.y = (f32)((double)move->y + p->pos.y + dy);
        p->pos.z = (f32)((double)dz + move->z + p->pos.z);

        if (flags & PF_CHILD_OBJECT) {
            if (Obj_Get(p->child) != NULL) {
                struct {
                    ParticleEmitter* P32 e;
                    Particle* P32 p;
                    f32 seconds;
                    FxView* P32 view;
                } params = {e, p, seconds, view};
                msg_SendToList(p->child, MSG_4, &params);
            }
            continue;
        }

        p->sprite.pos[0] = (s16)(s32)((double)p->pos.x * 256.0f);
        p->sprite.pos[1] = (s16)(s32)((double)p->pos.y * 256.0f);
        p->sprite.pos[2] = (s16)(s32)((double)p->pos.z * 256.0f);

        u16* anim = (u16*)&p->child;        // frameCount, framePos, frameSpeed, colorCount
        u16 before = anim[1];
#ifdef RE_ENHANCEMENTS
        u16 pos = (u16)(before + Frame_Count((s32)(anim[2] / FRAME_RATE), (f32)seconds * FRAME_RATE));
#else
        u16 pos = (u16)(before + (s32)((double)anim[2] * seconds));
#endif
        anim[1] = pos;
        if ((pos & 0xFF00) != (before & 0xFF00)) {
            if (pos >= anim[0]) {
                if (flags & PF_CLAMP_ANIM) {
                    anim[2] = 0;
                    anim[1] = (u16)(anim[0] - 0x100);
                } else {
                    anim[1] = (u16)(pos - anim[0]);
                }
            }
            p->sprite.material = p->frames[anim[1] >> 8];
        }
        before = p->colorPos;
#ifdef RE_ENHANCEMENTS
        pos = (u16)(before + Frame_Count((s32)(p->colorSpeed / FRAME_RATE), (f32)seconds * FRAME_RATE));
#else
        pos = (u16)(before + (s32)((double)p->colorSpeed * seconds));
#endif
        p->colorPos = pos;
        if ((pos & 0xFF00) != (before & 0xFF00)) {
            if ((s32)pos >= (s32)anim[3] - 0x100)
                p->colorPos = (u16)(anim[3] - 0x100);
            p->sprite.rgba = p->colors[p->colorPos >> 8];
        }

        double width = (double)seconds * p->sizeSpeed * 0.00390625f + p->sprite.width;
        p->sprite.width = (f32)width;
        if (!(width >= 0.0001f))
            p->sprite.width = 0.0001f;
        p->sprite.height = p->sprite.width;
        if (sprites != NULL) {
            p->sprite.next = *sprites;
            *sprites = &p->sprite;
        }
    }
}
RE_HOOK(0x004E0810, Particle_UpdateList);

// The defaults. With a frame the position and direction come from it.
void __fastcall Particle_InitParams(ParticleParams* p, const ObjFrame* frame, u32 unused)
{
    (void)unused;
    if (frame != NULL) {
        p->pos = frame->pos;
        p->dir = frame->fwd;
        hal_VecCross(&p->side, &frame->fwd, &frame->up);
    } else {
        p->dir = (HalVec3){0.0f, 0.0f, 1.0f};
        p->side = (HalVec3){1.0f, 0.0f, 0.0f};
    }
    p->vel = (HalVec3){0.0f, 0.0f, 0.0f};
    p->speedVar = 0.0f;
    p->spawnRadius = 0.0f;
    p->spreadSide = 0;
    p->spreadDir = 0;
    p->rate = 10.0f;
    p->rateVar = 0.0f;
    p->rateDecay = 0.0f;
    p->life = 2.0f;
    p->lifeVar = 0.0f;
    p->drag = 0.0f;
    p->unk_58 = 1.0f;
    p->unk_5c = 0.7f;
    p->frames = g_ParticleTex;
    p->colors = NULL;
    p->numFrames = 0;
    p->numColors = 0;
    p->sizeStart = 0.05f;
    p->sizeEnd = 0.0f;
    p->maxParticles = 0;
    p->flags = PF_TRANSLUCENT;
    p->objFlags = 0;
    p->radius = 5.0f;
}
RE_HOOK(0x004E0E40, Particle_InitParams);

// An emitter on the given object, following the player.
// Quirk: a point force is filled in but never added to it.
void __fastcall Particle_CreateTestEmitter(ObjId obj)
{
    const ObjFrame* frame = Obj_GetFrame(obj);
    if (frame == NULL)
        return;
    ParticleParams p;
    Particle_InitParams(&p, frame, 0);
    p.flags |= PF_FOLLOW;
    p.colors = (u32*)g_ParticlePal;
    p.frames = g_ParticleTex;
    p.numFrames = 6;
    p.numColors = 16;
    p.sizeStart = 0.1f;
    p.sizeEnd = 1.0f;
    p.unk_58 = 1.0f;
    p.vel.y = -1.0f;
    p.spreadDir = 360;
    ObjId emitter = Particle_CreateEmitter(&p);
    ObjId parent = g_Player;
    g_TestForce.isPoint = 1;
    g_TestForce.pos = (HalVec3){113.0f, 0.0f, 115.0f};
    g_TestForce.accel = (HalVec3){0.0f, 0.0f, 0.0f};
    g_TestForce.radius2 = 128.0f;
    g_TestForce.strength = 1.0f;
    Particle_AttachEmitter(emitter, parent, NULL, 0.0f);
}
RE_HOOK(0x004E0F60, Particle_CreateTestEmitter);
