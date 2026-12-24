// The level's machines. Their running states are in level_machine_states.c.
#include <string.h>
#include "ai/level_machine.h"
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "gsys/gsys.h"
#include "main/dsphere.h"
#include "main/fireworks.h"
#include "main/fx_misc.h"
#include "main/gameloop.h"
#include "main/glows.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "weapons/shot.h"

#define g_HitList           RE_ARRAY(0x005430EC, ObjId)        // [4]
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_MachineFireSound  RE_ARRAY(0x0051AD5C, u32)          // by AiMachine.cls, -1 none
#define g_MachineMoveSound  RE_ARRAY(0x0051AD28, u32)          // by AiMachine.cls, into g_MoveSounds, -1 none
#define g_MachineDeathSound RE_ARRAY(0x0051AD90, u32)          // by AiMachine.cls, -1 none
#define g_MachineStillSound RE_ARRAY(0x0051ADC4, u8)           // by AiMachine.cls: kept while it stands
#define g_MachineGunSize    ((const HalVec3*)RE_ADDR(0x00527918))
#define g_MachineMoveSounds RE_ARRAY(0x00522774, MoveSound)

RE_FUNC(0x004DA8E0, void, __fastcall, Sfx_SpawnExplosionCluster, (const HalVec3* pos, u32 kind, f32 a, u32 b, f32 c, f32 d));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_SpawnDebrisCluster,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));

// The message 8 a gun sends to its new shot.
typedef struct MachineShot {
    u16 type;                   // +00
    u16 unk_02;
    u32 target;                 // +04
    u32 unk_08[2];
    f32 turnRate;               // +10
    f32 coneDeg;                // +14
    u32 unk_18[2];
} MachineShot;                  // 0x20

static inline u32 Machine_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

static inline u8 Machine_HasRipples(const AiMachine* m)
{
    return m->ripples[0] | m->ripples[1] | m->ripples[2] | m->ripples[3];
}

static inline u32 Machine_Room(const GameObj* obj)
{
    const ModelInst* inst = obj->inst;
    return inst != NULL ? inst->room : 0xffff;
}

static inline void Machine_PlayDeath(const GameObj* obj, const AiMachine* m)
{
    u32 sound = g_MachineDeathSound[m->cls];
    if (sound != 0xffffffff)
        Sfx_PlayAt(&obj->frame->pos, sound);
}

