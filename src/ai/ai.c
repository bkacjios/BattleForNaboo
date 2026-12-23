// AI record helpers: queued scripts, health, view cones, target choice, guns and aiming.
#include <math.h>
#include "ai/ai_local.h"
#include "weapons/weapons.h"
#include "ai/ai_move.h"
#include "main/frame_step.h"

// Queues a script call for Ai_RunScripts. 0 when the queue is full.
u8 __fastcall Ai_QueueScript(const void* script, u8 flag, void* zone)
{
    if (g_AiScriptCount >= 0x20)
        return 0;
    AiScriptCall* c = &g_AiScripts[g_AiScriptCount];
    c->script = script;
    c->zone = zone;
    c->flag = flag != 0;
    g_AiScriptCount++;
    return 1;
}
RE_HOOK(0x00441760, Ai_QueueScript);

// Also runs the calls queued meanwhile. Quirk: the script gets the zone as its object too.
void __cdecl Ai_RunScripts(void)
{
    for (s32 i = 0; i < g_AiScriptCount; i++) {
        AiScriptCall* c = &g_AiScripts[i];
        Script_Run_43F420(c->script, c->flag, c->zone, c->zone);
    }
}
RE_HOOK(0x004417D0, Ai_RunScripts);

void __cdecl Ai_ClearScripts(void)
{
    g_AiScriptCount = 0;
}
RE_HOOK(0x00441820, Ai_ClearScripts);

// Adds the actor to out, or for a group actor (type 0x1a: ids at +0x64) its members, nested groups at most 5 deep.
// Returns the new count.
s32 __fastcall Ai_CollectGroup(LevelActor* P32* out, s32 max, LevelActor* actor, s32 count)
{
    if (actor->type != 0x1a) {
        out[count] = actor;
        return count + 1;
    }
    const u32* ids = (const u32*)((const u8*)actor + 0x64);
    for (s32 i = 0; i < 20; i++) {
        if (ids[i] == 0)
            continue;
        LevelActor* a = g_Level->byId[ids[i] - 1];
        if (a->type == 0x1a) {
            if (++g_AiGroupDepth < 5)
                count = Ai_CollectGroup(out, max, a, count);
            g_AiGroupDepth--;
        } else {
            out[count++] = a;
        }
        if (count >= max)
            break;
    }
    return count;
}
RE_HOOK(0x00441840, Ai_CollectGroup);

s32 __fastcall Ai_GetHealth(AiRec* ai)
{
    if (ai->flags & AIF_OWN_HEALTH)
        return ai->health;
    return ai->actor->value;
}
RE_HOOK(0x00441900, Ai_GetHealth);

s32 __fastcall Ai_SubHealth(AiRec* ai, s32 damage)
{
    if (ai->flags & AIF_OWN_HEALTH) {
        ai->health -= damage;
        return ai->health;
    }
    ai->actor->value -= damage;
    return ai->actor->value;
}
RE_HOOK(0x00441930, Ai_SubHealth);

s32 __fastcall Ai_GetDamageTaken(AiRec* ai)
{
    if (ai->flags & AIF_OWN_HEALTH)
        return Actor_GetValue(ai->actor) - ai->health;
    return Actor_GetValue(ai->actor) - ai->actor->value;
}
RE_HOOK(0x00441970, Ai_GetDamageTaken);

x87_ret __fastcall Ai_GetHealthPercent(AiRec* ai)
{
    f32 h = hal_Rounded((long double)((ai->flags & AIF_OWN_HEALTH) ? ai->health : ai->actor->value) * 100.0f);
    return (long double)h / (long double)Actor_GetValue(ai->actor);
}
RE_HOOK(0x004419B0, Ai_GetHealthPercent);

// A hit on the object. Returns 1 when it is destroyed.
u8 __fastcall Ai_Damage(AiRec* ai, const AiHitMsg* msg)
{
    if (Ai_SubHealth(ai, msg->damage) <= 0) {
        Ai_Destroyed(ai);
        if (msg->sourceId == g_PlayerObjIds[0] && Ai_GetMode(ai) == 1)
            *(u16*)&g_PlayerShots[2] += 1;
        return 1;
    }
    if ((ai->flags & AIF_UNK_10) && ai->alert != 0 && ai->moveMode == 1) {
        AiMove_Hit(ai, msg);
        return 0;
    }
    if (ai->alert == 2)
        ai->alert = 3;
    return 0;
}
RE_HOOK(0x00441A30, Ai_Damage);

// Is `to` within range (horizontally) and inside the view cone? Nearer than 1 counts when in front, nearer than
// 0.001 always.
u8 __fastcall Ai_InRange(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit)
{
    HalVec3 d = Ai_Delta(to, &from->pos);
    long double len = hal_VecLength(&d);
    long double d2 = (long double)d.z * d.z + (long double)d.x * d.x;
    f32 d2f = hal_Rounded(d2);
    if (!((long double)range * range >= d2))
        return 0;
    if (!(len >= 0.001f))
        return 1;
    f32 dot = hal_Rounded(hal_VecDot(&from->fwd, &d));
    f32 dlen = hal_Rounded(hal_VecLength(&d));
    long double c = (long double)dot / (hal_VecLength(&from->fwd) * (long double)dlen);
    if (!(d2f >= 1.0f) && c >= 0.0f)
        return 1;
    return c >= cosLimit;
}
RE_HOOK(0x00441AD0, Ai_InRange);

u8 __fastcall Ai_InRangeDist(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32* outDist)
{
    HalVec3 d = Ai_Delta(to, &from->pos);
    long double len = hal_VecLength(&d);
    f32 lenf = hal_Rounded(len);
    if (len > range || !(lenf >= 0.001f))
        return 0;
    f32 dot = hal_Rounded(hal_VecDot(&from->fwd, &d));
    long double c = (long double)dot / (hal_VecLength(&from->fwd) * (long double)lenf);
    if (!(c >= cosLimit))
        return 0;
    *outDist = lenf;
    return 1;
}
RE_HOOK(0x00441BF0, Ai_InRangeDist);

