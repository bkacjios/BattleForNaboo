// The "stap", the battle droids' flying platform.
#include "ai/stap.h"
#include "ai/ai_move.h"
#include "ai/handler_local.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "sound/sound.h"

#define g_StapLodDists          RE_ADDR(0x00527A48)
#define g_StapLodDists14        RE_ADDR(0x00527A60)     // in level 0x14
#define g_StapShotSize          ((const HalVec3*)RE_ADDR(0x00527A78))
enum { STAP_SOUND = 0x25 };

u32 __fastcall AiStap_Handler(GameObj* obj, u16 msg, void* data)
{
    AiStap* s = obj->mem;
    switch (msg) {
    case 6:
        Actor_LoadCraftModel("stap");
        break;
    case 1: {
        LevelActor* actor = data;
        obj->inst = Model_CreateInst("stap", NULL);
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x * 1.1f;
        s->scale = (f32)scale;
        s->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)(g_StartLevel == 0x14 ? g_StapLodDists14 : g_StapLodDists);
        Model_CountLocators(obj->inst, "gn1", &s->group[0]);
        Model_CountLocators(obj->inst, "gn2", &s->group[1]);
        s->emitterOn = 0;
        AiSys_Create(&s->ai, obj, actor, 0, (void*)AiStap_Init, NULL);
        AiMove_StartFromActor(s->ai, actor);
        Ai_UpdateRoom(s->ai);
        s->emitterOn = 0;
        s->drawn = 0;
        u8* shadow = (u8*)GroundShadow_Create(1, 0, Handler_Bits(2.0f), Handler_Bits(2.0f), 0);
        s->shadow = (struct GroundShadow*)shadow;
        if (shadow != NULL)
            RE_AT(shadow + 0x14, u32) = Handler_Bits(0.25f);
        ModelInst* placed = obj->inst;
        if (placed != NULL)
            Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, s->scale);
        Unk_4E62F0_Query(obj->inst, s->colour, (u32)(uintptr_t)obj->frame, (u32)(uintptr_t)s->ai->actor);
        break;
    }
    case 2:
        if (s->emitterOn)
            sndRemoveEmitter(&s->em);
        if (s->shadow != NULL)
            GroundShadow_Free(s->shadow);
        AiSys_Remove(&s->ai);
        Model_FreeInst(obj->inst);
        break;
    case 3:
        AiMove_Update(s->ai, *(const f32*)data);
        if (AiStap_Update(s, data) && Ai_CheckDespawn(s->ai) && !AiMove_CrashDone(s->ai)) {
            AiStap_Sound(s, (const ObjBody*)obj->frame, data);
            ModelInst* placed = obj->inst;
            Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, s->scale);
        } else {
            Obj_Delete(obj->id);
        }
        break;
    case 4: {
        const f32 scale = s->scale;
        const f32 far = (f32)((long double)scale * (g_StartLevel == 0x14 ? 0.5f : 3.5f));
        if (!Model_DrawFrame(data, obj->inst, obj->frame, scale, far, 3)) {
            s->drawn = 0;
            break;
        }
        Model_UpdateLights(obj->inst, 0);
        s->drawn = 1;
        if (s->shadow != NULL) {
            const ModelInst* inst = obj->inst;
            if (inst->flags & INSTF_FADE) {
                const HalVec3* eye = &((const ModelView*)data)->camera->pos;
                const HalVec3* pos = &obj->frame->pos;
                long double x = (long double)pos->x - eye->x;
                long double y = (long double)pos->y - eye->y;
                long double z = (long double)pos->z - eye->z;
                if (!(x * x + y * y + z * z >= inst->lodDist[4]))
                    GroundShadow_Project(data, obj->frame, s->shadow, inst->unk_0e);
            } else {
                GroundShadow_Project(data, obj->frame, s->shadow, inst->unk_0e);
            }
        }
        break;
    }
    case 5: {
        // The message begins with the id of the shot, which is removed.
        if (s->state == 2)
            break;
        if (Ai_Damage(s->ai, data)) {
            List_Remove(g_HitList[2], obj);
            List_Remove(g_HitList[1], obj);
            List_Remove(g_HitList[3], obj);
            AiStap_AlarmNear(s);
            s->state = 2;
            AiMove_StartCrash(s->ai, data, 0);
            Sfx_PlayAt(&s->ai->body.frame.pos, 0xa);
        } else {
            AiStap_AlarmNear(s);
        }
        const ObjId shot = *(const ObjId*)data;
        if (shot != 0xffff)
            Obj_Delete(shot);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x00465B80, AiStap_Handler);

