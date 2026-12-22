// The effect objects: expanding shock waves and flashes, sprites, smoke, dust and water.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/random.h"
#include "main/sfx.h"
#include "main/sfx_local.h"
#include "main/shadows.h"
#include "hal/hal.h"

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
#define g_HasTerrain       RE_GLOBAL(0x0054310C, u8)
#define g_ExplosionFrames  RE_ARRAY(0x0054CD70, u16)

RE_FUNC(0x00431B60, u8*, __fastcall, Model_CreateInst, (const char* name, u32 unused));
RE_FUNC(0x00432430, void, __fastcall, Model_Free, (void* inst));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (TerrainHit * hit, f32 x, f32 z));
#define g_LevelData        RE_GLOBAL(0x00544914, u8*)
#define g_GlowData         RE_GLOBAL(0x00558590, const u8*)
#define g_GlowColor        RE_ARRAY(0x0054CD30, u8)
#define g_QupaColors       RE_ARRAY(0x00559BC4, u8)

#define g_WakeShadowTime   RE_GLOBAL(0x00559894, f32)
#define g_Time             RE_GLOBAL(0x00543040, f32)
#define g_PlayerObjIds     RE_ARRAY(0x0054C708, u32)

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Probe, (u16 * hit, f32 x, f32 z));
RE_FUNC(0x004A1C40, void, __fastcall, World_Unk_4A1C40, (const HalVec3* pos, u32 flag, f32 a, u32 b, s32 c));
RE_FUNC(0x004A22A0, void, __fastcall, World_Unk_4A22A0, (const HalVec3* pos, const u8* colour, f32 a, u32 b));

RE_FUNC(0x004D7470, void, __fastcall, Sfx_GetObjectExtents, (ObjId id, HalVec3* half, HalVec3* center));
RE_FUNC(0x004D9620, void, __fastcall, Sfx_Unk_4D9620,
        (u32 a, const ObjBody* body, u32 b, u32 c, f32 rate, const void* d, u32 e));
RE_FUNC(0x00433730, s32, __fastcall, Model_GetLocatorFrameEx,
        (u8 * inst, const char* name, s32 n, u32* group, ObjFrame* out, void* mtx, s32 mtxValid));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x004333D0, void, __fastcall, Model_SetRenderFlags, (void* inst, u32 unused, u32 flags, u32 a, u32 b, u32 c));
RE_FUNC(0x004321B0, void, __fastcall, Model_SetAlphaColor, (void* inst, const u8* rgba));
RE_FUNC(0x00432000, u8*, __fastcall, Model_CloneSingleInst, (const char* name));
RE_FUNC(0x00432660, u8*, __fastcall, Model_Find, (const char* name));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u16 room, const HalVec3* pos, const HalVec3* move, TerrainHit* hit, u32 mask));
RE_FUNC(0x004A8F90, void, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, u32 p5, u32 p6, u32 p7));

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

// ---- debris and random vectors ----

// Smoke that trails an object: grey puffs, or with a negative life the fire of an explosion.
ObjId __fastcall Craft_SpawnSmoke(ObjId id, const ObjFrame* frame, f32 life, f32 rate, f32 size)
{
    ParticleParams p;
    Particle_InitParams(&p, frame, 0);
    p.flags |= PF_RANDOM_FLIP | PF_CLAMP_ANIM;
    p.frames = g_ExplosionFrames;
    p.colors = g_ParticlePal + 16;
    p.numFrames = 11;
    p.frameRate = 0x1E00;
    p.numColors = 16;
    if (life < 0.0f) {
        p.flags &= ~PF_CLAMP_ANIM;
        p.numFrames = 20;
        p.frameRate = 0;
        p.colors = NULL;
        p.numColors = 0;
        life = -life;
    }
    double scale = g_LevelHasRooms ? 0.25f : 1.0f;
    p.sizeStart = (f32)(scale * size * 0.014285714f);
    p.sizeEnd = (f32)(scale * size * 0.016666668f);
    p.life = life;
    p.unk_58 = 1.0f;
    p.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    p.objFlags |= 0x09000000;
    p.rate = rate;
    p.spreadDir = 0;
    p.spreadSide = 0;
    p.spawnRadius = 0.0f;
    p.drag = 0.8f;
    ObjId emitter = Particle_CreateEmitter(&p);
    if (id != 0xFFFF) {
        HalVec3 offset = {0.0f, 0.0f, 0.0f};
        Particle_AttachEmitter(emitter, id, &offset, 0.0f);
    }
    return emitter;
}
RE_HOOK(0x004D2040, Craft_SpawnSmoke);

