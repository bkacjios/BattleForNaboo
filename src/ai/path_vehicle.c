// The vehicles that follow a path.
#include "ai/path_vehicle.h"
#include "ai/handler_local.h"
#include "ai/loop_slots.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "main/shadows.h"
#include "sound/sound.h"
#include "weapons/explosions.h"

#define g_InCutscene            RE_GLOBAL(0x005430FC, u8)
#define g_StartCraft            RE_ARRAY(0x005216BC, u8)            // [level]
#define g_PathVehicleNames      RE_ARRAY(0x00527CB0, const char* P32)   // by kind
#define g_PathVehicleShadows    RE_ARRAY(0x00527CE0, PathVehicleShadow)
#define g_PathVehicleLoop       RE_ARRAY(0x0051AFD8, u32)           // engine sound by kind
#define g_PathVehicleShot       RE_ARRAY(0x0051B004, u32)           // fire sound by kind
#define g_MachineJetName        RE_ARRAY(0x005278C8, char)          // "wkX"
#define g_PathVehicleLoops      ((AiLoopSlots*)RE_ADDR(0x00549AF8))
#define g_CalloutTime           RE_GLOBAL(0x00549E20, f32)
#define g_CalloutGap            RE_GLOBAL(0x0051AFD4, f32)

u32 __fastcall AiPathVehicle_Handler(GameObj* obj, u16 msg, void* data)
{
    AiPathVehicle* v = obj->mem;
    switch (msg) {
    case 6:
        Actor_LoadCraftModel(g_PathVehicleNames[RE_AT((const u8*)data + 0x80, u32)]);
        return 0;
    case 1: {
        LevelActor* actor = data;
        u8* a = data;
        long double d = Sfx_GetDistanceUnit() * 50.0f;
        v->nearDist2 = (f32)(d * d);
        v->passSpeed = (f32)(Sfx_GetDistanceUnit() * 100.0f);
        v->loopSlot = 0xff;
        v->actor = actor;
        v->kind = RE_AT(a + 0x80, u32);
        if (g_InCutscene) {
            Actor_LoadCraftModel(g_PathVehicleNames[RE_AT(a + 0x80, u32)]);
            if (RE_AT(a + 0x80, u32) == PATHVEHICLE_BSTAP)
                RE_AT(a + 0xa8, f32) = g_StartCraft[g_StartLevel] == 1 ? 0.35f : 0.6f;
        }
        obj->inst = Model_CreateInst(g_PathVehicleNames[RE_AT(a + 0x80, u32)], NULL);
        ModelInst* inst = obj->inst;
        if (g_HasGround)
            inst->flags |= INSTF_FADE;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        v->scale = (f32)scale;
        if (RE_AT(a + 0x80, u32) == PATHVEHICLE_SINF2)
            v->scale = (f32)(scale * 0.3f);
        v->radius = (f32)((long double)inst->def->drawScale * hal_Rounded(v->scale));
        v->frameDist = RE_AT(a + 0x84, f32);
        inst->lodDist = (f32*)actor->range;
        if (g_HasGround || g_LevelHasRooms)
            inst->flags |= INSTF_FADE;
        v->emitterOn = 0;
        Model_CountLocators(obj->inst, "gn1", &v->group[0]);
        Model_CountLocators(obj->inst, "gn2", &v->group[1]);
        AiSys_Create(&v->ai, obj, actor, 0, (void*)AiPathVehicle_Init, NULL);
        switch (RE_AT(a + 0x80, u32)) {
        case PATHVEHICLE_BSTAP: case PATHVEHICLE_TFWC: case PATHVEHICLE_AAT: case PATHVEHICLE_SINF2:
            v->ai->flags |= AIF_UNK_20;
            break;
        default:
            v->ai->flags &= ~(u32)AIF_UNK_20;
            break;
        }
        v->moving = AiMove_StartFromActor(v->ai, actor) != 0;
        if (g_InCutscene)
            v->soundOn = g_StartLevel == 0x15 ? 0 : !v->moving;
        else
            v->soundOn = 1;
        Ai_UpdateRoom(v->ai);
        ModelInst* placed = obj->inst;
        Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, v->scale);
        Unk_4E62F0_Query(obj->inst, v->colour, (u32)(uintptr_t)&v->ai->body, (u32)(uintptr_t)v->ai->actor);
        const PathVehicleShadow* kind = &g_PathVehicleShadows[RE_AT(a + 0x80, u32)];
        v->shadow = NULL;
        if (__builtin_islessgreater(kind->alpha, 0.0f)
            && !(g_LevelHasRooms && ((const ModelInst*)obj->inst)->unk_0e == 0xffff)
            && g_LevelHasRooms + g_HasGround != 0) {
            u8* shadow = (u8*)GroundShadow_Create(kind->texture, 0,
                                                  Handler_Bits((f32)((long double)kind->length * hal_Rounded(v->radius))),
                                                  Handler_Bits((f32)((long double)kind->width * hal_Rounded(v->radius))), 1);
            v->shadow = (struct GroundShadow*)shadow;
            if (shadow != NULL) {
                RE_AT(shadow + 0x18, u32) = Handler_Bits(g_PathVehicleShadows[RE_AT(a + 0x80, u32)].alpha);
                RE_AT(shadow + 0x14, u32) = Handler_Bits(g_PathVehicleShadows[RE_AT(a + 0x80, u32)].fadeHeight);
                RE_AT(shadow + 0x08, u32) = Handler_Bits(g_PathVehicleShadows[RE_AT(a + 0x80, u32)].unk_10);
                RE_AT(shadow + 0x1c, u32) = Handler_Bits(g_PathVehicleShadows[RE_AT(a + 0x80, u32)].unk_14);
            }
        }
        v->drawn = 0;
        AiPathVehicle_ResetJets(v);
        v->callout.set = -1;
        AiCallout_Init(&v->callout, (s32)RE_AT(a + 0x80, u32));
        break;
    }
    case 2:
        AiPathVehicle_Nop();
        AiLoopSlots_Stop(g_PathVehicleLoops, v->loopSlot);
        AiCallout_Release(&v->callout);
        if (v->shadow != NULL)
            GroundShadow_Free(v->shadow);
        if (v->emitterOn)
            sndRemoveEmitter(&v->em);
        AiSys_Remove(&v->ai);
        Model_FreeInst(obj->inst);
        break;
    case 3: {
        const FxUpdate* u = data;
        AiMove_Update(v->ai, u->seconds);
        if (AiPathVehicle_Update(v, u) && Ai_CheckDespawn(v->ai))
            AiPathVehicle_Jets(obj, v, u->seconds);
        else
            Obj_Delete(obj->id);
        break;
    }
    case 4: {
        u8 drawn;
        if (v->frameDist > 0.0f) {
            drawn = Model_DrawFrame(data, obj->inst, obj->frame, v->scale,
                                    (f32)((long double)v->scale + v->frameDist), 3);
        } else {
            ModelInst* placed = obj->inst;
            Frame_ToMatrix(&placed->nodes[0].node.data->local, obj->frame, v->scale);
            drawn = Model_Draw(data, obj->inst, NULL, v->radius, 3);
        }
        v->drawn = drawn;
        if (v->shadow != NULL) {
            if (!drawn && g_LevelHasRooms)
                break;
            const ModelInst* inst = obj->inst;
            if (inst->flags & INSTF_FADE) {
                const HalVec3* eye = &((const ModelView*)data)->camera->pos;
                const HalVec3* pos = &obj->frame->pos;
                long double x = (long double)pos->x - eye->x;
                long double y = (long double)pos->y - eye->y;
                long double z = (long double)pos->z - eye->z;
                if (!(x * x + y * y + z * z >= inst->lodDist[4]))
                    GroundShadow_Project(data, obj->frame, v->shadow, inst->unk_0e);
            } else {
                GroundShadow_Project(data, obj->frame, v->shadow, inst->unk_0e);
            }
        }
        if (drawn) {
            // Quirk: the byte at +0x47 of the actor is put back after the lights.
            u8 saved = RE_AT((const u8*)v->ai->actor + 0x47, u8);
            Model_UpdateLights(obj->inst, 0);
            RE_AT((u8*)v->ai->actor + 0x47, u8) = saved;
        }
        break;
    }
    case 5: {
        if (g_LevelHasRooms && ((const ModelInst*)obj->inst)->unk_0e == 0xffff)
            break;
        AiPathVehicle_DamageEffect(data);
        if (v->state != 1)
            break;
        if (Ai_Damage(v->ai, data)) {
            v->state = 2;
            v->wreckTime = 5.0f;
            AiMove_Stop(v->ai);
            Sfx_PlayAt(&v->ai->body.frame.pos, 0x85);
            AiPathVehicle_Wreck(obj, v);
            break;
        }
        if ((u8)v->callout.set == 0xff)
            break;
        u16 type = RE_AT((const u8*)data + 8, u16);
        if (type >= 0xe || type == 6)
            break;
        u32 source = RE_AT((const u8*)data + 4, u32);
        if (source == 0xffff)
            break;
        for (s32 i = 0; i < 2; i++) {
            if (source != g_PlayerObjIds[i])
                continue;
            if (!(Ai_GetHealthPercent(v->ai) >= 50.0f)) {
                v->callout.unk_08 = 1;
                if (!v->callout.unk_09)
                    g_CalloutTime = (f32)((long double)g_CalloutGap * 0.25f + g_CalloutTime);
            }
            AiCallout_Speak(&v->callout);
            break;
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0046D7F0, AiPathVehicle_Handler);

void __fastcall AiPathVehicle_ResetJets(AiPathVehicle* v)
{
    if (v->kind == PATHVEHICLE_TFWC)
        v->jetTimer = 0.0f;
}
RE_HOOK(0x0046E000, AiPathVehicle_ResetJets);

void __cdecl AiPathVehicle_Nop(void)
{
}
RE_HOOK(0x0046E030, AiPathVehicle_Nop);

// The two jets of a "tfwc" that was drawn, longer the faster it flies.
void __fastcall AiPathVehicle_Jets(GameObj* obj, AiPathVehicle* v, f32 seconds)
{
    if (!v->drawn || v->kind != PATHVEHICLE_TFWC)
        return;
    long double left = (long double)v->jetTimer - seconds;
    v->jetTimer = (f32)left;
    if (left > 0.0f)
        return;
    v->jetTimer = 0.1f;
    char name[4];
    memcpy(name, g_MachineJetName, 4);
    const ObjBody* ride = (const ObjBody*)obj->frame;
    long double speed = __builtin_sqrtl((long double)ride->vel.x * ride->vel.x
                                        + (long double)ride->vel.z * ride->vel.z)
                        * 0.2f;
    f32 part = hal_Rounded(speed);
    if (!(speed < 1.0f))
        part = 1.0f;
    else if (!(part > 0.0f))
        return;
    for (s32 i = 0; i < 2; i++) {
        name[2] = (char)('1' + i);
        ObjBody jet;
        Model_GetLocatorFrame(obj->inst, name, 0, &jet.frame, NULL, 0);
        jet.frame.fwd.x = -jet.frame.fwd.x;
        jet.frame.fwd.y = -jet.frame.fwd.y;
        jet.frame.fwd.z = -jet.frame.fwd.z;
        jet.frame.pos.x = (f32)((long double)jet.frame.fwd.x * 0.1f + jet.frame.pos.x);
        jet.frame.pos.y = (f32)((long double)jet.frame.fwd.y * 0.1f + jet.frame.pos.y);
        jet.frame.pos.z = (f32)((long double)jet.frame.fwd.z * 0.1f + jet.frame.pos.z);
        jet.vel = ((const ObjBody*)obj->frame)->vel;
        f32 length = (f32)(((long double)Random_Float() * 0.4f + 1.6f) * part);
        Sfx_SpawnJet(obj->id, &jet, -0.1f, Handler_Bits(4.0f), Handler_Bits(100.0f), length, 0.2f, 0,
                     Handler_Bits(1.0f));
    }
}
RE_HOOK(0x0046E050, AiPathVehicle_Jets);

void __fastcall AiPathVehicle_DamageEffect(const u8* damage)
{
    Sfx_DamageEffect(damage, 0);
}
RE_HOOK(0x0046E250, AiPathVehicle_DamageEffect);

// A random turn about the up axis, in steps of ten degrees, of the side axis: what a wreck spins about.
static void PathVehicle_RandomSpin(AiPathVehicle* v, const ObjBody* body)
{
    v->dustTimer = 0.0f;
    v->spun = 0.0f;
    HalVec3 side;
    hal_VecCross(&side, &body->frame.fwd, &body->frame.up);
    f32 deg = (f32)((long double)((s32)(s16)Random_Next() % 24 - 12) * 10.0f);
    HalQuat q;
    hal_QuatFromUnitAxisAngle(&q, &body->frame.up, deg);
    hal_QuatRotateVector(&q, &side, &v->spinAxis);
}

// The vehicle is destroyed.
void __fastcall AiPathVehicle_Wreck(GameObj* obj, AiPathVehicle* v)
{
    ObjBody* body = (ObjBody*)obj->frame;
    f32 size = 1.0f;
    switch (v->kind) {
    case PATHVEHICLE_GIAN: case PATHVEHICLE_FSPDR: case PATHVEHICLE_AAT:
        PathVehicle_RandomSpin(v, body);
        body->vel.y = -20.0f;
        size = 0.5f;
        goto bang;
    case PATHVEHICLE_BSTAP:
        hal_VecCross(&v->spinAxis, &body->frame.up, &body->frame.fwd);
        body->vel.y = -28.0f;
    bang: {
            const f32* sphere = Model_GetBoundingSphere(obj->inst);
            HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
            Explosion_Spawn(&centre, 1, (f32)((long double)sphere[3] * size * 0.01f), 0, 0xffffffff);
            break;
        }
    case PATHVEHICLE_SWSPDR:
    case PATHVEHICLE_TFWC:
        if (v->kind == PATHVEHICLE_SWSPDR)
            size = 0.5f;
        PathVehicle_RandomSpin(v, body);
        Sfx_SpawnExplosionCluster(&body->frame.pos, 7, (f32)((long double)size * 6.0f), 0xc,
                                  (f32)((long double)size * 0.03f), (f32)((long double)size * 0.06f));
        Sfx_SpawnSmokeEmitter(&body->frame.pos, obj->id, (f32)((long double)size * 10.0f),
                              (f32)((long double)size * 5.0f), 2.0f, 1.0f);
        {
            HalVec3 spray = { size, (f32)((long double)size * 40.0f), size };
            Sfx_SpawnObjectSpray(obj->id, &spray);
        }
        break;
    case PATHVEHICLE_NSTAR: case PATHVEHICLE_NPC: case PATHVEHICLE_NBMBR: case PATHVEHICLE_SINF2:
        v->airTime = 0.0f;
        if (g_HasGround + g_LevelHasRooms != 0)
            Craft_SpawnSmoke(obj->id, &body->frame, 1.2f, 12.0f, 5.0f);
        else
            Sfx_SpawnFireEmitter(&body->frame.pos, obj->id, 6.0f, 4.0f, 1.0f, 3.0f);
        break;
    default:
        break;
    }
}
RE_HOOK(0x0046E270, AiPathVehicle_Wreck);

// Set up by AiSys_Create.
void __fastcall AiPathVehicle_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiPathVehicle* v = obj->mem;
    ((AiRec*)(uintptr_t)obj->unk_10)->flags |= AIF_UNK_10;
    Ai_InitFromActor((AiRec*)(uintptr_t)obj->unk_10, (AiGunCallback)AiPathVehicle_Fire, 0, 400.0f, 450.0f, 0.0f);
    Handler_Enlist(obj, 4);
    v->state = 1;
}
RE_HOOK(0x0046E5C0, AiPathVehicle_Init);

// The callback of the gun.
u32 __fastcall AiPathVehicle_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiPathVehicle* v = obj->mem;
    HalVec3 size = { 0.35f, 0.35f, 20.0f };
    f32 speed = 140.0f;
    const u32 kind = v->kind;
    const u8 big = kind == PATHVEHICLE_NSTAR || kind == PATHVEHICLE_NPC || kind == PATHVEHICLE_NBMBR
                   || kind == PATHVEHICLE_SINF2;
    if (g_LevelHasRooms) {
        if (big)
            speed = 660.0f;
        else if (kind == PATHVEHICLE_TFWC)
            speed = 444.0f;
    } else {
        size = (HalVec3){ 0.5f, 0.5f, 40.0f };
        if (g_HasGround) {
            speed = 260.0f;
            if (big) {
                size.z = 80.0f;
                speed = 660.0f;
            } else if (kind == PATHVEHICLE_TFWC) {
                speed = 450.0f;
            }
        } else {
            speed = 500.0f;
            if (big) {
                size.z = 80.0f;
                speed = 1300.0f;
            }
        }
    }
    s32 group = v->group[v->barrel & 1];
    if (group < 0)
        group = v->group[0];
    ObjBody muzzle;
    if (group < 0)
        hal_MemCopy(&muzzle, obj->frame, sizeof muzzle);
    else
        Model_GetLocatorFrameEx(obj->inst, NULL, 0, &group, &muzzle.frame, NULL, 0);
    f32 rate = RE_AT((const u8*)v->ai->actor + 0xe0, f32);
    if (rate > 0.0f)
        Ai_TurnToTarget(v->ai, &muzzle.frame, speed, rate);
    Ai_Wobble(v->ai, &muzzle.frame, 0);
    f32 clear;
    if (Ai_CheckLineOfFire(v->ai, &muzzle.frame, 0, &clear)) {
        Ai_FireWeapon(v->ai, ((v->ai->flags & 0x20) | 0x40) >> 5, &muzzle.frame, &size, 1, speed);
        Sfx_PlayAt(&v->ai->body.frame.pos, g_PathVehicleShot[v->kind]);
    }
    return 0;
}
RE_HOOK(0x0046E690, AiPathVehicle_Fire);