// The cosine of the angle between forward and d, as a float.
static f32 Ai_CosTo(const ObjFrame* from, const HalVec3* d)
{
    f32 dot = hal_Rounded(hal_VecDot(&from->fwd, d));
    f32 len = hal_Rounded(hal_VecLength(d));
    return hal_Rounded((long double)dot / (hal_VecLength(&from->fwd) * (long double)len));
}

// The turn axis forward x d, normalized unless it is zero.
static void Ai_TurnAxis(const ObjFrame* from, const HalVec3* d, HalVec3* out)
{
    HalVec3 axis;
    hal_VecCross(&axis, &from->fwd, d);
    if (hal_VecLength(&axis) != 0.0f)
        hal_VecNormalize(&axis);
    *out = axis;
}

u8 __fastcall Ai_InViewCone(const ObjFrame* from, const HalVec3* to, f32 range, f32 cosLimit, f32 unused,
                            HalVec3* outAxis)
{
    (void)unused;
    HalVec3 d = Ai_Delta(to, &from->pos);
    if (!((long double)range * range >= (long double)d.z * d.z + (long double)d.x * d.x))
        return 0;
    hal_VecNormalize(&d);
    f32 c = Ai_CosTo(from, &d);
    if (!(c >= cosLimit))
        return 0;
    (void)Math_Acos(c);   // computed and dropped
    Ai_TurnAxis(from, &d, outAxis);
    return 1;
}
RE_HOOK(0x00441CC0, Ai_InViewCone);

// Degrees between forward and the target; *outAxis = the turn axis.
x87_ret __fastcall Ai_AngleTo(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis)
{
    HalVec3 d = Ai_Delta(to, &from->pos);
    f32 angle = hal_Rounded((long double)Math_Acos(Ai_CosTo(from, &d)) * 57.29578f);
    Ai_TurnAxis(from, &d, outAxis);
    return angle;
}
RE_HOOK(0x00441E00, Ai_AngleTo);

x87_ret __fastcall Ai_AngleToDist(const ObjFrame* from, const HalVec3* to, HalVec3* outAxis, f32* outDist)
{
    HalVec3 d = Ai_Delta(to, &from->pos);
    *outDist = hal_Rounded(hal_VecLength(&d));
    f32 angle = hal_Rounded((long double)Math_Acos(Ai_CosTo(from, &d)) * 57.29578f);
    Ai_TurnAxis(from, &d, outAxis);
    return angle;
}
RE_HOOK(0x00441EF0, Ai_AngleToDist);

// The other objects of the list with the same handler as obj, at most max, within radius on the ground plane.
s32 __fastcall Ai_FindSameNear(ObjId* out, s32 max, GameObj* obj, f32 radius, ObjId list)
{
    const HalVec3* pos = (const HalVec3*)obj->frame;
    if (pos == NULL)
        return 0;
    f32 x = pos->x, z = pos->z;
    f32 r2 = hal_Rounded((long double)radius * radius);
    u32 it;
    s32 n = 0;
    for (ObjId id = List_First(list, &it); id != NODE_NIL; id = List_Next(&it)) {
        GameObj* o = Obj_Get(id);
        if (o == NULL || o->handler != obj->handler || o == obj)
            continue;
        const HalVec3* p = (const HalVec3*)Obj_GetFrame(id);
        if (p == NULL)
            continue;
        long double dx = (long double)x - p->x;
        long double dz = (long double)z - p->z;
        if (!(r2 >= dz * dz + dx * dx))
            continue;
        out[n++] = id;
        if (n >= max)
            break;
    }
    return n;
}
RE_HOOK(0x00442000, Ai_FindSameNear);

void __fastcall Ai_SetMode(AiRec* ai, s32 mode)
{
    if (mode > 3)
        mode = 3;
    ai->mode = (u16)mode;
    Obj_SetAiMode(Obj_Get(ai->objId), mode);
}
RE_HOOK(0x00442110, Ai_SetMode);

// Flag bits 9 and 10 hold 3 - mode.
void __fastcall Obj_SetAiMode(GameObj* obj, s32 mode)
{
    if (mode > 3)
        mode = 3;
    obj->flags = (u16)((obj->flags & 0xf9ff) | (0x600 - ((u32)mode << 9)));
}
RE_HOOK(0x00442160, Obj_SetAiMode);

s32 __fastcall Ai_GetMode(AiRec* ai)
{
    return (s16)ai->mode;
}
RE_HOOK(0x004421A0, Ai_GetMode);

// The two view cones (degrees) and ranges; the first choice comes after a random delay of up to 1 s.
void __fastcall Ai_InitTargeting(AiRec* ai, f32 coneDeg, f32 range, f32 coneDeg2, f32 range2)
{
    ai->target.cosLimit = hal_Rounded(Ai_Fcos((long double)coneDeg * 0.017453292f));
    ai->target.range = range;
    ai->target.range2 = range2;
    ai->target.cosLimit2 = hal_Rounded(Ai_Fcos((long double)coneDeg2 * 0.017453292f));
    s32 r = (s16)Random_Next() % 30;
    ai->target.enabled = 1;
    ai->target.idleOnly = 0;
    ai->target.playerLock = 0;
    ai->target.timer = hal_Rounded((long double)r * 0.033333335f);
}
RE_HOOK(0x004421C0, Ai_InitTargeting);

// The level actor's weapon block (Actor_GetBlock482440).
typedef struct AiWeaponDef {
    u32 targetId;               // +00 fixed target actor
    f32 coneDeg;                // +04 as in Ai_InitTargeting
    f32 range;                  // +08
    f32 coneDeg2;               // +0c
    f32 range2;                 // +10
    f32 period;                 // +14 as in AiGun_Setup
    s32 shots;                  // +18
    f32 variance;               // +1c
    u32 unk_20;
    f32 pause;                  // +24
} AiWeaponDef;

