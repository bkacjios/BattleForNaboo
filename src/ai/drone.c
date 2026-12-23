// The drone.
#include "ai/drone.h"
#include "ai/handler_local.h"
#include "ai/mounted_gun.h"
#include "ai/static_actor.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/light_set.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "sound/sound.h"
#include "main/frame_step.h"

#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)     // +0x6c the variables of the craft object
RE_VAR(0x005499AC, StaticActor* P32, g_StaticTable);
RE_VAR_DEF(0x005499AC, 4, StaticActor* P32, g_StaticTable);
#define g_DroneDiveSound    RE_ARRAY(0x0051AF68, u32)          // by AiDrone.kind
#define g_DroneDeathSound   RE_ARRAY(0x0051AF74, u32)

// The hit message sent to what the explosion reaches.
typedef struct BlastHit {
    u32 shot;                   // +00 0xffff
    u32 sourceId;               // +04
    u16 kind;                   // +08
    u16 damage;                 // +0a
    HalVec3 push;               // +0c
    u32 unk_18;
    s32 unk_1c;
} BlastHit;                     // 0x20

u32 __fastcall AiDrone_Handler(GameObj* obj, u16 msg, void* data)
{
    AiDrone* d = obj->mem;
    switch (msg) {
    case 6:
        Actor_LoadCraftModel(((const LevelActor*)data)->model);
        return 0;
    case 1: {
        const LevelActor* actor = data;
        d->actor = actor;
        if (actor->type != 0x24) {
            obj->inst = NULL;
        } else {
            d->kind = 0;
            obj->inst = Model_CreateInst(actor->model, NULL);
        }
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        d->emitterOn = 0;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        d->scale = (f32)scale;
        d->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)actor->range;
        Model_CountLocators(obj->inst, "gn1", &d->group);
        AiSys_Create(&d->ai, obj, data, 0, (void*)AiDrone_Init, NULL);
        AiMove_StartFromActor(d->ai, data);
        if (RE_AT((const u8*)actor + 0xa0, f32) > 0.0f)
            d->ai->moveFlags |= 0x100;
        Ai_UpdateRoom(d->ai);
        if (g_HasGround) {
            d->shadow = Shadow_Create(1, Handler_Bits(d->radius), Handler_Bits(d->radius));
            RE_AT((u8*)d->shadow + 0x18, f32) = 0.5f;
        } else {
            d->shadow = NULL;
        }
        ModelInst* placed = obj->inst;
        if (placed != NULL)
            Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, d->scale);
        Unk_4E62F0_Query(obj->inst, d->colour, (u32)(uintptr_t)obj->frame, (u32)(uintptr_t)d->ai->actor);
        break;
    }
    case 2:
        if (d->shadow != NULL)
            gsys_free(d->shadow);
        if (d->emitterOn)
            sndRemoveEmitter(&d->em);
        AiSys_Remove(&d->ai);
        Model_FreeInst(obj->inst);
        break;
    case 3:
        if (!AiDrone_Update(d, obj, data) || !Ai_CheckDespawn(d->ai))
            Obj_Delete(obj->id);
        break;
    case 4: {
        f32 far = (f32)((long double)d->scale * RE_AT((const u8*)d->actor + 0xa4, f32));
        if (!Model_DrawFrame(data, obj->inst, obj->frame, d->scale, far, 3))
            break;
        if (d->shadow != NULL)
            Shadow_Project(data, obj->frame, d->shadow, 0xffff, 0);
        if (d->emitterOn)
            Sfx_MoveEmitter(&d->em, &obj->frame->pos, &((const ObjBody*)obj->frame)->vel, 0);
        Model_UpdateLights(obj->inst, 0);
        break;
    }
    case 5: {
        if (d->state == 4)
            break;
        if (Ai_Damage(d->ai, data)) {
            AiDrone_Explode(d, obj);
            Obj_Delete(obj->id);
            break;
        }
        ObjId shot = *(const ObjId*)data;
        if (shot != 0xffff)
            Obj_Delete(shot);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x00469EF0, AiDrone_Handler);

// The distance of a sphere (centre, radius squared) from the blast, and how much of the blast reaches it.
static inline u8 Drone_Reach(const HalVec3* pos, const f32* sphere, f32 radius, f32* part)
{
    long double dz = (long double)pos->z - sphere[2];
    long double dy = (long double)pos->y - sphere[1];
    long double dx = (long double)pos->x - sphere[0];
    long double len = __builtin_sqrtl(dx * dx + dy * dy + dz * dz);
    long double dist = len - __builtin_sqrtl(sphere[3]);
    f32 stored = (f32)dist;
    if (!(dist < radius))
        return 0;
    if (stored < 0.0f)
        *part = 1.0f;
    else
        *part = (f32)(1.0f - ((long double)stored * stored) / ((long double)radius * radius));
    return 1;
}