s32 __fastcall AiMachine_Handler(GameObj* obj, s32 msg, void* data)
{
    AiMachine* m = obj->mem;
    switch (msg & 0xffff) {
    case MSG_LOAD:
        Actor_LoadCraftModel(Actor_Model(data));
        return 0;
    case MSG_CREATE: {
        LevelActor* actor = data;
        m = gsys_malloc(sizeof(AiMachine), 0);
        obj->mem = m;
        m->actor = actor;
        Actor_LoadCraftModel(Actor_Model(actor));
        obj->inst = Model_CreateInst(Actor_Model(actor), NULL);
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        ModelGlow_Alloc(obj->inst);
        m->animated = actor->type == ACTORTYPE_MACHINE_ANIMATED;
        if (m->animated) {
            inst = obj->inst;
            inst->flags |= INSTF_BIGSPHERE;
            m->cls = ((const AiAnimMachineActor*)m->actor)->cls + 0xb;
        } else {
            m->cls = ((const AiMachineActor*)m->actor)->cls;
            if (m->cls == 3 && strcmp(Actor_Model(actor), "tfwc") != 0)
                m->cls = 0;
        }
        inst = obj->inst;
        long double scale = (long double)*(const f32*)&inst->def->scale * actor->scale.x;
        m->scale = (f32)scale;
        m->radius = (f32)(scale * inst->def->drawScale);
        m->farScale = m->animated ? 0.0f : ((const AiMachineActor*)data)->farScale;
        inst->lodDist = actor->range;
        if (g_HasGround || g_LevelHasRooms)
            inst->flags |= INSTF_FADE;
        m->emitterOn = 0;
        AiSys_Create(&m->ai, obj, actor, 0, AiMachine_Init, NULL);
        m->moving = AiMove_StartFromActor(m->ai, actor) != 0;
        Ai_UpdateRoom(m->ai);
        if (m->cls == 3) {
            (void)AiMove_SetHeight(m->ai, 0.01f);
            f32 phase = (f32)Random_Float();
            f32 period = (f32)(Random_Float() + 1.2f);
            f32 amp = (f32)(Random_Float() * 0.3f + 0.3f);
            AiMove_SetSway(m->ai, 1, amp, period, phase);
        }
        if (m->animated) {
            const AiAnimMachineActor* def = (const AiAnimMachineActor*)m->actor;
            Anim_ReadSpans(Actor_Model(&def->head), m->spans, 4);
            m->spans[4].start = def->start;
            m->spans[4].end = def->end;
            m->spans[4].numMarks = 0;
            Anim_InitState(&m->anim, m->spans);
            s32 want = def->span;
            s32 i = 4;
            if (want != 0 && want < 5) {
                s32 k = 0;
                while (k < want - 1 && m->spans[k].start != 0xffff)
                    k++;
                if (m->spans[k].start != 0xffff)
                    i = k;
            }
            const AnimSpan* span = &m->spans[i];
            if (span->end > span->start)
                Anim_Play(&m->anim, i, 1, def->rate, 0.0f, 0.0f);
        }
        inst = obj->inst;
        Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, m->scale);
        Model_InitLighting(obj->inst, m->colour, NULL, NULL);
        m->callout.set = -1;
        m->shadow = NULL;
        m->structure = 0;
        m->drawn = 0;
        m->special = AIMACHINE_NONE;

        const char* model = Actor_Model(actor);
        if (strcmp(model, "smgls_all") == 0 || strcmp(model, "smglg") == 0) {
            f32 size = (f32)((long double)m->radius + m->radius);
            m->shadow = GroundShadow_Create(0xd, 0, Machine_Bits(size), Machine_Bits(size), 0);
            if (m->shadow != NULL)
                m->shadow->fadeHeight = 200.0f;
            if (g_StartLevel < 0xb)
                AiCallout_Init(&m->callout, 0x2a);
        } else if (strcmp(model, "cssphere") == 0) {
            m->structure = 1;
            m->special = AIMACHINE_SPHERE;
            inst = obj->inst;
            inst->def->shapes = NULL;
            inst->flags &= (u16)~INSTF_FADE;
        } else if (strcmp(model, "dcstracbeam") == 0) {
            m->structure = 1;
            m->special = AIMACHINE_BEAM;
            inst = obj->inst;
            inst->flags &= (u16)~INSTF_FADE;
        } else if (strcmp(model, "cnvy_lod_2") == 0) {
            m->special = AIMACHINE_CONVOY;
        } else if (strcmp(model, "comsat_main") == 0) {
            m->special = AIMACHINE_COMSAT;
        } else if (strcmp(model, "minisat_rot") == 0) {
            m->special = AIMACHINE_SATROT;
        } else if (strcmp(model, "minisat_bs") == 0) {
            m->special = AIMACHINE_SATBS;
        } else if (m->cls != 3 && m->cls != 6 && m->cls != 10) {
            u32 size = Machine_Bits(m->radius);
            m->shadow = GroundShadow_Create(1, 0, size, size, 0);
        }
        AiMachine_StartSpecial(obj, m);
        memset(m->ripples, 0, sizeof m->ripples);
        return 1;
    }
    case MSG_DESTROY:
        AiMachine_Nop();
        AiCallout_Release(&m->callout);
        if (m->emitterOn)
            sndRemoveEmitter(&m->em);
        if (m->shadow != NULL)
            GroundShadow_Free(m->shadow);
        AiSys_Remove(&m->ai);
        ModelGlow_Free(obj->inst);
        Model_FreeInst(obj->inst);
        return 1;
    case MSG_UPDATE: {
        const FxUpdate* u = data;
        if (m->animated) {
            const HalVec3* v = &((const ObjBody*)obj->frame)->vel;
            long double speed = __builtin_sqrtl((long double)v->x * v->x + (long double)v->y * v->y
                                                + (long double)v->z * v->z)
                / ((const AiAnimMachineActor*)m->actor)->rateSpeed;
            if (speed > 4.0f)
                speed = 4.0f;
            m->anim.rate = (f32)(speed * ((const AiAnimMachineActor*)m->actor)->rate);
            Anim_Advance(&m->anim, u->seconds);
        }
        AiMove_Update(m->ai, u->seconds);
        AiMachine_Sounds(m, (const ObjBody*)obj->frame, u);
        if (AiMachine_Update(m, u) && Ai_CheckDespawn(m->ai)) {
            if (Machine_HasRipples(m))
                Dsphere_UpdateRipples(m->ripples, &u->seconds);
            m->drawn = 0;
        } else {
            Obj_Delete(obj->id);
        }
        return 1;
    }
    case MSG_DRAW: {
        ModelView* view = data;
        u8 seen;
        if (m->farScale > 0.0f) {
            seen = Model_DrawFrame(view, obj->inst, obj->frame, m->scale,
                                   (f32)((long double)m->scale + m->farScale), 3);
        } else {
            ModelInst* inst = obj->inst;
            Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, m->scale);
            seen = Model_Draw(view, obj->inst, NULL, m->radius, 3);
        }
        if (m->shadow != NULL) {
            if (!seen && g_LevelHasRooms)
                return 1;
            GroundShadow_Project(view, obj->frame, m->shadow, ((const ModelInst*)obj->inst)->room);
        }
        if (seen) {
            u8 lights = Model_UpdateColour(obj->inst, m->colour, ((const DrawMsg*)data)->dt, NULL, NULL);
            Model_UpdateLights(obj->inst, lights);
            ModelInst* inst = obj->inst;
            if (inst->glowSlot != 0)
                ModelGlow_Draw(view, inst);
            if (Machine_HasRipples(m))
                Dsphere_DrawRipples(m->ripples, &obj->frame->pos, view);
            m->drawn = 1;
            if (m->animated)
                Anim_Apply(&m->anim, obj->inst);
        }
        return 1;
    }
    case MSG_HIT: {
        DamageMsg* hit = data;
        AiMachine_Hit(obj, m, data);
        if (m->state == MACHINE_ALIVE) {
            if (Ai_Damage(m->ai, data)) {
                m->state = MACHINE_SINKS;
                m->wreckTime = 5.0f;
                AiMove_Stop(m->ai);
                Sfx_PlayAt(&m->ai->body.frame.pos, 0x5c);
                AiMachine_Die(obj, m, data);
            } else if ((u8)m->callout.set != 0xff && hit->kind < DAMAGE_RAM && hit->kind != 6 && hit->ownerId != 0xffff
                       && (hit->ownerId == g_PlayerObjIds[0] || hit->ownerId == g_PlayerObjIds[1])) {
                if (!(Ai_GetHealthPercent(m->ai) >= 50.0f)) {
                    m->callout.canReplace = 1;
                    if (m->callout.replaced == 0)
                        RE_GLOBAL(0x00549E20, f32) += 4.0f;
                }
                AiCallout_Speak(&m->callout);
            }
        } else if (m->state == MACHINE_SOLID) {
            Ai_Damage(m->ai, data);
            hit->sound = 0x71;
        }
        return 1;
    }
    }
    return 1;
}
RE_HOOK(0x0045FAE0, AiMachine_Handler);