s32 __fastcall Sfx_DebrisHandler(GameObj* obj, s32 msg, void* data)
{
    DebrisFx* d = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        DebrisParams* p = data;
        d->body.frame.pos = *p->pos;
        d->body.vel = *p->vel;
        d->body.frame.fwd = *p->vel;
        d->body.frame.fwd.z = 0.0f;
        if (d->body.frame.fwd.x > 0.0f || d->body.frame.fwd.x < 0.0f) {
            d->spin = (f32)((double)hal_VecNormalize(&d->body.frame.fwd) * 360.0f);
        } else {
            d->body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
            d->spin = 360.0f;
        }
        d->body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
        obj->frame = &d->body.frame;
        d->axis = (HalVec3){-d->body.vel.z, 0.0f, d->body.vel.x};
        if (!(d->axis.x > 0.0f || d->axis.x < 0.0f) && !(d->body.vel.x > 0.0f || d->body.vel.x < 0.0f))
            d->axis.x = 1.0f;
        hal_VecNormalize(&d->axis);
        d->gravity = 20.0f;
        d->drag = 0.0f;
        d->bounce = 0.5f;
        d->life = 2.0f;
        d->sinceBounce = 0.0f;
        double size = (double)p->size * 0.33333334f;
        d->size = (f32)size;
        if (size >= 0.0 && (Random_Next() & 3) != 0) {
            d->inst = Model_CreateInst("debris1", 0);
            *(u16*)(d->inst + 0xE) = p->room;
            d->size = (f32)((double)*(const f32*)(*(u8**)d->inst + 0x3C) * d->size);
        } else {
            // Quirk: the parameters are changed.
            if (!(d->size >= 0.0f))
                p->size = -p->size;
            d->gravity = 0.0f;
            d->drag = 0.8f;
            d->inst = NULL;
            d->life = (f32)((double)d->life * 0.5f);
        }
        List_Insert(g_FadingList, obj);
        f32 life = d->inst == NULL ? -p->smokeLife : p->smokeLife;
        d->smoke = Craft_SpawnSmoke(obj->id, obj->frame, life, p->smokeRate, p->size);
        break;
    }
    case MSG_DESTROY:
        if (d->inst != NULL)
            Model_Free(d->inst);
        break;
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        if (!(d->life < 0.0f)) {
            double life = (double)d->life - dt;
            d->life = (f32)life;
            if (!(life >= 0.0)) {
                Obj_Delete(obj->id);
                break;
            }
        }
        d->sinceBounce = (f32)((double)dt + d->sinceBounce);
        HalVec3* pos = &d->body.frame.pos;
        HalVec3* vel = &d->body.vel;
        TerrainHit hit;
        u8 bounce = 0;
        if (g_LevelHasRooms) {
            if (d->inst != NULL && *(u16*)(d->inst + 0xE) != 0xFFFF) {
                HalVec3 move = {(f32)((double)dt * vel->x), (f32)((double)dt * vel->y), (f32)((double)dt * vel->z)};
                if (World_HitRoom(*(u16*)(d->inst + 0xE), pos, &move, &hit, 0xFF)) {
                    hit.normal.x = (f32)((double)hit.normal.x * -1.0f);
                    hit.normal.y = (f32)((double)hit.normal.y * -1.0f);
                    hit.normal.z = (f32)((double)hit.normal.z * -1.0f);
                    bounce = 1;
                }
            } else if (pos->y > 0.0f) {
                hit.normal = (HalVec3){0.0f, 1.0f, 0.0f};
                bounce = 1;
            }
        } else if (g_HasTerrain) {
            bounce = !((double)Terrain_Height(&hit, pos->x, pos->z) >= pos->y);
        } else {
            goto move;
        }
        if (bounce) {
            HalVec3 dir;
            double len = hal_VecNormalizeTo(&dir, vel);
            double into = (double)dir.y * hit.normal.y + (double)dir.z * hit.normal.z + (double)dir.x * hit.normal.x;
            into += into;
            f32 dot = Stored(into);
            if (into > 0.0) {
                if (!(d->sinceBounce >= 0.25f)) {
                    f32 x = vel->x, z = vel->z;
                    if (!((double)z * z + (double)x * x >= 0.040000003f))
                        len = 0.0;
                }
                double speed = len * d->bounce;
                d->sinceBounce = 0.0f;
                f32 s = Stored(speed);
                if (!(speed >= 0.01f)) {
                    *vel = (HalVec3){0.0f, 0.0f, 0.0f};
                } else {
                    if (!(d->life >= 0.0f)) {
                        double life = (double)d->life + 1.0f;
                        d->life = (f32)life;
                        if (life >= 0.0) {
                            d->life = 0.0f;
                            return 1;
                        }
                    }
                    vel->x = (f32)(((double)dir.x - (double)dot * hit.normal.x) * s);
                    vel->y = (f32)(((double)dir.y - (double)dot * hit.normal.y) * s);
                    vel->z = (f32)(((double)dir.z - (double)dot * hit.normal.z) * s);
                }
            }
        }
        if (g_LevelHasRooms && d->inst != NULL && *(u16*)(d->inst + 0xE) != 0xFFFF) {
            HalVec3 to = {(f32)((double)dt * vel->x + pos->x), (f32)((double)dt * vel->y + pos->y),
                          (f32)((double)dt * vel->z + pos->z)};
            World_TrackRoom(*(u16*)(d->inst + 0xE), pos, &to, (u16*)(d->inst + 0xE), 0, 0, 1);
        }
    move:
        pos->x = (f32)((double)dt * vel->x + pos->x);
        pos->y = (f32)((double)dt * vel->y + pos->y);
        pos->z = (f32)((double)dt * vel->z + pos->z);
        double vy = (double)dt * d->gravity + vel->y;
        vel->x = (f32)(vel->x - (double)dt * d->drag * vel->x);
        vel->y = (f32)(vy - vy * d->drag * dt);
        vel->z = (f32)(vel->z - (double)d->drag * vel->z * dt);
        HalQuat turn;
        hal_QuatFromUnitAxisAngle(&turn, &d->axis, (f32)((double)dt * d->spin));
        HalVec3 v = d->body.frame.fwd;
        hal_QuatRotateVector(&turn, &v, &d->body.frame.fwd);
        v = d->body.frame.up;
        hal_QuatRotateVector(&turn, &v, &d->body.frame.up);
        Frame_Orthonormalize(&d->body.frame);
        break;
    }
    case MSG_4:
        if (d->inst != NULL) {
            FxInst* inst = (FxInst*)d->inst;
            Frame_ToMatrix(&inst->matrix, &d->body.frame, d->size);
            Model_Draw(data, inst, &d->body.frame.pos, 1.0f, 3);
        }
        break;
    }
    return 1;
}
RE_HOOK(0x004D22B0, Sfx_DebrisHandler);

