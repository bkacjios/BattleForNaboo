// The level models "cg%s" and the fires on the parts of the core.
#include <string.h>
#include "ai/level_scenery.h"
#include "ai/handler_local.h"
#include "ai/static_actor.h"
#include "camera/camera.h"
#include "main/collide.h"
#include "main/frame.h"
#include "main/glows.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_local.h"
#include "sound/sound.h"
#include "main/random.h"
#include "main/sfx_emitters.h"
#include "weapons/explosions.h"

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
#define g_InCutscene    RE_GLOBAL(0x005430FC, u8)
#define g_CoreParts     RE_ARRAY(0x00549DD0, CorePart)          // [5]
RE_VAR(0x0054C52C, LevelActor* P32* P32, g_StaticActors);
RE_VAR_DEF(0x0054C52C, 4, LevelActor* P32* P32, g_StaticActors);
RE_VAR(0x005499AC, StaticActor* P32, g_StaticTable);
#define g_CoreHits           RE_GLOBAL(0x00543818, u16)              // hits the player has finished the parts with

u32 __fastcall LevelScenery_Handler(GameObj* obj, u16 msg, void* data)
{
    LevelScenery* s = obj->mem;
    switch (msg) {
    case 6: {
        char name[0x10];
        crt_sprintf(name, "cg%s", ((const LevelActor*)data)->model);
        Actor_LoadCraftModel(name);
        return 0;
    }
    case 1: {
        LevelActor* actor = data;
        s->actor = actor;
        ModelDef* def = Model_FindSimple(actor->model);
        obj->inst = Model_InitSimpleInst(def, (ModelInst*)s->inst);
        ModelInst* inst = obj->inst;
        s->scale = (f32)((long double)*(const f32*)&inst->def->unk_3c * actor->scale.x);
        obj->frame = (ObjFrame*)&s->body;
        Frame_SetRotation(obj->frame, actor->euler.x, actor->euler.y, actor->euler.z);
        s->body.frame.pos = actor->pos;
        s->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        Frame_ToMatrix(&((ModelInst*)obj->inst)->nodes[0].node.data->local, obj->frame, s->scale);
        ((ModelInst*)obj->inst)->lodDist = actor->range;
        const f32* sphere = Model_GetBoundingSphere(obj->inst);
        s->centre = (HalVec3){ sphere[0], sphere[1], sphere[2] };
        s->radius = (f32)__builtin_sqrtl(sphere[3]);
        ((ModelInst*)obj->inst)->nodes[0].draw.objects->renderFlags |= 8;
        List_Insert(g_ObjLists[1], obj);
        if (g_InCutscene)
            break;
        char name[0x10];
        crt_sprintf(name, "cg%s", actor->model);
        ModelInst* shape = Model_CreateInst(name, NULL);
        if (shape != NULL) {
            shape->nodes[0].draw.local = ((ModelInst*)obj->inst)->nodes[0].draw.local;
            CollideMesh_Add(obj->id, shape);
            Model_FreeInst(shape);
        }
        if (strcmp(actor->model, "core") != 0)
            break;
        for (s32 i = 0; i < 5; i++) {
            if (i == 2)
                continue;
            CorePart* part = &g_CoreParts[i];
            part->hits = 0;
            CoreFireParams params = { part->actor, (u8)i };
            part->fire = Obj_Create((void*)CoreFire_Handler, &params, 1, 100);
        }
        break;
    }
    case 2:
        if (!g_InCutscene)
            CollideMesh_Remove(obj->id);
        Model_FreeInst(obj->inst);
        if (!(s->actor->flags & 0xc00))
            Spawn_AddToGrid(s->actor);
        break;
    case 4:
        Model_Draw(data, obj->inst, &s->centre, s->radius, 3);
        break;
    case 5:
        if (RE_AT((const u8*)data + 8, u16) != 0xffff)
            Sfx_DamageEffect(data, 0);
        break;
    }
    return 1;
}
RE_HOOK(0x0046C3C0, LevelScenery_Handler);