// A frame of the vehicle. 0: it is to be removed.
u8 __fastcall AiPathVehicle_Update(AiPathVehicle* v, const FxUpdate* u)
{
    switch (v->state) {
    case 2:
        return !AiPathVehicle_GoDown(Obj_Get(v->ai->objId), v, u->seconds);
    case 1:
        if (g_LevelHasRooms && ((const ModelInst*)Obj_Get(v->ai->objId)->inst)->unk_0e == 0xffff)
            break;
        Ai_SelectTarget(v->ai, 5, 0, u->seconds);
        if (Ai_TargetInRange2(v->ai, NULL))
            Ai_UpdateGun(v->ai, 0, u->seconds, 0);
        break;
    }
    if (!g_InCutscene) {
        if (v->moving)
            AiPathVehicle_Sounds(v, &v->ai->body, u);
    } else if (v->moving) {
        if (v->soundOn) {
            if (!(hal_VecLength(&v->ai->body.vel) > 0.05f)) {
                if (v->emitterOn) {
                    sndRemoveEmitter(&v->em);
                    v->emitterOn = 0;
                    v->soundOn = 0;
                }
            } else {
                AiPathVehicle_Sounds(v, &v->ai->body, u);
            }
        } else if (g_StartLevel != 0x15 && hal_VecLength(&v->ai->body.vel) > 0.05f) {
            v->soundOn = 1;
        }
    }
    return 1;
}
RE_HOOK(0x0046E8E0, AiPathVehicle_Update);

