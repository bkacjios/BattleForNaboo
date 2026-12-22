// The level's machines. Their running states are in the update function at 0x461190.
#include <string.h>
#include "ai/level_machine.h"
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "gsys/gsys.h"
#include "main/fireworks.h"
#include "main/fx_misc.h"
#include "main/glows.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"

#define g_HitList           RE_ARRAY(0x005430EC, ObjId)        // [4]
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_MachineFireSound  RE_ARRAY(0x0051AD5C, u32)          // by AiMachine.cls, -1 none
#define g_MachineMoveSound  RE_ARRAY(0x0051AD28, u32)          // by AiMachine.cls, into g_MoveSounds, -1 none
#define g_MachineDeathSound RE_ARRAY(0x0051AD90, u32)          // by AiMachine.cls, -1 none
#define g_MachineStillSound RE_ARRAY(0x0051ADC4, u8)           // by AiMachine.cls: kept while it stands
#define g_MachineGunSize    ((const HalVec3*)0x00527918)
#define g_MachineMoveSounds RE_ARRAY(0x00522774, MoveSound)

RE_FUNC(0x00461190, u8, __fastcall, AiMachine_Update_461190, (AiMachine* m, const FxUpdate* u));
RE_FUNC(0x004A44C0, void, __fastcall, Anim_InitState, (u32* state, u32 table));
RE_FUNC(0x004A44F0, void, __fastcall, Anim_LoadTable_4A44F0, (const char* model, u8* table, u32 n));
RE_FUNC(0x004A4870, void, __fastcall, Anim_Start_4A4870, (u8* anim, u32 n, u32 mode, f32 speed, f32 a, f32 b));
RE_FUNC(0x004A45D0, void, __thiscall, Anim_Advance_4A45D0, (u8* anim, f32 seconds));
RE_FUNC(0x004A4800, void, __fastcall, Anim_Apply_4A4800, (u8* anim, ModelInst* inst));
RE_FUNC(0x004D8920, void, __fastcall, Fx_Damage_4D8920, (void* msg, u32 type));
RE_FUNC(0x004DA8E0, void, __fastcall, Sfx_Unk_4DA8E0, (const HalVec3* pos, u32 kind, f32 a, u32 b, f32 c, f32 d));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));
RE_FUNC(0x004DEAA0, u32, __fastcall, Fx_EffectStart_4DEAA0, (u32* effect, const ObjFrame* f, f32 size, void* hit));
RE_FUNC(0x004DEC80, u8, __fastcall, Fx_EffectUpdate_4DEC80, (u32* effect, const FxUpdate* u));
RE_FUNC(0x004DED40, void, __fastcall, Fx_EffectDraw_4DED40, (u32* effect, const ObjFrame* f, ModelView* view));

// The message 8 a gun sends to its new shot.
typedef struct MachineShot {
    u16 type;                   // +00
    u16 unk_02;
    u32 target;                 // +04
    u32 unk_08[2];
    f32 unk_10;
    f32 unk_14;
    u32 unk_18[2];
} MachineShot;                  // 0x20

static inline u32 Machine_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