static inline void Drone_Push(BlastHit* hit, const HalVec3* pos, const f32* from, long double scale)
{
    HalVec3 d;
    d.x = (f32)((long double)pos->x - from[0]);
    d.y = (f32)((long double)pos->y - from[1]);
    d.z = (f32)((long double)pos->z - from[2]);
    hal_VecNormalize(&d);
    hit->push.x = (f32)(d.x * scale);
    hit->push.y = (f32)(d.y * scale);
    hit->push.z = (f32)(d.z * scale);
}

// Damages and pushes what is near, then the flash and the bang.
void __fastcall AiDrone_Explode(AiDrone* d, GameObj* obj)
{
    const ObjFrame* frame = obj->frame;
    BlastHit hit;
    memset(&hit, 0, sizeof hit);
    hit.shot = 0xffff;
    hit.sourceId = obj->id;
    hit.kind = 6;
    hit.unk_18 = 0;
    hit.unk_1c = -1;
    d->state = 4;
    f32 radius = RE_AT((const u8*)d->actor + 0x8c, f32);
    u32 next;
    for (ObjId id = List_First(g_HitList[0], &next); id != 0xffff; id = List_Next(&next)) {
        GameObj* o = Obj_Get(id);
        if (o == NULL || o->inst == NULL || o == obj)
            continue;
        const f32* s = Model_GetBoundingSphere(o->inst);
        f32 sphere[4] = { s[0], s[1], s[2], s[3] };
        f32 part;
        if (!Drone_Reach(&frame->pos, sphere, radius, &part))
            continue;
        hit.damage = (u16)(s32)((long double)RE_AT((const u8*)d->actor + 0x90, s32) * part);
        Drone_Push(&hit, &frame->pos, sphere, (long double)part * -20.0f);
        for (s32 i = 0; id != 0xffff && i < 2; i++) {
            if (id != g_PlayerObjIds[i])
                continue;
            u8* craft = (u8*)g_PlayerCraft[0];
            if ((RE_AT(craft + 0x120, u32) & 4) != 4)
                hit.push.y = (f32)((long double)hit.push.y - 5.0f);
            u8* vars = RE_AT(craft + 0x6c, u8* P32);
            for (s32 k = 0; k < 5; k++) {
                u8* slot = vars + k * 0x14;
                if (!(RE_AT(slot + 0x3c0, f32) > 0.0f) && slot[0x3c4] == 0) {
                    slot[0x3c4] = 1;
                    *(HalVec3*)(void*)(slot + 0x3b4) = hit.push;
                    RE_AT(slot + 0x3c0, f32) = 0.5f;
                    slot[0x3c5] = 1;
                    break;
                }
            }
            break;
        }
        msg_SendToList(id, 5, &hit);
    }
    for (u32 id = StaticActor_First(&next); id != 0xffff; id = StaticActor_Next(&next)) {
        const StaticActor* st = &g_StaticTable[id & 0xffff];
        f32 part;
        if (!Drone_Reach(&frame->pos, &st->pos.x, radius, &part))
            continue;
        hit.damage = (u16)(s32)((long double)RE_AT((const u8*)d->actor + 0x90, s32) * part);
        Drone_Push(&hit, &frame->pos, &st->pos.x, (long double)part * 20.0f);
        StaticActor_Damage(id, &hit);
    }
    Sfx_SpawnExplosionFlash(0x8002, &frame->pos, &frame->up, NULL, 0.0f, RE_AT((const u8*)d->actor + 0x8c, f32), 1.0f,
                            1.0f);
    Sfx_PlayAt(&frame->pos, g_DroneDeathSound[d->kind]);
}
RE_HOOK(0x0046A250, AiDrone_Explode);

void __fastcall AiDrone_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiDrone* d = obj->mem;
    d->pitch = 0.0f;
    d->yaw = 0.0f;
    d->step = 10.0f;
    Ai_InitFromActor((AiRec*)(uintptr_t)obj->unk_10, (AiGunCallback)AiDrone_Fire, 0, 200.0f, 450.0f, 0.0f);
    Handler_Enlist(obj, 7);
    d->quiet = 1.0f;
    d->diving = 0;
    d->state = 1;
    if (RE_AT((const u8*)d->actor + 0x84, u32) != 0)
        d->state = 3;
}
RE_HOOK(0x0046A750, AiDrone_Init);

