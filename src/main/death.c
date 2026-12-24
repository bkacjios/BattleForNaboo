// What a destroyed scenery object leaves behind.
#include "re/hook.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/random.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "main/sfx.h"
#include "sound/sound.h"
#include "weapons/shot.h"
#include "weapons/explosions.h"
#include "world/l3d.h"

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_ObjFreeTop        RE_GLOBAL(0x00543C68, s32)
#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_GlowColor         RE_GLOBAL(0x0054CD30, u32)
#define k_CrashSounds       RE_ARRAY(0x0051C390, u32)       // [4]

RE_FUNC(0x0040D810, u32, __cdecl, hal_Get0x32000, (void));

// The largest of the object's three scales.
static f32 LargestScale(const LevelActor* actor)
{
    const f32* s = &actor->scale.x;
    f32 m = !(s[1] >= s[0]) ? s[0] : s[1];
    return m > s[2] ? m : s[2];
}

// A given size, or one from the object's largest scale.
static f32 SizeOr(f32 given, const LevelActor* actor)
{
    return given > 0.0f ? given : LargestScale(actor);
}

void __fastcall Wreck_Sound(const HalVec3* pos)
{
    if (g_StartLevel != LEVEL_BATTLE_FOR_NABOO)
        Sfx_PlayAt(pos, 0x1D);
    else
        Sfx_PlayAt(pos, k_CrashSounds[Random_Next() & 3]);
}
RE_HOOK(0x004EE450, Wreck_Sound);

// A jump to Sfx_PlayAt that the wreck states call.
void __fastcall Wreck_PlayAt(const HalVec3* pos, u32 sound)
{
    Sfx_PlayAt(pos, sound);
}
RE_HOOK(0x004EE490, Wreck_PlayAt);

// Several explosions about a point.
void __fastcall Wreck_Cluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 size, f32 size2)
{
    if (!(g_ObjFreeTop > max + 10))
        return;
    s32 count = min;
    if (max - min > 0)
        count = (s16)Random_Next() % (max - min) + min;
    f32 span = hal_Rounded((f32)((long double)size2 - size));
    for (s32 i = 0; i < count; i++) {
        HalVec3 v;
        Sfx_RandomUnitVector(&v);
        long double d = ((long double)Random_Float() - 0.5f) * radius;
        d += d;
        v.x = (f32)(v.x * d + pos->x);
        v.y = (f32)(v.y * d + pos->y);
        v.z = (f32)(v.z * d + pos->z);
        f32 a = (f32)((long double)Random_Float() * 0.2f);
        f32 s = (f32)((long double)Random_Float() * span + size);
        Explosion_SpawnKind1(&v, i == 0, s, *(const u32*)&a, 0xFFFFFFFF);
    }
}
RE_HOOK(0x004EE4B0, Wreck_Cluster);

void __fastcall Wreck_Explode(GameObj* obj, void* mem)
{
    (void)obj;
    const WreckDef* def = *(const WreckDef* const*)mem;
    const LevelActor* rec = (const LevelActor*)def;
    const HalVec3* pos = &rec->pos;
    const HalVec3* scale = &rec->scale;
    if (def->explode) {
        f32 size = def->explosionSize;
        if (!(size > 0.0f)) {
            size = (f32)((long double)LargestScale(rec) * 0.015f);
            if (!(size > 0.0f))
                size = 0.0001f;
        }
        Explosion_SpawnKind1(pos, 1, size, 0, 0xFFFFFFFF);
        Wreck_Sound(pos);
    }
    def = *(const WreckDef* const*)mem;
    if (def->pair) {
        Explosion_SpawnPair(pos, 0, def->pairSize, def->pairSize2);
        Sfx_PlayAt(pos, 0x1F);
    }
    if (def->cluster) {
        f32 radius = LargestScale(rec);
        long double s = (long double)def->clusterSize * 0.2f;
        Wreck_Cluster(pos, def->clusterMin, radius, def->clusterMax, (f32)s, (f32)(s * 1.2f));
        Sfx_PlayAt(pos, 0x30);
    }
    if (def->flash) {
        if (def->flashKind == 2) {
            ObjBody body;
            body.frame.pos = *pos;
            body.frame.fwd = (HalVec3){ 0.0f, 0.0f, 1.0f };
            body.frame.up = (HalVec3){ 0.0f, 1.0f, 0.0f };
            body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
            HalVec3 size;
            size.x = (f32)((long double)scale->x * 1.5f);
            size.y = (f32)((long double)scale->y * 1.5f);
            size.z = (f32)((long double)scale->z * 1.5f);
            Sfx_SpawnGlow(&body, &size, def->flashSeconds, 3.0f, NULL, 0xFFFF);
        } else {
            u32 type = (def->flashOnGround ? 0x8000u : 0u) | (def->flashKind != 0 ? 1u : 2u);
            f32 size = LargestScale(rec);
            Sfx_SpawnExplosionFlash(type, pos, NULL, NULL, (f32)((long double)size * def->flashScale), size, 1.0f,
                                    def->flashSeconds);
        }
    }
    if (def->debris) {
        f32 size = LargestScale(rec);
        f32 life = def->debrisLife;
        Sfx_SpawnDebrisCluster(pos, def->debrisKind, size, def->debrisCount, 5.0f, 1.0f, def->debrisLow,
                       (f32)((long double)def->debrisHigh - def->debrisLow), 1.0f, 1.0f, life,
                       (f32)((long double)life * 0.2f), 5, 0x32, 0xFFFF);
    }
}
RE_HOOK(0x004EDFD0, Wreck_Explode);

