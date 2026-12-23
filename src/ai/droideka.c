// The droideka. A burst's four shots come from its four locator groups in turn; the spread narrows as it goes.
#include "ai/droideka.h"
#include "ai/ai_move.h"
#include "ai/handler_local.h"
#include "main/dsphere.h"
#include "main/frame.h"
#include "main/ground_shadows.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "main/sfx_emitters.h"
#include "sound/sound.h"
#include "weapons/weapons.h"

#define g_DroidekaSpans         RE_ADDR(0x00527AA0)             // of the animation
#define g_DroidekaGuns          RE_ARRAY(0x00527B10, u8)        // [4] the order of the locator groups
#define g_DroidekaSpine         ((const char*)RE_ADDR(0x00527B2C))       // "spineRfl"
#define g_DroidekaLocator       ((const char*)RE_ADDR(0x00527B38))       // "gn%d"
#define g_DroidekaName          ((const char*)RE_ADDR(0x00527B40))       // "droideka"
#define g_DroidekaFired         RE_GLOBAL(0x00549D78, u8)       // bursts begun, counted in this frame
#define g_DroidekaFiredLast     RE_GLOBAL(0x00549D79, u8)       // in the frame before
#define g_DroidekaFrame         RE_GLOBAL(0x00549D7C, u32)
#define g_FrameCount            RE_GLOBAL(0x00542D28, u32)
#define g_Unk_543100            RE_GLOBAL(0x00543100, f32)

RE_FUNC(0x00504644, int, __cdecl, Crt_Sprintf, (char* out, const char* format, ...));

enum { ANIM_WHEEL = 0, ANIM_ENDED = 0x20000, ANIM_MARKED = 0x40000 };
enum { MSG_DROIDEKA_CALL = 0x1000, ROLL_SOUND = 5 };

// world/anim_play.c and anim_keys.c
typedef struct AnimState AnimState;
void __fastcall Anim_InitState(u32* state, u32 table);
void __thiscall Anim_Advance(AnimState* s, f32 dt);
void __fastcall Anim_Apply(AnimState* s, ModelInst* inst);
void __fastcall Anim_Play(AnimState* s, u32 span, u8 loop, f32 rate, f32 offset, f32 blendTime);
s32 __fastcall Anim_SpanLength(const u32* state, u32 n);

#define ANIM(d) ((AnimState*)&(d)->anim)

static void Play(AiDroideka* d, u32 span, u8 loop, f32 rate, f32 blend)
{
    Anim_Play(ANIM(d), span, loop, rate, 0.0f, blend);
}

// A random number -1 to 1 times `scale`, not rounded.
static long double Random(f32 scale)
{
    return (long double)(s16)Random_Next() * scale;
}