// A random direction downwards and that times speed: the Y column of a matrix turned about x by up to range degrees,
// then about y at random, then by the two optional angles, negated.
void __fastcall Sfx_RandomDownDir(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 tiltX, s32 turnY)
{
    HalMatrix m;
    s32 angle = range != 0 ? (s16)Random_Next() % range : 0;
    hal_MtxSetRotX(&m, (f32)angle);
    s32 turn = (s16)Random_Next();
    hal_MtxRotateY(&m, (f32)turn);
    if (tiltX != 0)
        hal_MtxRotateX(&m, (f32)tiltX);
    if (turnY != 0)
        hal_MtxRotateY(&m, (f32)turnY);
    double x = -(double)m.m[1];
    dir->x = (f32)x;
    dir->y = -m.m[4];
    dir->z = -m.m[7];
    velocity->x = (f32)(x * speed);
    velocity->y = (f32)((double)speed * dir->y);
    velocity->z = (f32)((double)speed * dir->z);
}
RE_HOOK(0x004D2A20, Sfx_RandomDownDir);

// As Sfx_RandomDownDir with a smallest angle; either output may be NULL.
void __fastcall Sfx_RandomDownDirFrom(HalVec3* velocity, HalVec3* dir, f32 speed, s32 range, s32 base, s32 tiltX,
                                      s32 turnY)
{
    HalMatrix m;
    s32 angle = (range != 0 ? (s16)Random_Next() % range : 0) + base;
    hal_MtxSetRotX(&m, (f32)angle);
    s32 turn = (s16)Random_Next();
    hal_MtxRotateY(&m, (f32)turn);
    if (tiltX != 0)
        hal_MtxRotateX(&m, (f32)tiltX);
    if (turnY != 0)
        hal_MtxRotateY(&m, (f32)turnY);
    if (dir != NULL) {
        dir->x = -m.m[1];
        dir->y = -m.m[4];
        dir->z = -m.m[7];
    }
    if (velocity != NULL) {
        velocity->x = (f32)-((double)m.m[1] * speed);
        velocity->y = (f32)-((double)m.m[4] * speed);
        velocity->z = (f32)-((double)m.m[7] * speed);
    }
}
RE_HOOK(0x004D2B30, Sfx_RandomDownDirFrom);

// A random factor between low and high.
static double RandomBetween(f32 low, f32 high)
{
    s32 r = (s16)(Random_Next() & 0xFFF);
    return (double)r * ((double)high - low) * 0.00024420026f + low;
}

void __thiscall Sfx_RandomScale(HalVec3* v, f32 low, f32 high)
{
    double k = RandomBetween(low, high);
    v->x = (f32)(k * v->x);
    v->y = (f32)(k * v->y);
    v->z = (f32)(k * v->z);
}
RE_HOOK(0x004D2C50, Sfx_RandomScale);

// in, turned at random by up to range degrees about x and y and scaled by low to high.
void __fastcall Sfx_ScatterVector(HalVec3* out, const HalVec3* in, s32 range, f32 low, f32 high)
{
    HalMatrix m;
    f32 k = Stored(RandomBetween(low, high));
    s32 angle = range != 0 ? (s16)Random_Next() % range : 0;
    hal_MtxSetRotX(&m, (f32)angle);
    angle = range != 0 ? (s16)Random_Next() % range : 0;
    hal_MtxRotateY(&m, (f32)angle);
    hal_MtxPreScale(&m, k, k, k);
    hal_MtxRotateVector(&m, in, out);
}
RE_HOOK(0x004D2CC0, Sfx_ScatterVector);

// ---- water spray ----

