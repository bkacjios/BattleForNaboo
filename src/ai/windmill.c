// The windmills.
#include "ai/windmill.h"
#include "ai/handler_local.h"
#include "ai/static_actor.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/sfx.h"
#include "main/sfx_bursts.h"
#include "sound/sound.h"
#include "weapons/shot.h"

#define g_FrameCount            RE_GLOBAL(0x00542D28, u32)
#define g_LevelCounters         RE_ARRAY(0x00542D54, s32)           // [0x80]
#define g_WindmillAngle         RE_ARRAY(0x00549D84, f32)           // [4] degrees
#define g_WindmillFrame         RE_ARRAY(0x00549D94, u32)           // [4] the frame it was last turned
#define g_WindmillCounter       RE_ARRAY(0x00549DA4, u8)            // [4] the level counter that is its speed
#define g_WindmillCount         RE_GLOBAL(0x00549DA8, s32)

enum { WINDMILLS = 4, WINDMILL_SOUND = 0xb, WINDMILL_BROKEN = 0x2000 };   // the latter in the actor's flags

u32 __fastcall LevelWindmill_Handler(GameObj* obj, u16 msg, void* data)
{
    LevelWindmill* m = obj->mem;
    switch (msg) {
    case MSG_LOAD:
        Actor_LoadCraftModel("windmill");
        g_WindmillCount = 0;
        break;
    case MSG_CREATE: {
        LevelActor* actor = data;
        m->actor = actor;
        ModelInst* inst = Model_CreateInst("windmill", NULL);
        m->inst = inst;
        obj->inst = inst;
        obj->frame = &m->body.frame;
        inst->flags |= INSTF_FADE;
        if (m->actor->flags & WINDMILL_BROKEN)
            Model_ShowShadow(m->inst);
        else
            List_Insert(g_HitList[0], obj);
        List_Insert(g_FadingList, obj);
        StaticActor_Shade(m->actor, &m->actor->pos, 0xffff);
        Model_SetColor(m->inst, m->actor->colour);
        m->emitterOn = 0;
        const ModelDef* def = ((const ModelInst*)obj->inst)->def;
        long double scale = (long double)*(const f32*)&def->scale * m->actor->scale.x;
        m->scale = (f32)scale;
        m->radius = (f32)(scale * def->drawScale);
        ((ModelInst*)obj->inst)->lodDist = (f32*)m->actor->range;

        m->wheel = WINDMILLS;
        const u32 tag = actor->condition.flagRef;     // here of the counter that is the speed
        if (tag != 0 && (tag & 0xffff) != 0xffff && (tag & 0xffff0000) == 0x30000) {
            const u8 counter = tag & 0x7f;
            if (counter > 0) {
                s32 i;
                for (i = 0; i < WINDMILLS; i++) {
                    if (g_WindmillCounter[i] == counter)
                        break;
                    if (i >= g_WindmillCount) {
                        g_WindmillCount = g_WindmillCount + 1;
                        g_WindmillAngle[i] = 0.0f;
                        g_WindmillFrame[i] = 0;
                        g_WindmillCounter[i] = counter;
                        break;
                    }
                }
                m->wheel = i;
            }
        }
        Frame_SetRotation(&m->body.frame, actor->euler.x, actor->euler.y, actor->euler.z);
        m->body.frame.pos = actor->pos;
        m->body.vel.z = 0.0f;
        m->body.vel.y = 0.0f;
        m->body.vel.x = 0.0f;
        Frame_ToMatrix(&m->inst->nodes[0].draw.local, &m->body.frame, m->scale);
        break;
    }
    case MSG_DESTROY:
        if (m->emitterOn)
            sndRemoveEmitter(&m->em);
        Model_FreeInst(obj->inst);
        Spawn_AddToGrid(m->actor);
        break;
    case MSG_UPDATE: {
        const FxUpdate* u = data;
        const s32 i = m->wheel;
        if (i < WINDMILLS && g_WindmillFrame[i] != g_FrameCount) {
            g_WindmillFrame[i] = g_FrameCount;
            g_WindmillAngle[i] = (f32)((long double)g_LevelCounters[g_WindmillCounter[i] & 0x7f] * u->seconds
                                       + g_WindmillAngle[i]);
        }
        if (!(m->actor->flags & WINDMILL_BROKEN))
            LevelWindmill_Sound(m, (const ObjBody*)obj->frame, u);
        if (!Spawn_IsNear(&m->body.frame.pos))
            Obj_Delete(obj->id);
        break;
    }
    case MSG_DRAW:
        if (Model_Draw(data, obj->inst, NULL, m->radius, 3) && !(m->actor->flags & WINDMILL_BROKEN)
            && m->wheel < WINDMILLS) {
            // The sails: the first child of the first child.
            HalNode* sails = m->inst->nodes[0].node.children->children;
            hal_MtxSetRotY(&sails->data->local, g_WindmillAngle[m->wheel]);
        }
        break;
    case MSG_HIT: {
        const DamageMsg* damage = data;
        LevelWindmill_HitBurst(obj, damage->hit);
        m->actor->value -= damage->damage;
        if (m->actor->value > 0)
            break;
        if (m->emitterOn) {
            m->emitterOn = 0;
            sndRemoveEmitter(&m->em);
        }
        Model_ShowShadow(m->inst);
        m->actor->flags |= WINDMILL_BROKEN;
        const u32 source = damage->ownerId;
        u8 byPlayer = 0;
        if (source != 0xffff)
            for (s32 i = 0; i < 2; i++)
                if (source == g_PlayerObjIds[i]) {
                    byPlayer = 1;
                    break;
                }
        const u32 pieces = (Random_Next() & 3) + 2;
        LevelWindmill_Break(&m->actor->pos, m->inst, pieces, byPlayer);
        List_Remove(g_HitList[0], obj);
        break;
    }
    default:
        return 0;
    }
    return 1;
}
RE_HOOK(0x00467CB0, LevelWindmill_Handler);

