// The hovering tank.
#include "ai/tank.h"
#include "ai/handler_local.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "weapons/explosions.h"
#include "weapons/shot.h"

RE_FUNC(0x0040D810, u32, __cdecl, hal_Get0x32000, (void));

u32 __fastcall AiTank_Handler(GameObj* obj, u16 msg, void* data)
{
    AiTank* t = obj->mem;
    switch (msg) {
    case MSG_LOAD:
        Actor_LoadCraftModel("aat");
        break;
    case MSG_CREATE: {
        const LevelActor* actor = data;
        t->actor = actor;
        obj->inst = Model_CreateInst("aat", NULL);
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        t->scale = (f32)scale;
        t->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)actor->range;
        Model_CountLocators(obj->inst, "gn1", &t->group[0]);
        Model_CountLocators(obj->inst, "gn2", &t->group[1]);
        Model_CountLocators(obj->inst, "gn3", &t->group[2]);
        AiSys_Create(&t->ai, obj, data, 0, AiTank_Init, NULL);
        AiMove_StartFromActor(t->ai, data);
        f32 phase = (f32)Random_Float();
        f32 period = (f32)((long double)Random_Float() + 2.0f);
        f32 amp = (f32)((long double)Random_Float() * 0.2f + 0.2f);
        AiMove_SetSway(t->ai, 0, amp, period, phase);
        Ai_UpdateRoom(t->ai);
        f32 size = (f32)((long double)t->radius * 1.3f);
        t->emitterOn = 0;
        t->shadow = GroundShadow_Create(6, 1, Handler_Bits(size), Handler_Bits(size), 0);
        ModelInst* placed = obj->inst;
        if (placed != NULL)
            Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, t->scale);
        Unk_4E62F0_Query(obj->inst, t->colour, &t->ai->body, NULL);
        break;
    }
    case MSG_DESTROY:
        if (t->emitterOn)
            sndRemoveEmitter(&t->em);
        if (t->shadow != NULL)
            GroundShadow_Free(t->shadow);
        AiSys_Remove(&t->ai);
        Model_FreeInst(obj->inst);
        break;
    case MSG_UPDATE:
        if (AiTank_Update(t, obj, data) && Ai_CheckDespawn(t->ai)) {
            AiTank_Sound(t, (const ObjBody*)obj->frame, data);
            ModelInst* inst = obj->inst;
            Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, t->scale);
        } else {
            Obj_Delete(obj->id);
        }
        break;
    case MSG_4:
        if (Model_Draw(data, obj->inst, NULL, t->radius, 3)) {
            Model_UpdateLights(obj->inst, 0);
            if (t->shadow != NULL)
                GroundShadow_Project(data, obj->frame, t->shadow, ((const ModelInst*)obj->inst)->unk_0e);
        }
        break;
    case MSG_HIT: {
        if (t->state >= TANK_FALLING)
            break;
        const f32* s = Model_GetBoundingSphere(obj->inst);
        HalVec3 centre = { s[0], s[1], s[2] };
        f32 radius2 = s[3];
        ObjBody body;
        body.frame.up = obj->frame->up;
        body.frame.fwd = obj->frame->fwd;
        body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        if (Ai_Damage(t->ai, data)) {
            u8 colour[4] = { 0x64, 0x73, 0x80, 0x10 };
            List_Remove(g_HitList[2], obj);
            List_Remove(g_HitList[1], obj);
            List_Remove(g_HitList[3], obj);
            if (hal_Get0x32000() > 0xa000) {
                f32 r = (f32)__builtin_sqrtl(radius2);
                HalVec3 up;
                Sfx_RandomUnitVector(&up);
                Sfx_SpawnExplosionFlash(0x8002, &centre, &up, colour, (f32)((long double)r * 0.3f),
                                        (f32)((long double)r * 0.9f), 1.0f, 0.5f);
                Sfx_SpawnSmokeEmitter(&centre, 0xffff, 3.0f, 3.0f, 2.0f, 0.4f);
                body.vel.y = -5.0f;
                body.frame.pos = centre;
                Sfx_SpawnBurstSphere(&body.frame.pos, NULL, 1.0f, 14.0f, 1.0f, 0.2f,
                                     ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
                Sfx_SpawnBurstSphere(&centre, NULL, 1.3f, 14.0f, 1.0f, 0.2f, ((const ModelInst*)obj->inst)->unk_0e,
                                     -1.0f);
            }
            Explosion_Spawn(&centre, 1, 0.08f, 0, 0xffffffff);
            AiTank_Silence(t);
            Sfx_PlayAt(&obj->frame->pos, 0);
            AiMove_SetSpeed(t->ai, 1, 0.0f, 0.5f);
            t->state = TANK_FALLING;
        } else {
            body.vel.y = 0.01f;
            Sfx_PointOnRay(((const DamageMsg*)data)->hit, &centre, &body.frame.pos, 0.2f);
            if (hal_Get0x32000() > 0xa000)
                Sfx_SpawnBurstSphere(&centre, NULL, 0.5f, 3.0f, 1.0f, 0.2f, ((const ModelInst*)obj->inst)->unk_0e,
                                     -1.0f);
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0046B680, AiTank_Handler);

void __fastcall AiTank_Init(GameObj* obj, void* unused, void* param)
{
    (void)unused;
    (void)param;
    AiTank* t = obj->mem;
    t->pitch = 0.0f;
    t->yaw = 0.0f;
    t->step = 10.0f;
    Ai_InitFromActor(obj->unk_10, AiTank_Fire, 0, 100.0f, 450.0f, 0.0f);
    Handler_Enlist(obj, 7);
    t->state = TANK_LOOKING;
}
RE_HOOK(0x0046BCB0, AiTank_Init);

// The callback of the gun: the two barrels in turn.
u32 __fastcall AiTank_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiTank* t = obj->mem;
    HalVec3 size = { 0.5f, 0.5f, 40.0f };
    f32 speed = 260.0f;
    if (g_LevelHasRooms) {
        size.x = size.y = 0.35f;
        size.z = 20.0f;
        speed = 140.0f;
    }
    ObjFrame muzzle;
    Model_GetLocatorFrameEx(obj->inst, NULL, 0, &t->group[1 + (t->barrel & 1)], &muzzle, NULL, 0);
    f32 rate = ((const AiTankActor*)t->ai->actor)->weapon.turnRate;
    if (rate > 0.0f)
        Ai_TurnToTarget(t->ai, &muzzle, speed, rate);
    Ai_Wobble(t->ai, &muzzle, 0);
    f32 clear;
    if (Ai_CheckLineOfFire(t->ai, &muzzle, 0, &clear)) {
        Ai_FireWeapon(t->ai, ((t->ai->flags & AIF_ENEMY_SHOTS) | 0x40) >> 5, &muzzle, &size, 1, speed);
        Sfx_PlayAt(&t->ai->body.frame.pos, 1);
    }
    t->barrel++;
    return 0;
}
RE_HOOK(0x0046BD90, AiTank_Fire);

// The end of the fall: smoke, explosions and thrown pieces.
static void Tank_Crash(GameObj* obj)
{
    const f32* s = Model_GetBoundingSphere(obj->inst);
    HalVec3 centre = { s[0], s[1], s[2] };
    f32 radius2 = s[3];
    if (hal_Get0x32000() <= 0xa000)
        return;
    f32 r = (f32)__builtin_sqrtl(radius2);
    Sfx_SpawnSmokeEmitter(&centre, 0xffff, 2.5f, 3.5f, 3.0f, 0.8f);
    Sfx_SpawnExplosionCluster(&centre, 5, 5.0f, 8, 0.06f, 0.1f);
    if ((s32)(s16)Random_Next() % 100 < 30)
        Sfx_SpawnExplosionFlash(1, &centre, NULL, NULL, (f32)((long double)r * 0.6f), (f32)((long double)r * 1.6f),
                                0.7f, 0.5f);
    s32 count = (s32)(s16)Random_Next() % 5 + 5;
    for (s32 i = 0; i < count; i++) {
        HalVec3 pos, vel;
        Sfx_RandomDownDirFrom(&pos, &vel, (f32)((long double)Random_Float() + 0.5f), 0x46, 0xa, 0, 0);
        pos.x = (f32)((long double)centre.x + pos.x);
        pos.y = (f32)((long double)centre.y + pos.y);
        pos.z = (f32)((long double)centre.z + pos.z);
        long double k = (long double)Random_Float() * 10.0f + 10.0f;
        vel.x = (f32)(vel.x * k);
        vel.y = (f32)(vel.y * k);
        vel.z = (f32)(vel.z * k);
        u16 room = ((const ModelInst*)obj->inst)->unk_0e;
        f32 life = (f32)((long double)Random_Float() * 1.2f + 2.0f);
        f32 size = (f32)((long double)Random_Float() + 1.5f);
        long double rate = Random_Float();
        Sfx_SpawnDebris(&pos, &vel, (f32)(rate + rate + 3.0f), size, life, room);
    }
}

u8 __fastcall AiTank_Update(AiTank* t, GameObj* obj, const f32* seconds)
{
    ObjBody* body = (ObjBody*)obj->frame;
    switch (t->state) {
    case TANK_LOOKING:
        AiTank_Look(t, 10.0f);
        break;
    case TANK_ALIVE:
        AiMove_Update(t->ai, *seconds);
        AiTank_Look(t, *seconds);
        if (Ai_TargetInRange2(t->ai, NULL))
            Ai_UpdateGun(t->ai, 0, *seconds, 0);
        break;
    case TANK_FALLING: {
        long double vy = (long double)*seconds * 15.0f + body->vel.y;
        body->vel.y = (f32)vy;
        HalVec3 to;
        to.x = (f32)((long double)body->vel.x * *seconds + body->frame.pos.x);
        to.y = (f32)(vy * *seconds + body->frame.pos.y);
        to.z = (f32)((long double)body->vel.z * *seconds + body->frame.pos.z);
        long double ground = Sfx_SurfaceHeightAt(obj, 0);
        if (ground > body->frame.pos.y) {
            Obj_MoveTo(obj, &to);
            break;
        }
        to.y = (f32)ground;
        t->state = TANK_ON_GROUND;
        Obj_MoveTo(obj, &to);
        Tank_Crash(obj);
        break;
    }
    case TANK_ON_GROUND:
        Obj_Delete(obj->id);
        break;
    }
    return 1;
}
RE_HOOK(0x0046BEF0, AiTank_Update);

void __thiscall AiTank_Look(AiTank* t, f32 dt)
{
    Ai_SelectTarget(t->ai, 5, 0, dt);
    t->state = TANK_ALIVE;
}
RE_HOOK(0x0046C290, AiTank_Look);

// The hum of the tank near the eye.
void __fastcall AiTank_Sound(AiTank* t, const ObjBody* body, const FxUpdate* u)
{
    if (t->state >= TANK_FALLING)
        return;
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double s = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    s += dz * dz;
    long double range = g_MachineMoveSounds[0].maxDistance;
    long double r2 = range * range;
    if (t->emitterOn) {
        if (s > r2 + 50.0f) {
            t->emitterOn = 0;
            sndRemoveEmitter(&t->em);
        } else {
            Sfx_MoveEmitter(&t->em, &body->frame.pos, &body->vel, 0);
        }
    } else if (s < r2) {
        t->emitterOn = 1;
        Sfx_AddEmitter(&t->em, &body->frame.pos, &body->vel, 0);
    }
}
RE_HOOK(0x0046C2C0, AiTank_Sound);

void __fastcall AiTank_Silence(AiTank* t)
{
    if (t->emitterOn) {
        t->emitterOn = 0;
        sndRemoveEmitter(&t->em);
    }
}
RE_HOOK(0x0046C390, AiTank_Silence);