void __fastcall Ai_InitFromActor(AiRec* ai, AiGunCallback callback, s32 which, f32 a, f32 b, f32 cone)
{
    const AiWeaponDef* def = (const AiWeaponDef*)Actor_GetBlock482440(ai->actor);
    if (def == NULL || def->shots <= 0)
        return;
    Ai_InitTargeting(ai, def->coneDeg, def->range, def->coneDeg2, def->range2);
    if (def->targetId != 0 && (def->targetId & 0xffff) != 0xffff)
        ai->target.actorId = (u16)def->targetId;
    AiGun_Setup(&ai->guns[which == 0 ? 0 : 1], callback, def->period, def->pause, (f32)def->shots, def->variance, a,
                b, cone);
}
RE_HOOK(0x00442260, Ai_InitFromActor);

// Drops the target; a negative id stops the choice, else the actor becomes the fixed target.
void __fastcall Ai_SetFixedTarget(AiRec* ai, s32 actorId, s32 which)
{
    Ai_ClearTarget(ai);
    if (actorId < 0)
        ai->target.enabled = 0;
    else if (which == 0)
        ai->target.actorId = (u16)actorId;
    else
        ai->target.unk_16 = (u16)actorId;
}
RE_HOOK(0x00442330, Ai_SetFixedTarget);

// Once a second picks the target: the fixed actor if there is one, else the nearest object of the lists of class
// cls inside the first cone, then of cls2. Mode 1 objects may pick the player instead.
//   class: 0 none, 1 player list, 2-4 one list by mode, 5 four lists by mode, 6 one list by mode,
//   7-10 = 1-4 for targets of AI mode 0 only, without the player roll.
// Quirk: always returns 0 (AiTarget_Set does).
u8 __fastcall Ai_SelectTarget(AiRec* ai, s32 cls, s32 cls2, f32 dt)
{
    AiTarget* t = &ai->target;
    if (t->enabled == 0 || ai->alert < 3)
        return 0;
    t->timer = hal_Rounded((long double)t->timer - dt);
    if (t->timer > 0.0f)
        return 0;
    t->timer = 1.0f;

    u8 lists[4] = {0};
    u8 noPlayerRoll, idleOnly;
    u32 best;
    f32 bestDist;
    for (;;) {
        s32 count = 1;
        noPlayerRoll = 0;
        idleOnly = 0;
        switch ((u32)cls) {
        case 0:
            AiTarget_Clear(t);
            return 0;
        case 7:
            idleOnly = 1;
            // fall through
        case 1:
            lists[0] = 0;
            noPlayerRoll = 1;
            break;
        case 8:
            noPlayerRoll = 1;
            idleOnly = 1;
            // fall through
        case 2:
            lists[0] = ai->mode == 1 ? 6 : 3;
            break;
        case 9:
            noPlayerRoll = 1;
            idleOnly = 1;
            // fall through
        case 3:
            lists[0] = ai->mode == 1 ? 4 : 1;
            break;
        case 10:
            noPlayerRoll = 1;
            idleOnly = 1;
            // fall through
        case 4:
            lists[0] = ai->mode == 1 ? 5 : 2;
            break;
        case 6:
            lists[0] = ai->mode != 1 ? 16 : 15;
            break;
        case 5:
            if (ai->mode == 1) {
                lists[0] = 15; lists[1] = 4; lists[2] = 6; lists[3] = 5;
                count = 4;
            } else if (ai->mode == 0) {
                lists[0] = 16; lists[1] = 1; lists[2] = 3; lists[3] = 2;
                count = 4;
            } else {
                count = 0;
            }
            break;
        default:
#ifdef RE_FIXES
            count = 0;
            break;
#else
            break;   // Quirk: the lists of the pass before, or none set
#endif
        }

        best = NODE_NIL;
        bestDist = 0.0f;
        if (t->actorId != 0 && t->actorId != 0xffff) {
            best = Ai_PickFromGroup(ai, t->actorId);
        } else {
            for (s32 i = 0; i < count; i++) {
                u32 it;
                for (ObjId id = List_First(g_ObjLists[lists[i]], &it); id != NODE_NIL; id = List_Next(&it)) {
                    if (idleOnly && Obj_GetAiMode(id) != 0)
                        continue;
                    if (Obj_Get(id)->flags & 0x40)
                        continue;
                    f32 dist;
                    const HalVec3* pos = (const HalVec3*)Obj_GetFrame(id);
                    if (Ai_InRangeDist(Obj_GetFrame(ai->objId), pos, t->range, t->cosLimit, &dist) == 1 &&
                        (best == NODE_NIL || !(dist >= bestDist))) {
                        bestDist = dist;
                        best = id;
                    }
                }
            }
        }
        if (best != NODE_NIL || cls2 == 0)
            break;
        cls = cls2;
        cls2 = 0;
    }

    if (!noPlayerRoll && ai->mode == 1) {
        bool roll = best == NODE_NIL;
        if (!roll)
            roll = (s16)Random_Next() % 100 < g_AiPlayerPickChance[g_AiSkill];
        bool playerFirst = false;
        f32 range, cosLimit;
        if ((s16)Random_Next() % 100 < g_AiPlayerFirstChance[g_AiSkill]) {
            playerFirst = true;
            range = t->range2;
            cosLimit = t->cosLimit2;
            roll = true;
        } else {
            range = t->range;
            cosLimit = t->cosLimit;
        }
        if (roll) {
            u32 it;
            for (ObjId id = List_First(g_ObjLists[0], &it); id != NODE_NIL; id = List_Next(&it)) {
                if (Obj_Get(id)->flags & 0x40)
                    break;
                f32 dist;
                const HalVec3* pos = (const HalVec3*)Obj_GetFrame(id);
                if (Ai_InRangeDist(Obj_GetFrame(ai->objId), pos, range, cosLimit, &dist) != 1)
                    continue;
                if (playerFirst)
                    playerFirst = false;
                else if (best != NODE_NIL && dist >= bestDist)
                    continue;
                bestDist = dist;
                best = id;
                idleOnly = 1;
            }
        }
    }

    if (best == g_PlayerObjIds[0] || t->playerLock == 1) {
        t->timer = 5.0f;
        t->playerLock = t->playerLock == 0;
    }
    t->idleOnly = idleOnly;
    AiTarget_Clear(t);
    if (best == NODE_NIL)
        return 0;
    return AiTarget_Set(t, best);
}
RE_HOOK(0x00442380, Ai_SelectTarget);

