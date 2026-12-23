// The battle droids.
#include <string.h>
#include "ai/bdroid.h"
#include "ai/ai_move.h"
#include "ai/handler_local.h"
#include "ai/static_actor.h"
#include "main/collide.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/ground_shadows.h"
#include "main/light_set.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "sound/sound.h"
#include "weapons/explosions.h"
#include "weapons/weapons.h"
#include "main/frame_step.h"

#define g_FrameCount            RE_GLOBAL(0x00542D28, u32)
#define g_Unk_543100            RE_GLOBAL(0x00543100, f32)        // seconds since the craft appeared
#define g_LowMemory             RE_GLOBAL(0x00543418, u8)
#define g_BdroidCacheCount      RE_GLOBAL(0x00549BB8, u8)         // poses of the walk made this frame
#define g_BdroidFidgeting       RE_GLOBAL(0x00549BB9, u8)         // droids in view that move while idle
#define g_BdroidCacheFrame      RE_GLOBAL(0x00549BBC, u32)
#define g_BdroidFidgets         RE_GLOBAL(0x00549BC0, u8)         // the count of the frame before
#define g_BdroidSpans           RE_ADDR(0x00549BC8)               // AnimSpan[18]
#define g_BdroidSpan9End        RE_GLOBAL(0x00549C5A, u16)
#define g_BdroidSpan10Start     RE_GLOBAL(0x00549C68, u16)
#define g_BdroidSpan10End       RE_GLOBAL(0x00549C6A, u16)
#define g_BdroidCache           RE_ADDR(0x00549CE8)               // BdroidPose[8]
#define g_BdroidFrame           RE_GLOBAL(0x00549D28, u32)
#define g_PlayerCraft           RE_ARRAY(0x0054C700, u8* P32)         // +0x6c the variables of the craft object

u8 __fastcall World_HitRoom(u16 room, const HalVec3* pos, const HalVec3* delta, CollideHit* out, u32 flags);

// The animation player, ported in world/.
void __fastcall Anim_ReadSpans(const char* model, void* spans, u32 max);
void __fastcall Anim_InitState(u32* state, u32 table);
s32 __fastcall Anim_SpanLength(const u32* state, u32 n);
void __thiscall Anim_Advance(void* state, f32 dt);
void __fastcall Anim_Apply(void* state, ModelInst* inst);
void __fastcall Anim_Play(void* state, u32 span, u8 loop, f32 rate, f32 offset, f32 blendTime);

enum {
    BDROID_SPANS = 18, BDROID_CACHE = 8,
    SPAN_WALK = 3, SPAN_DUCK = 5, SPAN_FALL = 9, SPAN_TUMBLE = 10, SPAN_IDLE = 14, SPAN_TURN = 15, SPAN_RAISE = 16,
    SPAN_FLINCH = 17,
    ANIM_PLAYS = 0x1, ANIM_AT_END = 0x20000, ANIM_WRAP = 0x10000,
    BDROID_STEP_SOUND = 2
};

// A pose of the walk another droid was given this frame.
typedef struct BdroidPose {
    f32 rate;
    ModelInst* P32 inst;
} BdroidPose;

static inline long double Bdroid_Sqrt(long double a)
{
    long double r;
    __asm__("fsqrt" : "=t"(r) : "0"(a));
    return r;
}

