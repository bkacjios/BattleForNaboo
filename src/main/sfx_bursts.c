// Effects: balls of quads, particle streams, debris chunks and the large explosions.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "camera/camera.h"
#include "main/fireworks.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/particle.h"
#include "main/random.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "weapons/explosions.h"

#include <string.h>

#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_ModelList        RE_GLOBAL(0x005430AC, ObjId)      // g_ObjLists[1]
#define g_ObjFreeTop       RE_GLOBAL(0x00543C68, s32)
RE_VAR(0x00559B84, u16*, g_ParticleTex);
RE_VAR(0x00559724, BurstQuads*, g_BurstQuads);
RE_VAR_DEF(0x00559724, 4, BurstQuads*, g_BurstQuads);
RE_VAR(0x0055972C, QupaTable*, g_QupaData); // the streams' first state
RE_VAR_DEF(0x0055972C, 4, QupaTable*, g_QupaData);
#define g_QupaColors       RE_ARRAY(0x00559BC4, u8)
#define g_LogoId           RE_GLOBAL(0x005598EC, u32)        // the logo being blown up, 0xffff: none

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

// The directions of a ball of quads.
void __cdecl Sfx_InitBurstQuads(void)
{
    Sfx_InitQupa();
    g_BurstQuads = gsys_malloc(sizeof(BurstQuads), 0);
    s16 (*out)[4] = g_BurstQuads->dirs;
    for (int i = 0; i < 0x100; i++, out++) {
        HalVec3 v;
        v.x = hal_Rounded((s32)(s16)(Random_Next() & 0x1FF) - 256.0);
        v.y = hal_Rounded((s32)(s16)(Random_Next() & 0x1FF) - 256.0);
        v.z = hal_Rounded((s32)(s16)(Random_Next() & 0x1FF) - 256.0);
        hal_VecNormalize(&v);
        (*out)[0] = (s16)(s32)((long double)v.x * 256.0f);
        (*out)[1] = (s16)(s32)((long double)v.y * 256.0f);
        (*out)[2] = (s16)(s32)((long double)v.z * 256.0f);
        (*out)[3] = 0;
    }
    g_BurstQuads->color[3] = 0xFF;
    g_BurstQuads->color[2] = 0xFF;
    g_BurstQuads->color[1] = 0xFF;
    g_BurstQuads->color[0] = 0xFF;
    g_BurstQuads->uv[1] = 0x7FFF;
    g_BurstQuads->uv[0] = 0x7FFF;
}
RE_HOOK(0x004D9980, Sfx_InitBurstQuads);

// The first state of the particle streams: four groups of 32, then their velocities and a wave.
void __cdecl Sfx_InitQupa(void)
{
    g_QupaData = gsys_malloc(sizeof(QupaTable), 0);
    memset(g_QupaData, 0, sizeof(QupaTable));
    for (int g = 0; g < 4; g++) {
        for (int i = 0; i < 32; i++) {
            s16* at = g_QupaData->groups[g].particles[i];
            s32 r = (s16)Random_Next() - 0x3FFF;
            at[0] = (s16)(s32)((long double)r * 6.1035156e-05f * 256.0f);
            r = (s16)(Random_Next() & 0xFF);
            at[1] = (s16)(s32)((long double)r * -6.1035156e-05f * 256.0f);
            r = (s16)Random_Next();
            at[2] = (s16)(s32)((long double)r * -0.00061035156f * 256.0f);
            long double life = 4096.0f / ((long double)Random_Float() * 1.7f + 0.5f);
            if (life < 1.0f)
                life = 1.0f;
            else if (life > 32767.0f)
                life = 32767.0f;
            s16* age = g_QupaData->ages[g][i];
            age[1] = (s16)(s32)life;
            s32 phase = (s32)(Random_Next() & 0xFF);
            age[0] = (s16)phase;
        }
    }
    s16 (*out)[4] = g_QupaData->velocities;
    f32 last = 0.0f;
    for (int i = 1; i <= 32; i++, out++) {
        (*out)[0] = 0;
        long double s = __builtin_sinl((long double)i * 0.09817477315664291);
        (*out)[1] = (s16)(s32)((s - last) * -4096.0f);
        last = hal_Rounded(s);
        (*out)[2] = 0;
    }
    out = g_QupaData->extra;
    for (int i = 0; i < 32; i++, out++) {
        (*out)[0] = (s16)(s32)(((long double)Random_Float() - 0.5f) * 0.4f * 256.0f);
        (*out)[1] = 0;
        (*out)[2] = 0;
    }
    g_QupaData->uv[0] = 0x147;
    g_QupaData->uv[1] = 0x147;
}
RE_HOOK(0x004D9B00, Sfx_InitQupa);