// The message an object sends itself once its delay has passed.
static void TakeDamage(GameObj* obj)
{
    DamageMsg hit = { 0xFFFF, 0xFFFF, 6, 0xFFFF, { 0.0f, 0.0f, 0.0f }, NULL, -1 };
    msg_SendToList(obj->id, 5 /* MSG_HIT */, &hit);
}

s32 __fastcall Wreck_Handler(GameObj* obj, s32 msg, void* data)
{
    struct {
        const WreckDef* def;
        u32 unk_04;
        f32 delay;
    }* m = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        m->def = data;
        m->delay = ((const WreckDef*)data)->delay;
        List_Insert(g_FadingList, obj);
        return 1;
    case MSG_DESTROY:
    case MSG_4:
        return 1;
    case MSG_UPDATE:
        if (m->delay >= 0.0f) {
            long double t = (long double)m->delay - *(const f32*)data;
            m->delay = (f32)t;
            if (!(t > 0.0f))
                TakeDamage(obj);
        }
        return 1;
    case 5 /* MSG_HIT */:
        if (g_ObjFreeTop > 20 && hal_Get0x32000() > 0xA000)
            Wreck_Explode(obj, m);
        Obj_Delete(obj->id);
        return 1;
    }
    return 0;
}
RE_HOOK(0x004EDE50, Wreck_Handler);

typedef struct RuinMem {
    u32 unk_00;
    const RuinDef* def;
    f32 delay;
    ObjFrame frame;                 // +0c
    HalVec3 scale;                  // +30
} RuinMem;

void __fastcall Ruin_Effects(GameObj* obj, void* mem)
{
    (void)obj;
    const RuinMem* m = mem;
    const RuinDef* def = m->def;
    const LevelActor* rec = (const LevelActor*)def;
    const HalVec3* scale = &rec->scale;
    HalVec3 pos = rec->pos;
    ObjId owner = 0xFFFF;
    // Quirk: without an object to follow, the original passes whatever its stack holds as the frame for the craft
    // smoke; here there is none.
    const ObjFrame* frame = NULL;
    if (def->owner != 0xFFFF) {
        const LevelActor* a = L3d_GetById((u16)def->owner);
        if (a != NULL && a->objId != 0xFFFF) {
            owner = a->objId;
            frame = Obj_GetFrame(owner);
            if (frame != NULL)
                pos = frame->pos;
        }
    }
    if (def->smoke)
        Sfx_SpawnSmokeEmitter(&pos, owner, def->smokeAmount, SizeOr(def->smokeSize, rec), def->smokeSeconds,
                              def->smokeLimit);
    if (def->fire)
        Sfx_SpawnFireEmitter(&pos, owner, def->fireA, SizeOr(def->fireSize, rec), def->fireB, def->fireC);
    if (def->craftSmoke && frame != NULL)
        Craft_SpawnSmoke(owner, frame, def->craftSmokeLife, def->craftSmokeRate, SizeOr(def->craftSmokeSize, rec));
    if (def->splash && g_HasGround) {
        pos.y = (f32)Sfx_GroundHeight(1, pos.x, pos.z);
        long double wide = (long double)(!(scale->z >= scale->x) ? scale->x : scale->z) * 0.008f;
        f32 end = (f32)wide;
        long double v = wide * def->splashStart;
        f32 start = v > 0.0001f ? (f32)v : 0.0001f;
        v = (long double)scale->y * 0.5f;
        f32 spin = v < 0.0001f ? 0.0001f : (f32)v;
        v = (long double)spin * def->splashHeight;
        f32 height = v < 0.0001f ? 0.0001f : (f32)v;
        Sfx_SpawnWaterSplash(&pos, start, end, height, spin, def->splashSeconds);
    }
    if (def->puff) {
        u32 color;
        const s32* c = def->puffColor;
        if (c[0] != -1 && c[1] != -1 && c[2] != -1 && c[3] != -1)
            color = (u8)c[0] | (u32)(u8)c[1] << 8 | (u32)(u8)c[2] << 16 | (u32)(u8)c[3] << 24;
        else
            color = g_GlowColor;
        f32 size = (f32)((long double)SizeOr(def->puffSize, rec) * 0.002f);
        Vapour_Spawn(&pos, &color, size, 15.0f, 0.2f, 0xFFFF, NULL);
    }
    if (def->dust) {
        f32 rise = def->dustRise;
        if (!(rise > 0.0001f))
            rise = 0.0001f;
        long double v = (long double)(!(scale->z >= scale->x) ? scale->x : scale->z) * 0.008f;
        f32 size = v > 0.00001f ? (f32)v : 0.00001f;
        Sfx_SpawnDustPuff(&pos, size, rise);
    }
}
RE_HOOK(0x004EE7A0, Ruin_Effects);

s32 __fastcall Ruin_Handler(GameObj* obj, s32 msg, void* data)
{
    RuinMem* m = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        const LevelActor* rec = data;
        m->def = data;
        m->delay = m->def->delay;
        m->frame.pos = rec->pos;
        Frame_SetRotation(&m->frame, rec->euler.x, rec->euler.y, rec->euler.z);
        m->scale = ((const LevelActor*)m->def)->scale;
        obj->frame = &m->frame;
        List_Insert(g_FadingList, obj);
        return 1;
    }
    case MSG_DESTROY:
    case MSG_4:
        return 1;
    case MSG_UPDATE:
        if (m->delay >= 0.0f) {
            long double t = (long double)m->delay - *(const f32*)data;
            m->delay = (f32)t;
            if (!(t > 0.0f))
                TakeDamage(obj);
        }
        return 1;
    case 5 /* MSG_HIT */:
        if (g_ObjFreeTop > 20 && hal_Get0x32000() > 0xA000)
            Ruin_Effects(obj, m);
        Obj_Delete(obj->id);
        return 1;
    }
    return 0;
}
RE_HOOK(0x004EE5D0, Ruin_Handler);