void __fastcall AiTarget_Clear(AiTarget* t)
{
    if (t->active == 1 && t->id != NODE_NIL) {
        t->id = NODE_NIL;
        t->active = 0;
    }
}
RE_HOOK(0x00442940, AiTarget_Clear);

// Returns 0 in every case.
u8 __fastcall AiTarget_Set(AiTarget* t, u32 id)
{
    if (id != NODE_NIL) {
        t->id = id;
        t->active = 1;
    }
    return 0;
}
RE_HOOK(0x00442970, AiTarget_Set);

// The nearest member of the fixed target actor (or group) inside the first cone.
u32 __fastcall Ai_PickFromGroup(AiRec* ai, u32 actorId)
{
    LevelActor* P32 members[20];
    s32 n = Ai_CollectGroup(members, 20, g_Level->byId[(s32)(actorId - 1)], 0);
    if (n <= 0)
        return NODE_NIL;
    u32 best = NODE_NIL;
    f32 bestDist = 0.0f;
    for (s32 i = n - 1; i >= 0; i--) {
        LevelActor* a = members[i];
        u32 id = a->objId;
        if (id == NODE_NIL)
            continue;
        const HalVec3* pos;
        if (id & 0x80000000) {
            if (a->value <= 0)
                continue;
            pos = (const HalVec3*)StaticActor_GetRecord(id);
            if (pos == NULL)
                continue;
        } else {
            pos = (const HalVec3*)Obj_GetFrame(id);
            if (pos == NULL || (Obj_Get(id)->flags & 0x40))
                continue;
        }
        f32 dist;
        if (Ai_InRangeDist(&ai->body.frame, pos, ai->target.range, ai->target.cosLimit, &dist) &&
            (best == NODE_NIL || !(dist >= bestDist))) {
            bestDist = dist;
            best = id;
        }
    }
    return best;
}
RE_HOOK(0x004429A0, Ai_PickFromGroup);

// A dead target is dropped.
u8 __fastcall Ai_HasTarget(AiRec* ai)
{
    AiTarget* t = &ai->target;
    if (t->enabled == 0 || t->active == 0 || t->id == NODE_NIL)
        return 0;
    if (t->id & 0x80000000) {
        const LevelActor* a = StaticActor_Get(t->id);
        if (a == NULL || a->value <= 0) {
            AiTarget_Clear(t);
            return 0;
        }
    } else {
        const GameObj* obj = Obj_Get(t->id);
        if (obj == NULL || (obj->flags & 0x40)) {
            AiTarget_Clear(t);
            return 0;
        }
    }
    return 1;
}
RE_HOOK(0x00442B60, Ai_HasTarget);

static const HalVec3* Ai_TargetPos(u32 id)
{
    if (id & 0x80000000)
        return (const HalVec3*)StaticActor_GetRecord(id);
    return (const HalVec3*)Obj_GetFrame(id);
}

u8 __fastcall Ai_TargetInRange2(AiRec* ai, const ObjFrame* frame)
{
    if (frame == NULL)
        frame = &ai->body.frame;
    if (!Ai_HasTarget(ai) || ai->alert < 3)
        return 0;
    return Ai_InRange(frame, Ai_TargetPos(ai->target.id), ai->target.range2, ai->target.cosLimit2);
}
RE_HOOK(0x00442BE0, Ai_TargetInRange2);

u8 __fastcall Ai_TargetInRange(AiRec* ai, const ObjFrame* frame)
{
    if (frame == NULL)
        frame = &ai->body.frame;
    if (!Ai_HasTarget(ai))
        return 0;
    return Ai_InRange(frame, Ai_TargetPos(ai->target.id), ai->target.range, ai->target.cosLimit);
}
RE_HOOK(0x00442C60, Ai_TargetInRange);

// Frame of the target: with out, a copy whose position is the model's centre. A static actor has a frame only as a
// copy (out, or a shared one).
ObjFrame* __fastcall Ai_GetTargetFrame(AiRec* ai, ObjBody* out)
{
    u32 id = ai->target.id;
    if (id == NODE_NIL)
        return NULL;
    if (id & 0x80000000) {
        const LevelActor* a = StaticActor_Get(id);
        if (a == NULL)
            return NULL;
        if (out == NULL)
            out = &g_AiStaticBody;
        Frame_SetRotation(&out->frame, a->euler.x, a->euler.y, a->euler.z);
        out->frame.pos = *(const HalVec3*)StaticActor_GetRecord(ai->target.id);
        out->vel.z = 0.0f;
        out->vel.y = 0.0f;
        out->vel.x = 0.0f;
        return &out->frame;
    }
    GameObj* obj = Obj_Get(id);
    if (obj == NULL)
        return NULL;
    if (out == NULL || obj->inst == NULL)
        return obj->frame;
    hal_MemCopy(out, obj->frame, sizeof(ObjBody));
    out->frame.pos = *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)obj->inst);
    return &out->frame;
}
RE_HOOK(0x00442CE0, Ai_GetTargetFrame);

u32 __fastcall Ai_GetTargetId(AiRec* ai)
{
    return ai->target.id;
}
RE_HOOK(0x00442E50, Ai_GetTargetId);