// ---- balls of quads ----

static u32 SpawnSphere(BurstSphereParams* p, f32 seconds, f32 radius, f32 startSize, f32 endSize, const u8* color,
                       u32 room, f32 gravity)
{
    p->color = color;
    p->radius = radius;
    p->startSize = startSize;
    p->endSize = endSize;
    p->seconds = seconds;
    p->room = (u16)room;
    p->gravity = gravity;
    if (gravity < 0.0f)
        p->gravity = hal_Rounded((long double)radius * 0.1f * 15.0f);
    p->count = 0x100;
    s32 count = (0x1F - (s32)((long double)radius * -16.0f)) & ~0x1F;
#ifndef RE_FIXES      // the ball has 0x100 quads: a larger one draws what is behind them
    if (count >= 0x100)
        p->count = (u16)count;
#else
    (void)count;
#endif
    return Obj_Create((void*)(uintptr_t)RE_CODE(0x004D9F00), p, 4, 10);
}

// seconds: how long it lasts. gravity below 0: by the radius.
u32 __fastcall Sfx_SpawnBurstSphere(const HalVec3* pos, const u8* color, f32 seconds, f32 radius, f32 startSize,
                                    f32 endSize, u32 room, f32 gravity)
{
    BurstSphereParams p;
    p.body.frame.pos = *pos;
    p.body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
    p.body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    p.body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    return SpawnSphere(&p, seconds, radius, startSize, endSize, color, room, gravity);
}
RE_HOOK(0x004D9DA0, Sfx_SpawnBurstSphere);

u32 __fastcall Sfx_SpawnBurstSphereBody(const ObjBody* body, const u8* color, f32 seconds, f32 radius, f32 startSize,
                                        f32 endSize, u32 room, f32 gravity)
{
    BurstSphereParams p;
    p.body = *body;
    return SpawnSphere(&p, seconds, radius, startSize, endSize, color, room, gravity);
}
RE_HOOK(0x004DA270, Sfx_SpawnBurstSphereBody);

// The parts every one-primitive effect sets up.
static void InitLink(FxLink* link, void* prim)
{
    link->data = &link->object;
    link->obj.flags = FXOBJ_POINTS;
    link->object = &link->obj;
    link->obj.prims = prim;
}