// The callback of the drone's gun.
u32 __fastcall AiDrone_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiDrone* d = obj->mem;
    HalVec3 size = { 0.4f, 0.4f, 30.0f };
    f32 speed = 200.0f;
    if (g_LevelHasRooms) {
        size.x = size.y = 0.15f;
        size.z = 15.0f;
    } else if (!g_HasGround) {
        speed = 300.0f;
    }
    ObjBody muzzle;
    if (d->group >= 0)
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &d->group, &muzzle.frame, NULL, 0);
    else
        hal_MemCopy(&muzzle, obj->frame, 0x30);
    f32 rate = RE_AT((const u8*)d->ai->actor + 0xc8, f32);
    if (rate > 0.0f)
        Ai_TurnToTarget(d->ai, &muzzle.frame, 200.0f, rate);
    Ai_Wobble(d->ai, &muzzle.frame, 0);
    f32 clear;
    if (Ai_CheckLineOfFire(d->ai, &muzzle.frame, 0, &clear)) {
        Ai_FireWeapon(d->ai, ((d->ai->flags & 0x20) | 0x40) >> 5, &muzzle.frame, &size, 1, speed);
        Sfx_PlayAt(&muzzle.frame.pos, 0x3c);
    }
    return 0;
}
RE_HOOK(0x0046A840, AiDrone_Fire);

// A frame of the drone. 0: it has blown up.
u8 __fastcall AiDrone_Update(AiDrone* d, GameObj* obj, const FxUpdate* u)
{
    const f32* player = (const f32*)RE_AT((const u8*)g_PlayerCraft[0] + 0x6c, void* P32);
    ObjBody* body = (ObjBody*)obj->frame;
    HalVec3 to;
    to.x = hal_Rounded((long double)player[0] - body->frame.pos.x);
    to.y = hal_Rounded((long double)player[1] - body->frame.pos.y);
    long double z = (long double)player[2] - body->frame.pos.z;
    to.z = hal_Rounded(z);
    long double dist2 = z * to.z + (long double)to.y * to.y + (long double)to.x * to.x;
    if (dist2 > 0.0f)
        d->playerDist = (f32)__builtin_sqrtl(dist2);
    else
        d->playerDist = 0.001f;

    const u8* actor = (const u8*)d->actor;
    f32 trigger = RE_AT(actor + 0x88, f32);
    if (trigger > 0.0f && trigger > d->playerDist) {
        AiDrone_Explode(d, obj);
        Ai_Destroyed(d->ai);
        return 0;
    }
    f32 range = RE_AT(actor + 0x94, f32);
    if (range > 0.0f && RE_AT(actor + 0x98, f32) > d->playerDist) {
        hal_VecNormalize(&to);
        long double a = (long double)RE_AT(actor + 0x94, f32) - d->playerDist;
        f32 half = (f32)((long double)RE_AT(actor + 0x94, f32) * 0.5f);
        if (a < half)
            a = half;
        long double v = (1.0f - a / RE_AT(actor + 0x94, f32)) * RE_AT(actor + 0x98, f32) * u->seconds;
        body->frame.pos.x = (f32)(v * to.x + body->frame.pos.x);
        body->frame.pos.y = (f32)(v * to.y + body->frame.pos.y);
        body->frame.pos.z = (f32)(v * to.z + body->frame.pos.z);
        if (!d->diving && d->quiet > 0.5f) {
            Sfx_PlayAt(&body->frame.pos, 0x3d);
            d->quiet = 0.0f;
            d->diving = 1;
        }
    } else {
        d->diving = 0;
        d->quiet = (f32)((long double)d->quiet + u->seconds);
    }

    switch (d->state) {
    case 1:
        if (RE_AT(actor + 0x80, u32) != 0)
            AiDrone_Look(d, 10.0f);
        break;
    case 2:
        AiMove_Update(d->ai, u->seconds);
        if (RE_AT((const u8*)d->actor + 0x80, u32) != 0) {
            AiDrone_Look(d, u->seconds);
            actor = (const u8*)d->actor;
            f32 step = RE_AT(actor + 0xa0, f32);
            if (step > 0.0f) {
                d->step = step;
                AiDrone_Aim(d, obj);
                actor = (const u8*)d->actor;
                f32 ry = (f32)((long double)RE_AT(actor + 0x20, f32) + d->yaw);
                f32 rx = (f32)((long double)RE_AT(actor + 0x1c, f32) + d->pitch);
                Frame_SetRotation(obj->frame, rx, ry, RE_AT(actor + 0x24, f32));
            }
            if (Ai_TargetInRange2(d->ai, NULL))
                Ai_UpdateGun(d->ai, 0, u->seconds, 0);
        }
        break;
    case 3: {
        if (!g_HasGround) {
            d->state = 1;
            return 1;
        }
        long double vy = (long double)u->seconds * 5.0f + body->vel.y;
        body->vel.y = (f32)vy;
        HalVec3 move;
        move.x = (f32)((long double)body->vel.x * u->seconds);
        move.y = (f32)(vy * u->seconds);
        move.z = (f32)((long double)body->vel.z * u->seconds);
        CollideHit ground;
        if (Ground_HitSegment(&body->frame.pos, &move, &ground, 0xff)) {
            body->frame.pos.y = (f32)((long double)ground.pos.y - d->radius);
            d->state = 1;
            return 1;
        }
        body->frame.pos.x = (f32)((long double)move.x + body->frame.pos.x);
        body->frame.pos.y = (f32)((long double)move.y + body->frame.pos.y);
        body->frame.pos.z = (f32)((long double)move.z + body->frame.pos.z);
        break;
    }
    default:
        return 1;
    }
    AiDrone_Sound(d, body, u);
    return 1;
}
RE_HOOK(0x0046A9B0, AiDrone_Update);

