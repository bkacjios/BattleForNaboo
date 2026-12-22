// The effect objects: expanding shock waves and flashes, sprites, smoke, dust and water.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/random.h"
#include "main/sfx.h"
#include "main/sfx_local.h"

#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_ShockModels      RE_ARRAY(0x005587AC, void*)       // [4]
#define g_ShockFrames      RE_ARRAY(0x005587BC, void*)       // [20] materials of model 2
#define g_ShockSizes       RE_ARRAY(0x00532560, f32)         // by type
#define g_SmokeFrames      RE_ARRAY(0x0054CE04, u16)         // [8] materials
#define g_WaterLoaded      RE_GLOBAL(0x00559728, u8)
#define g_DustForce        RE_GLOBAL(0x00559870, ParticleForce)
#define g_Gravity          RE_GLOBAL(0x005423F0, f32)
#define g_ParticleTex      RE_GLOBAL(0x00559B84, u16*)
#define g_ParticlePal      RE_GLOBAL(0x00559B88, u32*)
#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00431F20, void, __fastcall, Model_InitInstance, (void* model, FxInst* inst));
RE_FUNC(0x00432B40, s32, __fastcall, View_AddObject, (FxView* view, const HalVec3* pos, f32 radius));
RE_FUNC(0x00432D10, void, __fastcall, Model_Draw,
        (FxView* view, FxInst* inst, const HalVec3* pos, f32 radius, u32 flags));
RE_FUNC(0x00459810, void, __fastcall, Model_SetColor, (FxInst* inst, const u8* color));
RE_FUNC(0x0044C840, const ObjFrame*, __fastcall, Camera_Frame, (u32 camera));

// A value as the original stores it before reading it again.
static f32 Stored(double value)
{
    volatile f32 f = (f32)value;
    return f;
}

// ---- shock waves and flashes ----