s32 __fastcall Sfx_BurstSphereHandler(GameObj* obj, s32 msg, void* data)
{
    BurstSphereFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const BurstSphereParams* p = data;
        fx = gsys_malloc(sizeof(BurstSphereFx), 0);
        obj->mem = fx;
        memset(fx, 0, sizeof(*fx));
        InitLink(&fx->link, &fx->prim);
        fx->prim.flags = 0;
        fx->link.obj.verts = g_BurstQuads->dirs;
        fx->prim.size = p->count;
        fx->prim.numColours = 1;
        fx->prim.numSizes = 1;
        fx->prim.material = g_ParticleTex[15];
        fx->prim.colours = (const u8 (*)[4])&g_BurstQuads->color;
        fx->prim.sizes = (const u16 (*)[2])&g_BurstQuads->uv;
        fx->radius = p->radius;
        fx->body = p->body;
        fx->flags = 0;
        fx->time = 0.0f;
        fx->rate = hal_Rounded(1.0f / (long double)p->seconds);
        fx->cull = fx->radius;
        fx->startSize = p->startSize;
        fx->grow = hal_Rounded((long double)p->endSize - p->startSize);
        fx->gravity = p->gravity;
        if (p->color == NULL)
            fx->flags = 0x10;
        else
            *(u32*)fx->prim.rgba = *(const u32*)p->color;
        fx->prim.maxWidth = 3.5f;
        fx->prim.maxHeight = 4.6666669f;
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_UPDATE: {
        const f32* dt = data;
        long double t = (long double)fx->rate * *dt + fx->time;
        fx->time = hal_Rounded(t);
        if (t >= 1.0f) {
            Obj_Delete(obj->id);
            break;
        }
        HalVec3* pos = &fx->body.frame.pos;
        pos->x = hal_Rounded((long double)*dt * fx->body.vel.x + pos->x);
        pos->y = hal_Rounded((long double)*dt * fx->body.vel.y + pos->y);
        pos->z = hal_Rounded((long double)*dt * fx->body.vel.z + pos->z);
        fx->body.vel.y = hal_Rounded((long double)fx->gravity * *dt + fx->body.vel.y);
        break;
    }
    case MSG_DRAW: {
        FxView* view = data;
        long double s = __builtin_sinl((long double)fx->time * 1.5707963705062866);
        f32 wave = hal_Rounded(s);
        f32 size = hal_Rounded(s * fx->radius);
        HalVec3 scale = {size, size, size};
        if (!Model_SphereVisibleViews((ModelView*)view, &fx->body.frame.pos, hal_Rounded((long double)wave * fx->cull)))
            break;
        Frame_ToMatrixScaled(&fx->link.matrix, &fx->body.frame, &scale);
        fx->link.next = view->instances;
        view->instances = &fx->link;
        if (fx->flags & 0x10) {
            const u32* ramp = (const u32*)RE_ADDR(0x00559EC4);
            *(u32*)fx->prim.rgba = ramp[-(s32)((long double)fx->time * -64.0f)];
        }
        long double grown = (long double)wave * fx->grow + fx->startSize;
        fx->prim.height = hal_Rounded(grown);
        fx->prim.width = hal_Rounded(grown);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D9F00, Sfx_BurstSphereHandler);

// ---- particle streams ----

static void QupaCreate(GameObj* obj, const void* data)
{
    const QupaDef* const* param = data;
    QupaFx* fx = gsys_malloc(sizeof(QupaFx), 0);
    obj->mem = fx;
    obj->frame = &fx->body.frame;
    memset(fx, 0, sizeof(*fx));
    InitLink(&fx->link, &fx->prim);
    HalHeightmap* prim = &fx->prim;
    const QupaDef* def = *param;
    prim->flags = HALHM_CELLS | HALHM_MOVE | HALHM_COLOUR_BY_AGE | HALHM_A_BY_AGE | HALHM_B_BY_POINT;
    prim->material = g_ParticleTex[14];
#ifdef RE_FIXES
    const u8 groups = (u8)def->groups > 4 ? 4 : (u8)def->groups;
    prim->size = (u16)(groups << 5);
#else
    prim->size = (u16)(def->groups << 5);
#endif
    memcpy(&prim->width, &def->pointSize, 4);
    memcpy(&prim->height, &def->pointSize, 4);
    memcpy(prim->rgba, def->color, 4);
    prim->colours = (const u8 (*)[4])g_QupaColors;
    prim->sizes = (const u16 (*)[2])&g_QupaData->uv;
    prim->numColours = 0x40;
    prim->numSizes = 1;
    prim->maxHeight = def->size;
    prim->cells = (HalHeightCell*)fx->groups;
    prim->maxWidth = hal_Rounded((long double)def->size * 1.3333334f);
    prim->velocity[0] = (s16)(s32)((long double)def->accel.x * 256.0f);
    prim->velocity[1] = (s16)(s32)((long double)def->accel.y * 256.0f);
    prim->velocity[2] = (s16)(s32)((long double)def->accel.z * 256.0f);
#ifdef RE_FIXES
    fx->count = groups;
#else
    fx->count = (u8)def->groups;
#endif
    fx->scale.x = def->scaleX;
    fx->scale.z = def->scaleZ;
    fx->scale.y = def->scaleY;
    fx->rate = def->rate;
    // Quirk: no limit on the groups; there is room for four.
    hal_MemCopy(fx->groups, g_QupaData->groups, fx->count * sizeof(QupaGroup));
    hal_MemCopy(fx->ages, g_QupaData->ages, (u32)fx->count << 8);
    for (s32 i = 0; i < fx->count; i++) {
        QupaGroup* g = &fx->groups[i];
        g->alive = 0xFFFFFFFF;
        g->velocities = g_QupaData->velocities;
        g->extra = g_QupaData->extra;
        g->ages = fx->ages[i];
        if (i < fx->count - 1)
            g->next = g + 1;
    }
    fx->body = *def->body;
    fx->owner = def->owner;
    if (fx->owner != 0xFFFF) {
        HalMatrix frame, inverse;
        Frame_ToMatrix(&frame, Obj_GetFrame(fx->owner), 1.0f);
        hal_MtxInverse(&inverse, &frame);
        hal_MtxTransformPoint(&inverse, &fx->body.frame.pos, &fx->localPos);
        hal_MtxRotateVector(&inverse, &fx->body.frame.fwd, &fx->localFwd);
        hal_MtxRotateVector(&inverse, &fx->body.frame.up, &fx->localUp);
    }
    fx->unk_994 = 10.0f;
    fx->age = 0;
    List_Insert(g_FadingList, obj);
}

// Up to four groups of particles that the renderer moves; the effect ends three updates after the last one died.
s32 __fastcall Sfx_QupaHandler(GameObj* obj, s32 msg, void* data)
{
    QupaFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        QupaCreate(obj, data);
        break;
    case MSG_UPDATE: {
        u32 alive = 0;
        for (s32 i = 0; i < fx->count; i++)
            alive |= fx->groups[i].alive;
        if (alive != 0 && fx->age == 0) {
            if (fx->owner != 0xFFFF) {
                const ObjBody* owner = (const ObjBody*)Obj_GetFrame(fx->owner);
                if (owner == NULL) {
                    fx->age = 1;
                } else {
                    HalMatrix m;
                    Frame_ToMatrix(&m, &owner->frame, 1.0f);
                    hal_MtxTransformPoint(&m, &fx->localPos, &fx->body.frame.pos);
                    hal_MtxRotateVector(&m, &fx->localFwd, &fx->body.frame.fwd);
                    hal_MtxRotateVector(&m, &fx->localUp, &fx->body.frame.up);
                    fx->body.vel = owner->vel;
                }
            }
        } else if (fx->age++ == 3) {
            Obj_Delete(obj->id);
            break;
        }
        fx->prim.frameTime = hal_Rounded((long double)fx->rate * *(const f32*)data);
        break;
    }
    case MSG_DRAW:
        if (fx->age == 0) {
            FxView* view = data;
            Frame_ToMatrixScaled(&fx->link.matrix, &fx->body.frame, &fx->scale);
            fx->link.next = view->instances;
            view->instances = &fx->link;
        }
        break;
    }
    return 1;
}
RE_HOOK(0x004DA3A0, Sfx_QupaHandler);