// A frame of the destroyed vehicle. 1: it is down.
u8 __fastcall AiPathVehicle_GoDown(GameObj* obj, AiPathVehicle* v, f32 seconds)
{
    ObjBody* body = (ObjBody*)obj->frame;
    f32 size;
    switch (v->kind) {
    case PATHVEHICLE_TFWC:
    case PATHVEHICLE_SWSPDR: {
        if (!(v->spun >= 30.0f)) {
            long double step = (long double)seconds * 10.0f;
            f32 deg = (f32)step;
            v->spun = (f32)(step + v->spun);
            Frame_Rotate(&body->frame, &v->spinAxis, deg, 0);
            long double left = (long double)v->dustTimer - seconds;
            v->dustTimer = (f32)left;
            if (!(left > 0.0f)) {
                v->dustTimer = 1.0f / 30.0f;
                HalVec3 corner, a, b, at;
                Sfx_GetTopFace(obj->id, &corner, &a, &b, 0.8f);
                f32 r1 = (f32)Random_Float();
                long double r2 = Random_Float();
                at.x = (f32)((long double)b.x * r2 + (long double)a.x * r1 + corner.x);
                at.y = (f32)((long double)b.y * r2 + (long double)a.y * r1 + corner.y);
                at.z = (f32)((long double)b.z * r2 + (long double)a.z * r1 + corner.z);
                Ai_SpawnDust(&at);
            }
        }
        AiPathVehicle_Slow(body, hal_Rounded((long double)seconds * 40.0f));
        body->vel.y = (f32)((long double)seconds + body->vel.y);
        Obj_MoveByVelocity(obj, 0, seconds);
        long double ground = Sfx_SurfaceHeightAt(obj, 0);
        if (ground > body->frame.pos.y)
            return 0;
        body->frame.pos.y = (f32)ground;
        return 1;
    }
    case PATHVEHICLE_GIAN: case PATHVEHICLE_FSPDR: case PATHVEHICLE_AAT:
        size = 0.5f;
        break;
    case PATHVEHICLE_BSTAP:
        size = 1.0f;
        break;
    case PATHVEHICLE_NSTAR: case PATHVEHICLE_NPC: case PATHVEHICLE_NBMBR: case PATHVEHICLE_SINF2: {
        HalVec3 side;
        hal_VecCross(&side, &body->frame.fwd, &body->frame.up);
        HalQuat roll, pitch, both;
        hal_QuatFromUnitAxisAngle(&roll, &body->frame.fwd, (f32)((long double)seconds * 40.0f));
        hal_QuatFromUnitAxisAngle(&pitch, &side, (f32)((long double)seconds * 10.0f));
        hal_QuatMul(&pitch, &roll, &both);
        Frame_RotateQuat(&body->frame, &both, 0);
        body->vel.y = (f32)((long double)seconds * 30.0f + body->vel.y);
        Obj_MoveByVelocity(obj, 0, seconds);
        if (g_HasGround + g_LevelHasRooms != 0) {
            long double ground = Sfx_SurfaceHeightAt(obj, 0);
            if (ground > body->frame.pos.y)
                return 0;
            body->frame.pos.y = (f32)ground;
            if (g_HasGround) {
                Sfx_SpawnExplosionFlash(0x8002, &body->frame.pos, NULL, NULL, 5.0f, 8.0f, 1.0f, 0.6f);
                ShadowObj_CreateFading(3, body->frame.pos.x, body->frame.pos.z, Handler_Bits(5.0f),
                                       Handler_Bits(10.0f), 0.5f);
                Sfx_SpawnDebrisCluster(&body->frame.pos, 0xa, 6.0f, 0x10, 5.0f, 1.0f, 2.0f, 1.0f, 1.0f, 1.0f, 14.0f,
                                       6.0f, 5, 0x28, 0xffff);
                Sfx_SpawnExplosionCluster(&body->frame.pos, 4, 5.0f, 8, 0.1f, 0.15f);
            }
            return 1;
        }
        long double air = (long double)seconds + v->airTime;
        v->airTime = (f32)air;
        if (!(air > 5.0f))
            return 0;
        Explosion_Spawn(&body->frame.pos, 1, 0.1f, 0, 0xffffffff);
        Sfx_SpawnExplosionFlash(0x8002, &body->frame.pos, NULL, NULL, 5.0f, 8.0f, 1.0f, 0.6f);
        return 1;
    }
    default:
        return 0;
    }

    // Tumbling until it hits the ground.
    Frame_Rotate(&body->frame, &v->spinAxis, (f32)((long double)seconds * 200.0f), 0);
    f32 slow = hal_Rounded((long double)seconds * 40.0f);
    AiPathVehicle_Slow(body, slow);
    body->vel.y = (f32)((long double)slow + body->vel.y);
    Obj_MoveByVelocity(obj, 0, seconds);
    long double ground = Sfx_SurfaceHeightAt(obj, 0);
    if (ground > body->frame.pos.y)
        return 0;
    body->frame.pos.y = (f32)ground;
    ObjBody shock = *body;
    Sfx_GetObjectExtents(obj->id, &shock.vel, NULL);
    shock.vel.x = (f32)((long double)shock.vel.x * 1.1f);
    shock.vel.y = (f32)((long double)shock.vel.y * 1.1f);
    shock.vel.z = (f32)((long double)shock.vel.z * 1.1f);
    Sfx_SpawnShockwave(0x8002, (const SfxTransform*)&shock, NULL, 0.3f, 0.7f, 1.0f);
    const f32* sphere = Model_GetBoundingSphere(obj->inst);
    HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
    long double r = (long double)sphere[3] * size;
    f32 radius = (f32)(r * 0.4f);
    Sfx_SpawnExplosionCluster(&centre, 5, radius, 8, (f32)(r * 0.005f), (f32)(r * 0.007f));
    Sfx_SpawnDebrisCluster(&centre, 5, radius, 8, 5.0f, 0.5f, 1.0f, 0.8f, 1.0f, 1.0f, 14.0f, 4.0f, 5, 0x28, 0xffff);
    return 1;
}
RE_HOOK(0x0046EA50, AiPathVehicle_GoDown);