void __fastcall Ai_ClearTarget(AiRec* ai)
{
    AiTarget_Clear(&ai->target);
}
RE_HOOK(0x00442E70, Ai_ClearTarget);

void __fastcall Obj_SetFlag40(GameObj* obj)
{
    obj->flags |= 0x40;
}
RE_HOOK(0x00442E90, Obj_SetFlag40);

void __fastcall Obj_ClearFlag40(GameObj* obj)
{
    obj->flags &= 0xffbf;
}
RE_HOOK(0x00442EB0, Obj_ClearFlag40);

void __fastcall AiGun_Setup(AiGun* gun, AiGunCallback callback, f32 period, f32 pause, f32 shots, f32 variance,
                            f32 a, f32 b, f32 cone)
{
    gun->period = period;
    gun->pause = pause;
    gun->shots = (s16)(s32)shots;
    if (gun->shots == 0)
        gun->shots = 1;
    gun->callback = (void*)callback;
    gun->variance = variance;
    gun->timer = 0.0f;
    gun->armed = 1;
    gun->shot = 0;
    gun->delay = 0.0f;
    gun->burst = 0;
    gun->damageScale = 1.0f;
    gun->range = (s16)(s32)b;
    gun->unk_26 = (s16)(s32)a;
    if (cone > 45.0f)
        cone = 45.0f;
    gun->cone = (u8)(s32)((long double)cone * 2.8222222f);
    gun->blocked = 0;
    gun->fireRange = 0.0f;
}
RE_HOOK(0x00442ED0, AiGun_Setup);

void __fastcall Ai_SetupGun(AiRec* ai, AiGunCallback callback, f32 period, f32 pause, f32 shots, f32 variance,
                            s32 which, f32 a, f32 b, f32 cone)
{
    AiGun_Setup(&ai->guns[which == 0 ? 0 : 1], callback, period, pause, shots, variance, a, b, cone);
}
RE_HOOK(0x00442FB0, Ai_SetupGun);

// When the shot timer runs out the callback fires (burst 0); after `shots` shots the gun pauses or starts over.
// While a burst delay runs, its expiry calls the callback with the burst number.
void __fastcall AiGun_Update(AiRec* ai, AiGun* gun, f32 dt, u32 unused)
{
    (void)unused;
    if (gun->callback == NULL)
        return;
    gun->timer = hal_Rounded((long double)gun->timer - dt);
    if (gun->timer > 0.0f && !(gun->delay > 0.0f))
        return;

    if (gun->delay > 0.0f) {
        gun->delay = hal_Rounded((long double)gun->delay - dt);
        if (gun->delay > 0.0f || gun->armed == 0)
            return;
        gun->delay = 0.0f;
        gun->burst++;
        s32 burst = gun->burst;
        if (((AiGunCallback)gun->callback)(Obj_Get(ai->objId), burst) != 0)
            gun->callback = NULL;
        return;
    }

    if (gun->armed == 0) {
        gun->timer = 0.0f;
        gun->armed = 1;
        gun->shot = 0;
        gun->delay = 0.0f;
        gun->burst = 0;
        return;
    }
    gun->delay = 0.0f;
    gun->burst = 0;
    if (((AiGunCallback)gun->callback)(Obj_Get(ai->objId), 0) != 0)
        gun->callback = NULL;
    gun->shot++;
    if (gun->shot >= gun->shots) {
        if (gun->pause < 0.0f || gun->pause > 0.0f) {
            gun->armed = 0;
            gun->timer = gun->pause;
            return;
        }
        gun->shot = 0;
    }
    gun->timer = hal_Rounded((long double)gun->period / (long double)gun->shots);
    if (gun->variance < 0.0f || gun->variance > 0.0f) {
        long double r = ((long double)Random_Float() - 0.5f) * gun->variance;
        gun->timer = hal_Rounded(__builtin_fabsl(r + r) + gun->timer);
    }
#ifdef RE_ENHANCEMENTS
    gun->timer = Frame_WholeTime(gun->timer);
#endif
}
RE_HOOK(0x00443020, AiGun_Update);

void __fastcall Ai_UpdateGun(AiRec* ai, s32 which, f32 dt, u32 unused)
{
    AiGun_Update(ai, &ai->guns[which == 0 ? 0 : 1], dt, unused);
}
RE_HOOK(0x004431D0, Ai_UpdateGun);

// Quirk: the fifth argument is not used.
u32 __fastcall Ai_FireWeapon(AiRec* ai, u32 type, const ObjFrame* frame, const HalVec3* size, u32 unused, f32 speed)
{
    (void)unused;
    return Weapon_Fire(type, ai->objId, frame, size, 0, speed, 1.0f);
}
RE_HOOK(0x00443210, Ai_FireWeapon);

void __thiscall AiGun_SetDelay(AiGun* gun, f32 delay)
{
    if (gun->callback != NULL && gun->armed != 0)
#ifdef RE_ENHANCEMENTS
        gun->delay = Frame_WholeTime(delay);
#else
        gun->delay = delay;
#endif
}
RE_HOOK(0x00443250, AiGun_SetDelay);

void __fastcall Ai_SetGunDelay(AiRec* ai, s32 which, f32 delay)
{
    AiGun_SetDelay(&ai->guns[which == 0 ? 0 : 1], delay);
}
RE_HOOK(0x00443280, Ai_SetGunDelay);

x87_ret __fastcall Ai_GetDamageScale(AiRec* ai)
{
    return ai->guns[0].damageScale;
}
RE_HOOK(0x004432C0, Ai_GetDamageScale);

u8 __thiscall Ai_SetDamageScale(AiRec* ai, f32 scale)
{
    ai->guns[0].damageScale = scale;
    return 1;
}
RE_HOOK(0x004432E0, Ai_SetDamageScale);