// What a new machine does besides moving, by its model or class.
void __fastcall AiMachine_StartSpecial(GameObj* obj, AiMachine* m)
{
    switch (m->special) {
    case AIMACHINE_NONE:
        if (m->cls == 3) {
            m->u.seconds = 0.0f;
        } else if (m->cls == 6) {
            u32 handle = Fireworks_Spawn(&obj->frame->pos, obj->id, Machine_Bits(0.2f), Machine_Bits(0.5f),
                                         Machine_Bits(-1.0f));
            m->u.fireworks.id = handle;
            m->u.fireworks.seconds = 0.0f;
            m->state = MACHINE_STANDS;
        }
        break;
    case AIMACHINE_CONVOY:
        m->u.convoy.wheel = Model_GetNode(obj->inst, "Wheel", &m->u.convoy.wheelDef);
        m->u.convoy.turned = 0.0f;
        m->u.convoy.seconds = 0.0f;
        break;
    case AIMACHINE_SPHERE: {
        m->state = MACHINE_SOLID;
        AiMachineSphere* p = gsys_malloc(sizeof(AiMachineSphere), 0);
        m->u.sphere = p;
        p->wait = 0.0f;
        for (s32 i = 0; i < 8; i++)
            p->ids[i] = 0xffff;
        p->tip.x = 0.0f;
        p->tip.y = 0.0f;
        p->tip.z = 1.0f;
        p->spin = 0.0f;
        break;
    }
    case AIMACHINE_BEAM: {
        m->state = MACHINE_SOLID;
        u32 ref = m->actor->condition.counterRef;
        if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0)
            m->u.beam.counter = (u8)(ref & 0x7f);
        m->u.beam.value = 0;
        m->u.beam.alpha = 0x80;
        break;
    }
    case AIMACHINE_SATROT:
        m->u.satrot.turned = 0.0f;
        hal_MemCopy(&m->u.satrot.heading, &obj->frame->fwd, sizeof(HalVec3));
        break;
    }
}
RE_HOOK(0x00460610, AiMachine_StartSpecial);