s32 __fastcall Sfx_WaterSprayHandler(GameObj* obj, s32 msg, void* data)
{
    WaterSprayFx* d = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const SplashParams* p = data;
        d->owner = p->owner;
        d->scale = *p->scale;
        f32 largest = d->scale.x > d->scale.y ? d->scale.x : d->scale.y;
        if (d->scale.z > largest)
            largest = d->scale.z;
        d->type = (u8)p->type;
        if (d->type >= 1 && d->type <= 3) {
            d->inst = Model_CloneSingleInst("wtrspray");
            Model_SetRenderFlags(d->inst, 0, 0x9010000, 0, 0, 0);
            d->body.frame.pos = *p->pos;
            d->body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
            d->body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
            d->body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
            d->grow = p->grow;
            d->rate = p->rate;
            d->time = 0.0f;
            if (d->type == 3)
                *(u32*)d->color = *(const u32*)p->color;
            else
                *(u32*)d->color = 0xFFFFFFFF;
            Model_SetAlphaColor(d->inst, d->color);
            d->radius = (f32)((double)largest * *(const f32*)(*(u8**)d->inst + 0x50));
            if (d->type == 2 || d->type == 3) {
                d->spin = p->spin;
                double angle = Math_Asin((f32)((double)d->scale.y / p->spin));
                d->angle = (f32)angle;
                d->endAngle = (f32)(3.1415927f - angle);
                d->flashed = 0;
                d->width = (f32)((double)d->scale.x + d->grow);
            }
        } else if (d->type == 0) {
            d->inst = Model_CreateInst("wtrspray", 0);
            Model_SetRenderFlags(d->inst, 0, 0x9010000, 0, 0, 0);
            d->body = *(const ObjBody*)Obj_GetFrame(d->owner);
            d->body.frame.pos.y = Terrain_Height(NULL, d->body.frame.pos.x, d->body.frame.pos.z);
            d->body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
            d->radius = (f32)((double)largest * *(const f32*)(*(u8**)d->inst + 0x50));
            double r = ((double)Random_Float() - 0.5f) * 2.0;
            d->endAngle = d->scale.y;
            d->angle = (f32)__builtin_fabs(r);
            r = ((double)Random_Float() - 0.5f) * 2.0;
            d->flashed = 1;
            d->width = 1.0f;
            d->spin = (f32)__builtin_fabs(r);
        }
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_DESTROY:
        if (d->inst != NULL && d->type <= 3)
            Model_Free(d->inst);
        break;
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        if (d->type >= 1 && d->type <= 3) {
            double time = (double)dt * d->rate + d->time;
            if (time >= 1.0f) {
                Obj_Delete(obj->id);
                break;
            }
            d->time = (f32)time;
            double grown = (double)d->grow * d->rate * dt;
            d->scale.x = (f32)(grown + d->scale.x);
            d->scale.z = (f32)(grown + d->scale.z);
            d->color[3] = (u8)(s32)(255.0f - time * 255.0f);
            Model_SetAlphaColor(d->inst, d->color);
            if (d->type == 2 || d->type == 3) {
                double angle = (double)d->endAngle * d->rate * dt + d->angle;
                d->angle = (f32)angle;
                double height = __builtin_sinl((long double)angle) * d->spin;
                d->scale.y = (f32)height;
                if (!(height > 0.0))
                    d->scale.y = 0.01f;
            }
            if (d->type == 2 && d->flashed == 0 && d->time > 0.4f) {
                HalVec3 pos = {d->body.frame.pos.x, (f32)((double)d->body.frame.pos.y - 0.05f), d->body.frame.pos.z};
                d->flashed = 1;
                Sfx_SpawnFlash(&pos, NULL, NULL, 0.01f, (f32)((double)d->width * 0.6f),
                               (f32)(1.0 / d->rate * 2.2f));
            }
        } else if (d->type == 0) {
            if (Obj_GetFrame(d->owner) == NULL) {
                Obj_Delete(obj->id);
                break;
            }
            d->body = *(const ObjBody*)Obj_GetFrame(d->owner);
            d->body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
            d->body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
            d->body.frame.pos.y = Terrain_Height(NULL, d->body.frame.pos.x, d->body.frame.pos.z);
            double width = (double)d->width - ((double)dt + dt);
            d->flashed = 0;
            d->width = (f32)width;
            if (!(width > 0.0))
                d->width = 0.0f;
            double phase = (double)dt + d->angle;
            d->angle = (f32)phase;
            if (phase >= 1.0f)
                d->angle = (f32)(phase - 1.0f);
            phase = (double)dt * 1.6f + d->spin;
            d->spin = (f32)phase;
            if (phase >= 1.0f)
                d->spin = (f32)(phase - 1.0f);
            double a = (__builtin_sinl((long double)d->spin * 6.2831854820251465) + 1.0f) * 0.5f;
            double b = (__builtin_sinl((long double)d->angle * 6.2831854820251465) + 1.0f) * 0.5f;
            double height = (a + a) * b + d->endAngle;
            d->scale.y = (f32)height;
            if (!(height > 0.0))
                d->scale.y = 0.0001f;
        }
        break;
    }
    case MSG_4: {
        FxInst* inst = (FxInst*)d->inst;
        if (d->type >= 1 && d->type <= 3) {
            Frame_ToMatrixScaled(&inst->matrix, &d->body.frame, &d->scale);
            Model_Draw(data, inst, &d->body.frame.pos, d->radius, 3);
        } else if (d->type == 0) {
            HalVec3 scale = {d->scale.x, (f32)((double)d->scale.y * d->width), d->scale.z};
            if (d->width > 0.0f) {
                Frame_ToMatrixScaled(&inst->matrix, &d->body.frame, &scale);
                Model_Draw(data, inst, &d->body.frame.pos, d->radius, 3);
            }
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D6130, Sfx_WaterSprayHandler);

// A spray that follows an object, as wide as scale.
ObjId __fastcall Sfx_SpawnObjectSpray(ObjId owner, const HalVec3* scale)
{
    if (!g_WaterLoaded)
        return 0xFFFF;
    SplashParams p;
    p.owner = 0xFFFF;
    p.type = 2;
    p.pos = (const HalVec3*)Obj_GetFrame(owner);
    p.scale = scale;
    p.spin = (f32)((double)scale->y + scale->y);
    p.rate = 1.0f;
    p.grow = 20.0f;
    return Obj_Create(Sfx_WaterSprayHandler, &p, 1, 0xF);
}
RE_HOOK(0x004D60A0, Sfx_SpawnObjectSpray);

HalVec3* __fastcall Sfx_RandomUnitVector(HalVec3* out)
{
    double len;
    do {
        out->x = (f32)(((double)Random_Float() - 0.5f) * 2.0);
        out->y = (f32)(((double)Random_Float() - 0.5f) * 2.0);
        double z = ((double)Random_Float() - 0.5f) * 2.0;
        out->z = (f32)z;
        len = (double)out->x * out->x + (double)out->y * out->y + z * z;
    } while (!(len > 0.00001f));
    hal_VecNormalize(out);
    return out;
}
RE_HOOK(0x004D5F80, Sfx_RandomUnitVector);

// in with its components rotated and the first that is not zero negated.
void __fastcall Sfx_PerpendicularVector(HalVec3* out, const HalVec3* in)
{
    out->x = in->y;
    out->y = in->z;
    f32 x = in->x;
    out->z = x;
    if (out->x > 0.0f || out->x < 0.0f)
        out->x = -out->x;
    else if (out->y > 0.0f || out->y < 0.0f)
        out->y = -out->y;
    else if (x > 0.0f || x < 0.0f)
        out->z = -x;
    else
        out->x = 1.0f;
}
RE_HOOK(0x004D6010, Sfx_PerpendicularVector);

// ---- recoloured copies of a model ----

// count copies of the model's object, each with its polygons in one of the colours (16 bit).
void __fastcall Sfx_CreateColorCopies(HalObject** out, const char* name, const u16* colors, s32 count)
{
    u8* model = Model_Find(name);
    u8* obj = (u8*)*(void**)(*(u8**)(model + 0x18) + 4);
    u32 size = *(u32*)(obj - 4);
    out[0] = gsys_malloc(count * 0x50, 0);
    u8* tmp = gsys_malloc(size, 0);
    for (s32 i = 0; i < count; i++) {
        out[i] = (HalObject*)((u8*)out[0] + i * 0x50);
        hal_MemCopy(tmp, obj, size);
        *(u32*)(tmp + 8) |= 8;
        *(u32*)tmp = 0;
        *(u32*)(tmp + 0x20) += (u32)(tmp - obj);
        *(u32*)(*(u8**)(tmp + 0x20) + 8) += (u32)(tmp - obj);
        *(u32*)(tmp + 0x18) = 0;
        *(u32*)(tmp + 0x10) = 0;
        u8* mesh = *(u8**)(tmp + 0x20);
        u8* poly = *(u8**)(mesh + 8);
        for (s32 n = *(s32*)(mesh + 0xC); n > 0; n--) {
            *(u32*)(poly + 8) = (u32)colors[i] << 16;
            poly += (*(u32*)(poly + 4) >> 22) & 0xFC;
        }
        hal_MemCopy(out[i], tmp, 0x50);
        hal_ClearObjectViewFlags(out[i]);
        hal_CompileObject(out[i]);
    }
    gsys_free(tmp);
}
RE_HOOK(0x004D1EC0, Sfx_CreateColorCopies);

// ---- glows ----

s32 __fastcall Sfx_GlowHandler(GameObj* obj, s32 msg, void* data)
{
    GlowFx* g = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const GlowParams* p = data;
        s32 kind = p->flags & 0xF;
        g = gsys_malloc(sizeof(GlowFx), 0);
        obj->mem = g;
        __builtin_memset(g, 0, sizeof(GlowFx));
        g->link.unk_0c = &g->link.object;
        g->link.object = &g->link.obj;
        g->link.obj.flags = 0x320200;
        g->link.obj.prims = &g->prim;
        const u8* table = g_GlowData;
        if (kind != 1)
            table += 0x400;
        g->link.obj.verts = (void*)table;
        g->prim.next = NULL;
        g->prim.unk_06 = 0x80;
        g->prim.unk_1c = 4;
        g->prim.unk_1e = 4;
        g->prim.material = g_ParticleTex[14];
        g->prim.uv = g_GlowData + 0x800;
        g->prim.color[3] = 0xFF;
        g->prim.unk_18 = g_GlowData + 0x810;
        g->prim.color[2] = 0xFF;
        g->prim.color[1] = 0xFF;
        g->prim.color[0] = 0xFF;
        g->scale = p->scale;
        g->body = *p->body;
        g->flags = (u8)p->flags;
        if (p->accel != NULL)
            g->accel = *p->accel;
        else
            g->accel = (HalVec3){0.0f, 0.0f, 0.0f};
        if (!(g->body.vel.y > 0.0f || g->body.vel.y < 0.0f))
            g->flags |= 0x20;
        g->time = 0.0f;
        g->rate = (f32)(1.0 / p->seconds);
        f32 side = g->scale.z < g->scale.y ? g->scale.y : g->scale.z;
        g->radius = g->scale.x > side ? g->scale.x : side;
        g->flags |= 0x10;
        g->ramp = p->ramp;
        if (p->color != NULL) {
            *(u32*)g->color = *(const u32*)p->color;
        } else if (p->room != 0xFFFF) {
            const u8* room = *(u8**)(g_LevelData + 0x10) + p->room * 0x40;
            s32 sum = room[0xA] + room[9] + room[8] + room[7] + room[6] + room[5] + 0x60;
            s32 light = 0x100 - sum / 3;
            if (light > 0x80 && kind != 2) {
                g->flags &= ~0x10;
                g->light = 0xFF;
            } else {
                g->light = light < 0 ? 0 : light > 0xFF ? 0xFF : (u8)light;
            }
        }
        if (kind == 1) {
            g->prim.size1 = p->size;
            g->prim.size0 = p->size;
            g->prim.unk_20 = p->unk_18;
            *(u32*)g->color = *(u32*)g_GlowColor;
            g->flags &= ~0x10;
            g->light = 0xFF;
        } else {
            s32 dark = 0xFF - g->light;
            f32 size = g_LevelHasRooms ? 0.02f : 0.01f;
            g->prim.size1 = size;
            g->prim.size0 = size;
            g->prim.unk_20 = g_LevelHasRooms ? 10.0f : 5.0f;
            g->color[0] = (u8)(g_GlowColor[0] * dark / 255);
            g->color[1] = (u8)(g_GlowColor[1] * dark / 255);
            g->color[2] = (u8)(g_GlowColor[2] * dark / 255);
            g->color[3] = 0xFF;
            g->flags |= 0x40;
        }
        g->prim.unk_24 = (f32)((double)g->prim.unk_20 * 1.3333334f);
        List_Insert(g_FadingList, obj);
        break;
    }
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        double time = (double)g->rate * dt + g->time;
        g->time = (f32)time;
        if (time >= 1.0f) {
            Obj_Delete(obj->id);
            break;
        }
        HalVec3* pos = &g->body.frame.pos;
        HalVec3* vel = &g->body.vel;
        pos->x = (f32)((double)dt * vel->x + pos->x);
        pos->y = (f32)((double)dt * vel->y + pos->y);
        pos->z = (f32)((double)dt * vel->z + pos->z);
        if (!(g->flags & 0x20))
            vel->y = (f32)((double)dt * 25.0f + vel->y);
        vel->x = (f32)((double)dt * g->accel.x + vel->x);
        vel->y = (f32)((double)dt * g->accel.y + vel->y);
        vel->z = (f32)((double)dt * g->accel.z + vel->z);
        break;
    }
    case MSG_4: {
        double grow = __builtin_sinl((long double)g->time * 1.5707963705062866);
        HalVec3 scale = {(f32)(grow * g->scale.x), (f32)(grow * g->scale.y), (f32)(grow * g->scale.z)};
        FxView* view = data;
        if (!View_AddObject(view, &g->body.frame.pos, (f32)(grow * g->radius)))
            break;
        Frame_ToMatrixScaled(&g->link.matrix, &g->body.frame, &scale);
        g->link.next = view->instances;
        view->instances = g;
        u8 flags = g->flags;
        if (flags & 0x10) {
            const u8* ramp = g_QupaColors - (s32)((double)g->time * -64.0f) * 4;
            s32 add = ramp[3] / 3;
            for (s32 i = 0; i < 3; i++) {
                s32 c = g->color[i] + add;
                g->prim.color[i] = c > 0xFF ? 0xFF : (u8)c;
            }
            g->prim.color[3] = 0xFF;
        } else {
            const u8* ramp = g->ramp != NULL ? g->ramp : g_QupaColors + 0x200;
            const u8* c = ramp - (s32)((double)g->time * -64.0f) * 4;
            s32 light = g->light;
            g->prim.color[0] = (u8)(c[0] * light / 255);
            g->prim.color[1] = (u8)(c[1] * light / 255);
            g->prim.color[2] = (u8)(c[2] * light / 255);
            g->prim.color[3] = c[3];
        }
        if (flags & 0x40)
            g->prim.material = g_ParticleTex[19];
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004D4660, Sfx_GlowHandler);