static inline u32 Machine_Room(const GameObj* obj)
{
    const ModelInst* inst = obj->inst;
    return inst != NULL ? inst->unk_0e : 0xffff;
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
    case 6:                                         // load
        Actor_LoadCraftModel(((const LevelActor*)data)->model);
        return 0;
    case MSG_CREATE: {
        LevelActor* actor = data;
        const u8* raw = data;
        m = gsys_malloc(sizeof(AiMachine), 0);
        obj->mem = m;
        m->actor = actor;
        Actor_LoadCraftModel(actor->model);
        obj->inst = Model_CreateInst(actor->model, NULL);
        ModelInst* inst = obj->inst;
        inst->flags |= INSTF_FADE;
        ModelGlow_Alloc(obj->inst);
        m->animated = actor->type == 0x1b;
        if (m->animated) {
            inst = obj->inst;
            inst->flags |= INSTF_BIGSPHERE;
            m->cls = RE_AT((const u8*)m->actor + 0x80, u32) + 0xb;
        } else {
            m->cls = RE_AT((const u8*)m->actor + 0x84, u32);
            if (m->cls == 3 && strcmp(actor->model, "tfwc") != 0)
                m->cls = 0;
        }
        inst = obj->inst;
        long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x;
        m->scale = (f32)scale;
        m->radius = (f32)(scale * inst->def->drawScale);
        m->farScale = m->animated ? 0.0f : RE_AT(raw + 0x80, f32);
        inst->lodDist = actor->range;
        if (g_HasGround || g_LevelHasRooms)
            inst->flags |= INSTF_FADE;
        m->emitterOn = 0;
        AiSys_Create(&m->ai, obj, actor, 0, (void*)AiMachine_Init, NULL);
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
            const u8* def = (const u8*)m->actor;
            Anim_LoadTable_4A44F0(RE_AT(def + 0x4c, const char*), m->animTable, 4);
            m->unk_e0 = RE_AT(def + 0x88, u16);
            m->unk_e2 = RE_AT(def + 0x8c, u16);
            m->unk_e4 = 0;
            Anim_InitState((u32*)m->anim, (u32)(uintptr_t)m->animTable);
            s32 want = RE_AT(def + 0x84, s32);
            s32 i = 4;
            if (want != 0 && want < 5) {
                s32 k = 0;
                while (k < want - 1 && RE_AT(m->animTable + k * 0x10, u16) != 0xffff)
                    k++;
                if (RE_AT((u8*)m + (k + 0xa) * 0x10, u16) != 0xffff)
                    i = k;
            }
            const u8* entry = (const u8*)m + (i + 0xa) * 0x10;
            if (RE_AT(entry + 2, u16) > RE_AT(entry, u16))
                Anim_Start_4A4870(m->anim, i, 1, RE_AT(def + 0x90, f32), 0.0f, 0.0f);
        }
        inst = obj->inst;
        Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, m->scale);
        Unk_4E62F0_Query(obj->inst, m->colour, 0, 0);
        m->callout.set = -1;
        m->shadow = NULL;
        m->structure = 0;
        m->drawn = 0;
        m->special = AIMACHINE_NONE;

        const char* model = actor->model;
        if (strcmp(model, "smgls_all") == 0 || strcmp(model, "smglg") == 0) {
            f32 size = (f32)((long double)m->radius + m->radius);
            m->shadow = GroundShadow_Create(0xd, 0, Machine_Bits(size), Machine_Bits(size), 0);
            if (m->shadow != NULL)
                RE_AT((u8*)m->shadow + 0x18, f32) = 200.0f;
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
        m->effect = 0;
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
                / RE_AT((const u8*)m->actor + 0x94, f32);
            if (speed > 4.0f)
                speed = 4.0f;
            RE_AT(m->anim + 0x18, f32) = (f32)(speed * RE_AT((const u8*)m->actor + 0x90, f32));
            Anim_Advance_4A45D0(m->anim, u->seconds);
        }
        AiMove_Update(m->ai, u->seconds);
        AiMachine_Sounds(m, (const ObjBody*)obj->frame, u);
        if (AiMachine_Update_461190(m, u) && Ai_CheckDespawn(m->ai)) {
            if (m->effect != 0)
                Fx_EffectUpdate_4DEC80(&m->effect, u);
            m->drawn = 0;
        } else {
            Obj_Delete(obj->id);
        }
        return 1;
    }
    case MSG_4: {                                   // draw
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
            GroundShadow_Project(view, obj->frame, m->shadow, ((const ModelInst*)obj->inst)->unk_0e);
        }
        if (seen) {
            u8 lights = Model_UpdateColour(obj->inst, m->colour, RE_AT((const u8*)view + 0x290, f32), NULL, NULL);
            Model_UpdateLights(obj->inst, lights);
            ModelInst* inst = obj->inst;
            if (inst->unk_0a != 0)
                ModelGlow_Draw(view, inst);
            if (m->effect != 0)
                Fx_EffectDraw_4DED40(&m->effect, obj->frame, view);
            m->drawn = 1;
            if (m->animated)
                Anim_Apply_4A4800(m->anim, obj->inst);
        }
        return 1;
    }
    case 5: {                                       // hit
        u8* hit = data;
        const AiHitMsg* h = data;
        AiMachine_Hit(obj, m, data);
        if (m->state == 1) {
            if (Ai_Damage(m->ai, h)) {
                m->state = 2;
                m->unk_6c = 5.0f;
                AiMove_Stop(m->ai);
                Sfx_PlayAt(&m->ai->body.frame.pos, 0x5c);
                AiMachine_Die(obj, m, data);
            } else if ((u8)m->callout.set != 0xff && h->unk_08 < 0xe && h->unk_08 != 6 && h->sourceId != 0xffff
                       && (h->sourceId == g_PlayerObjIds[0] || h->sourceId == g_PlayerObjIds[1])) {
                if (!(Ai_GetHealthPercent(m->ai) >= 50.0f)) {
                    m->callout.unk_08 = 1;
                    if (m->callout.unk_09 == 0)
                        RE_GLOBAL(0x00549E20, f32) += 4.0f;
                }
                AiCallout_Speak(&m->callout);
            }
        } else if (m->state == 5) {
            Ai_Damage(m->ai, h);
            RE_AT(hit + 0x1c, u32) = 0x71;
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
            m->u.word = 0;
        } else if (m->cls == 6) {
            u32 handle = Fireworks_Spawn(&obj->frame->pos, obj->id, Machine_Bits(0.2f), Machine_Bits(0.5f),
                                         Machine_Bits(-1.0f));
            RE_AT(m->u.bytes + 4, u32) = handle;
            m->u.word = 0;
            m->state = 4;
        }
        break;
    case AIMACHINE_CONVOY:
        RE_AT(m->u.bytes + 4, void*) =
            Model_GetNode(obj->inst, "Wheel", (ModelNode**)(void*)(m->u.bytes + 8));
        RE_AT(m->u.bytes + 0xc, u32) = 0;
        m->u.word = 0;
        break;
    case AIMACHINE_SPHERE: {
        m->state = 5;
        u8* p = gsys_malloc(0x94, 0);
        m->u.word = (u32)(uintptr_t)p;
        RE_AT(p + 0x8c, u32) = 0;
        for (s32 i = 0; i < 8; i++)
            ((u32*)p)[i] = 0xffff;
        RE_AT(p + 0x80, u32) = 0;
        RE_AT(p + 0x84, u32) = 0;
        RE_AT(p + 0x88, f32) = 1.0f;
        RE_AT(p + 0x90, u32) = 0;
        break;
    }
    case AIMACHINE_BEAM: {
        m->state = 5;
        u32 ref = RE_AT((const u8*)m->actor + 0x6c, u32);
        if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0)
            m->u.bytes[0] = (u8)(ref & 0x7f);
        m->u.bytes[2] = 0;
        m->u.bytes[1] = 0x80;
        break;
    }
    case AIMACHINE_SATROT:
        RE_AT(m->u.bytes + 0xc, u32) = 0;
        hal_MemCopy(m->u.bytes, &obj->frame->fwd, sizeof(HalVec3));
        break;
    }
}
RE_HOOK(0x00460610, AiMachine_StartSpecial);

