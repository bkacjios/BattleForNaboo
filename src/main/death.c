// What a destroyed scenery object leaves behind.
#include "re/hook.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/random.h"
#include "main/sfx.h"
#include "sound/sound.h"
#include "weapons/explosions.h"
#include "world/l3d.h"

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_ObjFreeTop        RE_GLOBAL(0x00543C68, s32)
#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_GlowColor         RE_GLOBAL(0x0054CD30, u32)
#define k_CrashSounds       RE_ARRAY(0x0051C390, u32)       // [4]

RE_FUNC(0x0040D810, u32, __cdecl, hal_Get0x32000, (void));
RE_FUNC(0x004D6E30, ObjId, __fastcall, Sfx_Unk_4D6E30,
        (const HalVec3* pos, ObjId owner, f32 a, f32 size, f32 b, f32 c));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));

// The largest of the object's three scales.
static f32 LargestScale(const u8* def)
{
    const f32* s = (const f32*)(def + 0x28);
    f32 m = !(s[1] >= s[0]) ? s[0] : s[1];
    return m > s[2] ? m : s[2];
}

// A given size, or one from the object's largest scale.
static f32 SizeOr(f32 given, const u8* def)
{
    return given > 0.0f ? given : LargestScale(def);
}

void __fastcall Wreck_Sound(const HalVec3* pos)
{
    if (g_StartLevel != 0x10)
        Sfx_PlayAt(pos, 0x1D);
    else
        Sfx_PlayAt(pos, k_CrashSounds[Random_Next() & 3]);
}
RE_HOOK(0x004EE450, Wreck_Sound);

// Several explosions about a point.
void __fastcall Wreck_Cluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 size, f32 size2)
{
    if (!(g_ObjFreeTop > max + 10))
        return;
    s32 count = min;
    if (max - min > 0)
        count = (s16)Random_Next() % (max - min) + min;
    f32 span = (f32)((long double)size2 - size);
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
    const u8* rec = *(const u8* const*)mem;
    const WreckDef* def = (const WreckDef*)rec;
    const HalVec3* pos = (const HalVec3*)(rec + 0x10);
    const f32* scale = (const f32*)(rec + 0x28);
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
            size.x = (f32)((long double)scale[0] * 1.5f);
            size.y = (f32)((long double)scale[1] * 1.5f);
            size.z = (f32)((long double)scale[2] * 1.5f);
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
        Sfx_Unk_4DAA00(pos, def->debrisKind, size, def->debrisCount, 5.0f, 1.0f, def->debrisLow,
                       (f32)((long double)def->debrisHigh - def->debrisLow), 1.0f, 1.0f, life,
                       (f32)((long double)life * 0.2f), 5, 0x32, 0xFFFF);
    }
}
RE_HOOK(0x004EDFD0, Wreck_Explode);

// The message an object sends itself once its delay has passed.
static void TakeDamage(GameObj* obj)
{
    struct {
        u32 a, b;
        u16 kind, d;
        u32 e, f, g, h;
        u32 i;
    } hit = { 0xFFFF, 0xFFFF, 6, 0xFFFF, 0, 0, 0, 0, 0xFFFFFFFF };
    msg_SendToList(obj->id, 5, &hit);
}

s32 __fastcall Wreck_Handler(GameObj* obj, s32 msg, void* data)
{
    struct {
        const u8* def;
        u32 unk_04;
        f32 delay;
    }* m = obj->mem;
    switch ((u16)msg) {
    case 1:
        m->def = data;
        m->delay = ((const WreckDef*)data)->delay;
        List_Insert(g_FadingList, obj);
        return 1;
    case 2:
    case 4:
        return 1;
    case 3:
        if (m->delay >= 0.0f) {
            long double t = (long double)m->delay - *(const f32*)data;
            m->delay = (f32)t;
            if (!(t > 0.0f))
                TakeDamage(obj);
        }
        return 1;
    case 5:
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
    const u8* def;
    f32 delay;
    ObjFrame frame;                 // +0c
    HalVec3 scale;                  // +30
} RuinMem;

void __fastcall Ruin_Effects(GameObj* obj, void* mem)
{
    (void)obj;
    const RuinMem* m = mem;
    const u8* rec = m->def;
    const RuinDef* def = (const RuinDef*)rec;
    const f32* scale = (const f32*)(rec + 0x28);
    HalVec3 pos = *(const HalVec3*)(rec + 0x10);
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
        Sfx_Unk_4D6E30(&pos, owner, def->fireA, SizeOr(def->fireSize, rec), def->fireB, def->fireC);
    if (def->craftSmoke && frame != NULL)
        Craft_SpawnSmoke(owner, frame, def->craftSmokeLife, def->craftSmokeRate, SizeOr(def->craftSmokeSize, rec));
    if (def->splash && g_HasGround) {
        pos.y = (f32)Sfx_GroundHeight(1, pos.x, pos.z);
        long double wide = (long double)(!(scale[2] >= scale[0]) ? scale[0] : scale[2]) * 0.008f;
        f32 end = (f32)wide;
        long double v = wide * def->splashStart;
        f32 start = v > 0.0001f ? (f32)v : 0.0001f;
        v = (long double)scale[1] * 0.5f;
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
        long double v = (long double)(!(scale[2] >= scale[0]) ? scale[0] : scale[2]) * 0.008f;
        f32 size = v > 0.00001f ? (f32)v : 0.00001f;
        Sfx_SpawnDustPuff(&pos, size, rise);
    }
}
RE_HOOK(0x004EE7A0, Ruin_Effects);

s32 __fastcall Ruin_Handler(GameObj* obj, s32 msg, void* data)
{
    RuinMem* m = obj->mem;
    switch ((u16)msg) {
    case 1: {
        const u8* rec = data;
        m->def = rec;
        m->delay = ((const RuinDef*)data)->delay;
        m->frame.pos = *(const HalVec3*)(rec + 0x10);
        const f32* rot = (const f32*)(rec + 0x1C);
        Frame_SetRotation(&m->frame, rot[0], rot[1], rot[2]);
        m->scale = *(const HalVec3*)(m->def + 0x28);
        obj->frame = &m->frame;
        List_Insert(g_FadingList, obj);
        return 1;
    }
    case 2:
    case 4:
        return 1;
    case 3:
        if (m->delay >= 0.0f) {
            long double t = (long double)m->delay - *(const f32*)data;
            m->delay = (f32)t;
            if (!(t > 0.0f))
                TakeDamage(obj);
        }
        return 1;
    case 5:
        if (g_ObjFreeTop > 20 && hal_Get0x32000() > 0xA000)
            Ruin_Effects(obj, m);
        Obj_Delete(obj->id);
        return 1;
    }
    return 0;
}
RE_HOOK(0x004EE5D0, Ruin_Handler);
