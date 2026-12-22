// The ground vehicle enemy: it drives along its movement, fires, and is wrecked, sometimes skidding on for a while
// before it hits the ground.
#include <string.h>
#include "ai/ground_vehicle.h"
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "gsys/gsys.h"
#include "main/death.h"
#include "main/fx_misc.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/sfx.h"
#include "sound/sound.h"
#include "weapons/explosions.h"
#include "main/frame_step.h"

#define g_HitList           RE_ARRAY(0x005430EC, ObjId)        // [4]
#define g_VehicleLoops      ((AiLoopSlots*)RE_ADDR(0x00549AF8))
#define g_VehicleLodDists   RE_ADDR(0x005278D8)
#define g_VehicleGunSize    ((const HalVec3*)RE_ADDR(0x005278F0))
#define g_VehicleMoveSounds RE_ARRAY(0x00522774, MoveSound)

RE_FUNC(0x00488D00, x87_ret, __fastcall, Vehicle_GroundHeight, (const HalVec3* pos, u32 room, WorldHit* out));
RE_FUNC(0x004D8920, void, __fastcall, Fx_Damage_4D8920, (void* msg, u32 type));
RE_FUNC(0x004D9DA0, void, __fastcall, Sfx_Unk_4D9DA0,
        (const HalVec3* at, u32 kind, f32 a, f32 b, f32 c, f32 d, u32 room, f32 e));
RE_FUNC(0x004DA270, void, __fastcall, Sfx_Unk_4DA270,
        (const HalVec3* at, u32 kind, f32 a, f32 b, f32 c, f32 d, u32 room, f32 e));
RE_FUNC(0x004DA8E0, void, __fastcall, Sfx_Unk_4DA8E0, (const HalVec3* pos, u32 kind, f32 a, u32 b, f32 c, f32 d));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));

// The message 8 a gun sends to its new shot.
typedef struct ShotSetup {
    u16 type;                   // +00
    u16 unk_02;
    u32 target;                 // +04
    u32 unk_08[2];
    f32 unk_10;
    f32 unk_14;
    u32 unk_18;
    f32 unk_1c;
} ShotSetup;                    // 0x20

static inline u16 Vehicle_Room(const GameObj* obj)
{
    const ModelInst* inst = obj->inst;
    return inst != NULL ? inst->unk_0e : 0xffff;
}

static inline u32 Vehicle_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