s32 __fastcall Sfx_ShockwaveHandler(GameObj* obj, s32 msg, void* data)
{
    ShockwaveFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const ShockwaveParams* p = data;
        fx->transform = *p->transform;
        obj->frame = &fx->transform.frame;
        fx->type = p->type;
        Model_InitInstance(g_ShockModels[(u8)fx->type], &fx->inst);
        fx->inst.obj.flags = (fx->inst.obj.flags & 0xF93FFFFF) | 0x09100000;
        u8 type = (u8)fx->type;
        fx->startSize = (f32)((double)g_ShockSizes[type] * p->startSize);
        fx->grow = (f32)(((double)p->endSize - p->startSize) * g_ShockSizes[type]);
        fx->life = 1.0f;
        fx->spin = 640.0f;
        fx->angle = 0.0f;
        fx->rate = (f32)(1.0 / p->duration);
        if (p->color == NULL) {
            fx->color[0] = 0xFF;
            fx->color[1] = 0xFF;
            fx->color[2] = 0xFF;
        } else {
            *(u32*)fx->color = *(const u32*)p->color;
        }
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_UPDATE: {
        double dt = *(const f32*)data;
        double life = fx->life - dt * fx->rate;
        fx->life = (f32)life;
        if (!(life > 0.0))
            Obj_Delete(obj->id);
        else
            fx->angle = (f32)(dt * fx->spin + fx->angle);
        break;
    }
    case MSG_4: {
        FxView* view = data;
        fx->color[3] = (u8)(s32)((double)fx->life * 255.0f);
        Model_SetColor(&fx->inst, fx->color);
        if ((u8)fx->type == 2) {
            s32 i = (s32)((1.0 - fx->life) * 20.0f);
            if (i >= 20)
                i = 19;
            *(void**)&fx->inst.obj.renderFlags = g_ShockFrames[i];
        }
        double size;
        if (!(fx->type & 0x8000)) {
            size = __builtin_sin((1.0 - fx->life) * (double)1.5707963705062866f) * fx->grow + fx->startSize;
        } else {
            double s = __builtin_sin((1.0 - fx->life) * (double)3.1415927410125732f);
            if (fx->life > 0.5f)
                size = s * fx->grow + fx->startSize;
            else
                size = s * ((double)fx->grow + fx->startSize);
        }
        f32 s = Stored(size);
        HalVec3 scale = {(f32)((double)s * fx->transform.scale.x), (f32)((double)s * fx->transform.scale.y),
                         (f32)((double)s * fx->transform.scale.z)};
        Frame_ToMatrixScaled(&fx->inst.matrix, &fx->transform.frame, &scale);
        HalMatrix turn;
        hal_MtxSetRotY(&turn, fx->angle);
        hal_MtxMul(&fx->inst.matrix, &turn, &fx->inst.matrix);
        Model_Draw(view, &fx->inst, &fx->transform.frame.pos, (f32)((double)s + s), 3);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D2E20, Sfx_ShockwaveHandler);

// An up direction and a forward direction across it for a transform at pos.
static void UpTransform(SfxTransform* t, const HalVec3* pos, const HalVec3* up)
{
    t->frame.pos = *pos;
    if (up != NULL)
        t->frame.up = *up;
    else
        t->frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    const HalVec3* u = &t->frame.up;
    t->frame.fwd = (HalVec3){u->y, u->z, u->x};
    if (u->y > 0.0f || u->y < 0.0f)
        t->frame.fwd.x = -u->y;
    else if (u->z > 0.0f || u->z < 0.0f)
        t->frame.fwd.y = -u->z;
    else if (u->x > 0.0f || u->x < 0.0f)
        t->frame.fwd.z = -u->x;
    else
        t->frame.fwd.x = 1.0f;
}

u32 __fastcall Sfx_SpawnExplosionFlash(u32 type, const HalVec3* pos, const HalVec3* up, const u8* color, f32 start,
                                       f32 end, f32 height, f32 duration)
{
    SfxTransform t;
    UpTransform(&t, pos, up);
    t.scale = (HalVec3){1.0f, height, 1.0f};
    Frame_OrthonormalizeUp(&t.frame);
    return Sfx_SpawnShockwave(type, &t, color, start, end, duration);
}
RE_HOOK(0x004D31B0, Sfx_SpawnExplosionFlash);

u32 __fastcall Sfx_SpawnFlash(const HalVec3* pos, const HalVec3* up, const u8* color, f32 start, f32 end, f32 duration)
{
    SfxTransform t;
    UpTransform(&t, pos, up);
    t.scale = (HalVec3){1.0f, 1.0f, 1.0f};
    Frame_OrthonormalizeUp(&t.frame);
    return Sfx_SpawnShockwave(0, &t, color, start, end, duration);
}
RE_HOOK(0x004D3310, Sfx_SpawnFlash);

// ---- sprites ----

s32 __fastcall Sfx_SpriteHandler(GameObj* obj, s32 msg, void* data)
{
    SpriteFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const SpriteParams* p = data;
        fx->sprite.rgba = 0xFFFFFFFF;
        fx->sprite.pivotY = 0;
        fx->sprite.pivotX = 0;
        fx->sprite.flags = 0x300;
        fx->startSize = p->startSize;
        fx->aspect = p->aspect;
        fx->sprite.material = g_ParticleTex[16];
        fx->pos = *p->pos;
        fx->t = 0.0f;
        fx->rate = p->rate;
        fx->grow = (f32)((double)p->endSize - p->startSize);
        fx->approach = p->approach;
        fx->widthScale = p->widthScale;
        fx->heightScale = p->heightScale;
        fx->fadeStart = p->fadeStart;
        if (p->fadeStart >= 1.0f)
            fx->fadeStart = 2.0f;
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_UPDATE: {
        const FxUpdate* u = data;
        f32 dt = u->seconds;
        f32 t = Stored((double)dt * fx->rate + fx->t);
        fx->t = t;
        if (t >= 1.0f) {
            Obj_Delete(obj->id);
            break;
        }
        double grow = (1.0 - __builtin_cos((double)t * (double)1.5707963705062866f)) * fx->grow;
        f32 width = Stored(((double)fx->aspect * 3.0f * grow + fx->startSize) * fx->widthScale);
        fx->width = width;
        fx->sprite.width = width;
        double height = ((double)fx->aspect * 0.25f * grow + fx->startSize) * fx->heightScale;
        fx->height = (f32)height;
        if (!(width >= 0.001f))
            fx->sprite.width = 0.001f;
        fx->sprite.height = (f32)height;
        if (!(height >= (double)0.001f))
            fx->sprite.height = 0.001f;
        if (t > fx->fadeStart) {
            s32 a = (s32)(((double)t - fx->fadeStart) / (1.0 - fx->fadeStart) * 255.0f);
            ((u8*)&fx->sprite.rgba)[3] = (u8)(0xFF - (u8)a);
        }
        if (fx->approach > 0.0f) {
            double dx = (double)u->eye->x - fx->pos.x;
            f32 dy = Stored((double)u->eye->y - fx->pos.y);
            f32 dz = Stored((double)u->eye->z - fx->pos.z);
            fx->pos.x = (f32)(dx * fx->approach * dt + fx->pos.x);
            fx->pos.y = (f32)((double)dy * fx->approach * dt + fx->pos.y);
            fx->pos.z = (f32)((double)dz * fx->approach * dt + fx->pos.z);
        }
        break;
    }
    case MSG_4: {
        FxView* view = data;
        f32 size = fx->width > fx->height ? fx->width : fx->height;
        if (!View_AddObject(view, &fx->pos, size))
            break;
        fx->sprite.pos[0] = (s16)(s32)(((double)fx->pos.x - view->eye->x) * 256.0f);
        fx->sprite.pos[1] = (s16)(s32)(((double)fx->pos.y - view->eye->y) * 256.0f);
        fx->sprite.pos[2] = (s16)(s32)(((double)fx->pos.z - view->eye->z) * 256.0f);
        fx->sprite.next = view->sprites;
        view->sprites = &fx->sprite;
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D7F70, Sfx_SpriteHandler);

// ---- smoke over a wreck ----

// A size for a new puff, 0.625 to 0.875 of the given one.
static double PuffSize(f32 size)
{
    double r = Random_Float();
    return (__builtin_fabs((r - 0.5f) * 0.5f) + (double)0.625f) * size;
}

s32 __fastcall Sfx_WreckSmokeHandler(GameObj* obj, s32 msg, void* data)
{
    WreckSmoke* s = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const WreckSmokeParams* p = data;
        s = gsys_malloc(sizeof(WreckSmoke), 0);
        obj->mem = s;
        FxInst* inst = (FxInst*)s;
        inst->unk_1c = &inst->object;
        inst->unk_18 = 0;
        inst->object = &inst->obj;
        inst->unk_14 = 0;
        inst->next = NULL;
        inst->obj.next = NULL;
        inst->obj.source = NULL;
        inst->obj.flags = 0x49000000;
        inst->obj.renderFlags = 0;
        inst->obj.lights = NULL;
        inst->obj.prims = &s->sprite;
        s->sprite.next = NULL;
        s->sprite.pos[2] = 0;
        s->sprite.pos[1] = 0;
        s->sprite.pos[0] = 0;
        s->sprite.flags = 0x300;
        s->sprite.flags |= (u16)(Random_Next() & 0x1C00);
        s->sprite.rgba = 0xFFFFFFFF;
        s->alpha = 255.0f;
        s->size = p->size;
        double size = PuffSize(s->size);
        s->curSize = (f32)size;
        s->grow = (f32)(size + size - size);
        f32 wide = Stored(size + 0.0001f);
        s->sprite.height = wide;
        s->sprite.width = wide;
        s->sprite.material = g_SmokeFrames[0];
        hal_ClearObjectViewFlags(&inst->obj);
        s->pos = (HalVec3){-100.0f, -100.0f, -100.0f};
        double t = __builtin_fabs(((double)Random_Float() - 0.5f) * (double)0.8f);
        s->t = (f32)t;
        s->frame = (f32)(t * 16.0f);
        s->alpha = (f32)(255.0f - t * 510.0f);
        s->wreck = p->wreck;
        s->spread = p->spread;
        List_Insert(g_FadingList, obj);
        Sfx_RandomSurfacePointLocal(s->wreck, &s->point, s->spread);
        break;
    }
    case MSG_UPDATE: {
        if (Obj_Get(s->wreck) == NULL) {
            Obj_Delete(obj->id);
            break;
        }
        const f32* dt = data;
        double t = (double)*dt + s->t;
        s->t = (f32)t;
        s->frame = (f32)(t * 16.0f);
        s->alpha = (f32)(255.0f - (double)s->t * 510.0f);
        double cur = (double)*dt * s->grow;
        s->curSize = (f32)(cur + cur + s->curSize);
        // Quirk: the sprite gets the full size, not the current one.
        f32 size = s->size;
        s->sprite.height = size;
        s->sprite.width = size;
        if (!(s->t > 0.5f)) {
            ((u8*)&s->sprite.rgba)[3] = (u8)(s32)s->alpha;
        } else {
            s->alpha = 255.0f;
            s->t = 0.0f;
            s->frame = 0.0f;
            Sfx_RandomSurfacePointLocal(s->wreck, &s->point, s->spread);
            double c = PuffSize(s->size);
            s->curSize = (f32)c;
            s->grow = (f32)(c + c - c);
            s->sprite.height = (f32)c;
            s->sprite.width = (f32)c;
        }
        HalMatrix m;
        Frame_ToMatrix(&m, Obj_GetFrame(s->wreck), 1.0f);
        hal_MtxTransformPoint(&m, &s->point, &s->pos);
        break;
    }
    case MSG_4: {
        FxInst* inst = (FxInst*)s;
        hal_MtxSetTranslation(&inst->matrix, s->pos.x, s->pos.y, s->pos.z);
        s->sprite.material = g_SmokeFrames[(s32)s->frame % 8];
        View_AddObject(data, &s->pos, 1.0f);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D76A0, Sfx_WreckSmokeHandler);

// ---- directions ----

// A direction relative to the camera, and that times speed in velocity (if not NULL). Around the view axis it is the
// forward vector turned by base degrees (plus up to range) and rolled at random; around the up axis the camera's up
// vector tilted the same way.
void __fastcall Sfx_RandomDirFromCamera(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 base, u8 aroundUp)
{
    const ObjFrame* cam = Camera_Frame(0);
    HalQuat turn, a, b;
    if (!aroundUp) {
        if (range == 0) {
            hal_QuatFromUnitAxisAngle(&turn, &cam->up, (f32)base);
            hal_QuatRotateVector(&turn, &cam->fwd, dir);
        } else {
            s32 angle = (s16)Random_Next() % range + base;
            hal_QuatFromUnitAxisAngle(&a, &cam->up, (f32)angle);
            s32 roll = (s16)Random_Next();
            hal_QuatFromUnitAxisAngle(&b, &cam->fwd, (f32)roll);
            hal_QuatMul(&b, &a, &turn);
            hal_QuatRotateVector(&turn, &cam->fwd, dir);
        }
    } else if (range == 0) {
        HalVec3 worldUp = {0.0f, 1.0f, 0.0f};
        HalVec3 side, up;
        hal_VecCross(&side, &cam->up, &cam->fwd);
        hal_VecCross(&up, &worldUp, &cam->fwd);
        double len = hal_VecLength(&up);
        if (len > 1e-05f) {
            up.x = (f32)(up.x / len);
            up.y = (f32)(up.y / len);
            up.z = (f32)(up.z / len);
            hal_VecCross(&worldUp, &cam->fwd, &up);
            hal_VecNormalize(&worldUp);
            f32 angle = Stored(Math_Asin((f32)hal_VecDot(&side, &worldUp)) * -57.29578f);
            hal_QuatFromUnitAxisAngle(&turn, &cam->fwd, angle);
            hal_QuatRotateVector(&turn, &cam->up, &up);
        }
        hal_VecCross(&side, &up, &cam->fwd);
        // Quirk: without a side vector dir is left as it was.
        if (hal_VecLength(&side) > 1e-05f) {
            hal_QuatFromAxisAngle(&turn, &side, (f32)base);
            hal_QuatRotateVector(&turn, &up, dir);
        }
    } else {
        s32 angle = (s16)Random_Next() % range + base;
        hal_QuatFromUnitAxisAngle(&a, &cam->fwd, (f32)angle);
        s32 roll = (s16)Random_Next();
        hal_QuatFromUnitAxisAngle(&b, &cam->up, (f32)roll);
        hal_QuatMul(&b, &a, &turn);
        hal_QuatRotateVector(&turn, &cam->up, dir);
    }
    if (velocity != NULL) {
        velocity->x = (f32)((double)speed * dir->x);
        velocity->y = (f32)((double)speed * dir->y);
        velocity->z = (f32)((double)speed * dir->z);
    }
}
RE_HOOK(0x004D7AD0, Sfx_RandomDirFromCamera);

// ---- water, smoke and dust ----

void __thiscall Sfx_SpawnWaterSplash(const HalVec3* pos, f32 start, f32 end, f32 height, f32 spin, f32 seconds)
{
    if (!g_WaterLoaded)
        return;
    HalVec3 scale;
    f32 width = Stored((double)start * 300.0f);
    scale.x = width;
    scale.y = (f32)((double)height * 5.0f);
    scale.z = width;
    SplashParams p;
    p.scale = &scale;
    p.pos = pos;
    p.grow = (f32)(((double)end - start) * 20.0f);
    p.rate = (f32)(1.0 / seconds);
    p.spin = (f32)((double)spin * 5.0f);
    p.owner = 0xFFFF;
    p.type = 2;
    Obj_Create((void*)RE_CODE(0x004D6130), &p, 1, 15);
    Sfx_SpawnDustPuff(pos, (f32)((double)end * 0.75f), (f32)((double)spin * 0.4f));
    HalVec3 low = {pos->x, (f32)((double)pos->y - 0.05f), pos->z};
    Sfx_SpawnFlash(&low, NULL, NULL, (f32)((double)start * 100.0f), (f32)((double)end * 100.0f),
                   (f32)((double)seconds * 2.2f));
}
RE_HOOK(0x004D6830, Sfx_SpawnWaterSplash);

ObjId __fastcall Sfx_SpawnSmokeEmitter(const HalVec3* pos, ObjId parent, f32 amount, f32 size, f32 seconds, f32 limit)
{
    double scale = g_LevelHasRooms ? 0.25f : 1.0f;
    ParticleParams p;
    p.radius = (f32)((double)g_Gravity * 5.0f);
    p.pos = *pos;
    p.vel = (HalVec3){0.0f, (f32)((double)g_Gravity * seconds * -1.0f), 0.0f};
    p.speedVar = 0.0f;
    p.dir = (HalVec3){0.0f, 0.0f, 1.0f};
    p.side = (HalVec3){1.0f, 0.0f, 0.0f};
    p.spawnRadius = (f32)((double)amount * 0.1f);
    p.spreadDir = 0;
    p.spreadSide = 0;
    p.rate = (f32)((double)amount * 4.0f);
    p.rateVar = 0.0f;
    p.rateDecay = (f32)((double)amount * 0.5f);
    p.life = (f32)((double)amount * 0.1f / seconds);
    p.lifeVar = 0.0f;
    p.drag = 0.8f;
    p.unk_58 = 1.0f;
    p.unk_5c = 0.0f;
    p.frames = g_ParticleTex + 12;
    p.colors = g_ParticlePal;
    p.numFrames = 2;
    p.numColors = 16;
    p.sizeStart = (f32)(scale * size * 0.011111111f);
    p.sizeEnd = (f32)(scale * size * 0.014285714f);
    p.maxParticles = (u16)(s32)((double)p.rate * limit);
    p.objFlags = 0x09000000;
    p.flags = PF_TRANSLUCENT | PF_FOLLOW;
    ObjId emitter = Particle_CreateEmitter(&p);
    if (parent != 0xFFFF)
        Particle_AttachEmitter(emitter, parent, NULL, 0.0f);
    return emitter;
}
RE_HOOK(0x004D6990, Sfx_SpawnSmokeEmitter);

ObjId __thiscall Sfx_SpawnDustPuff(const HalVec3* pos, f32 size, f32 rise)
{
    size = (f32)((double)Sfx_DistanceToView(pos) * size * 0.022222223f);
    double scale = g_LevelHasRooms ? 0.25f : 1.0f;
    double endSize = scale * size * 1.5f;
    ParticleParams p;
    p.radius = (f32)((double)g_Gravity * 5.0f);
    p.pos = *pos;
    p.vel = (HalVec3){0.0f, (f32)((double)g_Gravity * rise * -1.0f), 0.0f};
    p.speedVar = 0.0f;
    p.dir = (HalVec3){0.0f, 0.0f, 1.0f};
    p.side = (HalVec3){1.0f, 0.0f, 0.0f};
    p.spawnRadius = (f32)((double)g_Gravity * 0.025f);
    p.spreadDir = 30;
    p.spreadSide = 30;
    p.rate = 60.0f;
    p.rateVar = 0.0f;
    p.rateDecay = 0.0f;
    p.life = 0.5f;
    p.lifeVar = 0.0f;
    p.drag = 0.05f;
    p.unk_58 = 1.0f;
    p.unk_5c = 0.0f;
    p.frames = g_ParticleTex + 14;
    p.colors = g_ParticlePal + 32;
    p.numFrames = 1;
    p.numColors = 16;
    p.sizeStart = (f32)(scale * size * 0.5f);
    p.sizeEnd = (f32)endSize;
    p.maxParticles = endSize >= 2.0f ? 5 : 20;
    p.objFlags = 0x09000000;
    p.flags = PF_TRANSLUCENT | PF_FOLLOW;
    ObjId emitter = Particle_CreateEmitter(&p);
    Particle_AddForce(emitter, &g_DustForce);
    return emitter;
}
RE_HOOK(0x004D6BE0, Sfx_SpawnDustPuff);

// Quirk: the parameter block is longer than the values set.
ObjId __fastcall Sfx_CreateTrail(ObjId id, s16 count, u32 a, u32 b, u32 c, u8 d, u8 e)
{
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || obj->inst == NULL)
        return 0xFFFF;
    TrailParams p;
    p.obj = id;
    p.count = count >= 1 ? count : 1;
    p.unk_08 = -1;
    p.a = a;
    p.b = b;
    p.c = c;
    p.d = d;
    p.e = e;
    return Obj_Create((void*)RE_CODE(0x004D3560), &p, 4, (u8)(obj->priority + 1));
}
RE_HOOK(0x004D34A0, Sfx_CreateTrail);
