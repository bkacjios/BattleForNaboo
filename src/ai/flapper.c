// The flapping enemy.
#include "ai/flapper.h"
#include "ai/handler_local.h"
#include "main/gameloop.h"
#include "main/model.h"

#define g_FlapperNames      RE_ARRAY(0x00527C2C, u32)          // by kind: const char*
#define g_FlapperSize       RE_GLOBAL(0x00527C20, HalVec3)     // of the shots
#define g_FlapperFormat     ((const char*)RE_ADDR(0x00527C54))          // "%s_%d"
RE_VAR(0x00549DB4, HalObject* [6], g_FlapperObjects);          // two per kind
RE_VAR_DEF(0x00549DB4, 0x18, HalObject* [6], g_FlapperObjects);

RE_FUNC(0x00504644, int, __cdecl, Crt_Sprintf, (char* out, const char* format, ...));

static inline const char* Flapper_Name(u32 kind)
{
    return (const char*)RE_IMAGE_PTR(g_FlapperNames[kind]);
}

// Message 6: both models of the kind and the objects they are drawn with.
u32 __fastcall AiFlapper_Load(const AiFlapperActor* actor)
{
    u32 kind = actor->kind;
    const char* name = Flapper_Name(kind);
    if ((s32)Actor_LoadCraftModel(name) <= 0)
        return 0;
    for (s32 i = 0; i < 2; i++) {
        char model[0x4c];
        if (i == 0)
            memcpy(model, name, strlen(name) + 1);
        else
            Crt_Sprintf(model, g_FlapperFormat, name, i);
        ModelDef* def = Model_Find(model);
        g_FlapperObjects[i + actor->kind * 2] = def->lods[0]->objects[0];
    }
    return 0;
}
RE_HOOK(0x0046B070, AiFlapper_Load);

u32 __fastcall AiFlapper_Handler(GameObj* obj, u16 msg, void* data)
{
    AiFlapper* f = obj->mem;
    switch (msg) {
    case MSG_LOAD:
        return AiFlapper_Load(data);
    case MSG_CREATE: {
        const AiFlapperActor* actor = data;
        f->actor = actor;
        f->kind = (u8)actor->kind;
        obj->inst = Model_CreateInst(Flapper_Name(f->kind), NULL);
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->head.scale.x;
        f->scale = (f32)scale;
        f->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)actor->head.range;
        Model_CountLocators(obj->inst, "gn1", &f->group);
        AiSys_Create(&f->ai, obj, data, 0, AiFlapper_Init, NULL);
        AiMove_StartFromActor(f->ai, data);
        Ai_UpdateRoom(f->ai);
        if (g_HasGround) {
            f->shadow = Shadow_Create(1, Handler_Bits(f->radius), Handler_Bits(f->radius));
            f->shadow->alpha = 0.5f;
        } else {
            f->shadow = NULL;
        }
        break;
    }
    case MSG_DESTROY:
        if (f->shadow != NULL)
            gsys_free(f->shadow);
        AiSys_Remove(&f->ai);
        Model_FreeInst(obj->inst);
        break;
    case MSG_UPDATE:
        if (!AiFlapper_Update(f, data) || !Ai_CheckDespawn(f->ai))
            Obj_Delete(obj->id);
        break;
    case MSG_4: {
        f32 far = (f32)((long double)f->scale + f->scale);
        if (!Model_DrawFrame(data, obj->inst, obj->frame, f->scale, far, 3))
            break;
        if (f->shadow != NULL)
            Shadow_Project(data, obj->frame, f->shadow, 0xffff, 0);
        long double phase = (long double)((const DrawMsg*)data)->dt * f->rate + f->phase;
        f->phase = (f32)phase;
        if (!(phase < 2.0f))
            f->phase = (f32)(phase - 2.0f);
#ifdef RE_FIXES
        // Quirk: only once in the original. After a frame of over a third of a second the phase can still be 2 or more,
        // and the object comes from behind the table: the random crash in level 18.
        while (f->phase >= 2.0f)
            f->phase -= 2.0f;
#endif
        ModelInst* inst = obj->inst;
        HalObject* shown = g_FlapperObjects[(s32)f->phase + f->kind * 2];
        inst->nodes[0].draw.objects->source = shown;
        break;
    }
    case MSG_HIT: {
        if (f->state == FLAPPER_GONE)
            break;
        if (Ai_Damage(f->ai, data)) {
            Obj_Delete(obj->id);
            break;
        }
        ObjId shot = ((const DamageMsg*)data)->sourceId;
        if (shot != 0xffff)
            Obj_Delete(shot);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0046B140, AiFlapper_Handler);

void __fastcall AiFlapper_Init(GameObj* obj, void* unused, void* param)
{
    (void)unused;
    (void)param;
    AiFlapper* f = obj->mem;
    Ai_InitFromActor(obj->unk_10, AiFlapper_Fire, 0, 100.0f, 450.0f, 0.0f);
    Handler_Enlist(obj, 4);
    f->state = FLAPPER_ALIVE;
    f->phase = 0.0f;
    f->rate = 6.0f;
}
RE_HOOK(0x0046B440, AiFlapper_Init);

// The callback of the gun.
u32 __fastcall AiFlapper_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiFlapper* f = obj->mem;
    ObjBody muzzle;
    if (f->group >= 0)
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &f->group, &muzzle.frame, NULL, 0);
    else
        hal_MemCopy(&muzzle, obj->frame, sizeof(ObjBody));
    f32 rate = ((const AiFlapperActor*)f->ai->actor)->weapon.turnRate;
    if (rate > 0.0f)
        Ai_TurnToTarget(f->ai, &muzzle.frame, 100.0f, rate);
    Ai_Wobble(f->ai, &muzzle.frame, 0);
    f32 clear;
    if (Ai_CheckLineOfFire(f->ai, &muzzle.frame, 0, &clear))
        Ai_FireWeapon(f->ai, ((f->ai->flags & AIF_ENEMY_SHOTS) | 0x40) >> 5, &muzzle.frame, &g_FlapperSize, 1, 100.0f);
    return 0;
}
RE_HOOK(0x0046B510, AiFlapper_Fire);

u8 __thiscall AiFlapper_Update(AiFlapper* f, const f32* seconds)
{
    AiMove_Update(f->ai, *seconds);
    if (f->actor->shoots != 0) {
        Ai_SelectTarget(f->ai, 5, 0, *seconds);
        if (Ai_TargetInRange2(f->ai, NULL))
            Ai_UpdateGun(f->ai, 0, *seconds, 0);
    }
    return 1;
}
RE_HOOK(0x0046B600, AiFlapper_Update);