void __cdecl AiMachine_Nop(void) {}
RE_HOOK(0x004607D0, AiMachine_Nop);

// The effects of any hit.
void __fastcall AiMachine_Hit(GameObj* obj, AiMachine* m, DamageMsg* hit)
{
    Sfx_DamageEffect(hit, m->structure != 0);
    if (m->structure && g_StartLevel == 6)
        Dsphere_AddRipple(m->ripples, &obj->frame->pos, (f32)((long double)m->radius + m->radius), hit);
}
RE_HOOK(0x004607F0, AiMachine_Hit);

// How the machine starts to die: by its special part, else by its class.
void __fastcall AiMachine_Die(GameObj* obj, AiMachine* m, const void* hit)
{
    ObjBody* body = (ObjBody*)obj->frame;
    const HalVec3* pos = &body->frame.pos;
    if (m->special == AIMACHINE_NONE) {
        switch (m->cls) {
        case 1:
            Sfx_SpawnExplosionCluster(pos, 3, 1.0f, 5, 0.01f, 0.015f);
            m->state = MACHINE_EXPLODES;
            m->u.seconds = 0.2f;
            break;
        case 3: {
            u8 spin = 0;
            if (hit != NULL && Sfx_ClassOfKind(((const DamageMsg*)hit)->kind) == 1
                && (s32)(s16)Random_Next() % 100 < 80)
                spin = 1;
            Machine_PlayDeath(obj, m);
            if (spin) {
                m->u.spin.spun = 0.0f;
                m->u.spin.dust = 0.0f;
                m->state = MACHINE_SPINS_DOWN;
                HalVec3 axis;
                hal_VecCross(&axis, &body->frame.fwd, &body->frame.up);
                f32 angle = (f32)((long double)((s32)(s16)Random_Next() % 24 - 12) * 10.0f);
                HalQuat q;
                hal_QuatFromUnitAxisAngle(&q, &body->frame.up, angle);
                hal_QuatRotateVector(&q, &axis, &m->u.spin.axis);
                Sfx_SpawnExplosionCluster(pos, 7, 6.0f, 12, 0.03f, 0.06f);
                if (!g_LowMemory)
                    Sfx_SpawnSmokeEmitter(pos, obj->id, 10.0f, 5.0f, 2.0f, 1.0f);
                HalVec3 size = { 1.0f, 40.0f, 1.0f };
                Sfx_SpawnObjectSpray(obj->id, &size);
            } else {
                Sfx_SpawnExplosionCluster(pos, 7, 6.0f, 12, 0.03f, 0.06f);
                if (!g_LowMemory)
                    Sfx_SpawnSmokeEmitter(pos, obj->id, 8.0f, 5.0f, 2.0f, 0.5f);
                Sfx_SpawnDebrisCluster(pos, 6, 4.0f, 10, 20.0f, 5.0f, 2.0f, 1.0f, 1.0f, 0.5f, 8.0f, 2.0f, 0xa, 0x3c,
                               Machine_Room(obj));
                ObjBody wreck;
                memcpy(&wreck, body, sizeof wreck);
                wreck.vel = (HalVec3){ 5.0f, 4.0f, 10.0f };
                for (s32 i = 0; i < 3; i++) {
                    Frame_Rotate(&wreck.frame, &wreck.frame.fwd, (f32)((Random_Float() - 0.5f) * 180.0f), 0);
                    if (Random_Next() & 1) {
                        wreck.frame.fwd.x = -wreck.frame.fwd.x;
                        wreck.frame.fwd.y = -wreck.frame.fwd.y;
                        wreck.frame.fwd.z = -wreck.frame.fwd.z;
                    }
                    f32 duration = (f32)(Random_Float() * 0.2f + 0.7f);
                    f32 end = (f32)((Random_Float() - 0.5f) * 0.4f + 1.2f);
                    f32 start = (f32)((Random_Float() - 0.5f) * 0.2f + 0.6f);
                    Sfx_SpawnShockwave(3, (const SfxTransform*)(const void*)&wreck, NULL, start, end, duration);
                }
                Obj_Delete(obj->id);
            }
            break;
        }
        case 5:
            m->state = MACHINE_BURSTS;
            m->u.burst.seconds = 0.0f;
            m->u.burst.left = 0x78;
            break;
        }
    }

    switch (m->special) {
    case AIMACHINE_CONVOY:
        m->state = MACHINE_SPINS_DOWN;
        m->u.spin.dust = 0.0f;
        m->u.spin.spun = 90.0f;
        m->u.spin.axis.x = 0.0f;
        m->u.spin.axis.y = 0.0f;
        m->u.spin.axis.z = 0.0f;
        Sfx_SpawnExplosionCluster(pos, 7, 6.0f, 12, 0.02f, 0.04f);
        if (!g_LowMemory)
            Sfx_SpawnSmokeEmitter(pos, obj->id, 10.0f, 3.0f, 2.0f, 1.0f);
        {
            HalVec3 size = { 0.1f, 20.0f, 0.1f };
            Sfx_SpawnObjectSpray(obj->id, &size);
        }
        Machine_PlayDeath(obj, m);
        break;
    case AIMACHINE_COMSAT:
        m->state = MACHINE_BLASTS;
        Machine_PlayDeath(obj, m);
        m->u.blasts.seconds = 0.0f;
        m->u.blasts.age = 0.0f;
        m->u.blasts.ended = 0;
        m->u.blasts.flashed = 0;
        break;
    case AIMACHINE_BEAM:
        Obj_Delete(obj->id);
        break;
    case AIMACHINE_SATROT:
        m->state = MACHINE_TUMBLES;
        Sfx_SpawnExplosionCluster(pos, 3, 10.0f, 5, 0.2f, 0.3f);
        Sfx_RandomUnitVector(&body->vel);
        body->vel.x = (f32)((long double)body->vel.x * 160.0f);
        body->vel.y = (f32)((long double)body->vel.y * 160.0f);
        body->vel.z = (f32)((long double)body->vel.z * 160.0f);
        Sfx_RandomUnitVector(&m->u.spin.axis);
        m->u.satrot.turned = 0.0f;
        break;
    case AIMACHINE_SATBS: {
        m->state = MACHINE_FALLS_IN_WATER;
        m->u.spin.seconds = 0.0f;
        ObjBody wreck;
        memcpy(&wreck, obj->frame, sizeof wreck);
        // the velocity's place takes the extents of the object
        Sfx_GetObjectExtents(obj->id, &wreck.vel, NULL);
        Sfx_SpawnShockwave(0x8002, (const SfxTransform*)(const void*)&wreck, NULL, 0.3f, 0.5f, 1.0f);
        body->vel.z = 0.0f;
        body->vel.y = 0.0f;
        body->vel.x = 0.0f;
        m->u.spin.spun = 0.0f;
        HalVec3 axis;
        hal_VecCross(&axis, &body->frame.fwd, &body->frame.up);
        f32 angle = (f32)((long double)((s32)(s16)Random_Next() % 24 - 12) * 10.0f);
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &body->frame.up, angle);
        hal_QuatRotateVector(&q, &axis, &m->u.spin.axis);
        break;
    }
    }
}
RE_HOOK(0x00460860, AiMachine_Die);