void __cdecl AiMachine_Nop(void) {}
RE_HOOK(0x004607D0, AiMachine_Nop);

// The effects of any hit.
void __fastcall AiMachine_Hit(GameObj* obj, AiMachine* m, void* hit)
{
    Fx_Damage_4D8920(hit, m->structure != 0);
    if (m->structure && g_StartLevel == 6)
        Fx_EffectStart_4DEAA0(&m->effect, obj->frame, (f32)((long double)m->radius + m->radius), hit);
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
            Sfx_Unk_4DA8E0(pos, 3, 1.0f, 5, 0.01f, 0.015f);
            m->state = 7;
            m->u.seconds = 0.2f;
            break;
        case 3: {
            u8 spin = 0;
            if (hit != NULL && Sfx_ClassOfKind(((const AiHitMsg*)hit)->unk_08) == 1
                && (s32)(s16)Random_Next() % 100 < 80)
                spin = 1;
            Machine_PlayDeath(obj, m);
            if (spin) {
                RE_AT(m->u.bytes + 0x10, u32) = 0;
                RE_AT(m->u.bytes + 0x14, u32) = 0;
                m->state = 3;
                HalVec3 axis;
                hal_VecCross(&axis, &body->frame.fwd, &body->frame.up);
                f32 angle = (f32)((long double)((s32)(s16)Random_Next() % 24 - 12) * 10.0f);
                HalQuat q;
                hal_QuatFromUnitAxisAngle(&q, &body->frame.up, angle);
                hal_QuatRotateVector(&q, &axis, (HalVec3*)(void*)(m->u.bytes + 0x18));
                Sfx_Unk_4DA8E0(pos, 7, 6.0f, 12, 0.03f, 0.06f);
                if (!g_LowMemory)
                    Sfx_SpawnSmokeEmitter(pos, obj->id, 10.0f, 5.0f, 2.0f, 1.0f);
                HalVec3 size = { 1.0f, 40.0f, 1.0f };
                Sfx_SpawnObjectSpray(obj->id, &size);
            } else {
                Sfx_Unk_4DA8E0(pos, 7, 6.0f, 12, 0.03f, 0.06f);
                if (!g_LowMemory)
                    Sfx_SpawnSmokeEmitter(pos, obj->id, 8.0f, 5.0f, 2.0f, 0.5f);
                Sfx_Unk_4DAA00(pos, 6, 4.0f, 10, 20.0f, 5.0f, 2.0f, 1.0f, 1.0f, 0.5f, 8.0f, 2.0f, 0xa, 0x3c,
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
            m->state = 6;
            m->u.word = 0;
            m->u.bytes[4] = 0x78;
            break;
        }
    }

    switch (m->special) {
    case AIMACHINE_CONVOY:
        m->state = 3;
        RE_AT(m->u.bytes + 0x14, u32) = 0;
        RE_AT(m->u.bytes + 0x10, f32) = 90.0f;
        RE_AT(m->u.bytes + 0x18, u32) = 0;
        RE_AT(m->u.bytes + 0x1c, u32) = 0;
        RE_AT(m->u.bytes + 0x20, u32) = 0;
        Sfx_Unk_4DA8E0(pos, 7, 6.0f, 12, 0.02f, 0.04f);
        if (!g_LowMemory)
            Sfx_SpawnSmokeEmitter(pos, obj->id, 10.0f, 3.0f, 2.0f, 1.0f);
        {
            HalVec3 size = { 0.1f, 20.0f, 0.1f };
            Sfx_SpawnObjectSpray(obj->id, &size);
        }
        Machine_PlayDeath(obj, m);
        break;
    case AIMACHINE_COMSAT:
        m->state = 8;
        Machine_PlayDeath(obj, m);
        m->u.word = 0;
        RE_AT(m->u.bytes + 4, u32) = 0;
        m->u.bytes[9] = 0;
        m->u.bytes[8] = 0;
        break;
    case AIMACHINE_BEAM:
        Obj_Delete(obj->id);
        break;
    case AIMACHINE_SATROT:
        m->state = 0xa;
        Sfx_Unk_4DA8E0(pos, 3, 10.0f, 5, 0.2f, 0.3f);
        Sfx_RandomUnitVector(&body->vel);
        body->vel.x = (f32)((long double)body->vel.x * 160.0f);
        body->vel.y = (f32)((long double)body->vel.y * 160.0f);
        body->vel.z = (f32)((long double)body->vel.z * 160.0f);
        Sfx_RandomUnitVector((HalVec3*)(void*)(m->u.bytes + 0x18));
        RE_AT(m->u.bytes + 0xc, u32) = 0;
        break;
    case AIMACHINE_SATBS: {
        m->state = 9;
        m->u.word = 0;
        ObjBody wreck;
        memcpy(&wreck, obj->frame, sizeof wreck);
        // the velocity's place takes the extents of the object
        Sfx_GetObjectExtents(obj->id, &wreck.vel, NULL);
        Sfx_SpawnShockwave(0x8002, (const SfxTransform*)(const void*)&wreck, NULL, 0.3f, 0.5f, 1.0f);
        body->vel.z = 0.0f;
        body->vel.y = 0.0f;
        body->vel.x = 0.0f;
        RE_AT(m->u.bytes + 0x10, u32) = 0;
        HalVec3 axis;
        hal_VecCross(&axis, &body->frame.fwd, &body->frame.up);
        f32 angle = (f32)((long double)((s32)(s16)Random_Next() % 24 - 12) * 10.0f);
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &body->frame.up, angle);
        hal_QuatRotateVector(&q, &axis, (HalVec3*)(void*)(m->u.bytes + 0x18));
        break;
    }
    }
}
RE_HOOK(0x00460860, AiMachine_Die);

