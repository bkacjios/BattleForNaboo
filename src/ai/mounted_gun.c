// The mounted guns of the levels.
#include <string.h>
#include "ai/mounted_gun.h"
#include "ai/model_pose.h"
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/light_set.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "weapons/explosions.h"

#define g_HitList           RE_ARRAY(0x005430EC, ObjId)        // [4]
#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_GunFireSound      RE_ARRAY(0x0051AEF8, u32)          // by AiMountedGun.kind
#define g_GunDeathSound     RE_ARRAY(0x0051AF0C, u32)
#define g_GunTurnSound      RE_ARRAY(0x0051AF20, u32)
#define g_MachineMoveSounds        RE_ARRAY(0x00522774, MoveSound)
#define g_GunMissileSize    RE_GLOBAL(0x00527B58, HalVec3)

// The message 8 a gun sends to its new shot.
typedef struct GunShotMsg {
    u16 type;                   // +00
    u16 unk_02;
    u32 target;                 // +04
    f32 unk_08;
    u32 unk_0c;
    f32 unk_10;
    f32 unk_14;
    u8 unk_18;
    u8 unk_19[3];
} GunShotMsg;

static inline u32 Gun_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

// The object's handler: load the model (6), create (1), destroy (2), update (3), draw (4), hit (5).
u32 __fastcall AiGunMount_Handler(GameObj* obj, u16 msg, void* data)
{
    AiMountedGun* g = obj->mem;
    switch (msg) {
    case 6:
        switch (((const LevelActor*)data)->type) {
        case 0x1e: Actor_LoadCraftModel("MtLaser"); break;
        case 0x1f: Actor_LoadCraftModel("MtLaserW"); break;
        case 0x20: Actor_LoadCraftModel("MtLaserS"); break;
        case 0x21: Actor_LoadCraftModel("MtMissl"); break;
        case 0x22: Actor_LoadCraftModel("MtMisslW"); break;
        case 0x2b: Actor_LoadCraftModel("quadlsr01"); break;
        }
        break;
    case 1: {
        const LevelActor* actor = data;
        g->actor = actor;
        switch (actor->type) {
        case 0x1e: g->kind = AIGUN_LASER; g->fixed = 0; obj->inst = Model_CreateInst("mtlaser", NULL); break;
        case 0x1f: g->kind = AIGUN_LASER_W; g->fixed = 0; obj->inst = Model_CreateInst("mtlaserw", NULL); break;
        case 0x20: g->kind = AIGUN_LASER; g->fixed = 0; obj->inst = Model_CreateInst("mtlasers", NULL); break;
        case 0x21: g->kind = AIGUN_MISSILE; g->fixed = 1; obj->inst = Model_CreateInst("mtmissl", NULL); break;
        case 0x22: g->kind = AIGUN_MISSILE_W; g->fixed = 1; obj->inst = Model_CreateInst("mtmisslw", NULL); break;
        case 0x2b: g->kind = AIGUN_QUAD; g->fixed = 0; obj->inst = Model_CreateInst("quadlsr01", NULL); break;
        default: obj->inst = NULL; break;
        }
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        g->scale = (f32)scale;
        g->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)actor->range;
        Model_CountLocators(obj->inst, "gn1", &g->group[0]);
        Model_CountLocators(obj->inst, "gn2", &g->group[1]);
        Model_CountLocators(obj->inst, "gn3", &g->group[2]);
        Model_CountLocators(obj->inst, "gn4", &g->group[3]);
        if (g->fixed) {
            g->node[0] = Model_GetNode(obj->inst, "Turret", &g->def[0]);
            g->node[2] = NULL;
            g->node[1] = NULL;
            g->def[2] = NULL;
            g->def[1] = NULL;
        } else if (g->kind != AIGUN_QUAD) {
            g->node[0] = Model_GetNode(obj->inst, "Turret2", &g->def[0]);
            g->node[1] = Model_GetNode(obj->inst, "Turret1", &g->def[1]);
            g->node[2] = Model_GetNode(obj->inst, "Barrel", &g->def[2]);
        } else {
            g->node[2] = NULL;
            g->node[1] = NULL;
            g->node[0] = NULL;
            g->def[2] = NULL;
            g->def[1] = NULL;
            g->def[0] = NULL;
        }
        AiSys_Create(&g->ai, obj, data, 0, (void*)AiGunMount_Init, NULL);
        Ai_UpdateRoom(g->ai);
        if (g_StartLevel == 0xa)
            g->ai->flags &= ~(u32)AIF_UNK_20;
        ModelInst* placed = obj->inst;
        Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, g->scale);
        Unk_4E62F0_Query(obj->inst, g->colour, (u32)(uintptr_t)obj->frame, (u32)(uintptr_t)g->ai->actor);
        break;
    }
    case 2:
        if (g->emitterOn)
            sndRemoveEmitter(&g->em);
        AiSys_Remove(&g->ai);
        Model_FreeInst(obj->inst);
        break;
    case 3:
        if (!AiGunMount_Update(g, obj, data) || !Ai_CheckDespawn(g->ai))
            Obj_Delete(obj->id);
        break;
    case 4:
        if (Model_Draw(data, obj->inst, NULL, g->radius, 3)) {
            Model_UpdateLights(obj->inst, 0);
            if (!g->fixed && g->kind != AIGUN_QUAD) {
                HalVec3 offset = { 0.0f, 0.0f, (f32)((long double)g->recoil * -0.1f) };
                ModelNode_Matrix(&g->node[2]->draw.local, g->def[2], &offset, 0.0f, 0.0f, 0.0f);
            }
        }
        break;
    case 5: {
        const u8* hit = data;
        if (g->state != 3) {
            AiGunMount_DamageEffect(hit);
            if (Ai_Damage(g->ai, data)) {
                AiGunMount_Smoke(obj, g);
                s32 r = (s16)Random_Next() % 3;
                g->step = 0.0f;
                g->state = 3;
                g->blasts = (u8)(r + 4);
                if (g->emitterOn) {
                    g->emitterOn = 0;
                    sndRemoveEmitter(&g->em);
                }
                if (g->kind != AIGUN_QUAD) {
                    while (obj->numGroups > 2)
                        List_Remove(obj->groups[obj->numGroups - 1], obj);
                    List_Insert(g_FadingList, obj);
                    Obj_SetFlag40(obj);
                    g->ai->flags |= AIF_UNK_2;
                }
            }
        }
        ObjId shot = *(const ObjId*)hit;
        if (shot != 0xffff)
            Obj_Delete(shot);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004685A0, AiGunMount_Handler);