// ---- clusters ----

// Several explosions about a point.
void __fastcall Sfx_SpawnExplosionCluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 size, f32 size2)
{
    if (!(g_ObjFreeTop > max + 10))
        return;
    s32 count = min;
    if (max - min > 0)
        count = (s16)Random_Next() % (max - min) + min;
    f32 span = hal_Rounded((long double)size2 - size);
    for (s32 i = 0; i < count; i++) {
        HalVec3 v;
        Sfx_RandomUnitVector(&v);
        long double d = ((long double)Random_Float() - 0.5f) * radius;
        d += d;
        v.x = hal_Rounded(v.x * d + pos->x);
        v.y = hal_Rounded(v.y * d + pos->y);
        v.z = hal_Rounded(v.z * d + pos->z);
        f32 a = hal_Rounded((long double)Random_Float() * 0.2f);
        f32 s = hal_Rounded((long double)Random_Float() * span + size);
        Explosion_Spawn(&v, i == 0, s, *(const u32*)&a, 0xFFFFFFFF);
    }
}
RE_HOOK(0x004DA8E0, Sfx_SpawnExplosionCluster);

// Several pieces of debris flying down and away from a point. The ranges are from low to low + range.
void __fastcall Sfx_SpawnDebrisCluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 rateLow, f32 rateRange,
                                       f32 sizeLow, f32 sizeRange, f32 lifeLow, f32 lifeRange, f32 speedLow,
                                       f32 speedRange, s32 base, s32 range, u32 room)
{
    if (!(g_ObjFreeTop > max * 2 + 10))
        return;
    s32 count = min;
    if (max - min != 0)
        count += (s16)Random_Next() % (max - min);
    for (; count > 0; count--) {
        HalVec3 at, velocity;
        f32 offset = hal_Rounded((long double)Random_Float() * radius);
        Sfx_RandomDownDirFrom(&at, &velocity, offset, range, base, 0, 0);
        at.x = hal_Rounded((long double)at.x + pos->x);
        at.y = hal_Rounded((long double)at.y + pos->y);
        at.z = hal_Rounded((long double)at.z + pos->z);
        long double speed = (long double)Random_Float() * speedRange + speedLow;
        velocity.x = hal_Rounded(velocity.x * speed);
        velocity.y = hal_Rounded(velocity.y * speed);
        velocity.z = hal_Rounded(velocity.z * speed);
        f32 life = hal_Rounded((long double)Random_Float() * lifeRange + lifeLow);
        f32 size = hal_Rounded((long double)Random_Float() * sizeRange + sizeLow);
        f32 rate = hal_Rounded((long double)Random_Float() * rateRange + rateLow);
        Sfx_SpawnDebris(&at, &velocity, rate, size, life, (u16)room);
    }
}
RE_HOOK(0x004DAA00, Sfx_SpawnDebrisCluster);