u32 __fastcall AiDroideka_Handler(GameObj* obj, u16 msg, void* data)
{
    AiDroideka* d = obj->mem;
    switch (msg) {
    case 6:
        Actor_LoadCraftModel(g_DroidekaName);
        break;
    case 1: {
        LevelActor* actor = data;
        d->actor = actor;
        RE_AT((u8*)actor + 0xb4, f32) = 180.0f;
        d->inst = Model_CreateInst(g_DroidekaName, NULL);
        obj->inst = d->inst;
        for (s32 i = 1; i < 5; i++) {
            char name[8];
            s32 group;
            Crt_Sprintf(name, g_DroidekaLocator, i);
            Model_CountLocators(d->inst, name, &group);
            d->group[i - 1] = (u8)group;
        }
        d->moving = 0;
        d->emitterOn = 0;
        d->speed = 1.0f;
        AiSys_Create(&d->ai, obj, actor, 0, NULL, NULL);
        Ai_InitFromActor(d->ai, NULL, 0, 80.0f, 450.0f, 0.0f);
        d->state = DROID_NONE;
        d->shots = 30000;
        Anim_InitState((u32*)&d->anim, (u32)g_DroidekaSpans);
        if (!AiMove_StartFromActor(d->ai, actor)) {
            d->ai->body.frame.pos = actor->pos;
            Frame_SetRotation(&d->ai->body.frame, actor->euler.x, actor->euler.y, actor->euler.z);
        }
        d->ai->body.vel.z = 0.0f;
        d->ai->body.vel.y = 0.0f;
        d->ai->body.vel.x = 0.0f;
        const ModelDef* def = d->inst->def;
        const long double scale = (long double)*(const f32*)&def->unk_3c * actor->scale.x;
        d->scale = (f32)scale;
        d->radius = (f32)(scale * def->drawScale);
        Frame_ToMatrix(&d->inst->nodes[0].node.data->local, &d->ai->body.frame, d->scale);
        d->unk_d4 = 0;
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList[0], obj);
        List_Insert(g_HitList[1], obj);
        Ai_UpdateRoom(d->ai);
        AiDroideka_SetState(d, RE_AT((const u8*)actor + 0xa8, u32) == 1 ? DROID_WALK : DROID_ROLL);
        d->shield = Dsphere_Create(obj->id, Handler_Bits(3.0f));
        Dsphere_SetUnkEC(d->shield, RE_AT((const u8*)actor + 0xac, u16));
        d->shieldUp = 0;
        d->noShield = 0;
        d->shieldDelay = 0.0f;
        d->shadow = GroundShadow_Create(1, 0, Handler_Bits(1.0f), Handler_Bits(1.0f), 0);
        break;
    }
    case 2:
        if (d->emitterOn)
            sndRemoveEmitter(&d->em);
        if (d->shadow != NULL)
            GroundShadow_Free(d->shadow);
        AiSys_Remove(&d->ai);
        Model_FreeInst(d->inst);
        break;
    case 3: {
        const f32 dt = *(const f32*)data;
        if (!Ai_CheckDespawn(d->ai)) {
            Obj_Delete(obj->id);
            break;
        }
        if (d->state == DROID_GONE)
            break;
        Anim_Advance(ANIM(d), dt);
        AiMove_Update(d->ai, dt);
        if (!AiDroideka_Update(d, data)) {
            Obj_Delete(obj->id);
            break;
        }
        AiDroideka_Sound(d, (const ObjBody*)obj->frame, data);
        Frame_ToMatrix(&d->inst->nodes[0].node.data->local, &d->ai->body.frame, d->scale);
        if (d->shield == 0xffff)
            break;
        if (Obj_Get(d->shield) == NULL) {
            d->shieldUp = 0;
            d->shield = 0xffff;
            if (d->state == DROID_ATTACK && d->shots < 1000) {
                d->prevState = DROID_WALK;
                AiDroideka_SetState(d, DROID_LOWER);
            }
            d->shieldDelay = 5.0f;
        } else {
            ModelNode* P32 defNode;
            ModelInstNode* node = Model_GetNode(obj->inst, g_DroidekaSpine, &defNode);
            HalVec3 spine;
            Model_GetNodePivot(&spine, node, defNode);
            Dsphere_SetPos(d->shield, &spine);
        }
        break;
    }
    case 4: {
        if (Model_Draw(data, d->inst, NULL, d->radius, 3) && d->state != DROID_GONE) {
            if ((d->anim.flags & 1) && d->anim.span == 2)
                d->anim.rate = (f32)((long double)d->speed * 24.0f);
            if (!(d->anim.span == 5 && d->aimAnim))
                Anim_Apply(ANIM(d), d->inst);
            const HalVec3* vel = &((const ObjBody*)obj->frame)->vel;
            const long double x = vel->x, y = vel->y, z = vel->z;
            const long double speed = __builtin_sqrtl(x * x + y * y + z * z) * 0.2857142984867096f;
            d->speed = (f32)speed;
            if (speed > 4.0f)
                d->speed = 4.0f;
            d->drawn = 1;
            if (d->shadow != NULL)
                GroundShadow_Project(data, obj->frame, d->shadow, ((const ModelInst*)obj->inst)->unk_0e);
        } else {
            d->drawn = 0;
        }
        const u32 frame = g_FrameCount;
        if (g_DroidekaFrame != frame) {
            g_DroidekaFrame = frame;
            g_DroidekaFiredLast = g_DroidekaFired;
            g_DroidekaFired = 0;
        }
        break;
    }
    case 5: {
        // The message begins with the id of the shot. The shield takes it while it is there.
        if (d->state == DROID_GONE || d->state == DROID_DEAD)
            break;
        if (Dsphere_IsState2Or3(d->shield)) {
            msg_SendToList(d->shield, msg, data);
            break;
        }
        AiDroideka_DamageEffect(obj, data);
        const u8* hit = data;
        if (Ai_Damage(d->ai, data)) {
            AiDroideka_CallOthers(d, RE_AT(hit + 4, u32));
            const HalVec3* dir = (const HalVec3*)(hit + 0xc);
            d->ai->body.frame.fwd.x = -dir->x;
            d->ai->body.frame.fwd.y = 0.0f;
            d->ai->body.frame.fwd.z = -dir->z;
            hal_VecNormalize(&d->ai->body.frame.fwd);
            d->ai->body.vel = *dir;
            AiDroideka_SetState(d, DROID_DEAD);
            while (obj->numGroups > 2)
                List_Remove(obj->groups[obj->numGroups - 1], obj);
            List_Insert(g_FadingList, obj);
        } else if (!d->noShield) {
            AiDroideka_CallOthers(d, RE_AT(hit + 4, u32));
            AiDroideka_SetState(d, DROID_ATTACK);
        }
        break;
    }
    case 7: {
        // A level script's order.
        if (d->state == DROID_GONE || d->state == DROID_DEAD)
            break;
        const u8* order = data;
        if (order[0] == 0) {
            if (order[1] == 0)
                AiDroideka_SetState(d, DROID_ROLL);
            else if (order[1] == 1)
                AiDroideka_SetState(d, DROID_WALK);
            else if (order[1] == 2)
                AiDroideka_SetState(d, DROID_ATTACK);
        } else if (order[0] == 2) {
            const u8* arg = (const u8*)(uintptr_t)RE_AT(order + 4, u32);
            if (arg[0] == 0x1f) {
                d->shots = RE_AT(arg + 4, s16);
                d->noShield = 1;
                AiDroideka_SetState(d, DROID_ATTACK);
            }
        }
        break;
    }
    case MSG_DROIDEKA_CALL:
        if (d->state == DROID_GONE || d->state == DROID_DEAD)
            break;
        AiDroideka_SetState(d, DROID_ATTACK);
        d->fireDelay = (f32)Random(1.0f / 65536.0f);
        break;
    }
    return 1;
}
RE_HOOK(0x004663E0, AiDroideka_Handler);