// A glow of the first kind with a fixed size.
void __fastcall Sfx_SpawnRing(const ObjBody* body, const HalVec3* scale, f32 seconds, const HalVec3* accel,
                              f32 unk_18, const u8* color, u16 room)
{
    GlowParams p;
    p.body = body;
    p.color = color;
    if (scale != NULL)
        p.scale = *scale;
    else
        p.scale = (HalVec3){4.0f, 4.0f, 4.0f};
    p.seconds = seconds;
    p.unk_18 = unk_18;
    p.size = 5.0f;
    p.room = room;
    p.flags = 1;
    p.accel = accel;
    p.ramp = NULL;
    Obj_Create(Sfx_GlowHandler, &p, 4, 0xA);
}
RE_HOOK(0x004D4ED0, Sfx_SpawnRing);

// A glow with half the given scale.
void __fastcall Sfx_SpawnGlow(const ObjBody* body, const HalVec3* scale, f32 seconds, f32 size, const u8* ramp,
                              u16 room)
{
    GlowParams p;
    p.body = body;
    p.color = ramp;
    p.ramp = ramp;
    p.seconds = seconds;
    if (scale != NULL)
        p.scale = *scale;
    else
        p.scale = (HalVec3){4.0f, 4.0f, 4.0f};
    p.size = (f32)((double)size * 0.0005f);
    p.room = room;
    p.unk_18 = 3.0f;
    p.accel = NULL;
    p.flags = 1;
    p.scale.x = (f32)((double)p.scale.x * 0.5f);
    p.scale.y = (f32)((double)p.scale.y * 0.5f);
    p.scale.z = (f32)((double)p.scale.z * 0.5f);
    Obj_Create(Sfx_GlowHandler, &p, 4, 0xA);
}
RE_HOOK(0x004D4FA0, Sfx_SpawnGlow);