// ---- the script's explosions ----

static LoopSound Loud(u16 fxId)
{
    LoopSound s = {fxId, 0x7F, 0x50, 100000.0f, 0.0f};
    return s;
}

static void SparkShower(const HalVec3* pos)
{
    g_LogoId = 0xFFFF;
    for (int i = 0; i < 60; i++) {
        HalVec3 v;
        Sfx_RandomUnitVector(&v);
        long double speed = (long double)Random_Float() * 60.0f + 20.0f;
        v.x = hal_Rounded(v.x * speed);
        v.y = hal_Rounded(v.y * speed);
        v.z = hal_Rounded(v.z * speed);
        f32 size = hal_Rounded((long double)Random_Float() * 10.0f + 5.0f);
        f32 one = 1.0f;
        Sfx_SpawnChunk(pos, &v, 0, *(const u32*)&size, *(const u32*)&one);
        LoopSound s = Loud(7);
        Sound_Add3d(pos, &s);
        s.fxId = 3;
        Sound_Add3d(pos, &s);
    }
}

static void Blast(const HalVec3* pos)
{
    const Camera* camera = Camera_Get(0);
    for (int i = 0; i < 2; i++) {
        s32 turn = (s16)Random_Next() % 20;
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &camera->body.frame.fwd, hal_Rounded(turn * 18));
        HalVec3 d;
        hal_QuatRotateVector(&q, &camera->body.frame.up, &d);
        long double distance = (long double)Random_Float() * 5.0f + 6.0f;
        HalVec3 p;
        p.x = hal_Rounded(d.x * distance + pos->x);
        p.y = hal_Rounded(d.y * distance + pos->y);
        p.z = hal_Rounded(d.z * distance + pos->z);
        HalVec3 up;
        Sfx_RandomUnitVector(&up);
        f32 duration = hal_Rounded((long double)Random_Float() * 0.2f + 1.0f);
        f32 height = hal_Rounded(((long double)Random_Float() - 0.5f) * 0.1f + 1.0f);
        long double e = (long double)Random_Float();
        f32 end = hal_Rounded(e + e + 20.0f);
        f32 start = hal_Rounded(((long double)Random_Float() - 0.5f) * 8.0f + 12.0f);
        Sfx_SpawnExplosionFlash(0x8002, &p, &up, NULL, start, end, height, duration);
    }
    LoopSound s = Loud(6);
    Sound_Add3d(pos, &s);
    s.fxId = 0x12;
    Sound_Add3d(pos, &s);
    Sfx_SpawnExplosionCluster(pos, 6, 32.0f, 6, 0.3f, 0.4f);
    Explosion_Spawn(pos, 0, 1.0f, 0, 0xFFFFFFFF);
    ObjBody body;
    body.frame.pos = *pos;
    body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
    body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    HalVec3 scale = {40.0f, 40.0f, 40.0f};
    // Quirk: the third value is a pointer into the stack that the handler does not read.
    Fireworks_SpawnBurst(&body, &scale, 0x3F800000, NULL, 0x41000000, (const u32*)RE_ADDR(0x00559EC4));
}

static void Timed(u32 kind, const HalVec3* pos, f32 delay, const HalVec3* up)
{
    Sfx_SpawnTimed(kind, pos, *(const u32*)&delay, up, NULL, NULL);
}

// The stages of the largest explosion, about the camera's direction.
static void GreatExplosion(const HalVec3* pos)
{
    const Camera* camera = Camera_Get(0);
    const HalVec3* eye = &camera->body.frame.pos;
    const HalVec3* fwd = &camera->body.frame.fwd;
    const HalVec3* up = &camera->body.frame.up;
    HalVec3 p;
    p.x = hal_Rounded((long double)fwd->x * 20.0f + eye->x);
    p.y = hal_Rounded((long double)fwd->y * 20.0f + eye->y);
    p.z = hal_Rounded((long double)fwd->z * 20.0f + eye->z);
    Timed(0, &p, 0.6f, NULL);
    HalVec3 side, tilted;
    hal_VecCross(&side, up, fwd);
    HalQuat q;
    hal_QuatFromAxisAngle(&q, &side, 10.0f);
    hal_QuatRotateVector(&q, up, &tilted);
    hal_VecNormalize(&tilted);
    p.x = hal_Rounded(pos->x - (long double)up->x * 30.0f);
    p.y = hal_Rounded(pos->y - (long double)up->y * 30.0f);
    p.z = hal_Rounded(pos->z - (long double)up->z * 30.0f);
    Timed(1, &p, 0.62f, &tilted);
    Timed(2, pos, 1.0f, NULL);
    Timed(7, &p, 1.55f, NULL);
    Timed(3, &p, 1.2f, &tilted);
    Timed(4, &p, 1.4f, &tilted);
    Timed(5, &p, 1.7f, &tilted);
    Timed(6, &p, 2.1f, &tilted);
}