s32 __fastcall AiVehicle_Handler(GameObj* obj, s32 msg, void* data)
{
    AiVehicle* v = obj->mem;
    switch (msg & 0xffff) {
    case 6: {                                       // load
        u16 type = *(const u16*)data;
        Actor_LoadCraftModel(type == 9 ? "dsf" : type == 10 ? "dbmbr" : "smg2a");
        return 0;
    }
    case MSG_CREATE: {
        LevelActor* actor = data;
        long double unit = Sfx_GetDistanceUnit() * 50.0f;
        v->nearDist2 = (f32)(unit * unit);
        v->farSound = (f32)(Sfx_GetDistanceUnit() * 100.0f);
        v->loopSlot = 0xff;
        const char* name;
        if (actor->type == 9) {
            v->kind = AIVEHICLE_DSF;
            name = "dsf";
        } else if (actor->type == 10) {
            v->kind = AIVEHICLE_DBMBR;
            name = "dbmbr";
        } else {
            v->kind = AIVEHICLE_SMG2A;
            name = "smg2a";
        }
        obj->inst = Model_CreateInst(name, NULL);
        v->actor = actor;
        ModelInst* inst = obj->inst;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        v->scale = (f32)scale;
        v->radius = (f32)(scale * inst->def->drawScale);
        inst->lodDist = (f32*)g_VehicleLodDists;
        inst->flags |= INSTF_FADE;
        v->emitterOn = 0;
        AiSys_Create(&v->ai, obj, actor, 0, (void*)AiVehicle_Init, NULL);
        AiMove_StartFromActor(v->ai, actor);
        Ai_UpdateRoom(v->ai);
        v->emitterOn = 0;
        inst = obj->inst;
        if (inst != NULL)
            Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, v->scale);
        Unk_4E62F0_Query(obj->inst, v->colour, 0, 0);

        if (g_HasGround || (g_LevelHasRooms && ((ModelInst*)obj->inst)->unk_0e != 0xffff)) {
            f32 width, length;
            u32 kind;
            if (v->kind == AIVEHICLE_DSF) {
                kind = 0xf;
                width = (f32)((long double)v->radius * 1.8000001f);
                length = (f32)((long double)v->radius * 2.25f);
            } else if (v->kind == AIVEHICLE_DBMBR) {
                kind = 0x10;
                width = length = (f32)((long double)v->radius * 1.2f);
            } else {
                kind = 0x11;
                width = length = (f32)((long double)v->radius * 1.5f);
            }
            v->shadow = GroundShadow_Create(kind, 0, Vehicle_Bits(width), Vehicle_Bits(length), 0);
            if (v->shadow != NULL) {
                RE_AT((u8*)v->shadow + 0x18, f32) = 300.0f;
                RE_AT((u8*)v->shadow + 0x14, f32) = 1.0f;
                RE_AT((u8*)v->shadow + 0x1c, f32) = 0.3f;
            }
        } else {
            v->shadow = NULL;
        }
        v->callout.set = -1;
        if (v->kind == AIVEHICLE_SMG2A && Ai_GetMode(v->ai) == 0)
            AiCallout_Init(&v->callout, 0x45);
        return 1;
    }
    case MSG_DESTROY:
        if (v->emitterOn)
            sndRemoveEmitter(&v->em);
        AiLoopSlots_Stop(g_VehicleLoops, v->loopSlot);
        AiCallout_Release(&v->callout);
        if (v->shadow != NULL)
            GroundShadow_Free(v->shadow);
        AiSys_Remove(&v->ai);
        Model_FreeInst(obj->inst);
        return 1;
    case MSG_UPDATE: {
        const FxUpdate* u = data;
        AiMove_Update(v->ai, u->seconds);
        if (AiVehicle_Update(v, obj, u) && Ai_CheckDespawn(v->ai)) {
            AiVehicle_Sounds(v, (const ObjBody*)obj->frame, u);
            ModelInst* inst = obj->inst;
            Frame_ToMatrix(&inst->nodes[0].draw.local, obj->frame, v->scale);
        } else {
            Obj_Delete(obj->id);
        }
        return 1;
    }
    case MSG_4: {                                   // draw
        ModelView* view = data;
        u8 seen = 0;
        if (Model_DrawFrame(view, obj->inst, obj->frame, v->scale, (f32)((long double)v->scale * 0.65f), 3)) {
            Model_UpdateLights(obj->inst, 0);
            seen = 1;
        }
        struct GroundShadow* shadow = v->shadow;
        if (shadow != NULL && (seen || !g_LevelHasRooms)) {
            const ModelInst* inst = obj->inst;
            if (inst->flags & INSTF_FADE) {
                const HalVec3* pos = &obj->frame->pos;
                const HalVec3* eye = &view->camera->pos;
                long double z = (long double)pos->z - eye->z;
                long double y = (long double)pos->y - eye->y;
                long double x = (long double)pos->x - eye->x;
                if (x * x + y * y + z * z >= inst->lodDist[4])
                    return 1;
            }
            GroundShadow_Project(view, obj->frame, shadow, inst->unk_0e);
        }
        return 1;
    }
    case 5: {                                       // hit
        if (g_LevelHasRooms)
            return 1;
        u32* hit = data;
        const AiHitMsg* m = data;
        Fx_Damage_4D8920(hit, 0);
        if (v->state == 1) {
            if (Ai_Damage(v->ai, m)) {
                List_Remove(g_HitList[2], obj);
                List_Remove(g_HitList[1], obj);
                List_Remove(g_HitList[3], obj);
                AiVehicle_Wreck(obj, v, hit);
                v->state = 2;
                AiMove_Stop(v->ai);
                v->dying = 0.0f;
                Sfx_PlayAt(&obj->frame->pos, 0x19);
            } else if ((u8)v->callout.set != 0xff && m->unk_08 < 0xe && m->unk_08 != 6 && m->sourceId != 0xffff
                       && (m->sourceId == g_PlayerObjIds[0] || m->sourceId == g_PlayerObjIds[1])) {
                if (!(Ai_GetHealthPercent(v->ai) >= 50.0f)) {
                    v->callout.unk_08 = 1;
                    if (v->callout.unk_09 == 0)
                        RE_GLOBAL(0x00549E20, f32) += 4.0f;
                }
                AiCallout_Speak(&v->callout);
            }
        }
        if (hit[0] != 0xffff)
            Obj_Delete(hit[0]);
        return 1;
    }
    }
    return 1;
}
RE_HOOK(0x0045E140, AiVehicle_Handler);