void __thiscall AiDrone_Look(AiDrone* d, f32 dt)
{
    Ai_SelectTarget(d->ai, 5, 0, dt);
    d->state = 2;
}
RE_HOOK(0x0046AD70, AiDrone_Look);

// Turns the drone towards where the target will be.
void __fastcall AiDrone_Aim(AiDrone* d, GameObj* obj)
{
    if (!Ai_TargetInRange(d->ai, NULL))
        return;
    ObjBody body;
    const ObjFrame* target = Ai_GetTargetFrame(d->ai, &body);
    HalVec3 lead;
    Ai_LeadTarget(obj->frame, (const ObjBody*)target, 200.0f, &lead);

    long double yaw = AiGunMount_Yaw(obj->frame, &lead);
#ifdef RE_ENHANCEMENTS
    const f32 most = d->step * g_FrameSteps;
    f32 yawStep = (f32)yaw;
    if ((long double)most < __builtin_fabsl(yaw))
        yawStep = yawStep < 0.0f ? -most : most;
    long double pitch = AiGunMount_Pitch(obj->frame, &lead);
    if ((long double)most < __builtin_fabsl(pitch))
        pitch = pitch < 0.0f ? -(long double)most : (long double)most;
#else
    f32 yawStep = (f32)yaw;
    if ((long double)d->step < __builtin_fabsl(yaw))
        yawStep = yawStep < 0.0f ? -d->step : d->step;
    long double pitch = AiGunMount_Pitch(obj->frame, &lead);
    if ((long double)d->step < __builtin_fabsl(pitch))
        pitch = pitch < 0.0f ? -(long double)d->step : (long double)d->step;
#endif

    if (yawStep > 0.0f) {
        long double v = (long double)yawStep + d->yaw;
        d->yaw = (f32)v;
        if (v > 180.0f)
            d->yaw = (f32)(v - 360.0f);
    } else if (yawStep < 0.0f) {
        long double v = (long double)yawStep + d->yaw;
        d->yaw = (f32)v;
        if (v < -180.0f)
            d->yaw = (f32)(v + 360.0f);
    }
    if (pitch > 0.0f) {
        long double v = pitch + d->pitch;
        d->pitch = (f32)v;
        if (v > 80.0f) {
            d->pitch = 80.0f;
            return;
        }
    }
    if (pitch < 0.0f) {
        long double v = pitch + d->pitch;
        d->pitch = (f32)v;
        if (v < -80.0f)
            d->pitch = -80.0f;
    }
}
RE_HOOK(0x0046ADA0, AiDrone_Aim);

// The hum of the drone near the eye.
void __fastcall AiDrone_Sound(AiDrone* d, const ObjBody* body, const FxUpdate* u)
{
    u32 id = g_DroneDiveSound[d->kind];
    const MoveSound* sound = &g_MachineMoveSounds[id];
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double s = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    s += dz * dz;
    long double r2 = (long double)sound->maxDistance * sound->maxDistance;
    if (d->emitterOn) {
        if (s > r2 + 50.0f) {
            d->emitterOn = 0;
            sndRemoveEmitter(&d->em);
        } else {
            Sfx_MoveEmitter(&d->em, &body->frame.pos, &body->vel, id);
        }
    } else if (s < r2) {
        d->emitterOn = 1;
        Sfx_AddEmitter(&d->em, &body->frame.pos, &body->vel, g_DroneDiveSound[d->kind]);
    }
}
RE_HOOK(0x0046AF80, AiDrone_Sound);