void __fastcall AiGunMount_DamageEffect(const u8* hit)
{
    Sfx_DamageEffect(hit, 0);
}
RE_HOOK(0x00468C30, AiGunMount_DamageEffect);

// The smoke of a destroyed gun; the quad has none.
void __fastcall AiGunMount_Smoke(const GameObj* obj, const AiMountedGun* g)
{
    if (g->kind != AIGUN_QUAD)
        Sfx_SpawnSmokeEmitter(&obj->frame->pos, 0xffff, 16.0f, 5.0f, 1.5f, 0.4f);
}
RE_HOOK(0x00468C50, AiGunMount_Smoke);

// Set up by AiSys_Create: a destroyed gun starts as a wreck.
void __fastcall AiGunMount_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiMountedGun* g = obj->mem;
    g->pitch = 0.0f;
    g->yaw = 0.0f;
    g->step = 10.0f;
    g->recoil = 0.0f;
    g->lastYaw = 0.0f;
    g->still = 0.0f;
    g->emitterOn = 0;
    AiRec* ai = (AiRec*)(uintptr_t)obj->unk_10;
    if (Ai_GetHealth(ai) <= 0) {
        g->state = 4;
        Model_ShowShadow(obj->inst);
        List_Insert(g_FadingList, obj);
        Obj_SetFlag40(obj);
        return;
    }
    Ai_InitFromActor(ai, (AiGunCallback)AiGunMount_Fire, 0, 350.0f, 450.0f, 0.0f);
    switch (Ai_GetMode((AiRec*)(uintptr_t)obj->unk_10)) {
    case 0:
        List_Insert(g_ObjLists[4], obj);
        List_Insert(g_HitList[2], obj);
        break;
    case 1:
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList[1], obj);
        break;
    default:
        List_Insert(g_ObjLists[4], obj);
        List_Insert(g_HitList[3], obj);
        break;
    }
    List_Insert(g_HitList[0], obj);
    g->state = 1;
    g->barrel = 0;
}
RE_HOOK(0x00468C90, AiGunMount_Init);