// Turns the frame towards where the target will be, at most `rate` degrees. Turns under 0.1 degrees are skipped.
void __fastcall Ai_TurnToTarget(AiRec* ai, ObjFrame* frame, f32 shotSpeed, f32 rate)
{
    if (!Ai_HasTarget(ai))
        return;
    ObjBody buf;
    const ObjBody* target = (const ObjBody*)Ai_GetTargetFrame(ai, &buf);
    HalVec3 lead, axis;
    Ai_LeadTarget(frame, target, shotSpeed, &lead);
    axis = lead;
    f32 angle = hal_Rounded(Ai_AngleTo(frame, &lead, &axis));
    if (!(__builtin_fabsl((long double)angle) > (double)0.1f))
        return;
    if (angle > rate)
        angle = rate;
    else if (!(angle >= -rate))
        angle = hal_Rounded(-(long double)rate);
    HalQuat q;
    hal_QuatFromAxisAngle(&q, &axis, angle);
    hal_QuatRotateVector(&q, &frame->fwd, &frame->fwd);
    hal_QuatRotateVector(&q, &frame->up, &frame->up);
}
RE_HOOK(0x00443300, Ai_TurnToTarget);

// Random jitter of forward and up, of the cone of gun 0. With keep the last angles (of any object) are used again.
void __fastcall Ai_Wobble(AiRec* ai, ObjFrame* frame, u8 keep)
{
    s8 amount = (s8)ai->guns[0].cone;
    if (amount == 0)
        return;
    HalVec3 side;
    hal_VecCross(&side, &frame->up, &frame->fwd);
    if (!keep) {
        f32 amp = hal_Rounded((long double)amount * 0.35433072f);
        long double a = ((long double)Random_Float() - 0.5f) * amp;
        g_AiWobblePitch = hal_Rounded(a + a);
        a = ((long double)Random_Float() - 0.5f) * amp;
        g_AiWobbleRoll = hal_Rounded(a + a);
    }
    HalQuat qa, qb, q;
    hal_QuatFromUnitAxisAngle(&qa, &side, g_AiWobblePitch);
    hal_QuatFromUnitAxisAngle(&qb, &frame->up, g_AiWobbleRoll);
    hal_QuatMul(&qb, &qa, &q);
    hal_QuatRotateVector(&q, &frame->fwd, &frame->fwd);
    hal_QuatRotateVector(&q, &frame->up, &frame->up);
}
RE_HOOK(0x00443420, Ai_Wobble);

static u8 Ai_RayHits(ObjId id, AiRayQuery* q, ModelHit* hit)
{
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || obj->inst == NULL)
        return 0;
    return Model_RayTest((ModelInst*)obj->inst, &q->origin, &q->delta, hit, 1.0f) != 0;
}

// The objects of the list whose model the ray hits, at most 8. Quirk: the distances are those of the last shape hit,
// in the order of the list, and only then sorted.
s32 __fastcall Ai_CollectTargets(const ObjFrame* ray, ObjId list, AiRayQuery* q)
{
    ModelHit hit;
    q->done = 0;
    q->origin = ray->pos;
    q->hitT = 0.0f;
    q->count = 0;
    q->delta.x = hal_Rounded((long double)ray->fwd.x * q->range);
    q->delta.y = hal_Rounded((long double)ray->fwd.y * q->range);
    q->delta.z = hal_Rounded((long double)ray->fwd.z * q->range);
    ObjId id;
    for (id = List_First(list, &q->iter); id != NODE_NIL; id = List_Next(&q->iter)) {
        if (Ai_RayHits(id, q, &hit)) {
            q->hitT = hit.t;
            break;
        }
    }
    if (id == NODE_NIL)
        q->done = 1;

    while (q->count < AI_MAX_TARGETS && id != NODE_NIL) {
        q->dists[q->count] = q->hitT;
        q->ids[q->count] = id;
        q->count++;
        if (q->done != 0) {
            id = NODE_NIL;
            continue;
        }
        for (id = List_Next(&q->iter); id != NODE_NIL; id = List_Next(&q->iter)) {
            if (Ai_RayHits(id, q, &hit)) {
                q->hitT = hit.t;
                break;
            }
        }
        if (id == NODE_NIL)
            q->done = 1;
    }

    s32 n = q->count;
    if (n > 2) {
        Ai_SortTargets(q->dists, q->ids, 0, n - 1);
    } else if (n == 2 && q->dists[0] > q->dists[1]) {
        f32 d = q->dists[0];
        u32 i = q->ids[0];
        q->dists[0] = q->dists[1];
        q->dists[1] = d;
        q->ids[0] = q->ids[1];
        q->ids[1] = i;
    }
    return q->count;
}
RE_HOOK(0x00443530, Ai_CollectTargets);

static void Ai_Swap(f32* keys, u32* ids, s32 i, s32 j)
{
    f32 k = keys[i];
    keys[i] = keys[j];
    keys[j] = k;
    u32 id = ids[i];
    ids[i] = ids[j];
    ids[j] = id;
}

// Quicksort of keys[lo..hi] and ids with them, smallest first.
void __fastcall Ai_SortTargets(f32* keys, u32* ids, s32 lo, s32 hi)
{
    while (lo < hi) {
        Ai_Swap(keys, ids, lo, (lo + hi) / 2);
        s32 last = lo;
        for (s32 i = lo + 1; i <= hi; i++) {
            if (!(keys[i] >= keys[lo]))
                Ai_Swap(keys, ids, ++last, i);
        }
        Ai_Swap(keys, ids, lo, last);
        Ai_SortTargets(keys, ids, lo, last - 1);
        lo = last + 1;
    }
}
RE_HOOK(0x00443760, Ai_SortTargets);