// Blows up the first object with the logo's model.
static void LogoExplosion(void)
{
    u32 next;
    for (ObjId id = List_First(g_ModelList, &next); id != 0xFFFF; id = List_Next(&next)) {
        GameObj* obj = Obj_Get(id);
        if (obj == NULL || obj->inst == NULL)
            continue;
        if (strcmp(((const ModelInst*)obj->inst)->def->name, (const char*)RE_ADDR(0x00532B00)) != 0)
            continue;
        g_LogoId = id;
        HalVec3 c, half;
        Sfx_GetObjectExtents(id, &half, &c);
        c.x = hal_Rounded((long double)c.x * 10.0f);
        c.y = hal_Rounded((long double)c.y * 10.0f);
        c.z = hal_Rounded((long double)c.z * 10.0f);
        const ObjFrame* f = obj->frame;
        c.x = hal_Rounded((long double)c.x + f->pos.x);
        c.y = hal_Rounded((long double)c.y + f->pos.y);
        c.z = hal_Rounded((long double)c.z + f->pos.z);
        c.x = hal_Rounded(c.x - (long double)half.z * f->fwd.x);
        c.y = hal_Rounded(c.y - (long double)half.z * f->fwd.y);
        c.z = hal_Rounded(c.z - (long double)half.z * f->fwd.z);
        HalVec3 side;
        hal_VecCross(&side, &f->up, &f->fwd);
        for (int i = 0; i < 40; i++) {
            long double r = (long double)Random_Float() - 0.5f;
            r *= (long double)half.x * 0.5f;
            f32 u = hal_Rounded(r + r);
            long double w = (long double)Random_Float() - 0.5f;
            w *= (long double)half.y * 0.5f;
            long double v = w + w;
            f = obj->frame;
            HalVec3 p;
            p.x = hal_Rounded(v * f->up.x + (long double)side.x * u + c.x);
            p.y = hal_Rounded(v * f->up.y + (long double)side.y * u + c.y);
            p.z = hal_Rounded(v * f->up.z + (long double)side.z * u + c.z);
            f32 a = hal_Rounded((long double)Random_Float() * 0.5f);
            f32 size = hal_Rounded((long double)Random_Float() * 0.3f + 0.9f);
            Explosion_Spawn(&p, 0, size, *(const u32*)&a, 0xFFFFFFFF);
        }
        LoopSound s = Loud(3);
        Sound_Add3d(&c, &s);
        Sfx_SpawnTimed(8, &c, 0, &half, &side, (const ObjBody*)obj->frame);
        break;
    }
}

// The effects the mission scripts ask for.
void __fastcall Sfx_ScriptExplosion(u32 which, const HalVec3* pos)
{
    switch (which) {
    case 0: SparkShower(pos); break;
    case 1: Blast(pos); break;
    case 2: GreatExplosion(pos); break;
    case 3: LogoExplosion(); break;
    }
}
RE_HOOK(0x004DAD10, Sfx_ScriptExplosion);

// ---- debris with a model ----