void __fastcall AiDroideka_DamageEffect(GameObj* obj, const u8* hit)
{
    (void)obj;
    Sfx_DamageEffect(hit, 0);
}
RE_HOOK(0x00466CF0, AiDroideka_DamageEffect);

// The droidekas within 10 of one that is hit attack too.
void __fastcall AiDroideka_CallOthers(AiDroideka* d, u32 sourceId)
{
    ObjId near[16];
    u32 msg[2] = { sourceId, 0 };
    s32 n = Ai_FindSameNear(near, 16, Obj_Get(d->ai->objId), 10.0f, g_ObjLists[1]);
    for (s32 i = n - 1; i >= 0; i--) {
        msg[1] = (u32)i;
        msg_SendToList(near[i], MSG_DROIDEKA_CALL, msg);
    }
}
RE_HOOK(0x00466D10, AiDroideka_CallOthers);

void __fastcall AiDroideka_SetState(AiDroideka* d, u8 state)
{
    ObjBody* body = &d->ai->body;
    const u8 old = d->state;
    if (state == old)
        return;
    switch (state) {
    case DROID_ROLL:
        d->prevState = old;
        d->state = DROID_ROLL;
        d->posed = 0;
        d->wait = (f32)((long double)(s16)Random_Next() * 0.000152587890625f + 4.0f);
        AiMove_SetMode(d->ai, 0);
        if (d->prevState == DROID_WALK) {
            Play(d, 3, 0, 24.0f, 0.0f);
            Sfx_PlayAt(&body->frame.pos, 0x23);
            d->moving = 0;
            d->wait = (f32)((long double)d->wait + 2.0f);
        } else {
            Play(d, ANIM_WHEEL, 0, 0.0f, 0.0f);
            d->moving = 0;
        }
        break;
    case DROID_WALK:
        if (old == DROID_CHANGE || old == DROID_LOWER) {
            d->state = DROID_WALK;
            AiMove_SetMode(d->ai, 1);
            Play(d, 2, 1, 24.0f, 0.0f);
            d->moving = 1;
        } else {
            d->nextState = DROID_WALK;
            d->prevState = old;
            d->state = DROID_CHANGE;
            Play(d, 1, 0, 35.0f, 0.0f);
        }
        break;
    case DROID_ATTACK:
        if (old == DROID_ATTACK || old == DROID_LOWER)
            break;
        d->prevState = old;
        d->state = DROID_ATTACK;
        Ai_SelectTarget(d->ai, 5, 0, 20.0f);
        d->dir = body->frame.fwd;
        {
            const long double turn = Ai_GetTargetAngle(d->ai) + 10.0f;
            d->turnLeft = 1.0f;
            d->turnRest = 0.0f;
            d->turn = (f32)turn;
        }
        AiMove_SetMode(d->ai, 0);
        if (d->prevState == DROID_WALK || d->prevState == DROID_CHANGE) {
            d->turnRate = (f32)(48.0f / (long double)Anim_SpanLength((const u32*)&d->anim, 3));
            Play(d, 3, 0, 48.0f, 0.0f);
            Sfx_PlayAt(&body->frame.pos, 0x23);
            d->unfolding = 1;
        } else {
            d->turnRate = (f32)(24.0f / (long double)Anim_SpanLength((const u32*)&d->anim, 4));
            Play(d, 4, 0, 24.0f, 0.0f);
            d->unfolding = 0;
        }
        {
            const s16 r = (s16)Random_Next();
            d->spread = 0.75f;
            d->shot = 0;
            d->moving = 0;
            d->fireDelay = (f32)((long double)r * 0.000030517578125f);
        }
        break;
    case DROID_LOWER:
        d->state = DROID_LOWER;
        d->nextState = d->prevState;
        d->turnLeft = 1.0f;
        if (d->prevState == DROID_WALK) {
            d->turnRate = (f32)(35.0f / (long double)Anim_SpanLength((const u32*)&d->anim, 1));
            Play(d, 1, 0, 35.0f, 0.0f);
        } else {
            d->turnRate = (f32)(24.0f / (long double)Anim_SpanLength((const u32*)&d->anim, 6));
            Play(d, 6, 0, 24.0f, 0.0f);
        }
        if (d->shieldUp == 1) {
            Dsphere_SetFlag10(d->shield);
            d->shieldUp = 0;
        }
        break;
    case DROID_DEAD: {
        d->state = DROID_DEAD;
        HalVec3* vel = &body->vel;
        vel->x = (f32)((long double)vel->x * 0.1f);
        vel->y = (f32)((long double)vel->y * 0.1f);
        vel->z = (f32)((long double)vel->z * 0.1f);
        vel->y = -10.0f;
        const f32* sphere = Model_GetBoundingSphere(d->inst);
        const HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
        const f32 radius = sphere[3];
        AiDroideka_Blast(Obj_Get(d->ai->objId), &centre, radius);
        Sfx_PlayAt(&centre, 0x20);
        d->ai->flags &= ~(u32)AIF_UNK_8;
        d->moving = 0;
        break;
    }
    case DROID_GONE:
        d->state = DROID_GONE;
        break;
    default:
        d->state = DROID_NONE;
        break;
    }
}
RE_HOOK(0x00466DA0, AiDroideka_SetState);