u32 __fastcall AiBdroid_Handler(GameObj* obj, u16 msg, void* data)
{
    AiBdroid* b = obj->mem;
    switch (msg) {
    case 6: {
        u8* kinds = data;       // the actor: +b0 red, +b4 standing figure, +b8 kneeling figure
        if (g_LowMemory) {
            RE_AT(kinds + 0xb0, u32) = 0;
            if (g_StartLevel == 0xf && !RE_AT(kinds + 0xb4, u32) && !RE_AT(kinds + 0xb8, u32))
                RE_AT(kinds + 0xb4, u32) = 1;
        }
        if (!RE_AT(kinds + 0xb4, u32) && !RE_AT(kinds + 0xb8, u32)) {
            if ((s32)Actor_LoadCraftModel("bdroid") > 0) {
                Anim_ReadSpans("bdroid", (void*)g_BdroidSpans, BDROID_SPANS);
                g_BdroidSpan9End = 0x131;
                g_BdroidCacheFrame = 0xffffffff;
            }
            if (RE_AT(kinds + 0xb0, u32) && (s32)Actor_LoadCraftModel("bdroidred") > 0) {
                const u8* plain = (const u8*)Model_Find("bdroid");
                u8* red = (u8*)Model_Find("bdroidred");
                RE_AT(red + 0x40, u32) = RE_AT(plain + 0x40, u32);
            }
        } else if ((s32)Actor_LoadCraftModel("bdroid_st") > 0) {
            // The rest pose of the figures' second node.
            static const u32 standing[9] = { 0x3dc4bbff, 0xbf317647, 0x3e33269e, 0xbdef5f4e, 0x3e2152b1,
                                             0x3f7b06b3, 0x3ead3544, 0x3f6f4278, 0xbde0f12c };
            static const u32 kneeling[9] = { 0x3dc4bbff, 0xbec952f4, 0x3e33269e, 0xbdef5f4e, 0x3e2152b1,
                                             0x3f7b06b3, 0x3ead3544, 0x3f6f4278, 0xbde0f12c };
            u8* def = (u8*)Model_Find("bdroid_st");
            for (s32 i = 0; i < 9; i++)
                RE_AT(RE_AT(def + 0x34, u8* P32) + 8 + i * 4, u32) = standing[i];
            def = (u8*)Model_Find("bdroid_kn");
            for (s32 i = 0; i < 9; i++)
                RE_AT(RE_AT(def + 0x34, u8* P32) + 8 + i * 4, u32) = kneeling[i];
        }
        return 0;
    }
    case 1: {
        LevelActor* actor = data;
        b->actor = actor;
        RE_AT((u8*)actor + 0xc0, u32) = Handler_Bits(180.0f);
        b->figure = 0;
        if (RE_AT((u8*)actor + 0xb4, u32)) {
            b->inst = Model_CreateInst("bdroid_st", NULL);
            b->figure = 1;
        } else if (RE_AT((u8*)actor + 0xb8, u32)) {
            b->inst = Model_CreateInst("bdroid_kn", NULL);
            b->figure = 1;
        } else {
            b->inst = Model_CreateInst(RE_AT((u8*)actor + 0xb0, u32) ? "bdroidred" : "bdroid", NULL);
        }
        obj->inst = b->inst;
        s32 group;
        Model_CountLocators(b->inst, "gn1", &group);
        b->gunGroup = (u8)group;
        b->walking = 0;
        b->emitterOn = 0;
        b->walkSpeed = 1.0f;
        b->hittable = 0;
        b->drawn = 0;
        AiSys_Create(&b->ai, obj, actor, 0, NULL, NULL);
        Ai_InitFromActor(b->ai, NULL, 0, 80.0f, 450.0f, 0.0f);
        b->state = 0;
        Anim_InitState((u32*)&b->anim, (u32)(uintptr_t)g_BdroidSpans);
        if (b->figure || !AiMove_StartFromActor(b->ai, actor)) {
            b->ai->body.frame.pos = actor->pos;
            Frame_SetRotation(&b->ai->body.frame, actor->euler.x, actor->euler.y, actor->euler.z);
        }
        b->ai->body.vel.z = 0.0f;
        b->ai->body.vel.y = 0.0f;
        b->ai->body.vel.x = 0.0f;
        {
            const ModelInst* inst = b->inst;
            long double scale = (long double)*(const f32*)&inst->def->unk_3c * actor->scale.x * 1.2f;
            b->scale = (f32)scale;
            b->radius = (f32)(scale * inst->def->drawScale);
            Frame_ToMatrix(&b->inst->nodes[0].node.data->local, &b->ai->body.frame, b->scale);
        }
        b->unk_c8 = 0;
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList[0], obj);
        Ai_UpdateRoom(b->ai);
        Unk_4E62F0_Query(obj->inst, b->colour, (u32)(uintptr_t)obj->frame, (u32)(uintptr_t)b->ai->actor);
        const u32 behaviour = RE_AT((u8*)actor + 0xa8, u32);
        AiBdroid_SetState(b, behaviour == 1 ? BDROID_WALK : behaviour == 2 ? BDROID_AIM : BDROID_IDLE);
        u8* shadow = (u8*)GroundShadow_Create(1, 1, Handler_Bits(1.0f), Handler_Bits(1.0f), 0);
        b->shadow = (struct GroundShadow*)shadow;
        if (shadow != NULL) {
            RE_AT(shadow + 0x1c, f32) = (f32)((long double)RE_AT(shadow + 0x1c, f32) * 0.7f);
            RE_AT((u8*)b->shadow + 0x14, u32) = 0;
        }
        break;
    }
    case 2:
        if (b->emitterOn)
            sndRemoveEmitter(&b->em);
        if (b->shadow != NULL)
            GroundShadow_Free(b->shadow);
        AiSys_Remove(&b->ai);
        Model_FreeInst(b->inst);
        break;
    case 3: {
        const FxUpdate* u = data;
        const f32 dt = u->seconds;
        if (!Ai_CheckDespawn(b->ai)) {
            Obj_Delete(obj->id);
            break;
        }
        if (b->state == BDROID_STILL)
            break;
        if (b->drawn && !b->hittable) {
            List_Insert(g_HitList[1], obj);
            b->hittable = 1;
        }
        if (!b->figure)
            Anim_Advance(&b->anim, dt);
        AiMove_Update(b->ai, dt);
        if (!AiBdroid_Update(b, u)) {
            Obj_Delete(obj->id);
            break;
        }
        AiBdroid_Sound(b, (const ObjBody*)obj->frame, u);
        HalVec3 scale;
        scale.x = hal_Rounded((long double)b->scale * 1.143f);
        scale.y = b->scale;
        scale.z = b->scale;
        Frame_ToMatrixScaled(&b->inst->nodes[0].node.data->local, &b->ai->body.frame, &scale);
        break;
    }
    case 4: {
        ModelView* view = data;
        if (Model_Draw(view, b->inst, NULL, b->radius, 3)) {
            if (b->state == BDROID_STILL) {
                Anim_Apply(&b->anim, b->inst);
            } else {
                const u8 kept = RE_AT((u8*)b->ai->actor + 0x47, u8);
                u8 changed = 0;
                const ObjBody* body = (const ObjBody*)obj->frame;
                if (body->vel.x < 0.0f || body->vel.x > 0.0f || body->vel.y < 0.0f || body->vel.y > 0.0f
                    || body->vel.z < 0.0f || body->vel.z > 0.0f)
                    changed = Model_UpdateColour(b->inst, b->colour, RE_AT((const u8*)data + 0x290, f32), NULL, NULL);
                Model_UpdateLights(b->inst, changed);
                RE_AT((u8*)b->ai->actor + 0x47, u8) = kept;
                if ((b->anim.flags & ANIM_PLAYS) && b->anim.span == SPAN_WALK) {
                    b->anim.rate = (f32)((long double)(s32)(s64)((long double)b->walkSpeed * 48.0f) * 0.5f);
                    if (g_BdroidCacheFrame != g_FrameCount) {
                        g_BdroidCacheFrame = g_FrameCount;
                        g_BdroidCacheCount = 0;
                    }
                    BdroidPose* cache = (BdroidPose*)g_BdroidCache;
                    const s32 count = g_BdroidCacheCount;
                    s32 i = 0;
                    while (i < count && (cache[i].rate < b->anim.rate || cache[i].rate > b->anim.rate))
                        i++;
                    if (i < count) {
                        // Another droid was posed like this: take its matrices.
                        u8* from = (u8*)cache[i].inst + 0x68;
                        u8* to = (u8*)b->inst + 0x68;
                        s32 nodes = RE_AT(RE_AT((u8*)b->inst->def + 0x14, const u8* P32), u16) - 1;
                        for (; nodes > 0; nodes--, from += sizeof(ModelInstNode), to += sizeof(ModelInstNode))
                            hal_MemCopy(to, from, sizeof(HalMatrix));
                    } else {
                        if (g_BdroidCacheCount < BDROID_CACHE) {
                            cache[count].rate = b->anim.rate;
                            cache[count].inst = b->inst;
                            g_BdroidCacheCount = g_BdroidCacheCount + 1;
                        }
                        Anim_Apply(&b->anim, b->inst);
                    }
                } else {
                    Anim_Apply(&b->anim, b->inst);
                }
                const HalVec3* v = &((const ObjBody*)obj->frame)->vel;
                long double x = v->x, y = v->y, z = v->z;
                long double speed = Bdroid_Sqrt(x * x + y * y + z * z) * 0.4f;
                b->walkSpeed = (f32)speed;
                if (speed > 4.0f)
                    b->walkSpeed = 4.0f;
            }
            struct GroundShadow* shadow = b->shadow;
            if (shadow != NULL) {
                const ModelInst* inst = obj->inst;
                u8 near = 1;
                if (inst->flags & INSTF_FADE) {
                    const HalVec3* eye = &view->camera->pos;
                    long double x = (long double)b->ai->body.frame.pos.x - eye->x;
                    long double y = (long double)b->ai->body.frame.pos.y - eye->y;
                    long double z = (long double)b->ai->body.frame.pos.z - eye->z;
                    near = !(x * x + y * y + z * z >= inst->lodDist[4]);
                }
                if (near)
                    GroundShadow_Project(view, obj->frame, shadow, inst->unk_0e);
            }
            b->drawn = 1;
        } else {
            b->drawn = 0;
        }
        if (g_BdroidFrame != g_FrameCount) {
            g_BdroidFrame = g_FrameCount;
            g_BdroidFidgets = g_BdroidFidgeting;
            g_BdroidFidgeting = 0;
        }
        break;
    }
    case 5: {
        if (b->state == BDROID_STILL || b->state == BDROID_DEAD)
            break;
        u8* hit = data;
        if (RE_AT(hit + 0xa, u16) == 0)
            RE_AT(hit + 0xa, u16) = 0x14;
        if (Ai_Damage(b->ai, (const AiHitMsg*)hit))
            AiBdroid_Die(b, obj, hit);
        else
            AiBdroid_SetState(b, BDROID_AIM);
        AiBdroid_AlarmNear(b, RE_AT(hit + 4, u32), RE_AT(hit + 8, u16) != 0xe);
        if (RE_AT(hit + 8, u16) == 0xe)
            RE_AT(hit + 0x1c, u32) = 0x11;
        if (RE_AT(hit, u32) != 0xffff)
            Obj_Delete(RE_AT(hit, u32));
        break;
    }
    case 7: {
        if (b->state == BDROID_STILL || b->state == BDROID_DEAD)
            break;
        const u8* order = data;
        if (order[0] == 0) {
            if (order[1] == 0)
                AiBdroid_SetState(b, BDROID_IDLE);
            else if (order[1] == 1)
                AiBdroid_SetState(b, BDROID_WALK);
            else if (order[1] == 2)
                AiBdroid_SetState(b, BDROID_AIM);
        }
        break;
    }
    case 0x1000: {
        if (b->state == BDROID_STILL || b->state == BDROID_DEAD)
            break;
        const BdroidAlarm* alarm = data;
        if (alarm->struck) {
            const ObjFrame* frame = obj->frame;
            const HalVec3* from = &alarm->body->frame.pos;
            HalVec3 d, side;
            d.x = hal_Rounded((long double)from->x - frame->pos.x);
            d.y = hal_Rounded((long double)from->y - frame->pos.y);
            d.z = hal_Rounded((long double)from->z - frame->pos.z);
            const f32 distance = hal_Rounded(hal_VecNormalize(&d));
            hal_VecCross(&side, &obj->frame->fwd, &d);
            if (side.y > 0.0f && !(distance >= 3.0f)) {
                const HalVec3* fwd = &obj->frame->fwd;
                long double dot = (long double)side.z * fwd->z + (long double)side.x * fwd->x
                                  + (long double)side.y * fwd->y;
                if (!(dot >= 0.5f)) {
                    AiBdroid_SetState(b, BDROID_DUCK);
                    break;
                }
            }
        }
        AiBdroid_SetState(b, BDROID_AIM);
        b->wait = (f32)((long double)(s16)Random_Next() * 1.5258789e-05f);
        break;
    }
    default:
        break;
    }
    return 1;
}
RE_HOOK(0x004633F0, AiBdroid_Handler);