// The gun's shot, the callback of its AI gun.
u32 __fastcall AiGunMount_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiMountedGun* g = obj->mem;
    ObjFrame muzzle;
    if (g->fixed) {
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &g->group[0], &muzzle, NULL, 0);
        f32 rate = RE_AT((const u8*)g->ai->actor + 0xa0, f32);
        if (rate > 0.0f)
            Ai_TurnToTarget(g->ai, &muzzle, 60.0f, rate);
        Ai_Wobble(g->ai, &muzzle, 0);
        u32 shot = Ai_FireWeapon(g->ai, 0xa, &muzzle, &g_GunMissileSize, 1, 60.0f);
        GunShotMsg msg;
        memset(&msg, 0, sizeof msg);
        msg.target = Ai_GetTargetId((AiRec*)(uintptr_t)obj->unk_10);
        msg.unk_08 = 1.0f / 15.0f;
        msg.unk_14 = -1.0f;
        msg.unk_18 = 2;
        if (shot != 0xffff)
            msg_SendToList(shot, 8, &msg);
        Sfx_PlayAt(&obj->frame->pos, g_GunFireSound[g->kind]);
        return 0;
    }

    s32* group = &g->group[0];
    if (g->kind == AIGUN_QUAD) {
        u8 n = g->barrel;
        g->barrel = (u8)(n + 1);
        group = &g->group[n & 3];
    }
    Model_GetLocatorFrameEx(obj->inst, NULL, 0, group, &muzzle, NULL, 0);
    f32 rate = RE_AT((const u8*)g->ai->actor + 0xa0, f32);
    if (rate > 0.0f)
        Ai_TurnToTarget(g->ai, &muzzle, 350.0f, rate);
    Ai_Wobble(g->ai, &muzzle, 0);
    f32 clear;
    if (!Ai_CheckLineOfFire(g->ai, &muzzle, 0, &clear))
        return 0;
    HalVec3 size = { 0.5f, 0.5f, 40.0f };
    if (g->kind != AIGUN_QUAD) {
        Ai_FireWeapon(g->ai, ((g->ai->flags & 0x20) | 0x40) >> 5, &muzzle, &size, 1, 350.0f);
        g->recoil = 1.0f;
        Sfx_PlayAt(&obj->frame->pos, g_GunFireSound[g->kind]);
        return 0;
    }
    u32 shot = Ai_FireWeapon(g->ai, ((g->ai->flags & 0x20) | 0x80) >> 5, &muzzle, &size, 1, 420.000030518f);
    // Quirk: the words the gun does not set go out as the stack had them; here they are 0.
    GunShotMsg msg;
    memset(&msg, 0, sizeof msg);
    msg.target = Ai_GetTargetId(g->ai);
    const u8* actor = (const u8*)g->actor;
    msg.unk_14 = RE_AT(actor + 0xa8, f32);
    msg.unk_10 = RE_AT(actor + 0xac, f32);
    if (!(msg.unk_10 > 0.1f))
        msg.unk_10 = 0.1f;
    msg_SendToList(shot, 8, &msg);
    return 0;
}
RE_HOOK(0x00468DC0, AiGunMount_Fire);