// ---- wakes and impacts ----

ObjId __fastcall Sfx_SpawnWake(const HalVec3* pos, u32 unused, f32 start, f32 end, f32 height, f32 seconds)
{
    (void)unused;
    if (!g_WaterLoaded)
        return 0xFFFF;
    HalVec3 scale = {start, height, start};
    SplashParams p;
    p.scale = &scale;
    p.pos = pos;
    p.spin = height;
    p.owner = 0xFFFF;
    p.type = 1;
    p.rate = (f32)(1.0 / seconds);
    p.grow = (f32)((double)end - start);
    return Obj_Create(Sfx_WaterSprayHandler, &p, 1, 0xF);
}
RE_HOOK(0x004D73D0, Sfx_SpawnWake);

// The same splash as two glows, the second half as large.
void __fastcall Sfx_SpawnImpactGlows(const ObjBody* body, const HalVec3* scale, f32 seconds, const u8* color,
                                     u16 room)
{
    GlowParams p;
    p.body = body;
    p.color = color;
    p.seconds = seconds;
    p.ramp = NULL;
    if (scale != NULL)
        p.scale = *scale;
    else
        p.scale = (HalVec3){4.0f, 4.0f, 4.0f};
    p.room = room;
    p.accel = NULL;
    p.flags = 2;
    Obj_Create(Sfx_GlowHandler, &p, 4, 0xA);
    p.flags = 1;
    p.unk_18 = 3.0f;
    p.scale.x = (f32)((double)p.scale.x * 0.5f);
    p.size = 0.0005f;
    p.scale.y = (f32)((double)p.scale.y * 0.5f);
    p.scale.z = (f32)((double)p.scale.z * 0.5f);
    Obj_Create(Sfx_GlowHandler, &p, 4, 0xA);
}
RE_HOOK(0x004D4550, Sfx_SpawnImpactGlows);