// Set up by AiSys_Create.
void __fastcall AiStap_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiStap* s = obj->mem;
    ((AiRec*)(uintptr_t)obj->unk_10)->flags |= AIF_UNK_10;
    Ai_InitFromActor((AiRec*)(uintptr_t)obj->unk_10, (AiGunCallback)AiStap_Fire, 0, 200.0f, 450.0f, 0.0f);
    Handler_Enlist(obj, 7);
    s->state = 1;
    s->unk_64 = 1.0f;
}
RE_HOOK(0x00466030, AiStap_Init);

// The droids within 20 of one that is hit grow more alert.
void __fastcall AiStap_AlarmNear(AiStap* s)
{
    ObjId near[16];
    s32 n = Ai_FindSameNear(near, 16, Obj_Get(s->ai->objId), 20.0f, g_ObjLists[1]);
    for (s32 i = n - 1; i >= 0; i--) {
        const GameObj* o = Obj_Get(near[i]);
        if (o == NULL)
            continue;
        AiRec* ai = (AiRec*)(uintptr_t)o->unk_10;
        if (ai == NULL)
            continue;
        ai->threat = hal_Rounded((long double)ai->threat + 0.5f);
        if (ai->threat > 1.0f)
            ai->threat = 1.0f;
    }
}
RE_HOOK(0x00466110, AiStap_AlarmNear);

u8 __fastcall AiStap_Update(AiStap* s, const f32* dt)
{
    if (s->state == 1) {
        Ai_SelectTarget(s->ai, 5, 0, *dt);
        if (Ai_TargetInRange2(s->ai, NULL))
            Ai_UpdateGun(s->ai, 0, *dt, 0);
    }
    return 1;
}
RE_HOOK(0x004661D0, AiStap_Update);

// The callback of the gun.
u32 __fastcall AiStap_Fire(GameObj* obj, s32 burst)
{
    AiStap* s = obj->mem;
    ObjBody muzzle;
    Model_GetLocatorFrameEx(obj->inst, NULL, 0, &s->group[burst & 1], &muzzle.frame, NULL, 0);
    f32 rate = RE_AT((const u8*)s->ai->actor + 0xd8, f32);
    if (rate > 0.0f)
        Ai_TurnToTarget(s->ai, &muzzle.frame, 200.0f, rate);
    Ai_Wobble(s->ai, &muzzle.frame, 0);
    f32 clear;
    if (Ai_CheckLineOfFire(s->ai, &muzzle.frame, 0, &clear))
        Ai_FireWeapon(s->ai, ((s->ai->flags & 0x20) | 0x40) >> 5, &muzzle.frame, g_StapShotSize, 1, 200.0f);
    return 0;
}
RE_HOOK(0x00466220, AiStap_Fire);

// The engine, near the eye.
void __fastcall AiStap_Sound(AiStap* s, const ObjBody* body, const FxUpdate* u)
{
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double sum = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    f32 dist2 = hal_Rounded(dz * dz + sum);
    long double range = Sfx_GetDistanceUnit() * g_MachineMoveSounds[STAP_SOUND].maxDistance;
    long double r2 = range * range;
    if (s->emitterOn) {
        if (r2 + 50.0f < dist2) {
            s->emitterOn = 0;
            sndRemoveEmitter(&s->em);
            return;
        }
        Sfx_MoveEmitter(&s->em, &body->frame.pos, &body->vel, STAP_SOUND);
    } else if (!(dist2 >= r2)) {
        s->emitterOn = 1;
        Sfx_AddEmitter(&s->em, &body->frame.pos, &body->vel, STAP_SOUND);
    }
}
RE_HOOK(0x00466300, AiStap_Sound);