// A frame of the gun by its state. 0: the gun is to be removed.
u8 __fastcall AiGunMount_Update(AiMountedGun* g, GameObj* obj, const FxUpdate* u)
{
    switch (g->state) {
    case 1:
        AiGunMount_Look(g, 10.0f);
        AiGunMount_TurnSound(g, u);
        break;
    case 2: {
        if (g->recoil > 0.0f) {
            long double left = (long double)g->recoil - ((long double)u->seconds + u->seconds);
            g->recoil = (f32)left;
            if (left < 0.0f)
                g->recoil = 0.0f;
        }
        AiGunMount_Look(g, u->seconds);
        AiGunMount_Aim(g, obj);
        if (g->kind == AIGUN_QUAD) {
            const u8* actor = (const u8*)g->actor;
            f32 ry = (f32)((long double)RE_AT(actor + 0x20, f32) + g->yaw);
            f32 rx = (f32)((long double)RE_AT(actor + 0x1c, f32) + g->pitch);
            Frame_SetRotation(obj->frame, rx, ry, RE_AT(actor + 0x24, f32));
            ModelInst* inst = obj->inst;
            Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, g->scale);
        } else if (g->fixed) {
            ModelNode_Matrix(&g->node[0]->draw.local, g->def[0], NULL, g->pitch, g->yaw, 0.0f);
        } else {
            ModelNode_Matrix(&g->node[0]->draw.local, g->def[0], NULL, 0.0f, g->yaw, 0.0f);
            ModelNode_Matrix(&g->node[1]->draw.local, g->def[1], NULL, g->pitch, 0.0f, 0.0f);
        }
        ObjFrame muzzle;
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &g->group[0], &muzzle, NULL, 0);
        if (Ai_TargetInRange2(g->ai, &muzzle))
            Ai_UpdateGun(g->ai, 0, u->seconds, 0);
        AiGunMount_TurnSound(g, u);
        break;
    }
    case 3: {
        long double left = (long double)g->step - u->seconds;
        g->step = (f32)left;
        if (!(left < 0.0f))
            break;
        g->step = (f32)(((long double)Random_Float() - 0.5f) * 0.16f + 0.1f);
        const HalVec3* pos = &obj->frame->pos;
        HalVec3 at;
        at.x = (f32)(((long double)Random_Float() - 0.5f) * 10.0f + pos->x);
        double y = pos->y;
        at.y = (f32)(y - __builtin_fabsl(((long double)Random_Float() - 0.5f) * 10.0f));
        long double r = (long double)Random_Float() - 0.5f;
        at.z = (f32)(r * 10.0f + obj->frame->pos.z);
        Sfx_RandomSurfacePoint(obj->id, &at, 0.7f);
        Explosion_Spawn(&at, 1, g->kind == AIGUN_QUAD ? 0.1f : 0.05f, 0, 0xffffffff);
        if (--g->blasts != 0)
            break;
        const f32* sphere = Model_GetBoundingSphere(obj->inst);
        at.x = sphere[0];
        at.y = sphere[1];
        at.z = sphere[2];
        f32 radius = (f32)__builtin_sqrtl(sphere[3]);
        Explosion_Spawn(&at, 1,
                        (f32)(g->kind == AIGUN_QUAD ? (long double)radius * 0.05f : (long double)radius * 0.03f), 0,
                        0xffffffff);
        if (g->kind == AIGUN_QUAD)
            return 0;
        Sfx_PlayAt(&obj->frame->pos, g_GunDeathSound[g->kind]);
        g->state = 4;
        List_Remove(g_HitList[0], obj);
        const ModelInst* inst = obj->inst;
        u32 room = inst != NULL ? inst->unk_0e : 0xffff;
        Sfx_SpawnDebrisCluster(&at, 4, (f32)((long double)radius * 0.05f), 7, 2.0f, 1.0f, 2.0f, 1.0f, 1.0f, 0.7f,
                               7.0f, 8.0f, 5, 0x23, room);
        Model_ShowShadow(obj->inst);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x00469110, AiGunMount_Update);