static void ChunkCreate(GameObj* obj, const ChunkParams* p)
{
    ChunkFx* fx = obj->mem;
    fx->body.frame.pos = *p->pos;
    fx->body.vel = *p->vel;
    fx->body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
    fx->spin = hal_Rounded(hal_VecNormalize(&fx->body.frame.fwd) * 360.0f);
    obj->frame = &fx->body.frame;
    fx->body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    fx->axis.y = 0.0f;
    fx->axis.x = -fx->body.vel.z;
    fx->axis.z = fx->body.vel.x;
    if (!(fx->axis.x > 0.0f || fx->axis.x < 0.0f) && !(fx->axis.z > 0.0f || fx->axis.z < 0.0f))
        fx->axis.x = 1.0f;
    hal_VecNormalize(&fx->axis);
    fx->gravity = 20.0f;
    fx->drag = 0.0f;
    fx->bounce = 0.5f;
    fx->life = 2.0f;
    fx->sinceBounce = 0.0f;
    fx->size = hal_Rounded((long double)p->size * 0.33333334f);
    char name[20];
    strcpy(name, (const char*)RE_ADDR(0x00532B10));    // "sw_crap_X"
    name[8] = (char)('1' + (s16)Random_Next() % 7);
    ModelInst* inst = Model_CreateInst(name, NULL);
    fx->inst = inst;
#ifdef RE_FIXES
    if (inst != NULL) {
        inst->room = p->room;
        fx->size = hal_Rounded((long double)inst->def->scale * fx->size);
    }
#else
    inst->room = p->room;
    // Quirk: no test for a missing model.
    fx->size = hal_Rounded((long double)inst->def->scale * fx->size);
#endif
    List_Insert(g_FadingList, obj);
}