// Explodes points of a part of the core, faster the more it has been hit.
u32 __fastcall CoreFire_Handler(GameObj* obj, u16 msg, void* data)
{
    CoreFire* f = obj->mem;
    switch (msg) {
    case 1: {
        const CoreFireParams* params = data;
        f->part = params->part;
        f->actor = params->actor;
        f->timer = 0.0f;
        List_Insert(g_FadingList, obj);
        break;
    }
    case 3: {
        u16 index = f->part;
        const CorePart* part = &g_CoreParts[index];
        if (part->done) {
            Obj_Delete(obj->id);
            break;
        }
        if (part->hits == 0)
            break;
        long double left = (long double)f->timer - ((const FxUpdate*)data)->seconds;
        f->timer = (f32)left;
        if (left > 0.0f)
            break;
        s32 hits = (s16)part->hits;
        if (index != 4) {
            long double t = (long double)2.0f / hits;
            f->timer = (f32)t;
            if (t < 0.04f)
                f->timer = 0.04f;
        } else {
            s32 tens = hits / 10;
            f->timer = tens != 0 ? (f32)((long double)2.0f / tens) : 1.0f;
            if (f->timer < 0.04f)
                f->timer = 0.04f;
        }
        StaticSlot* slot = StaticActor_GetSlot(f->actor);
        if (slot != NULL) {
            ObjBody box;
            HalVec3 at;
            Scenery_Box(slot->inst, &box);
            Scenery_RandomFacePoint(slot->inst, &box, &at, NULL, 0.98f);
            Explosion_SpawnPair(&at, 0, 0.03f, 0.055f);
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0046C720, CoreFire_Handler);

// A random point on the faces of the box that the camera sees. local, when given, gets it in the frame of the box.
void __fastcall Scenery_RandomFacePoint(const ModelInst* inst, const ObjBody* box, HalVec3* out, HalVec3* local,
                                        f32 shrink)
{
    const Camera* camera = Camera_Get(0);
    HalVec3 d;
    d.x = (f32)((long double)box->frame.pos.x - camera->body.frame.pos.x);
    d.y = (f32)((long double)box->frame.pos.y - camera->body.frame.pos.y);
    d.z = (f32)((long double)box->frame.pos.z - camera->body.frame.pos.z);
    long double length = hal_VecLength(&d);
    if (!(__builtin_islessgreater(length, 0.0L))) {
        *out = box->frame.pos;
        return;
    }
    d.x = (f32)(d.x / length);
    d.y = (f32)(d.y / length);
    d.z = (f32)(d.z / length);
    f32 ahead = (f32)hal_VecDot(&box->frame.fwd, &d);
    f32 above = (f32)hal_VecDot(&box->frame.up, &d);
    HalVec3 right;
    hal_VecCross(&right, &box->frame.up, &box->frame.fwd);
    f32 aside = (f32)hal_VecDot(&right, &d);
    HalVec3 size, centre;
    Scenery_LocalBox(inst, &box->frame, &size, &centre);

    HalVec3 p = right;
    long double z;
    switch ((s32)(s16)Random_Next() % 3) {
    case 2:     // a side
        p.x = (f32)((long double)size.x * shrink * (aside < 0.0f ? 0.5f : -0.5f));
        {
            long double v = (Random_Float() - 0.5f) * ((long double)size.y * shrink * 0.5f);
            p.y = (f32)(v + v);
            v = (Random_Float() - 0.5f) * ((long double)size.z * shrink * 0.5f);
            z = v + v;
        }
        break;
    case 1: {   // the top or the bottom
        long double v = (Random_Float() - 0.5f) * ((long double)size.x * shrink * 0.5f);
        p.x = (f32)(v + v);
        p.y = (f32)((long double)size.y * shrink * (above < 0.0f ? 0.5f : -0.5f));
        v = (Random_Float() - 0.5f) * ((long double)size.z * shrink * 0.5f);
        z = v + v;
        break;
    }
    default: {  // the front or the back
        long double v = (Random_Float() - 0.5f) * ((long double)size.x * shrink * 0.5f);
        p.x = (f32)(v + v);
        v = (Random_Float() - 0.5f) * ((long double)size.y * shrink * 0.5f);
        p.y = (f32)(v + v);
        z = (long double)size.z * shrink * (ahead < 0.0f ? 0.5f : -0.5f);
        break;
    }
    }
    p.x = (f32)((long double)centre.x + p.x);
    p.y = (f32)((long double)centre.y + p.y);
    p.z = (f32)(centre.z + z);
    if (local != NULL)
        *local = p;
    HalMatrix m;
    Frame_ToMatrix(&m, &box->frame, 1.0f);
    hal_MtxTransformPoint(&m, &p, out);
}
RE_HOOK(0x0046C920, Scenery_RandomFacePoint);

// The corners of the model's box (in unk_68 of the definition), placed by the instance.
static void Scenery_Corners(const ModelInst* inst, const HalMatrix* m, HalVec3* lo, HalVec3* hi)
{
    hal_MtxTransformPoint(m, (const HalVec3*)(inst->def->unk_68), lo);
    hal_MtxTransformPoint(m, (const HalVec3*)(inst->def->unk_68 + 0xc), hi);
}

// The size of the model's own box, each axis by the length of its column of the matrix.
static void Scenery_Size(const ModelInst* inst, const HalMatrix* m, HalVec3* size, s32 back)
{
    const HalVec3* lo = (const HalVec3*)(inst->def->unk_68);
    const HalVec3* hi = (const HalVec3*)(inst->def->unk_68 + 0xc);
    const f32* f = (const f32*)m;
    f32* out = &size->x;
    for (s32 i = 0; i < 3; i++) {
        s32 first = i >= back ? 6 : 0; // the order of the sum shows at the lower precisions
        long double length = __builtin_sqrtl((long double)f[i + first] * f[i + first]
                                             + (long double)f[i + 3] * f[i + 3]
                                             + (long double)f[i + 6 - first] * f[i + 6 - first]);
        out[i] = (f32)(((long double)(&hi->x)[i] - (&lo->x)[i]) * length);
    }
}

static void Scenery_Middle(const HalVec3* lo, const HalVec3* hi, HalVec3* out)
{
    out->x = (f32)(((long double)hi->x - lo->x) * 0.5f + lo->x);
    out->y = (f32)(((long double)hi->y - lo->y) * 0.5f + lo->y);
    out->z = (f32)(((long double)hi->z - lo->z) * 0.5f + lo->z);
}

// The size of the model's box, and its middle in the space of frame.
void __fastcall Scenery_LocalBox(const ModelInst* inst, const ObjFrame* frame, HalVec3* size, HalVec3* centre)
{
    const HalMatrix* m = &inst->nodes[0].draw.local;
    HalVec3 lo, hi;
    Scenery_Corners(inst, m, &lo, &hi);
    Scenery_Size(inst, m, size, 3);
    if (centre != NULL) {
        Scenery_Middle(&lo, &hi, centre);
        HalMatrix placed, inverse;
        Frame_ToMatrix(&placed, frame, 1.0f);
        hal_MtxInverse(&inverse, &placed);
        hal_MtxTransformPoint(&inverse, centre, centre);
    }
}
RE_HOOK(0x0046CC60, Scenery_LocalBox);

// The box of the model in the world: middle, directions and size (in vel).
void __fastcall Scenery_Box(const ModelInst* inst, ObjBody* out)
{
    const HalMatrix* m = &inst->nodes[0].draw.local;
    const f32* f = (const f32*)m;
    HalVec3 lo, hi;
    Scenery_Corners(inst, m, &lo, &hi);
    out->frame.fwd = (HalVec3){ f[2], f[5], f[8] };
    hal_VecNormalize(&out->frame.fwd);
    out->frame.up = (HalVec3){ f[1], f[4], f[7] };
    hal_VecNormalize(&out->frame.up);
    Scenery_Size(inst, m, &out->vel, 1);
    Scenery_Middle(&lo, &hi, &out->frame.pos);
}
RE_HOOK(0x0046CDF0, Scenery_Box);

u32 __fastcall StaticActor_Handler2A(u32 index, u32 msg, void* data)
{
    StaticActor* st = &g_StaticTable[index];
    LevelActor* actor = g_StaticActors[index];
    switch ((u16)msg) {
    case 6:
        Actor_LoadCraftModel(((const LevelActor*)data)->model);
        break;
    case 1: {
        st->flags |= 0x10;
        if (actor->flags & 0x2000) {
            st->flags &= 0xf0;
            StaticSlot* slot = StaticActor_GetSlot(index);
            if (slot != NULL && Model_ShowShadow(slot->inst)) {
                st->flags |= 2;
                if (RE_AT((const u8*)actor + 0x68, u32) != 0)
                    st->flags |= 1;
                ModelGlow_Free(slot->inst);
            }
        }
        const char* name = (const char*)st->model;
        if (strcmp(name, "tractor01_ft") == 0 || strcmp(name, "tractor02_ft") == 0
            || strcmp(name, "tractor04_ft") == 0) {
            CorePart* part = &g_CoreParts[(s8)name[8] - '1'];
            part->actor = (u16)index;
            part->done = (actor->flags & 0x2000) ? 1 : 0;
        } else if (strcmp(name, "deckbase2") == 0) {
            g_CoreParts[4].actor = (u16)index;
            g_CoreParts[4].done = (actor->flags >> 13) & 1;
        }
        return 1;
    }
    case 4: {
        StaticSlot* slot = StaticActor_GetSlot(index);
        long double left = (long double)slot->timer - RE_AT((const u8*)data + 0x290, f32);
        slot->timer = (f32)left;
        if (left > 0.0f)
            return 1;
        st->flags &= 0xe0;
        if (Model_ShowShadow(slot->inst)) {
            st->flags |= 2;
            if (RE_AT((const u8*)actor + 0x68, u32) != 0)
                st->flags |= 1;
            ModelGlow_Free(slot->inst);
        }
        return 1;
    }
    case 5: {
        u32 part = 0;
        u8 isPart = 0;
        if (g_CoreParts[0].actor == (u16)index) {
            part = 0;
            isPart = 1;
        } else if (g_CoreParts[1].actor == (u16)index) {
            part = 1;
            isPart = 1;
        } else if (g_CoreParts[3].actor == (u16)index) {
            part = 3;
            isPart = 1;
        } else if (g_CoreParts[4].actor == (u16)index) {
            part = 4;
            isPart = 1;
        }
        if (actor->value <= 0) {
            isPart = 0;
            Sfx_DamageEffect(data, 0);
        } else if (!isPart) {
            Sfx_DamageEffect(data, 0);
        } else {
            g_CoreParts[part].hits++;
            Scenery_HitSparks(data);
        }
        if (actor->value <= 0)
            return 1;
        actor->value -= RE_AT((const u8*)data + 0xa, u16);
        if (actor->value > 0)
            return 1;
        StaticSlot* slot = StaticActor_GetSlot(index);
        if (slot != NULL) {
            slot->timer = 0.4f;
            st->flags |= 8;
        }
        actor->flags |= 0x2000;
        if (RE_AT((const u8*)actor + 0x68, u32) == 0)
            st->flags &= 0xfe;
        ObjBody box;
        Scenery_Box(StaticActor_GetSlot(index)->inst, &box);
        if (isPart && g_CoreParts[part].fire != 0xffff) {
            g_CoreParts[part].done = 1;
            Obj_Delete(g_CoreParts[part].fire);
            g_CoreParts[part].fire = 0xffff;
        }
        if (isPart && part == 4)
            Scenery_BigBurst((f32)__builtin_sqrtl(st->radius2), &box);
        else
            Scenery_Burst((f32)__builtin_sqrtl(st->radius2), &box);
        Sfx_PlayAt(&st->pos, 0x30);
        if (RE_AT((const u8*)data + 4, u32) == g_PlayerObjIds[0])
            g_CoreHits++;
        return 1;
    }
    }
    return 0;
}
RE_HOOK(0x0046CF80, StaticActor_Handler2A);

static const SfxTransform* Scenery_Transform(const ObjBody* box)
{
    return (const SfxTransform*)box;
}

// The explosion of a part of the core or a tractor.
void __stdcall Scenery_Burst(f32 size, const ObjBody* box)
{
    Sfx_SpawnShockwave(0x8002, Scenery_Transform(box), NULL, 0.6f, 1.0f, 0.8f);
    f32 half = (f32)((long double)size * 0.5f);
    Sfx_SpawnExplosionCluster(&box->frame.pos, 0xa, half, 0x10, 0.5f, 1.0f);
    const Camera* camera = Camera_Get(0);
    HalVec3 at;
    at.x = (f32)((long double)box->frame.pos.x - (long double)half * camera->body.frame.fwd.x);
    at.y = (f32)((long double)box->frame.pos.y - (long double)half * camera->body.frame.fwd.y);
    at.z = (f32)((long double)box->frame.pos.z - (long double)half * camera->body.frame.fwd.z);
    Explosion_Spawn(&at, 1, (f32)((long double)half * 0.05f), Handler_Bits(0.3f), 0xffffffff);
}
RE_HOOK(0x0046D4F0, Scenery_Burst);

// The explosion of the deck.
void __stdcall Scenery_BigBurst(f32 size, const ObjBody* box)
{
    Sfx_SpawnShockwave(0x8002, Scenery_Transform(box), NULL, 0.6f, 1.0f, 0.8f);
    Sfx_SpawnExplosionCluster(&box->frame.pos, 0xe, (f32)((long double)size * 0.5f), 0x16, 1.5f, 2.0f);
    Sfx_SpawnExplosionFlash(1, &box->frame.pos, NULL, NULL, 40.0f, 200.0f, 1.0f, 1.0f);
    Camera_Get(0);
}
RE_HOOK(0x0046D5D0, Scenery_BigBurst);

// A hit on a part of the core: an explosion and a glow along the hit plane.
void __fastcall Scenery_HitSparks(const u8* damage)
{
    u8 colour[4] = { 0, 0xff, 0, 0xff };
    const u8* hit = (const u8*)(uintptr_t)RE_AT(damage + 0x18, u32);
    Explosion_SpawnDouble((const HalVec3*)(hit + 4), (u32)(uintptr_t)colour, 0.01f);
    long double distance = Sfx_DistanceToView((const HalVec3*)(hit + 4));
    f32 size = 1.0f;
    if (!(distance < 16.0f)) {
        long double s = distance * 0.0625f;
        size = (f32)s;
        if (s > 6.0f)
            size = 6.0f;
    }
    hit = (const u8*)(uintptr_t)RE_AT(damage + 0x18, u32);
    ObjBody body;
    body.frame.pos = *(const HalVec3*)(hit + 4);
    body.frame.fwd.x = -RE_AT(hit + 0x10, f32);
    body.frame.fwd.y = -RE_AT(hit + 0x14, f32);
    body.frame.fwd.z = -RE_AT(hit + 0x18, f32);
    Sfx_PerpendicularVector(&body.frame.up, &body.frame.fwd);
    body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
    Frame_Orthonormalize(&body.frame);
    HalVec3 scale = { 8.0f, 8.0f, 8.0f };
    Sfx_SpawnGlow(&body, &scale, 1.0f, size, (const u8*)(uintptr_t)RE_ADDR(0x0055A1C4), 0xffff);
}
RE_HOOK(0x0046D670, Scenery_HitSparks);