void __fastcall AiMachine_Init(GameObj* obj, u32 unused, void* param)
{
    (void)unused;
    (void)param;
    AiMachine* m = obj->mem;
    AiRec* ai = (AiRec*)(uintptr_t)obj->unk_10;
    ai->flags |= 0x10;
    Ai_InitFromActor(ai, (AiGunCallback)AiMachine_Fire, 0, 100.0f, 450.0f, 0.0f);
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
    List_Insert(g_HitList[0], obj);
    m->state = 1;
}
RE_HOOK(0x00460F40, AiMachine_Init);

// The gun: a shot when the line is clear. With the actor's +0xec at least 1 the shot follows the target.
u32 __fastcall AiMachine_Fire(GameObj* obj, s32 burst)
{
    (void)burst;
    AiMachine* m = obj->mem;
    ObjBody body;
    hal_MemCopy(&body, obj->frame, sizeof body);
    f32 turn = RE_AT((const u8*)m->ai->actor + 0xe4, f32);
    if (turn > 0.0f)
        Ai_TurnToTarget(m->ai, &body.frame, 100.0f, turn);
    Ai_Wobble(m->ai, &body.frame, 0);
    f32 lineDist;
    if (!Ai_CheckLineOfFire(m->ai, &body.frame, 0, &lineDist))
        return 0;
    ObjId shot = Ai_FireWeapon(m->ai, ((m->ai->flags & 0x20) | 0x40) >> 5, &body.frame, g_MachineGunSize, 1, 100.0f);
    u32 sound = g_MachineFireSound[m->cls];
    if (sound != 0xffffffff)
        Sfx_PlayAt(&body.frame.pos, sound);
    if (shot != 0xffff) {
        MachineShot s;
        s.type = 0;
        s.target = Ai_GetTargetId(m->ai);
        const u8* actor = (const u8*)m->actor;
        s.unk_14 = RE_AT(actor + 0xec, f32);
        if (s.unk_14 >= 1.0f) {
            s.unk_10 = RE_AT(actor + 0xf0, f32);
            if (!(s.unk_10 > 0.1f))
                s.unk_10 = 0.1f;
            msg_SendToList(shot, 8, &s);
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
    long double far = g_MachineMoveSounds[sound].maxDistance;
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