// The objects of the lists inside the cone and the distance band, best first; at most 32.
s32 __fastcall Ai_FindBestTarget(AiConeQuery* q)
{
    f32 keys[32];
    s32 n = 0;
    f32 cosLimit = hal_Rounded(Ai_Fcos((long double)q->coneDeg * 0.017453292f));
    q->ids[0] = NODE_NIL;
    for (s32 i = 0; q->lists[i] != 0xff && n < 32; i++) {
        u32 it;
        for (ObjId id = List_First(g_ObjLists[q->lists[i]], &it); id != NODE_NIL; id = List_Next(&it)) {
            if (id == q->ignoreId)
                continue;
            GameObj* obj = Obj_Get(id);
            if (q->skipFlag800 && (obj->flags & 0x800))
                continue;
            HalVec3 centre;
            const HalVec3* p;
            if (obj->inst != NULL) {
                centre = *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)obj->inst);
                p = &centre;
            } else {
                p = (const HalVec3*)obj->frame;
                if (p == NULL)
                    continue;
            }
            HalVec3 d = Ai_Delta(p, &q->pos);
            f32 d2 = hal_Rounded((long double)d.z * d.z + (long double)d.y * d.y + (long double)d.x * d.x);
            if (!((long double)q->maxRange * q->maxRange >= d2))
                continue;
            if (!(d2 >= (long double)q->minRange * q->minRange))
                continue;
            f32 dot = hal_Rounded(hal_VecDot(&q->dir, &d));
            long double c = (long double)dot / hal_VecLength(&d);
            if (!(c >= cosLimit))
                continue;
            q->ids[n] = id;
            keys[n] = hal_Rounded((1.0f - c) * 100.0f + __builtin_sqrtl(d2));
            if (++n == 32)
                break;
        }
    }
    if (n > 2) {
        Ai_SortTargets(keys, q->ids, 0, n - 1);
    } else if (n == 2 && keys[0] > keys[1]) {
        u32 id = q->ids[0];
        q->ids[0] = q->ids[1];
        q->ids[1] = id;
    }
    return n;
}
RE_HOOK(0x004438C0, Ai_FindBestTarget);

s32 __fastcall Obj_GetAiMode(ObjId id)
{
    GameObj* obj = Obj_Get(id);
    const AiRec* ai = (const AiRec*)(uintptr_t)obj->unk_10;
    if (ai != NULL)
        return (s16)ai->mode;
    return 3 - ((obj->flags >> 9) & 3);
}
RE_HOOK(0x00443B40, Obj_GetAiMode);

// May gun `which` (0, 1 or an AiGun*) fire along the ray? Stores the range in the gun. Looks at the objects of list 17:
// the first one that is not this object decides by its AI mode.
u8 __fastcall Ai_CheckLineOfFire(AiRec* ai, const ObjFrame* ray, s32 which, f32* out)
{
    f32 range;
    if (which == 0)
        range = ai->guns[0].range;
    else if (which == 1)
        range = ai->guns[1].range;
    else
        range = ((const AiGun*)(uintptr_t)which)->range;

    AiRayQuery q;
    q.range = range;
    s32 n = Ai_CollectTargets(ray, g_ObjLists[17], &q);
    u8 blocked = 0;
    if (q.range != range) {
        blocked = 1;
        if (out != NULL)
            *out = q.range;
    } else if (out != NULL) {
        *out = 0.0f;
    }
    AiGun* gun = which == 0 ? &ai->guns[0] : which == 1 ? &ai->guns[1] : (AiGun*)(uintptr_t)which;
    gun->fireRange = q.range;
    gun->blocked = blocked;
    if (n == 0)
        return 1;

    for (s32 i = 0; i < n; i++) {
        if (q.ids[i] == ai->objId)
            continue;
        s32 mode = Obj_GetAiMode(q.ids[i]);
        if (ai->mode != 1)
            return mode == 1;
        if (!ai->target.idleOnly)
            return mode != 1;
        return mode == 0;
    }
    return 1;
}
RE_HOOK(0x00443B80, Ai_CheckLineOfFire);

u8 __fastcall Ai_CheckLineOfFireAhead(AiRec* ai, const ObjBody* from, f32 dist, s32 which, f32* out)
{
    ObjBody b;
    hal_MemCopy(&b, from, sizeof(ObjBody));
    b.frame.pos.x = hal_Rounded((long double)b.frame.fwd.x * dist + b.frame.pos.x);
    b.frame.pos.y = hal_Rounded((long double)b.frame.fwd.y * dist + b.frame.pos.y);
    b.frame.pos.z = hal_Rounded((long double)b.frame.fwd.z * dist + b.frame.pos.z);
    return Ai_CheckLineOfFire(ai, &b.frame, which, out);
}
RE_HOOK(0x00443DE0, Ai_CheckLineOfFireAhead);

// Where the target is once a shot of the speed covers 3/4 of the distance.
void __fastcall Ai_LeadTarget(const ObjFrame* from, const ObjBody* target, f32 shotSpeed, HalVec3* out)
{
    HalVec3 d = Ai_Delta(&target->frame.pos, &from->pos);
    long double k = hal_VecLength(&d);
    k = shotSpeed > 0.0f ? k / shotSpeed * 0.75f : 0.0f;
    out->x = hal_Rounded(k * target->vel.x + target->frame.pos.x);
    out->y = hal_Rounded(k * target->vel.y + target->frame.pos.y);
    out->z = hal_Rounded(k * target->vel.z + target->frame.pos.z);
}
RE_HOOK(0x00443E60, Ai_LeadTarget);

void __cdecl Ai_Nop_443F00(void)
{
}
RE_HOOK(0x00443F00, Ai_Nop_443F00);

u8 __fastcall Ai_IsTwo(s32 n)
{
    return n == 2;
}
RE_HOOK(0x00443F20, Ai_IsTwo);