void __fastcall AiMachine_Init(GameObj* obj, void* unused, void* param)
{
    (void)unused;
    (void)param;
    AiMachine* m = obj->mem;
    AiRec* ai = obj->ai;
    ai->flags |= 0x10;
    Ai_InitFromActor(ai, AiMachine_Fire, 0, 100.0f, 450.0f, 0.0f);
    switch (Ai_GetSide(obj->ai)) {
    case SIDE_FRIEND:
        List_Insert(g_ObjLists[4], obj);
        List_Insert(g_HitList[2], obj);
        break;
    case SIDE_ENEMY:
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList[1], obj);
        break;
    default:
        List_Insert(g_ObjLists[7], obj);
        List_Insert(g_HitList[3], obj);
        break;
    }
    List_Insert(g_HitList[0], obj);
    m->state = MACHINE_ALIVE;
}
RE_HOOK(0x00460F40, AiMachine_Init);

// The gun: a shot when the line is clear. With the actor's shotCone at least 1 the shot follows the target.
// Quirk: a machine of type 0x1b is read as one of type 0xb, so the three values come from other fields of its weapon.
u32 __fastcall AiMachine_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiMachine* m = obj->mem;
    ObjBody body;
    hal_MemCopy(&body, obj->frame, sizeof body);
    f32 turn = ((const AiMachineActor*)m->ai->actor)->weapon.turnRate;
    if (turn > 0.0f)
        Ai_TurnToTarget(m->ai, &body.frame, 100.0f, turn);
    Ai_Wobble(m->ai, &body.frame, 0);
    f32 lineDist;
    if (!Ai_CheckLineOfFire(m->ai, &body.frame, 0, &lineDist))
        return 0;
    ObjId shot = Ai_FireWeapon(m->ai, ((m->ai->flags & AIF_ENEMY_SHOTS) | 0x40) >> 5, &body.frame, g_MachineGunSize,
            1, 100.0f);
    u32 sound = g_MachineFireSound[m->cls];
    if (sound != 0xffffffff)
        Sfx_PlayAt(&body.frame.pos, sound);
    if (shot != 0xffff) {
        MachineShot s;
        s.type = 0;
        s.target = Ai_GetTargetId(m->ai);
        const AiMachineActor* actor = (const AiMachineActor*)m->actor;
        s.coneDeg = actor->shotCone;
        if (s.coneDeg >= 1.0f) {
            s.turnRate = actor->shotTurn;
            if (!(s.turnRate > 0.1f))
                s.turnRate = 0.1f;
            msg_SendToList(shot, MSG_MODIFY_SHOT, &s);
        }
    }
    return 0;
}
RE_HOOK(0x00461010, AiMachine_Fire);