// Chooses a target, if it is time to.
void __thiscall AiGunMount_Look(AiMountedGun* g, f32 dt)
{
    Ai_SelectTarget(g->ai, 5, 0, dt);
    g->state = 2;
}
RE_HOOK(0x00469560, AiGunMount_Look);

// Turns the gun towards where the target will be, by at most `step` degrees.
void __fastcall AiGunMount_Aim(AiMountedGun* g, GameObj* obj)
{
    ObjBody gun;
    if (g->kind == AIGUN_QUAD)
        hal_MemCopy(&gun, obj->frame, 0x30);
    else
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &g->group[0], &gun.frame, NULL, 0);
    if (!Ai_TargetInRange(g->ai, &gun.frame))
        return;
    ObjBody body;
    const ObjFrame* target = Ai_GetTargetFrame(g->ai, &body);
    HalVec3 lead;
    Ai_LeadTarget(obj->frame, (const ObjBody*)target, 350.0f, &lead);
    if (g->fixed)
        ModelNode_Point(&gun.frame.pos, g->node[0], g->def[0]);
    else if (g->kind != AIGUN_QUAD)
        ModelNode_Point(&gun.frame.pos, g->node[1], g->def[1]);

    long double yaw = AiGunMount_Yaw(&gun.frame, &lead);
    f32 yawStep = (f32)yaw;
    if ((long double)g->step < __builtin_fabsl(yaw))
        yawStep = yawStep < 0.0f ? -g->step : g->step;
    long double pitchStep = AiGunMount_Pitch(&gun.frame, &lead);
    if ((long double)g->step < __builtin_fabsl(pitchStep))
        pitchStep = pitchStep < 0.0f ? -(long double)g->step : (long double)g->step;

    const u8* actor = (const u8*)g->actor;
    if (g->kind != AIGUN_QUAD) {
        if (yawStep > 0.0f) {
            long double v = (long double)yawStep + g->yaw;
            g->yaw = (f32)v;
            if (v > 180.0f)
                g->yaw = (f32)(v - 360.0f);
        } else if (yawStep < 0.0f) {
            long double v = (long double)yawStep + g->yaw;
            g->yaw = (f32)v;
            if (v < -180.0f)
                g->yaw = (f32)(v + 360.0f);
        }
        if (pitchStep > 0.0f) {
            long double v = pitchStep + g->pitch;
            g->pitch = (f32)v;
            if (v > 45.0f) {
                g->pitch = 45.0f;
                return;
            }
        }
        if (pitchStep < 0.0f) {
            long double v = pitchStep + g->pitch;
            g->pitch = (f32)v;
            if (v < -5.0f)
                g->pitch = -5.0f;
        }
        return;
    }

    // The quad: the limits of the actor, to both sides.
    if (yawStep > 0.0f && (long double)yawStep + g->yaw > RE_AT(actor + 0xb0, f32)) {
        g->yaw = RE_AT(actor + 0xb0, f32);
    } else {
        if (yawStep > 0.0f)
            g->yaw = (f32)((long double)yawStep + g->yaw);
        if (yawStep < 0.0f) {
            long double v = (long double)yawStep + g->yaw;
            g->yaw = (f32)v;
            f32 limit = -RE_AT(actor + 0xb0, f32);
            if (v < limit)
                g->yaw = limit;
        }
    }
    if (pitchStep > 0.0f) {
        long double v = pitchStep + g->pitch;
        g->pitch = (f32)v;
        if (v > RE_AT(actor + 0xb4, f32)) {
            g->pitch = RE_AT(actor + 0xb4, f32);
            return;
        }
    }
    // Quirk: by the side of the yaw, not of the pitch: a rise can be added twice and a fall lost.
    if (yawStep < 0.0f) {
        long double v = pitchStep + g->pitch;
        g->pitch = (f32)v;
        f32 limit = -RE_AT(actor + 0xb4, f32);
        if (v < limit)
            g->pitch = limit;
    }
}
RE_HOOK(0x00469590, AiGunMount_Aim);

