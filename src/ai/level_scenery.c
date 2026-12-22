// The level models "cg%s" and the fires on the parts of the core.
#include <string.h>
#include "ai/level_scenery.h"
#include "ai/handler_local.h"
#include "ai/static_actor.h"
#include "camera/camera.h"
#include "main/collide.h"
#include "main/frame.h"
#include "main/random.h"
#include "main/sfx_emitters.h"
#include "weapons/explosions.h"

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
#define g_InCutscene    RE_GLOBAL(0x005430FC, u8)
#define g_CoreParts     RE_ARRAY(0x00549DD0, CorePart)          // [5]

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

// The corners' difference, each axis by the length of its column of the matrix.
static void Scenery_Size(const HalMatrix* m, const HalVec3* lo, const HalVec3* hi, HalVec3* size)
{
    const f32* f = (const f32*)m;
    f32* out = &size->x;
    for (s32 i = 0; i < 3; i++) {
        long double length = __builtin_sqrtl((long double)f[i] * f[i] + (long double)f[i + 3] * f[i + 3]
                                             + (long double)f[i + 6] * f[i + 6]);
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
    Scenery_Size(m, &lo, &hi, size);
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
    Scenery_Size(m, &lo, &hi, &out->vel);
    Scenery_Middle(&lo, &hi, &out->frame.pos);
}
RE_HOOK(0x0046CDF0, Scenery_Box);