// Takes amount off the sideways speed.
void __thiscall AiPathVehicle_Slow(ObjBody* body, f32 amount)
{
    long double x = __builtin_fabsl((long double)body->vel.x) - amount;
    if (x < 0.0f)
        x = 0.0f;
    body->vel.x = (f32)((body->vel.x >= 0.0f ? 1.0f : -1.0f) * x);
    long double z = __builtin_fabsl((long double)body->vel.z) - amount;
    if (z < 0.0f)
        z = 0.0f;
    body->vel.z = (f32)((body->vel.z >= 0.0f ? 1.0f : -1.0f) * z);
}
RE_HOOK(0x0046F0C0, AiPathVehicle_Slow);

// The engine near the eye, and for "nstar" and "npc" the sound of passing fast.
void __fastcall AiPathVehicle_Sounds(AiPathVehicle* v, const ObjBody* body, const FxUpdate* u)
{
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double s = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    f32 dist2 = hal_Rounded(dz * dz + s);
    long double range = Sfx_GetDistanceUnit() * g_MachineMoveSounds[4].maxDistance;
    long double r2 = range * range;
    if (v->emitterOn) {
        if (r2 + 50.0f < dist2) {
            v->emitterOn = 0;
            sndRemoveEmitter(&v->em);
            return;
        }
        Sfx_MoveEmitter(&v->em, &body->frame.pos, &body->vel, g_PathVehicleLoop[v->kind]);
    } else if (!(dist2 >= r2)) {
        v->emitterOn = 1;
        Sfx_AddEmitter(&v->em, &body->frame.pos, &body->vel, g_PathVehicleLoop[v->kind]);
    }

    if (v->kind != PATHVEHICLE_NPC && v->kind != PATHVEHICLE_NSTAR)
        return;
    if (!(dist2 > v->nearDist2)) {
        if (v->loopSlot == 0xff) {
            if (v->emitterOn) {
                const HalVec3* eye = &((const ObjBody*)(const void*)u->eye)->vel;
                long double x = (long double)eye->x - body->vel.x;
                long double y = (long double)eye->y - body->vel.y;
                long double z = (long double)eye->z - body->vel.z;
                if (!(__builtin_sqrtl(z * z + y * y + x * x) >= v->passSpeed))
                    return;
                u32 sound = 0x5a + (((s16)Random_Next() & 7) != 0);
                v->loopSlot = AiLoopSlots_Start(g_PathVehicleLoops, &body->frame.pos, sound);
                return;
            }
        } else if (v->emitterOn) {
            AiLoopSlots_Move(g_PathVehicleLoops, v->loopSlot, &body->frame.pos);
            return;
        }
    }
    AiLoopSlots_Stop(g_PathVehicleLoops, v->loopSlot);
    v->loopSlot = 0xff;
}
RE_HOOK(0x0046F190, AiPathVehicle_Sounds);