// The effects of the killing hit: the wreck goes on for a while with smoke, or it goes at once in one of three ways.
void __fastcall AiVehicle_Wreck(GameObj* obj, AiVehicle* v, const u32* hit)
{
    const HalVec3* pos = &obj->frame->pos;
    u8 keepEffect = 1;
    if (g_HasGround + g_LevelHasRooms != 0) {
        u8 burn = 1;
        if (hit[0] != 0xffff && hit[1] != 0xffff && g_PlayerObjIds[0] == hit[1]) {
            const ObjFrame* shot = Obj_GetFrame(hit[0]);
            if (shot != NULL && !(hal_VecDot(&shot->fwd, &obj->frame->fwd) > -0.9063077f))
                burn = 0;                           // hit head on
        }
        if (burn && (s32)(s16)Random_Next() % 100 >= 30) {
            Sfx_RandomUnitVector(&v->spinAxis);
            long double r = Random_Float();
            v->spinSpeed = (f32)((r + r + 5.0f) * 60.0f);
            switch ((u32)((s32)(s16)Random_Next() % 7)) {
            case 0:
            case 3:
                Sfx_SpawnSmokeEmitter(pos, obj->id, 6.0f, 5.0f, 1.0f, 2.0f);
                return;
            case 1:
            case 4:
                Craft_SpawnSmoke(obj->id, obj->frame, 1.2f, 12.0f, 5.0f);
                return;
            case 6:
                Craft_SpawnSmoke(obj->id, obj->frame, 1.2f, 12.0f, 5.0f);
                /* fall through */
            case 2:
            case 5:
                Fx_Emitter_4D6E30(pos, obj->id, 6.0f, 4.0f, 1.0f, 2.0f);
                return;
            }
            return;
        }
        keepEffect = 0;
    }

    static const u8 colour[4] = { 0xfa, 0xf5, 0xff, 0x80 };
    u8 c[4];
    memcpy(c, colour, 4);
    switch ((s32)(s16)Random_Next() % 3) {
    case 2: {
        ObjBody body;
        memcpy(&body, obj->frame, sizeof body);
        Explosion_Spawn(pos, 1, (f32)((long double)v->scale * 0.02f), 0, 0xffffffff);
        s32 n = (s32)(s16)Random_Next() % 4 + 5;
        for (s32 i = 0; i < n; i++) {
            HalVec3 axis;
            Sfx_RandomUnitVector(&body.frame.pos);
            Sfx_RandomScale(&body.frame.pos, 0.5f, 2.0f);
            body.frame.pos.x = (f32)((long double)body.frame.pos.x + pos->x);
            body.frame.pos.y = (f32)((long double)body.frame.pos.y + pos->y);
            body.frame.pos.z = (f32)((long double)body.frame.pos.z + pos->z);
            Sfx_RandomUnitVector(&axis);
            Frame_Rotate(&body.frame, &axis, (f32)((Random_Float() - 0.5f) * 360.0f), 0);
            u32 room = ((const ModelInst*)obj->inst)->unk_0e;
            f32 b = (f32)((Random_Float() - 0.5f) * 8.0f + 20.0f);
            f32 a = (f32)((Random_Float() - 0.5f) * 0.8f + 0.7f);
            Sfx_Unk_4DA270(&body.frame.pos, 0, a, b, 2.0f, 0.5f, room, -1.0f);
        }
        break;
    }
    case 1: {
        Sfx_Unk_4DA8E0(pos, 6, 2.0f, 10, 0.06f, 0.09f);
        Sfx_Unk_4DA270(pos, 0, 0.5f, 20.0f, 2.0f, 0.5f, ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
        HalVec3 up;
        Sfx_RandomUnitVector(&up);
        f32 duration = (f32)(Random_Float() * 0.2f + 0.6f);
        f32 height = (f32)((Random_Float() - 0.5f) * 0.2f + 0.95f);
        Sfx_SpawnExplosionFlash(0x8002, pos, &up, c, 6.0f, 10.0f, height, duration);
        break;
    }
    case 0: {
        Explosion_Spawn(pos, 1, (f32)((long double)v->scale * 0.02f), 0, 0xffffffff);
        HalVec3 up;
        Sfx_RandomDirFromCamera(NULL, &up, 0.0f, 0x28, 0xf, 1);
        if (keepEffect)
            Sfx_SpawnExplosionFlash(1, pos, &up, c, 1.0f, 7.0f, 0.4f, 1.0f);
        Sfx_Unk_4D9DA0(pos, 0, 0.3f, 12.0f, 2.0f, 0.5f, ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
        Sfx_Unk_4DA270(pos, 0, 0.5f, 20.0f, 2.0f, 0.5f, ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
        break;
    }
    }
    Obj_Delete(obj->id);
}
RE_HOOK(0x0045E7B0, AiVehicle_Wreck);

void __fastcall AiVehicle_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiVehicle* v = obj->mem;
    v->state = 1;
    v->ai->flags |= 0x10;
    Ai_InitFromActor(v->ai, (AiGunCallback)AiVehicle_FireGun, 0, 300.0f, 450.0f, 0.0f);
    if (v->kind == AIVEHICLE_DBMBR)
        AiGun_Setup(&v->ai->guns[1], (AiGunCallback)AiVehicle_FireBomb, 1.0f, 0.0f, 1.0f, 0.0f, 300.0f, 450.0f, 0.0f);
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
        List_Insert(g_ObjLists[7], obj);
        List_Insert(g_HitList[3], obj);
        break;
    }
    if (!g_LevelHasRooms)
        List_Insert(g_HitList[0], obj);
}
RE_HOOK(0x0045ED20, AiVehicle_Init);

// The main gun: a shot at the target when the line is clear. With the actor's +0xe0 set it is a slow one that
// follows the target.
u32 __fastcall AiVehicle_FireGun(GameObj* obj, s32 burst)
{
    (void)burst;
    AiVehicle* v = obj->mem;
    ObjBody body;
    hal_MemCopy(&body, obj->frame, sizeof body);
    f32 turn = RE_AT((u8*)v->ai->actor + 0xd8, f32);
    if (turn > 0.0f)
        Ai_TurnToTarget(v->ai, &body.frame, 300.0f, turn);
    Ai_Wobble(v->ai, &body.frame, 0);
    f32 lineDist;
    if (!Ai_CheckLineOfFire(v->ai, &body.frame, 0, &lineDist))
        return 0;

    f32 e0 = 0.0f, e4 = 0.0f;
    u8 homing = v->kind <= AIVEHICLE_SMG2A;
    if (homing) {
        e0 = RE_AT((const u8*)v->actor + 0xe0, f32);
        e4 = RE_AT((const u8*)v->actor + 0xe4, f32);
    }
    ShotSetup s;
    ObjId shot;
    // Quirk: the original reads uninitialised stack for a kind above 2; there is none.
    if (homing && e0 > 0.0f) {
        u32 type = ((v->ai->flags & 0x20) | 0x80) >> 5;
        shot = Ai_FireWeapon(v->ai, type, &body.frame, g_VehicleGunSize, 1, 360.0f);
        s.type = 0;
        s.target = Ai_GetTargetId(v->ai);
        s.unk_14 = e0;
        s.unk_10 = e4 > 0.1f ? e4 : 0.1f;
        msg_SendToList(shot, 8, &s);
    } else {
        u32 type = ((v->ai->flags & 0x20) | 0x40) >> 5;
        shot = Ai_FireWeapon(v->ai, type, &body.frame, g_VehicleGunSize, 1, 300.0f);
    }
    s.type = 1;
    s.unk_1c = 1.6666666f;
    msg_SendToList(shot, 8, &s);
    Sfx_PlayAt(&body.frame.pos, 0x1a);
    return 0;
}
RE_HOOK(0x0045EE40, AiVehicle_FireGun);

// The second gun of the "dbmbr": a bomb thrown forward and up.
u32 __fastcall AiVehicle_FireBomb(GameObj* obj, s32 burst)
{
    (void)burst;
    HalVec3 size = { 0.0066f, 0.0066f, 0.0066f };
    ObjBody body;
    hal_MemCopy(&body, obj->frame, sizeof body);
    const ObjBody* from = (const ObjBody*)obj->frame;
    body.vel.x = (f32)((long double)from->frame.fwd.x * 10.0f + from->vel.x);
    body.vel.y = (f32)(((long double)from->frame.fwd.y + 1.0f) * 10.0f + from->vel.y);
    body.vel.z = (f32)((long double)from->frame.fwd.z * 10.0f + from->vel.z);
    Ai_FireWeapon((AiRec*)(uintptr_t)obj->unk_10, 8, &body.frame, &size, 0, 0.0f);
    Sfx_PlayAt(&body.frame.pos, 0x57);
    return 0;
}
RE_HOOK(0x0045F050, AiVehicle_FireBomb);

// Alive it picks targets and runs its guns; wrecked it spins and falls until it is under the ground.
u8 __fastcall AiVehicle_Update(AiVehicle* v, GameObj* obj, const FxUpdate* u)
{
    ObjBody* body = &v->ai->body;
    if (v->state == 1) {
        if (!g_LevelHasRooms) {
            Ai_SelectTarget(v->ai, 5, 0, u->seconds);
            if (Ai_TargetInRange2(v->ai, NULL))
                Ai_UpdateGun(v->ai, 0, u->seconds, 0);
        }
        return 1;
    }
    if (v->state != 2)
        return 1;

#ifdef RE_ENHANCEMENTS
    const f32 slow = Frame_Factor(0.99f, g_FrameSteps);
    body->vel.x *= slow;
    body->vel.z *= slow;
    body->vel.y += 3.0f * g_FrameSteps;
#else
    body->vel.x = (f32)((long double)body->vel.x * 0.99f);
    body->vel.z = (f32)((long double)body->vel.z * 0.99f);
    body->vel.y = (f32)((long double)body->vel.y + 3.0f);
#endif
    long double t = (long double)v->dying + u->seconds;
    v->dying = (f32)t;
    if (t > 1.0f)
        v->dying = 1.0f;
    if (v->emitterOn) {
        u32 bend = 0x2000 - (u32)(s32)((long double)v->dying * -8191.0f);
        sndFXPitchBend(sndCheckEmitter(&v->em), (u16)bend);
    }
    Frame_Rotate(&body->frame, &v->spinAxis, (f32)((long double)v->spinSpeed * u->seconds), 0);
    Obj_MoveByVelocity(obj, 0, u->seconds);

    HalVec3 centre;
    memcpy(&centre, Model_GetBoundingSphere(obj->inst), sizeof centre);
    WorldHit ground;
    if (!(Vehicle_GroundHeight(&body->frame.pos, Vehicle_Room(obj), &ground) >= body->frame.pos.y)) {
        AiVehicle_HitGround(obj, v, &body->frame.pos, &ground);
        Sfx_PlayAt(&centre, 0x19);
        Obj_Delete(obj->id);
        return 1;
    }
    Sfx_PlayAt(&centre, 0x1b);
    return 1;
}
RE_HOOK(0x0045F120, AiVehicle_Update);

// What the wreck does where it lands, by the kind of surface.
void __fastcall AiVehicle_HitGround(GameObj* obj, AiVehicle* v, const HalVec3* pos, const WorldHit* hit)
{
    switch (hit->unk_00) {
    case 1:
    case 2:
    case 4: {
        u32 room = Vehicle_Room(obj);
        Sfx_Unk_4DAA00(pos, 3, 3.0f, 6, 10.0f, 5.0f, 1.2f, 0.5f, 1.0f, 0.4f, 20.0f, 4.0f, 0xa, 0x3c, room);
        HalVec3 above = { pos->x, (f32)((long double)pos->y - 1.0f), pos->z };
        Sfx_SpawnFlashDefault(&above, NULL, NULL, 20.0f, 1.0f);
        Explosion_Spawn(pos, 1, (f32)((long double)v->radius * 0.001f), 0, 0xffffffff);
        break;
    }
    case 3: {
        u32 room = Vehicle_Room(obj);
        Sfx_Unk_4DAA00(pos, 3, 3.0f, 6, 10.0f, 5.0f, 1.2f, 0.5f, 1.0f, 0.4f, 20.0f, 4.0f, 0xa, 0x3c, room);
        Sfx_SpawnWaterSplash(pos, 0.02f, 0.1f, 1.0f, 10.0f, 1.0f);
        Sfx_Unk_4D9DA0(pos, 0, 1.0f, 6.0f, 1.0f, 2.0f, Vehicle_Room(obj), 3.0f);
        break;
    }
    }
}
RE_HOOK(0x0045F320, AiVehicle_HitGround);

// The engine loop (moving 3d sound) while the eye is near enough for the move sound, and the shared loop slot close by.
void __fastcall AiVehicle_Sounds(AiVehicle* v, const ObjBody* body, const FxUpdate* u)
{
    const HalVec3* pos = &body->frame.pos;
    const HalVec3* eye = u->eye;
    long double dx = (long double)pos->x - eye->x;
    long double dy = (long double)pos->y - eye->y;
    long double dz = (long double)pos->z - eye->z;
    f32 d2 = (f32)(dz * dz + (dx * dx + dy * dy));
    long double far = g_VehicleMoveSounds[4].maxDistance;
    far = far * far;
    if (v->emitterOn) {
        if (far + 50.0f < d2) {
            v->emitterOn = 0;
            sndRemoveEmitter(&v->em);
            return;
        }
        if (v->kind <= AIVEHICLE_DBMBR)
            Sfx_MoveEmitter(&v->em, pos, &body->vel, 4);
        else if (v->kind == AIVEHICLE_SMG2A)
            Sfx_MoveEmitter(&v->em, pos, &body->vel, 0x23);
    } else if (!(d2 >= far)) {
        v->emitterOn = 1;
        if (v->kind <= AIVEHICLE_DBMBR)
            Sfx_AddEmitter(&v->em, pos, &body->vel, 4);
        else if (v->kind == AIVEHICLE_SMG2A)
            Sfx_AddEmitter(&v->em, pos, &body->vel, 0x23);
    }

    if (d2 > v->nearDist2) {
        AiLoopSlots_Stop(g_VehicleLoops, v->loopSlot);
        v->loopSlot = 0xff;
        return;
    }
    if (v->loopSlot == 0xff) {
        if (v->emitterOn) {
            // the eye's velocity against the vehicle's
            const HalVec3* eyeVel = (const HalVec3*)((const u8*)u->eye + 0x24);
            long double x = (long double)eyeVel->x - body->vel.x;
            long double y = (long double)eyeVel->y - body->vel.y;
            long double z = (long double)eyeVel->z - body->vel.z;
            if (!(__builtin_sqrtl(z * z + y * y + x * x) >= v->farSound))
                return;
            v->loopSlot = AiLoopSlots_Start(g_VehicleLoops, pos, 0x1c);
            return;
        }
    } else if (v->emitterOn) {
        AiLoopSlots_Move(g_VehicleLoops, v->loopSlot, pos);
        return;
    }
    AiLoopSlots_Stop(g_VehicleLoops, v->loopSlot);
    v->loopSlot = 0xff;
}
RE_HOOK(0x0045F530, AiVehicle_Sounds);