// Tells the droids within ten units.
void __fastcall AiBdroid_AlarmNear(AiBdroid* b, u32 source, u8 struck)
{
    ObjId near[16];
    const ObjId list = g_ObjLists[1];
    s32 n = Ai_FindSameNear(near, 16, Obj_Get(b->ai->objId), 10.0f, list);
    if (n <= 0)
        return;
    BdroidAlarm alarm = { source, b->ai->objId, &b->ai->body, 0, struck, { 0 } };
    while (--n >= 0) {
        alarm.index = n;
        msg_SendToList(near[n], 0x1000, &alarm);
    }
}
RE_HOOK(0x004640F0, AiBdroid_AlarmNear);

void __fastcall AiBdroid_SetState(AiBdroid* b, u8 state)
{
    AiRec* ai = b->ai;
    switch (state) {
    case BDROID_IDLE:
        b->previous = b->state;
        b->state = BDROID_IDLE;
        {
            const s16 r = (s16)Random_Next();
            b->u.idle.shifting = 0;
            b->u.idle.wait = (f32)((long double)r * 0.00015258789f + 4.0f);
        }
        AiMove_SetMode(b->ai, 0);
        if (!b->figure)
            Anim_Play(&b->anim, SPAN_IDLE, 0, 0.0f, 0.0f, 0.0f);
        b->walking = 0;
        break;
    case BDROID_WALK:
        if (b->figure)
            break;
        b->previous = b->state;
        b->state = BDROID_WALK;
        AiMove_SetMode(ai, 1);
        Anim_Play(&b->anim, SPAN_WALK, 1, 24.0f, 0.0f, 0.0f);
        b->walking = 1;
        break;
    case BDROID_AIM: {
        if (b->state == BDROID_AIM || b->state == BDROID_FLINCH)
            break;
        if (b->state == BDROID_WALK)
            AiBdroid_SetState(b, BDROID_IDLE);
        else
            b->previous = b->state;
        AiRec* rec = b->ai;
        b->state = BDROID_AIM;
        Ai_SelectTarget(rec, 5, 0, 20.0f);
        b->u.swing = ai->body.frame.fwd;
        const long double angle = Ai_GetTargetAngle(b->ai) + 17.0f;
        b->turnLeft = 1.0f;
        b->retarget = 0.0f;
        b->turn = (f32)angle;
        if (b->figure) {
            b->turnRate = 4.0f;
        } else {
            const s32 length = Anim_SpanLength((const u32*)&b->anim, SPAN_TURN);
            b->turnRate = (f32)(48.0f / (long double)length);
            Anim_Play(&b->anim, SPAN_TURN, 0, 48.0f, 0.0f, 0.0f);
        }
        b->walking = 0;
        const s16 r = (s16)Random_Next();
        b->spread = 1.0f;
        b->wait = (f32)((long double)r * 3.0517578e-05f);
        b->ai->alert = 3;
        b->ai->actor->unk_48 = 3;
        break;
    }
    case BDROID_FLINCH: {
        b->resume = b->previous;
        b->state = BDROID_FLINCH;
        b->turnLeft = 1.0f;
        const s32 length = Anim_SpanLength((const u32*)&b->anim, SPAN_FLINCH);
        b->turnRate = (f32)(24.0f / (long double)length);
        if (!b->figure)
            Anim_Play(&b->anim, SPAN_FLINCH, 0, 24.0f, 0.0f, 0.0f);
        break;
    }
    case BDROID_STILL:
        b->state = BDROID_STILL;
        AiMove_SetMode(ai, 0);
        break;
    case BDROID_DUCK:
        b->state = BDROID_DUCK;
        if (!b->figure)
            Anim_Play(&b->anim, SPAN_DUCK, 0, 48.0f, 0.0f, 0.0f);
        break;
    default:
        b->state = 0;
        break;
    }
}
RE_HOOK(0x004641B0, AiBdroid_SetState);