s32 __fastcall Sfx_ChunkHandler(GameObj* obj, s32 msg, void* data)
{
    ChunkFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        ChunkCreate(obj, data);
        break;
    case MSG_DESTROY:
        if (fx->inst != NULL)
            Model_FreeInst(fx->inst);
        break;
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        if (!(fx->life < 0.0f)) {
            long double life = (long double)fx->life - dt;
            fx->life = hal_Rounded(life);
            if (life < 0.0f) {
                Obj_Delete(obj->id);
                break;
            }
        }
        long double size = (long double)fx->size - ((long double)dt + dt);
        fx->size = hal_Rounded(size);
        if (size < 0.1f)
            fx->size = 0.1f;
        HalVec3* pos = &fx->body.frame.pos;
        HalVec3* vel = &fx->body.vel;
        pos->x = hal_Rounded((long double)dt * vel->x + pos->x);
        pos->y = hal_Rounded((long double)dt * vel->y + pos->y);
        pos->z = hal_Rounded((long double)dt * vel->z + pos->z);
        long double vy = (long double)dt * fx->gravity + vel->y;
        vel->x = hal_Rounded(vel->x - (long double)dt * fx->drag * vel->x);
        vel->y = hal_Rounded(vy - vy * fx->drag * dt);
        vel->z = hal_Rounded(vel->z - (long double)vel->z * fx->drag * dt);
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &fx->axis, hal_Rounded((long double)dt * fx->spin));
        Frame_RotateQuat(&fx->body.frame, &q, 0);
        Frame_Orthonormalize(&fx->body.frame);
        break;
    }
    case MSG_DRAW: {
        ModelInst* inst = fx->inst;
        if (inst != NULL) {
            Frame_ToMatrix(&inst->nodes[0].draw.local, &fx->body.frame, fx->size);
            Model_Draw((ModelView*)data, inst, &fx->body.frame.pos, 1.0f, 3);
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004DB630, Sfx_ChunkHandler);

// ---- steps of the large explosions ----

static void Flash(u32 type, const TimedFx* fx, const HalVec3* up, const u8* color, f32 start, f32 end, f32 height,
                  f32 duration)
{
    Sfx_SpawnExplosionFlash(type, &fx->pos, up, color, start, end, height, duration);
}

// Six rings about the camera's direction, round the logo.
static void Rings(const TimedFx* fx)
{
    const Camera* camera = Camera_Get(0);
    const HalVec3* fwd = &camera->body.frame.fwd;
    ObjBody body;
    body.frame.pos = fx->pos;
    body.frame.up = camera->body.frame.up;
    HalVec3 side;
    hal_VecCross(&side, &camera->body.frame.up, fwd);
    body.frame.fwd = side;
    body.vel = (HalVec3){hal_Rounded((long double)side.x * -200.0f), 0.0f, hal_Rounded((long double)side.z * -200.0f)};
    HalVec3 accel = {hal_Rounded((long double)side.x * -100.0f), 0.0f, hal_Rounded((long double)side.z * -100.0f)};
    Frame_Orthonormalize(&body.frame);
    HalVec3 scale = {100.0f, 80.0f, 100.0f};
    Sfx_SpawnRing(&body, &scale, 1.0f, &accel, 3.0f, NULL, 0xFFFF);
    HalQuat q;
    hal_QuatFromAxisAngle(&q, fwd, 60.0f);
    for (int i = 0; i < 5; i++) {
        hal_QuatRotateVector(&q, &accel, &accel);
        Frame_RotateQuat(&body.frame, &q, 1);
        Sfx_SpawnRing(&body, &scale, 1.0f, &accel, 3.0f, NULL, 0xFFFF);
    }
}

// The logo's rings, one every 0.2 seconds for three. 1: it goes on.
static u8 LogoRings(TimedFx* fx, const f32* dt)
{
    if (fx->age < 0.0f) {
        fx->wait = 0.0f;
        fx->age = 0.0f;
    }
    long double age = (long double)fx->age + *dt;
    fx->age = hal_Rounded(age);
    if (!(age < 3.0f))
        return 0;
    long double wait = (long double)fx->wait - *dt;
    fx->wait = hal_Rounded(wait);
    if (wait > 0.0f)
        return 1;
    fx->wait = hal_Rounded(wait + 0.2f);
    long double u0 = (long double)Random_Float() - 0.5f;
    u0 *= (long double)fx->up.x * 0.4f;
    f32 u = hal_Rounded(u0 + u0);
    long double v = (long double)Random_Float() - 0.5f;
    v *= (long double)fx->up.y * 0.4f;
    v += v;
    ObjBody body = fx->body;
    HalVec3 p;
    p.x = hal_Rounded(v * fx->body.frame.up.x + (long double)u * fx->side.x + fx->pos.x);
    p.y = hal_Rounded(v * fx->body.frame.up.y + (long double)u * fx->side.y + fx->pos.y);
    p.z = hal_Rounded(v * fx->body.frame.up.z + (long double)u * fx->side.z + fx->pos.z);
    body.frame.pos = p;
    HalVec3 scale = {100.0f, 100.0f, 100.0f};
    HalVec3 accel = {0.0f, 0.0f, 0.0f};
    Sfx_SpawnRing(&body, &scale, 2.0f, &accel, 5.0f, NULL, 0xFFFF);
    LoopSound s = Loud(6);
    s.maxVol = (u8)(0x7F - (u8)(s32)((long double)fx->age * 9.0f));
    Sound_Add3d(&p, &s);
    return 1;
}

s32 __fastcall Sfx_TimedHandler(GameObj* obj, s32 msg, void* data)
{
    TimedFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const TimedParams* p = data;
        fx->delay = p->delay;
        fx->kind = p->kind;
        if (p->pos != NULL)
            fx->pos = *p->pos;
        if (p->up != NULL)
            fx->up = *p->up;
        if (p->side != NULL)
            fx->side = *p->side;
        if (p->body != NULL)
            fx->body = *p->body;
        fx->age = -1.0f;
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_UPDATE: {
        const f32* dt = data;
        long double delay = (long double)fx->delay - *dt;
        fx->delay = hal_Rounded(delay);
        if (delay > 0.0f)
            break;
        switch (fx->kind) {
        case 0:
            Sfx_SpawnSprite(&fx->pos, 0xFFFF, 5.0f, 38.0f, 4.0f / 3.0f, 0.1f, 0.15f, 0.0f, 0.85f, 0.3f);
            break;
        case 1:
            Flash(1, fx, &fx->up, NULL, 200.0f, 1000.0f, 0.8f, 0.4f);
            break;
        case 2: {
            u8 color[4] = {0xD2, 0, 0, 0xC8};
            Flash(1, fx, NULL, color, 40.0f, 180.0f, 5.5f, 0.6f);
            Flash(1, fx, NULL, color, 100.0f, 200.0f, 5.7f, 0.5f);
            break;
        }
        case 3:
            Flash(0, fx, &fx->up, NULL, 200.0f, 900.0f, 1.0f, 0.4f);
            break;
        case 4: {
            u8 color[4] = {0xFF, 0xF0, 0xE6, 0xF0};
            Flash(0, fx, &fx->up, color, 180.0f, 750.0f, 1.0f, 0.5f);
            break;
        }
        case 5: {
            u8 color[4] = {0xE6, 0xD2, 0xD7, 0xDC};
            Flash(0, fx, &fx->up, color, 160.0f, 500.0f, 1.0f, 0.8f);
            break;
        }
        case 6: {
            u8 color[4] = {0xC8, 0xA0, 0xA0, 0xC8};
            Flash(0, fx, &fx->up, color, 100.0f, 300.0f, 1.0f, 1.1f);
            break;
        }
        case 7:
            if (g_LogoId != 0xFFFF)
                Rings(fx);
            break;
        case 8:
            if (LogoRings(fx, dt))
                return 1;
            break;
        }
        Obj_Delete(obj->id);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004DBA10, Sfx_TimedHandler);