// The pieces and smoke of a windmill that breaks. The last two arguments are not read.
void __fastcall LevelWindmill_Break(const HalVec3* pos, ModelInst* inst, u32 pieces, u32 byPlayer)
{
    (void)pieces;
    (void)byPlayer;
    const f32* sphere = Model_GetBoundingSphere(inst);
    HalVec3 centre = { sphere[0], sphere[1], sphere[2] };
    Sfx_SpawnExplosionCluster(&centre, 7, 5.0f, 0xe, 0.1f, 0.2f);
    Sfx_SpawnSmokeEmitter(pos, 0xffff, 3.5f, 4.2f, 2.0f, 3.0f);
    Sfx_SpawnDebrisCluster(pos, 6, 2.0f, 0xa, 10.0f, 5.0f, 2.0f, 1.0f, 5.0f, 2.0f, 20.0f, 8.0f, 0x14, 0x32,
                           inst->room);
}
RE_HOOK(0x00468110, LevelWindmill_Break);

// The burst where a shot hit.
void __fastcall LevelWindmill_HitBurst(GameObj* obj, const CollideHit* hit)
{
    if (hit == NULL)
        return;
    Sfx_SpawnBurstSphere(&hit->pos, NULL, 0.8f, 1.0f, 2.0f, 0.5f,
                         ((const ModelInst*)obj->inst)->room, 25.0f);
}
RE_HOOK(0x004681F0, LevelWindmill_HitBurst);

// The creak of the sails near the eye. Its range is not scaled by the unit of distance.
void __fastcall LevelWindmill_Sound(LevelWindmill* m, const ObjBody* body, const FxUpdate* u)
{
    long double dx = (long double)body->frame.pos.x - u->eye->x;
    long double dy = (long double)body->frame.pos.y - u->eye->y;
    long double sum = dx * dx + dy * dy;
    long double dz = (long double)body->frame.pos.z - u->eye->z;
    long double dist2 = dz * dz + sum;
    long double range = g_MachineMoveSounds[WINDMILL_SOUND].maxDistance;
    long double r2 = range * range;
    if (m->emitterOn) {
        if (dist2 > r2 + 50.0f) {
            m->emitterOn = 0;
            sndRemoveEmitter(&m->em);
            return;
        }
        Sfx_MoveEmitter(&m->em, &body->frame.pos, &body->vel, WINDMILL_SOUND);
    } else if (!(dist2 >= r2)) {
        m->emitterOn = 1;
        Sfx_AddEmitter(&m->em, &body->frame.pos, &body->vel, WINDMILL_SOUND);
    }
}
RE_HOOK(0x00468240, LevelWindmill_Sound);