// Turns the heading the droid started from by the angle and makes that its heading.
static void Bdroid_Swing(AiBdroid* b, f32 angle)
{
    HalMatrix m;
    hal_MtxSetRotY(&m, angle);
    hal_MtxTransformPoint(&m, &b->u.swing, &b->ai->body.frame.fwd);
}

// Aims from the muzzle and shoots, turns further, or gives up, as Ai_AimAtTarget says.
static void Bdroid_Aim(AiBdroid* b)
{
    AiRec* ai = b->ai;
    const HalVec3* pos = &ai->body.frame.pos;
    s32 group = b->gunGroup;
    ObjFrame muzzle;
    Model_GetLocatorFrameEx(b->inst, NULL, 0, &group, &muzzle, NULL, 0);
    const s32 aim = Ai_AimAtTarget(b->ai, &muzzle, 15.0f, b->spread, 0.0f);
    if (aim == 0) {
        AiBdroid_SetState(b, BDROID_FLINCH);
    } else if (aim == 1) {
        const ObjFrame* target = Ai_GetTargetFrame(b->ai, NULL);
        u8 shoot = 1;
        u8 raise = 0;
        if (target != NULL) {
            HalVec3 d;
            d.x = hal_Rounded((long double)target->pos.x - pos->x);
            d.y = hal_Rounded((long double)target->pos.y - pos->y);
            d.z = hal_Rounded((long double)target->pos.z - pos->z);
            const long double distance = hal_VecLength(&d);
            if (distance > 50.0f) {
                b->wait = 2.0f;
                shoot = 0;
            } else if (!b->figure) {
                raise = !(distance >= 15.0f);
            }
        } else {
            raise = !b->figure;
        }
        if (shoot) {
            if (raise)
                Anim_Play(&b->anim, SPAN_RAISE, 0, 24.0f, 0.0f, 0.0f);
            const HalVec3 size = { 0.15f, 0.15f, 15.0f };
            Weapon_Fire(((b->ai->flags & 0x20) | 0x40) >> 5, b->ai->objId, &muzzle, &size, 0, 80.0f, 1.0f);
            Sfx_PlayAt(&muzzle.pos, 0x10);
            b->wait = (f32)((long double)(s16)Random_Next() * 3.0517578e-05f + 0.5f);
        }
    } else if (aim == 3) {
        b->retarget = (f32)Ai_GetTargetAngle(b->ai);
        b->turnLeft = 1.0f;
        b->turnRate = 2.0f;
        b->wait = 0.0f;
    } else {
        b->wait = (f32)((long double)(s16)Random_Next() * 3.0517578e-05f + 1.0f);
    }
    long double spread = (long double)b->spread - 0.25f;
    b->spread = (f32)spread;
    if (!(spread >= 0.1f))
        b->spread = 0.1f;
}