// What flies up where something hits the ground. Returns 0 for land, 1 for water, 2 in levels with rooms, 3 if the
// level has neither.
u8 __fastcall Sfx_SpawnImpact(const HalVec3* pos, const HalVec3* vel, u32 id, u32 unused, u16 room,
                              const ObjBody* body)
{
    (void)unused;
    if (g_HasTerrain + g_LevelHasRooms == 0)
        return 3;
    if (!g_HasTerrain) {
        Sfx_SpawnImpactGlows(body, NULL, 1.0f, NULL, room);
        return 2;
    }
    u16 hit[10];
    f32 height = Terrain_Probe(hit, pos->x, pos->z);
    if (hit[0] != 3) {
        World_Unk_4A1C40(pos, 0, 0.02f, 0, -1);
        World_Unk_4A22A0(pos, g_GlowColor, 0.01f, 0);
        if (id == g_PlayerObjIds[0]) {
            if (!((double)g_WakeShadowTime + 0.1f >= g_Time)) {
                g_WakeShadowTime = g_Time;
                ShadowObj_CreateFading(3, pos->x, pos->z, 0x3FC00000 /* 1.5f */, 0x3FC00000, 0.5f);
            }
        }
        s32 r = (s16)Random_Next() % 100;
        if (r < 4) {
            HalVec3 up;
            up.x = -vel->z;
            up.y = (f32)(-5.0f - (double)Random_Float() * 8.0f);
            up.z = -vel->x;
            Sfx_SpawnDebris(pos, &up, 20.0f, 1.5f, 0.7f, room);
        } else if (r < 0xE) {
            Sfx_SpawnSmokeEmitter(pos, 0xFFFF, 2.5f, 3.0f, 2.0f, 0.5f);
        }
        return 0;
    }
    HalVec3 spot = {*(const f32*)(hit + 2), height, *(const f32*)(hit + 6)};
    Sfx_SpawnDustPuff(&spot, 0.01f, 0.6f);
    // The original also builds a frame along vel here and uses it for nothing.
    spot.y = (f32)((double)spot.y - 0.2f);
    Sfx_SpawnWake(&spot, 0, 0.5f, 4.0f, 10.0f, 0.4f);
    return 1;
}
RE_HOOK(0x004D70D0, Sfx_SpawnImpact);

// ---- spawns around objects and hit surfaces ----