// How far to turn to face a point: 90 * (1 - cos) on the ground plane, negative to one side.
x87_ret __fastcall AiGunMount_Yaw(const ObjFrame* from, const HalVec3* to)
{
    HalVec3 d;
    d.x = (f32)((long double)to->x - from->pos.x);
    d.y = 0.0f;
    d.z = (f32)((long double)to->z - from->pos.z);
    hal_VecNormalize(&d);
    HalVec3 f = { from->fwd.x, 0.0f, from->fwd.z };
    hal_VecNormalize(&f);
    long double r = (1.0f - ((long double)f.z * d.z + (long double)f.x * d.x)) * 90.0f;
    if ((long double)f.x * d.z - (long double)f.z * d.x > 0.0f)
        r = -r;
    return r;
}
RE_HOOK(0x00469950, AiGunMount_Yaw);
RE_HOOK(0x00469CD0, AiGunMount_Yaw);

// The angle in degrees up or down to a point.
x87_ret __fastcall AiGunMount_Pitch(const ObjFrame* from, const HalVec3* to)
{
    HalVec3 d;
    d.x = (f32)((long double)to->x - from->pos.x);
    d.y = (f32)((long double)to->y - from->pos.y);
    d.z = (f32)((long double)to->z - from->pos.z);
    hal_VecNormalize(&d);
    HalVec3 h;
    if (__builtin_fabsf(from->fwd.y) == 1.0f) {
        h.x = 0.0f;
        h.y = from->fwd.y;
        h.z = 0.0f;
    } else {
        long double len = __builtin_sqrtl((long double)d.z * d.z + (long double)d.x * d.x);
        if (!(len < 0.0f || len > 0.0f)) {
            h.x = 0.0f;
            h.y = from->fwd.y < 0.0f ? -1.0f : 1.0f;
            h.z = 0.0f;
        } else {
            h.y = from->fwd.y;
            h.x = (f32)(len * d.x);
            h.z = (f32)(len * d.z);
            hal_VecNormalize(&h);
        }
    }
    f32 dot = (f32)hal_VecDot(&d, &h);
    long double angle = (long double)Math_Acos(dot) * 57.29578f;
    if (d.y > h.y)
        angle = -angle;
    return angle;
}
RE_HOOK(0x00469A10, AiGunMount_Pitch);
RE_HOOK(0x00469D90, AiGunMount_Pitch);

// The sound of the gun turning, near enough to the eye.
void __fastcall AiGunMount_TurnSound(AiMountedGun* g, const FxUpdate* u)
{
    const MoveSound* sound = &g_MachineMoveSounds[g_GunTurnSound[g->kind]];
    const ObjBody* body = &g->ai->body;
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double s = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    long double range = sound->maxDistance;
    if (dz * dz + s > range * range + 50.0f) {
        if (g->emitterOn) {
            g->emitterOn = 0;
            sndRemoveEmitter(&g->em);
        }
        g->still = 0.0f;
        g->lastYaw = g->yaw;
        return;
    }
    if (__builtin_fabsl((long double)g->yaw - g->lastYaw) < 2.0) {
        long double still = (long double)u->seconds + g->still;
        g->still = (f32)still;
        if (g->emitterOn && !(still < 0.2f)) {
            g->emitterOn = 0;
            sndRemoveEmitter(&g->em);
        }
    } else {
        g->still = 0.0f;
        if (!g->emitterOn) {
            Sfx_AddEmitter(&g->em, &body->frame.pos, &body->vel, g_GunTurnSound[g->kind]);
            g->emitterOn = 1;
        }
    }
    g->lastYaw = g->yaw;
}
RE_HOOK(0x00469B70, AiGunMount_TurnSound);