// The state's part of the frame. Returns 0 when the droid is gone.
u8 __fastcall AiBdroid_Update(AiBdroid* b, const FxUpdate* u)
{
    AiRec* ai = b->ai;
    const HalVec3* pos = &ai->body.frame.pos;
    switch (b->state) {
    case BDROID_DUCK:
        if ((b->anim.flags & ANIM_AT_END) || b->figure) {
            AiBdroid_SetState(b, BDROID_AIM);
            b->wait = (f32)((long double)(s16)Random_Next() * 1.5258789e-05f);
        }
        break;
    case BDROID_IDLE:
        if (b->u.idle.shifting) {
            if (b->anim.flags & ANIM_AT_END) {
                b->u.idle.shifting = 0;
                b->u.idle.wait = (f32)((long double)(s16)Random_Next() * 9.1552734e-05f + 5.0f);
                Anim_Play(&b->anim, SPAN_IDLE, 0, 0.0f, 0.0f, 0.0f);
            } else if (b->drawn) {
                g_BdroidFidgeting = g_BdroidFidgeting + 1;
            }
        } else if (!b->figure) {
            long double wait = (long double)b->u.idle.wait - u->seconds;
            b->u.idle.wait = (f32)wait;
            if (!(wait > 0.0f)) {
                if (g_BdroidFidgets > 0) {
                    b->u.idle.wait = (f32)((long double)(s16)Random_Next() * 0.00015258789f + 2.0f);
                } else {
                    Anim_Play(&b->anim, SPAN_IDLE, 0, 24.0f, 0.0f, 0.0f);
                    b->u.idle.shifting = 1;
                }
            }
        }
        break;
    case BDROID_AIM:
        if (!Ai_HasTarget(ai)) {
            Ai_SelectTarget(b->ai, 5, 0, u->seconds);
        } else if (b->turnLeft > 0.0f) {
            long double left = (long double)b->turnLeft - (long double)b->turnRate * u->seconds;
            b->turnLeft = hal_Rounded(left);
            if (!(left > 0.0f)) {
                if (b->retarget < 0.0f || b->retarget > 0.0f) {
                    const long double turn = (long double)b->retarget + b->turn;
                    b->retarget = 0.0f;
                    b->turn = hal_Rounded(turn);
                }
                b->turnLeft = 0.0f;
            }
            long double angle;
            if (b->retarget < 0.0f || b->retarget > 0.0f)
                angle = (long double)b->retarget - (long double)b->turnLeft * b->retarget + b->turn;
            else
                angle = (long double)b->turn - (long double)b->turnLeft * b->turn;
            Bdroid_Swing(b, (f32)angle);
        } else if (g_Unk_543100 > 1.0f) {
            long double wait = (long double)b->wait - u->seconds;
            b->wait = (f32)wait;
            if (!(wait > 0.0f))
                Bdroid_Aim(b);
        }
        break;
    case BDROID_FLINCH: {
        long double left = (long double)b->turnLeft - (long double)b->turnRate * u->seconds;
        b->turnLeft = hal_Rounded(left);
        if (!(left > 0.0f))
            b->turnLeft = 0.0f;
        Bdroid_Swing(b, (f32)((long double)b->turn * b->turnLeft));
        if (!(b->turnLeft > 0.0f) && (b->anim.flags & ANIM_AT_END))
            AiBdroid_SetState(b, b->resume);
        break;
    }
    case BDROID_DEAD: {
        if (b->u.death.falling) {
            if (b->anim.flags & ANIM_AT_END)
                AiBdroid_SetState(b, BDROID_STILL);
            break;
        }
        if (b->u.death.reels > 0) {
            if ((b->anim.flags & ANIM_WRAP) && --b->u.death.reels == 0) {
                Anim_Play(&b->anim, SPAN_FALL, 0, 18.0f, 0.0f, 0.0f);
                b->u.death.falling = 1;
                break;
            }
        } else if (b->u.death.sliding) {
            HalVec3* v = &ai->body.vel;
            HalVec3 n;
            hal_VecNormalizeTo(&n, v);
            const long double k = (long double)u->seconds * 15.0f;
            v->x = hal_Rounded((long double)v->x - n.x * k);
            v->y = hal_Rounded((long double)v->y - n.y * k);
            v->z = hal_Rounded((long double)v->z - n.z * k);
            long double x = v->x, y = v->y, z = v->z;
            if (!(x * x + y * y + z * z >= 0.01f) && (b->anim.flags & ANIM_AT_END)) {
                AiBdroid_SetState(b, BDROID_STILL);
                break;
            }
        } else if (b->u.death.airborne) {
            ai->body.vel.y = hal_Rounded((long double)u->seconds * 40.0f + ai->body.vel.y);
        } else {
            return 0;
        }
        if (!AiBdroid_Slide(b, u->seconds))
            break;
        // It has run into something.
        if (b->u.death.sliding) {
            const s32 start = g_BdroidSpan10Start;
            const s32 half = ((s32)g_BdroidSpan10End - start) / 2;
            if ((s32)(s64)b->anim.time - start >= half) {
                const f32* sphere = Model_GetBoundingSphere(b->inst);
                const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
                AiBdroid_Burst(NULL, &centre, (f32)Bdroid_Sqrt(sphere[3]), 4);
                AiBdroid_Cry(&centre);
                return 0;
            }
            Sfx_PlayAt(pos, 0x11);
            Anim_Play(&b->anim, SPAN_FALL, 0, 30.0f, 0.0f, 0.0f);
        } else if (b->u.death.airborne) {
            const f32* sphere = Model_GetBoundingSphere(b->inst);
            const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
            AiBdroid_Burst(NULL, &centre, (f32)Bdroid_Sqrt(sphere[3]), 4);
            AiBdroid_Cry(&centre);
            return 0;
        } else {
            Sfx_PlayAt(pos, 0x11);
            Anim_Play(&b->anim, SPAN_TUMBLE, 0, 30.0f, 0.0f, 0.0f);
        }
        b->u.death.falling = 1;
        break;
    }
    default:
        break;
    }
    // Some attack the player when he comes near.
    if (b->state == BDROID_IDLE || b->state == BDROID_WALK) {
        const f32 alertRange = RE_AT((const u8*)b->actor + 0xac, f32);
        if (alertRange > 0.0f) {
            const HalVec3* craft = RE_AT(g_PlayerCraft[0] + 0x6c, const HalVec3* P32);
            long double x = (long double)craft->x - pos->x;
            long double y = (long double)craft->y - pos->y;
            long double z = (long double)craft->z - pos->z;
            if (!(Bdroid_Sqrt(x * x + y * y + z * z) >= alertRange)) {
                AiBdroid_SetState(b, BDROID_AIM);
                AiBdroid_AlarmNear(b, g_PlayerObjIds[0], 0);
            }
        }
    }
    return 1;
}
RE_HOOK(0x00464550, AiBdroid_Update);