// The top face of an object's box, scaled: one corner and the edges from it to two others.
void __fastcall Sfx_GetTopFace(ObjId id, HalVec3* corner, HalVec3* edgeA, HalVec3* edgeB, f32 scale)
{
    HalMatrix m;
    HalVec3 size, center, p;
    Frame_ToMatrix(&m, Obj_GetFrame(id), 1.0f);
    Sfx_GetObjectExtents(id, &size, &center);
    double half = (double)scale * 0.5f;
    p.x = (f32)(center.x - (double)size.x * half);
    p.y = (f32)((double)size.y * half + center.y);
    p.z = (f32)(center.z - (double)size.z * half);
    hal_MtxTransformPoint(&m, &p, corner);
    p.x = (f32)((double)size.x * half + center.x);
    p.y = (f32)((double)size.y * half + center.y);
    p.z = (f32)(center.z - (double)size.z * half);
    hal_MtxTransformPoint(&m, &p, &p);
    edgeA->x = (f32)((double)p.x - corner->x);
    edgeA->y = (f32)((double)p.y - corner->y);
    edgeA->z = (f32)((double)p.z - corner->z);
    p.x = (f32)(center.x - (double)size.x * half);
    p.y = (f32)((double)size.y * half + center.y);
    p.z = (f32)((double)size.z * half + center.z);
    hal_MtxTransformPoint(&m, &p, &p);
    edgeB->x = (f32)((double)p.x - corner->x);
    edgeB->y = (f32)((double)p.y - corner->y);
    edgeB->z = (f32)((double)p.z - corner->z);
}
RE_HOOK(0x004D8750, Sfx_GetTopFace);

// Glow and marks where something hits a surface. hit +18 points to the record: position +04, direction +10.
void __fastcall Sfx_SurfaceBurst(const u8* hit)
{
    const u8* rec = *(const u8* const*)(hit + 0x18);
    if (rec == NULL)
        return;
    ObjBody body;
    body.frame.pos = *(const HalVec3*)(rec + 4);
    body.frame.fwd.x = -*(const f32*)(rec + 0x10);
    body.frame.fwd.y = -*(const f32*)(rec + 0x14);
    body.frame.fwd.z = -*(const f32*)(rec + 0x18);
    Sfx_PerpendicularVector(&body.frame.up, &body.frame.fwd);
    HalVec3 scale = {1.0f, 2.0f, 1.0f};
    body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    Frame_Orthonormalize(&body.frame);
    Sfx_SpawnGlow(&body, &scale, 1.0f, 2.0f, NULL, 0xFFFF);
    World_Unk_4A1C40(&body.frame.pos, 1, 0.008f, 0, -1);
}
RE_HOOK(0x004D8C90, Sfx_SurfaceBurst);

void __fastcall Sfx_SpawnJet(u32 owner, const ObjBody* body, f32 a, u32 b, u32 c, f32 d, f32 seconds, u32 unused,
                             u32 e)
{
    (void)unused;
    if (!(d > 0.0f) || !((double)hal_VecLength(&body->vel) > 0.0))
        return;
    JetParams p;
    p.body = body;
    p.unk_04 = 0;
    p.unk_08 = (const void*)RE_ADDR(0x00532AAC);
    p.unk_0c = 0;
    p.unk_10 = (f32)((double)a * 0.5f);
    p.unk_14 = d;
    p.unk_18 = *(f32*)&b;
    p.unk_1c = *(f32*)&c;
    p.unk_20 = -0.5f;
    p.rate = (f32)(1.0 / seconds);
    p.unk_28 = e;
    p.unk_2c = 0.3f;
    p.owner = owner;
    p.unk_34 = 0;
    p.unk_38 = 0;
    Obj_Create((void*)(uintptr_t)RE_CODE(0x00402964), &p, 4, 0xF);
}
RE_HOOK(0x004D94A0, Sfx_SpawnJet);

void __fastcall Sfx_SpawnWaterJet(u32 owner, const ObjBody* body, u32 a, u32 b, u32 c, f32 d, f32 seconds, u32 unused,
                                  u32 e, u32 f)
{
    (void)a;
    (void)b;
    (void)c;
    (void)unused;
    if (!g_WaterLoaded || !(d > 0.0f) || !((double)hal_VecLength(&body->vel) > 0.0))
        return;
    Sfx_Unk_4D9620(owner, body, 0, e, (f32)(1.0 / seconds), (const void*)RE_ADDR(0x0054CDC0), f);
}
RE_HOOK(0x004D9590, Sfx_SpawnWaterJet);

typedef struct TrailSpawnParams {
    ObjId obj;
    s16 count;
    u8 locator;             // +06
    u32 group;              // +08
    u32 unk_0c;             // +0c
    u32 unk_10;             // 0
    u32 unk_14;
    u8 unk_18, unk_19;
    ObjFrame frame;         // +1c the locator
} TrailSpawnParams;         // 0x4c (with padding)

// Starts the trail object at a locator of an object's model.
ObjId __fastcall Sfx_SpawnLocatorTrail(ObjId id, s16 count, u32 a, const char* name, u32 n, u32 b, u8 c)
{
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || obj->inst == NULL)
        return 0xFFFF;
    TrailSpawnParams p;
    if (!Model_GetLocatorFrameEx((u8*)obj->inst, name, n & 0xFF, &p.group, &p.frame, NULL, 0))
        return 0xFFFF;
    p.locator = (u8)n;
    p.obj = id;
    p.unk_18 = c;
    p.unk_19 = 0;
    p.unk_10 = 0;
    p.count = count < 1 ? 1 : count;
    p.unk_0c = a;
    p.unk_14 = b;
    return Obj_Create((void*)(uintptr_t)RE_CODE(0x004D3560), &p, 4, (u8)(obj->priority + 1));
}
RE_HOOK(0x004D4430, Sfx_SpawnLocatorTrail);