// Frame of the target object (no static actors); with out and a model, a copy at the model's centre, moved by the
// model's radius along offsetDir.
ObjFrame* __fastcall Ai_GetTargetCentre(AiRec* ai, ObjBody* out, const HalVec3* offsetDir)
{
    u32 id = ai->target.id;
    if (id == NODE_NIL)
        return NULL;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || obj->frame == NULL)
        return NULL;
    if (out == NULL || obj->inst == NULL)
        return obj->frame;
    hal_MemCopy(out, obj->frame, sizeof(ObjBody));
    const f32* sphere = Model_GetBoundingSphere((ModelInst*)obj->inst);
    out->frame.pos = *(const HalVec3*)sphere;
    if (offsetDir != NULL) {
        long double r = __builtin_sqrtl(sphere[3]);
        out->frame.pos.x = hal_Rounded(r * offsetDir->x + out->frame.pos.x);
        out->frame.pos.y = hal_Rounded(r * offsetDir->y + out->frame.pos.y);
        out->frame.pos.z = hal_Rounded(r * offsetDir->z + out->frame.pos.z);
    }
    return &out->frame;
}
RE_HOOK(0x00443F40, Ai_GetTargetCentre);

void __fastcall Ai_OffsetByRadius(HalVec3* pos, u32 id, const HalVec3* dir)
{
    if (id & 0x80000000)
        return;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || obj->inst == NULL)
        return;
    const f32* sphere = Model_GetBoundingSphere((ModelInst*)obj->inst);
    long double r = __builtin_sqrtl(sphere[3]);
    pos->x = hal_Rounded(r * dir->x + pos->x);
    pos->y = hal_Rounded(r * dir->y + pos->y);
    pos->z = hal_Rounded(r * dir->z + pos->z);
}
RE_HOOK(0x00444000, Ai_OffsetByRadius);

// Direction from `from` to where the target is after the shot's flight; without a target, the object's forward.
u8 __fastcall Ai_GetLeadDir(AiRec* ai, const HalVec3* from, HalVec3* out, f32 shotSpeed, const HalVec3* offsetDir)
{
    ObjBody buf;
    const ObjBody* target = (const ObjBody*)Ai_GetTargetCentre(ai, &buf, offsetDir);
    if (target == NULL) {
        *out = ai->body.frame.fwd;
        return 0;
    }
    HalVec3 d = Ai_Delta(&target->frame.pos, from);
    long double k = hal_VecLength(&d);
    k = shotSpeed > 0.0f ? k / shotSpeed : 0.0f;
    HalVec3 lead;
    lead.x = hal_Rounded(k * target->vel.x + target->frame.pos.x);
    lead.y = hal_Rounded(k * target->vel.y + target->frame.pos.y);
    lead.z = hal_Rounded(k * target->vel.z + target->frame.pos.z);
    *out = Ai_Delta(&lead, from);
    hal_VecNormalize(out);
    return 1;
}
RE_HOOK(0x00444070, Ai_GetLeadDir);

// Turns the frame to the target. maxAngle >= 0: only within that angle; negative: turns at most -maxAngle. spread
// moves the aim point off by a random horizontal offset below the target. Returns 0 no target, 1 turned, 3 outside.
s32 __fastcall Ai_AimAtTarget(AiRec* ai, ObjFrame* frame, f32 maxAngle, f32 spread, f32 shotSpeed)
{
    ObjBody buf;
    const ObjBody* target = (const ObjBody*)Ai_GetTargetFrame(ai, &buf);
    if (target == NULL)
        return 0;
    HalVec3 lead;
    Ai_LeadTarget(frame, target, shotSpeed, &lead);
    HalVec3 d = Ai_Delta(&lead, &frame->pos);
    hal_VecNormalize(&d);
    f32 dot = hal_Rounded(hal_VecDot(&frame->fwd, &d));
    f32 angle = hal_Rounded((long double)Math_Acos(dot) * 57.29578f);
    if (!(maxAngle >= 0.0f) && !(maxAngle != maxAngle)) {
        maxAngle = hal_Rounded(-(long double)maxAngle);
        if (angle > maxAngle)
            angle = maxAngle;
    } else if (angle > maxAngle) {
        return 3;
    }
    if (spread > 0.0f) {
        HalVec3 v;
        v.y = -1.0f;
        v.x = hal_Rounded(0.5f - (long double)(s16)Random_Next() * 3.0517578e-05f);
        v.z = hal_Rounded(0.5f - (long double)(s16)Random_Next() * 3.0517578e-05f);
        long double k = (long double)spread / hal_VecLength(&v);
        v.x = hal_Rounded(k * v.x);
        v.y = hal_Rounded(k * v.y);
        v.z = hal_Rounded(k * v.z);
        Ai_OffsetByRadius(&lead, ai->target.id, &v);
        d = Ai_Delta(&lead, &frame->pos);
        hal_VecNormalize(&d);
        dot = hal_Rounded(hal_VecDot(&frame->fwd, &d));
        angle = hal_Rounded((long double)Math_Acos(dot) * 57.29578f);
        if (angle > maxAngle)
            angle = maxAngle;
    }
    HalVec3 axis;
    hal_VecCross(&axis, &frame->fwd, &d);
    hal_VecNormalize(&axis);
    HalQuat q;
    hal_QuatFromAxisAngle(&q, &axis, angle);
    hal_QuatRotateVector(&q, &frame->fwd, &frame->fwd);
    hal_QuatRotateVector(&q, &frame->up, &frame->up);
    return 1;
}
RE_HOOK(0x00444190, Ai_AimAtTarget);

x87_ret __fastcall Ai_GetTargetAngle(AiRec* ai)
{
    const ObjFrame* target = Ai_GetTargetFrame(ai, NULL);
    if (target == NULL)
        return 0.0f;
    return Frame_Angle_469CD0(&ai->body, target);
}
RE_HOOK(0x00444450, Ai_GetTargetAngle);

// Levels below 3 drop the target.
void __fastcall Ai_SetAlert(AiRec* ai, u32 level)
{
    if (ai->alert != level && (s32)level >= 0 && (s32)level <= 4) {
        ai->alert = (u8)level;
        if ((u8)level < 3)
            Ai_ClearTarget(ai);
    }
}
RE_HOOK(0x00444490, Ai_SetAlert);