// Takes amount off the size of the velocity's x and z, down to 0.
void __thiscall AiMachine_Brake(ObjBody* body, f32 amount)
{
    long double x = __builtin_fabsl((long double)body->vel.x) - amount;
    if (!(x >= 0.0f))
        x = 0.0f;
    body->vel.x = (f32)((long double)(!(body->vel.x >= 0.0f) ? -1.0f : 1.0f) * x);
    long double z = __builtin_fabsl((long double)body->vel.z) - amount;
    if (!(z >= 0.0f))
        z = 0.0f;
    body->vel.z = (f32)((long double)(!(body->vel.z >= 0.0f) ? -1.0f : 1.0f) * z);
}
RE_HOOK(0x00462B90, AiMachine_Brake);

// The moving 3d sound, while the eye is within the sound's distance.
void __fastcall AiMachine_Sounds(AiMachine* m, const ObjBody* body, const FxUpdate* u)
{
    const HalVec3* pos = &body->frame.pos;
    const HalVec3* eye = u->eye;
    long double dx = (long double)pos->x - eye->x;
    long double dy = (long double)pos->y - eye->y;
    long double dz = (long double)pos->z - eye->z;
    long double d2 = dx * dx + dy * dy + dz * dz;
    u32 sound = g_MachineMoveSound[m->cls];
    long double far = g_MachineMoveSounds[(s32)sound].maxDistance;    // Quirk: -1 = none reads the one before
    far = far * far;
    if (m->emitterOn) {
        if (!(d2 > far + 50.0f) && (!(hal_VecLength(&body->vel) < 0.05f) || g_MachineStillSound[m->cls])) {
            Sfx_MoveEmitter(&m->em, pos, &body->vel, g_MachineMoveSound[m->cls]);
            return;
        }
        m->emitterOn = 0;
        sndRemoveEmitter(&m->em);
        return;
    }
    if (!(d2 < far) || sound == 0xffffffff)
        return;
    if (g_MachineStillSound[m->cls]) {
        m->emitterOn = 1;
        Sfx_AddEmitter(&m->em, pos, &body->vel, g_MachineMoveSound[m->cls]);
    } else if (m->moving && hal_VecLength(&body->vel) > 0.05f) {
        m->emitterOn = 1;
        Sfx_AddEmitter(&m->em, pos, &body->vel, g_MachineMoveSound[m->cls]);
    }
}
RE_HOOK(0x00462C60, AiMachine_Sounds);