void __fastcall AiDroideka_Blast(GameObj* obj, const HalVec3* pos, f32 radius)
{
    HalVec3 up;
    Sfx_RandomUnitVector(&up);
    Sfx_SpawnExplosionFlash(0x8003, pos, &up, NULL, (f32)((long double)radius * 1.2),
                            (f32)((long double)radius + radius), 1.0f, 0.8f);
    Sfx_SpawnExplosionCluster(pos, 6, (f32)((long double)radius * 0.4f), 10, (f32)((long double)radius * 0.04f),
                              (f32)((long double)radius * 0.06f));
    Sfx_SpawnBurstSphere(pos, NULL, 2.0f, (f32)((long double)radius * 14.0f), 1.0f, 2.0f,
                         ((const ModelInst*)obj->inst)->unk_0e, -1.0f);
}
RE_HOOK(0x004672E0, AiDroideka_Blast);

// Turns the direction it had by `deg` about the vertical.
static void Turn(AiDroideka* d, f32 deg)
{
    HalMatrix m;
    hal_MtxSetRotY(&m, deg);
    hal_MtxTransformPoint(&m, &d->dir, &d->ai->body.frame.fwd);
}

// Returns 0 when the object is to be removed.
u8 __fastcall AiDroideka_Update(AiDroideka* d, const f32* dt)
{
    ObjBody* body = &d->ai->body;
    switch (d->state) {
    case DROID_ROLL:
        if (d->posed) {
            if (d->anim.flags & ANIM_ENDED) {
                d->posed = 0;
                d->wait = (f32)((long double)(s16)Random_Next() * 0.000091552734375f + 5.0f);
                Play(d, ANIM_WHEEL, 0, 0.0f, 0.0f);
            } else if (d->drawn) {
                g_DroidekaFired++;
            }
        } else {
            const long double wait = (long double)d->wait - *dt;
            d->wait = (f32)wait;
            if (!(wait > 0.0f)) {
                // one droideka at a time stands as it starts
                if (g_DroidekaFiredLast > 0) {
                    d->wait = (f32)((long double)(s16)Random_Next() * 0.000152587890625f + 2.0f);
                } else {
                    Play(d, ANIM_WHEEL, 0, 24.0f, 0.0f);
                    d->posed = 1;
                }
            }
        }
        break;
    case DROID_ATTACK:
        if (d->unfolding && (d->anim.flags & ANIM_ENDED))
            d->unfolding = 0;
        if (!d->shieldUp && !d->unfolding) {
            Dsphere_SetFlag8(d->shield);
            d->shieldUp = 1;
            Sfx_PlayAt(&body->frame.pos, 0x22);
        }
        if (!Ai_HasTarget(d->ai)) {
            Ai_SelectTarget(d->ai, 5, 0, *dt);
            break;
        }
        if (d->turnLeft > 0.0f) {
            const long double left = (long double)d->turnLeft - (long double)d->turnRate * *dt;
            d->turnLeft = (f32)left;
            if (!(left > 0.0f)) {
                if (d->turnRest != 0.0f) {
                    d->turn = (f32)((long double)d->turnRest + d->turn);
                    d->turnRest = 0.0f;
                }
                if (d->anim.span != 4)
                    Play(d, 4, 0, 24.0f, 0.5f);
                d->turnLeft = 0.0f;
            }
            long double angle;
            if (d->turnRest == 0.0f)
                angle = (long double)d->turn - (long double)d->turnLeft * d->turn;
            else
                angle = (long double)d->turnRest - (long double)d->turnLeft * d->turnRest + d->turn;
            Turn(d, (f32)angle);
        } else if (d->fireDelay < 0.0f) {
            if (!(d->anim.flags & ANIM_MARKED))
                break;
            ObjFrame muzzle;
            s32 group = d->group[g_DroidekaGuns[d->shot]];
            Model_GetLocatorFrameEx(d->inst, NULL, 0, &group, &muzzle, NULL, 0);
            Ai_AimAtTarget(d->ai, &muzzle, -15.0f, d->spread, 0.0f);
            Dsphere_SetValue(d->shield, Handler_Bits(2.0f));
            const HalVec3 size = { 0.15f, 0.15f, 15.0f };
            Weapon_Fire(((d->ai->flags & 0x20) | 0x40) >> 5, d->ai->objId, &muzzle, &size, 0, 80.0f, 1.0f);
            d->shots--;
            Sfx_PlayAt(&muzzle.pos, 0x21);
            if (++d->shot >= 4) {
                d->anim.flags &= ~2u;       // the firing animation stops looping
                d->fireDelay = (f32)((long double)(s16)Random_Next() * 0.000030517578125f + 1.5f);
                if (d->shots <= 0) {
                    d->noShield = 1;
                    AiDroideka_SetState(d, DROID_LOWER);
                    break;
                }
            }
            const long double spread = (long double)d->spread - 0.25f;
            d->spread = (f32)spread;
            if (spread < 0.1f)
                d->spread = 0.1f;
        } else {
            if (!(g_Unk_543100 > 1.0f))
                break;
            const long double delay = (long double)d->fireDelay - *dt;
            d->fireDelay = (f32)delay;
            if (delay > 0.0f)
                break;
            ObjFrame muzzle;
            s32 group = d->group[0];
            Model_GetLocatorFrameEx(d->inst, NULL, 0, &group, &muzzle, NULL, 0);
            const s32 aim = Ai_AimAtTarget(d->ai, &muzzle, 15.0f, d->spread, 0.0f);
            if (aim == 0) {
                AiDroideka_SetState(d, DROID_LOWER);
            } else if (aim == 1) {
                const ObjFrame* target = Ai_GetTargetFrame(d->ai, NULL);
                if (target != NULL) {
                    HalVec3 to = Ai_Delta(&target->pos, &body->frame.pos);
                    const long double dist = hal_VecLength(&to);
                    if (dist > 50.0f) {
                        d->fireDelay = 2.0f;
                        break;
                    }
                    d->aimAnim = !(dist < 15.0f);
                } else {
                    d->aimAnim = 0;
                }
                Play(d, 5, 1, 24.0f, 0.0f);
                d->shot = 0;
            } else if (aim == 3) {
                d->turnRest = (f32)Ai_GetTargetAngle(d->ai);
                d->turnLeft = 1.0f;
                d->turnRate = 2.0f;
                d->fireDelay = 0.0f;
            } else {
                d->fireDelay = (f32)((long double)(s16)Random_Next() * 0.000030517578125f + 1.0f);
            }
        }
        break;
    case DROID_LOWER: {
        const long double left = (long double)d->turnLeft - (long double)d->turnRate * *dt;
        d->turnLeft = (f32)left;
        if (!(left > 0.0f))
            d->turnLeft = 0.0f;
        Turn(d, (f32)((long double)d->turn * d->turnLeft));
        if (d->turnLeft > 0.0f)
            break;
    }
        // fall through
    case DROID_CHANGE:
        if (d->anim.flags & ANIM_ENDED)
            AiDroideka_SetState(d, d->nextState);
        break;
    case DROID_DEAD:
        return 0;
    }
    return 1;
}
RE_HOOK(0x004673D0, AiDroideka_Update);