// One of four cries.
void __fastcall AiBdroid_Cry(const HalVec3* pos)
{
    switch (Random_Next() & 3) {
    case 0: Sfx_PlayAt(pos, 0xc); break;
    case 1: Sfx_PlayAt(pos, 0xd); break;
    case 2: Sfx_PlayAt(pos, 0xe); break;
    case 3: Sfx_PlayAt(pos, 0xf); break;
    }
}
RE_HOOK(0x00464F50, AiBdroid_Cry);

// The pieces of a droid that comes apart. `obj` gives the room of the debris and may be NULL for kind 4.
void __fastcall AiBdroid_Burst(GameObj* obj, const HalVec3* pos, f32 radius, u32 kind)
{
    switch (kind) {
    case 0:
    case 1:
        Explosion_Spawn(pos, 0, (f32)((long double)radius * 0.04f), 0, 0xffffffff);
        if ((Random_Next() & 7) == 3) {
            HalVec3 vel;
            Sfx_RandomDownDirFrom(&vel, NULL, (f32)(Random_Float() * 5.0f + 10.0f), 0x28, 0xa, 0, 0);
            Sfx_SpawnDebris(pos, &vel, 40.0f, 0.4f, 0.4f, ((const ModelInst*)obj->inst)->unk_0e);
        }
        break;
    case 2: {
        Sfx_SpawnExplosionCluster(pos, 3, 1.0f, 5, 0.01f, 0.02f);
        HalVec3 vel;
        Sfx_RandomDownDirFrom(&vel, NULL, (f32)(Random_Float() * 5.0f + 10.0f), 0xf, 5, 0, 0);
        Sfx_SpawnDebris(pos, &vel, 60.0f, 0.7f, 0.5f, ((const ModelInst*)obj->inst)->unk_0e);
        break;
    }
    case 3:
        Explosion_Spawn(pos, 0, (f32)((long double)radius * 0.04f), Handler_Bits(0.1f), 0xffffffff);
        for (s32 i = (s16)Random_Next() % 4 + 4; i > 0; i--) {
            HalVec3 p;
            Sfx_RandomUnitVector(&p);
            const long double f = Random_Float();
            p.x = hal_Rounded(p.x * f + pos->x);
            p.y = hal_Rounded(p.y * f + pos->y);
            p.z = hal_Rounded(p.z * f + pos->z);
            Sfx_SpawnBurstSphere(&p, NULL, 1.0f, 3.0f, 1.0f, 0.2f, ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
        }
        break;
    case 4:
        Explosion_SpawnSeries(pos, 5, radius, 0.1f, 0.05f, 0.1f, 0xffffffff);
        break;
    default:
        break;
    }
}
RE_HOOK(0x00464FD0, AiBdroid_Burst);

// The pieces and the cry of a droid that bursts where it is.
static void Bdroid_Explode(AiBdroid* b, GameObj* obj, u32 kind)
{
    const f32* sphere = Model_GetBoundingSphere(b->inst);
    const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
    AiBdroid_Burst(obj, &centre, (f32)Bdroid_Sqrt(sphere[3]), kind);
    AiBdroid_Cry(&centre);
}

// Away from the shot: the droid slides on its back, facing where the shot came from.
static void Bdroid_Throw(AiBdroid* b, const u8* hit, f32 power)
{
    ObjBody* body = &b->ai->body;
    body->vel.y = 0.0f;
    if (power > 20.0f)
        power = 20.0f;
    body->vel.x = hal_Rounded((long double)power * body->vel.x);
    body->vel.y = hal_Rounded((long double)power * body->vel.y);
    body->vel.z = hal_Rounded((long double)power * body->vel.z);
    const HalVec3* shot = (const HalVec3*)(hit + 0xc);
    body->frame.fwd.x = -shot->x;
    body->frame.fwd.y = 0.0f;
    body->frame.fwd.z = -shot->z;
    hal_VecNormalize(&body->frame.fwd);
    Anim_Play(&b->anim, SPAN_TUMBLE, 0, 24.0f, 0.0f, 0.0f);
    b->u.death.sliding = 1;
}

// How it dies depends on the weapon and how hard the shot was.
void __fastcall AiBdroid_Die(AiBdroid* b, GameObj* obj, u8* hit)
{
    ObjBody* body = &b->ai->body;
    while (obj->numGroups > 2)
        List_Remove(obj->groups[obj->numGroups - 1], obj);
    List_Insert(g_FadingList, obj);
    AiRec* ai = b->ai;
    b->walking = 0;
    b->state = BDROID_DEAD;
    b->u.idle.shifting = 0;
    b->u.death.falling = 0;
    b->u.death.sliding = 0;
    b->u.death.airborne = 0;
    b->u.death.reels = 0;
    AiMove_SetMode(ai, 0);
    if (b->figure) {
        Bdroid_Explode(b, obj, 0);
        return;
    }
    const f32 power = hal_Rounded(hal_VecNormalizeTo(&body->vel, (const HalVec3*)(hit + 0xc)) * 0.1f);
    const u16 weapon = RE_AT(hit + 8, u16);
    if (weapon != 0xe && weapon != 8 && weapon != 7) {
        if ((s16)Random_Next() % 100 < 17) {
            // It reels forward and bursts from the chest.
            b->u.death.reels = (u8)((Random_Next() & 3) + 2);
            Anim_Play(&b->anim, SPAN_WALK, 1, 24.0f, 0.0f, 0.0f);
            body->vel.x = hal_Rounded((long double)body->frame.fwd.x * 2.5f);
            body->vel.y = hal_Rounded((long double)body->frame.fwd.y * 2.5f);
            body->vel.z = hal_Rounded((long double)body->frame.fwd.z * 2.5f);
            ModelInstNode* chest = Model_GetNode(obj->inst, "chestDAG", NULL);
            if (chest == NULL)
                return;
            HalMatrix m;
            Model_GetNodeMatrix(&m, chest);
            HalVec3 at;
            memcpy(&at, (const u8*)&m + 0x24, sizeof at);
            at.y = hal_Rounded((long double)at.y - 2.0f);
            AiBdroid_Burst(obj, &at, 0.0f, 2);
            AiBdroid_Cry(&at);
            chest->node.children = NULL;
            chest->node.data->objects = NULL;
        } else if ((s16)Random_Next() % 100 < 50 && power > 0.1f) {
            Bdroid_Throw(b, hit, power);
        } else {
            Bdroid_Explode(b, obj, 3);
        }
        return;
    }
    if (!(power > 0.01f)) {
        Bdroid_Explode(b, obj, 1);
        Obj_Delete(obj->id);
        return;
    }
    u8 wall = 0;
    if (power > 20.0f && g_LevelHasRooms) {
        // Would it be thrown into something within ten times the speed?
        HalVec3 d, p;
        d.x = hal_Rounded((long double)body->vel.x * 10.0f);
        d.y = hal_Rounded((long double)body->vel.y * 10.0f);
        d.z = hal_Rounded((long double)body->vel.z * 10.0f);
        const ModelInst* inst = obj->inst;
        hal_MtxRotateVector(&inst->nodes[0].draw.local, &inst->def->sphereCentre, &p);
        p.x = hal_Rounded((long double)p.x + body->frame.pos.x);
        p.y = hal_Rounded((long double)p.y + body->frame.pos.y);
        p.z = hal_Rounded((long double)p.z + body->frame.pos.z);
        wall = World_HitRoom(((const ModelInst*)obj->inst)->unk_0e, &p, &d, NULL, 0xff) != 0;
    }
    const u8 thrown = wall || !(power >= 20.0f) || (!(power >= 25.0f) && (s8)(Random_Next() & 0x7f) < 0x3f);
    if (thrown) {
        Bdroid_Throw(b, hit, wall ? 19.0f : power);
    } else {
        // Up into the air.
        body->vel.x = hal_Rounded((long double)body->vel.x * -5.0f);
        body->vel.y = hal_Rounded((long double)body->vel.y * -5.0f);
        body->vel.z = hal_Rounded((long double)body->vel.z * -5.0f);
        body->vel.y = -15.0f;
        const HalVec3* shot = (const HalVec3*)(hit + 0xc);
        body->frame.fwd.x = -shot->x;
        body->frame.fwd.y = 0.0f;
        body->frame.fwd.z = -shot->z;
        hal_VecNormalize(&body->frame.fwd);
        Anim_Play(&b->anim, SPAN_FALL, 0, 24.0f, 10.0f, 0.0f);
        b->u.death.airborne = 1;
    }
    RE_AT(hit + 0x1c, u32) = 0x11;
}
RE_HOOK(0x00465250, AiBdroid_Die);

// Moves the dead droid on by its speed. Returns 1 when that would take it into something.
u8 __thiscall AiBdroid_Slide(AiBdroid* b, f32 dt)
{
    GameObj* obj = Obj_Get(b->ai->objId);
    if (obj == NULL || obj->frame == NULL || obj->inst == NULL)
        return 1;
    ObjBody* body = (ObjBody*)obj->frame;
    HalVec3 step;
    step.x = hal_Rounded((long double)dt * body->vel.x);
    step.y = hal_Rounded((long double)dt * body->vel.y);
    const long double z = (long double)dt * body->vel.z;
    step.z = hal_Rounded(z);
#ifdef RE_ENHANCEMENTS
    if (!(z * step.z + (long double)step.y * step.y + (long double)step.x * step.x >=
          0.0001f * g_FrameSteps * g_FrameSteps))
#else
    if (!(z * step.z + (long double)step.y * step.y + (long double)step.x * step.x >= 0.0001f))
#endif
        return 0;
    ModelInst* inst = obj->inst;
    HalVec3 centre, from, to;
    hal_MtxRotateVector(&inst->nodes[0].draw.local, &inst->def->sphereCentre, &centre);
    from.x = hal_Rounded((long double)centre.x + body->frame.pos.x);
    from.y = hal_Rounded((long double)centre.y + body->frame.pos.y);
    from.z = hal_Rounded((long double)centre.z + body->frame.pos.z);
    to.x = hal_Rounded((long double)from.x + step.x);
    to.y = hal_Rounded((long double)from.y + step.y);
    to.z = hal_Rounded((long double)from.z + step.z);
    CollideHit hit;
    if (g_LevelHasRooms) {
        if (World_HitRoom(((const ModelInst*)obj->inst)->unk_0e, &from, &step, &hit, 0xff))
            return 1;
        ModelInst* placed = obj->inst;
        World_TrackRoom(placed->unk_0e, &from, &to, &placed->unk_0e, 0.0f, &centre, 1);
    }
    if (StaticActors_HitSegment(&from, &step, &hit, 1.0f))
        return 1;
    body->frame.pos.x = hal_Rounded((long double)step.x + body->frame.pos.x);
    body->frame.pos.y = hal_Rounded((long double)step.y + body->frame.pos.y);
    body->frame.pos.z = hal_Rounded((long double)step.z + body->frame.pos.z);
    return 0;
}
RE_HOOK(0x00465890, AiBdroid_Slide);

// The steps of a walking droid, heard near the eye.
void __fastcall AiBdroid_Sound(AiBdroid* b, const ObjBody* body, const FxUpdate* u)
{
    if (!b->walking) {
        if (b->emitterOn) {
            sndRemoveEmitter(&b->em);
            b->emitterOn = 0;
        }
        return;
    }
    long double x = (long double)body->frame.pos.x - u->eye->x;
    long double y = (long double)body->frame.pos.y - u->eye->y;
    long double z = (long double)body->frame.pos.z - u->eye->z;
    long double dist2 = x * x + y * y + z * z;
    long double range = g_MachineMoveSounds[BDROID_STEP_SOUND].maxDistance;
    long double r2 = range * range;
    if (b->emitterOn) {
        if (dist2 > r2 + 50.0f) {
            b->emitterOn = 0;
            sndRemoveEmitter(&b->em);
            return;
        }
        Sfx_MoveEmitter(&b->em, &body->frame.pos, &body->vel, BDROID_STEP_SOUND);
    } else if (!(dist2 >= r2)) {
        b->emitterOn = 1;
        Sfx_AddEmitter(&b->em, &body->frame.pos, &body->vel, BDROID_STEP_SOUND);
    }
}
RE_HOOK(0x00465A70, AiBdroid_Sound);