// The rolling, near the eye.
void __fastcall AiDroideka_Sound(AiDroideka* d, const ObjBody* body, const FxUpdate* u)
{
    if (!d->moving) {
        if (d->emitterOn) {
            sndRemoveEmitter(&d->em);
            d->emitterOn = 0;
        }
        return;
    }
    const long double dx = (long double)body->frame.pos.x - u->eye->x;
    const long double dy = (long double)body->frame.pos.y - u->eye->y;
    const long double sum = dx * dx + dy * dy;
    const long double dz = (long double)body->frame.pos.z - u->eye->z;
    const long double dist2 = dz * dz + sum;
    // Quirk: unlike the other enemies, the sound's distance is not taken in the sound's unit
    const long double range = g_MachineMoveSounds[ROLL_SOUND].maxDistance;
    const long double r2 = range * range;
    if (d->emitterOn) {
        if (dist2 > r2 + 50.0f) {
            d->emitterOn = 0;
            sndRemoveEmitter(&d->em);
            return;
        }
        Sfx_MoveEmitter(&d->em, &body->frame.pos, &body->vel, ROLL_SOUND);
    } else if (!(dist2 >= r2)) {
        d->emitterOn = 1;
        Sfx_AddEmitter(&d->em, &body->frame.pos, &body->vel, ROLL_SOUND);
    }
}
RE_HOOK(0x00467BA0, AiDroideka_Sound);
