// The sphere objects with models "dsphere" and "dsphit", their ripples where shots hit, and the show's sounds.
#include "re/hook.h"
#include <string.h>
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/particle.h"
#include "main/object.h"
#include "main/model.h"
#include "main/dsphere.h"
#include "main/frame.h"
#include "main/random.h"
#include "main/sfx_emitters.h"
#include "main/sfx_local.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"
#include "weapons/shot.h"
#include "world/l3d.h"

RE_VAR(0x00559958, ModelDef* P32, g_DsphereModel);
RE_VAR_DEF(0x00559958, 4, ModelDef* P32, g_DsphereModel);
#define g_SlotTimes        RE_ARRAY(0x005597D0, DsphereHit)

#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_HitList          RE_GLOBAL(0x005430EC, ObjId)
#define g_LoopSounds       RE_ARRAY(0x005220B4, LoopSound)
#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)

u32 __fastcall sndFXVolume(u32 vid, u8 vol);
u32 __fastcall sndFXSurroundPanning(u32 vid, u8 span);
u32 __fastcall sndFXDoppler(u32 vid, u16 doppler);
u32 __fastcall sndFXPanning(u32 vid, u8 pan);

// Obj handlers are compared by address, so the original's thunk stays the handler.
#define DSPHERE_HANDLER    RE_CODE(0x00402536)

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject * obj));

enum { DS_OPENING_WAITS = 1, DS_GROWING, DS_UP, DS_SHRINKING, DS_BURSTING };

enum {
    DSF_RIPPLES = 0x01,     // hits are showing
    DSF_ACTOR = 0x02,       // made from a level actor
    DSF_LINKED = 0x04,      // and follows the actor it is linked to
    DSF_OPEN = 0x08,        // asked to grow
    DSF_CLOSE = 0x10,       // asked to shrink
};

typedef struct DsphereFx {
    u32 target;             // ObjId it surrounds, 0xffff for an actor's
    FxInst inst;            // +04
    ObjBody body;           // +a8
    LevelActor* P32 actor;      // +d8
    HalVec3 offset;         // +dc from the linked object
    u8 state;               // +e8 DS_
    u8 flags;               // +e9 DSF_
    u8 alpha;               // +ea
    u8 unk_eb;
    s16 hp;                 // +ec negative: takes no damage
    u8 ripples[4];          // +ee 1 + pool index, 0: free
    u8 unk_f2[2];
    f32 grow;               // +f4 0 to 1
    f32 radius;             // +f8
    f32 scale;              // +fc
    f32 phase;              // +100 of the wobble
    f32 flash;              // +104 an angle
    f32 fade;               // +108
} DsphereFx;                // 0x10c

_Static_assert(__builtin_offsetof(DsphereFx, body) == 0xa8 && sizeof(DsphereFx) == 0x10c, "dsphere");

typedef struct Ripple {
    FxLink link;
    u8 used;                // +94
    u8 unk_95[3];
    f32 life;               // +98 1 to 0
    HalVec3 offset;         // +9c from the sphere's centre
} Ripple;                   // 0xa8

RE_VAR(0x00559954, Ripple* P32, g_DspherePool);     // [4]
RE_VAR_DEF(0x00559954, 4, Ripple* P32, g_DspherePool);

_Static_assert(sizeof(Ripple) == 0xa8, "ripple");

// The level actor of a sphere, type 0x27.
typedef struct DsphereActor {
    LevelActor head;
    u32 unk_7c;
    u32 link;               // +80 id of the actor it follows, 0 or 0xffff: none
} DsphereActor;

// Takes the first free one of the six slots.
void __fastcall Dsphere_AddHit(u32 id)
{
    for (s32 i = 0; i < 6; i++) {
        if (!(g_SlotTimes[i].time >= 0.0f)) {
            g_SlotTimes[i].time = 0.0f;
            g_SlotTimes[i].id = id;
            g_SlotTimes[i].voice = 0xFFFFFFFF;
            return;
        }
    }
}
RE_HOOK(0x004DDB60, Dsphere_AddHit);

void __cdecl Dsphere_Init(void)
{
    Model_LoadPackage("feds/dsphere", NULL, 1, 0x100000, 0, 0, 0);
    g_DsphereModel = Model_FindSimple("dsphere");
    g_DsphereModel->shapes = NULL;
    ModelDef* hit = Model_FindSimple("dsphit");
    g_DspherePool = gsys_malloc(4 * sizeof(Ripple), 0);
    Ripple* e = g_DspherePool;
    for (s32 i = 0; i < 4; i++, e++) {
        __builtin_memset(e, 0, sizeof(Ripple));
        e->link.unk_0c = &e->link.object;
        e->link.object = &e->link.obj;
        e->link.obj.source = hit->lods[0]->objects[0];
        e->link.obj.flags = HALOBJ_INSTANCE;
        e->link.obj.renderFlags = HALOBJR_COLOUR;
        hal_ClearObjectViewFlags(&e->link.obj);
    }
}
RE_HOOK(0x004DDD90, Dsphere_Init);

ObjId __thiscall Dsphere_Create(ObjId parent, u32 arg)
{
    GameObj* obj = Obj_Get(parent);
    if (obj == NULL)
        return 0xFFFF;
    DsphereParams p;
    p.unk_00 = 0xFFFF;
    p.parent = parent;
    p.arg = arg;
    return Obj_Create((void*)(uintptr_t)DSPHERE_HANDLER, &p, 4, (u8)(obj->priority + 1));
}
RE_HOOK(0x004DDE60, Dsphere_Create);

// The state of the sphere, or NULL if id is not one.
static DsphereFx* Dsphere_Get(ObjId id)
{
    if (id == 0xFFFF)
        return NULL;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || (uintptr_t)obj->handler != DSPHERE_HANDLER)
        return NULL;
    return obj->mem;
}

void __fastcall Dsphere_SetPos(ObjId id, const HalVec3* pos)
{
    DsphereFx* d = Dsphere_Get(id);
    if (d != NULL)
        d->body.frame.pos = *pos;
}
RE_HOOK(0x004DDED0, Dsphere_SetPos);

void __fastcall Dsphere_SetFlag8(ObjId id)
{
    DsphereFx* d = Dsphere_Get(id);
    if (d != NULL)
        d->flags = (u8)((d->flags & ~DSF_CLOSE) | DSF_OPEN);
}
RE_HOOK(0x004DDF20, Dsphere_SetFlag8);

void __fastcall Dsphere_SetFlag10(ObjId id)
{
    DsphereFx* d = Dsphere_Get(id);
    if (d != NULL)
        d->flags = (u8)((d->flags & ~DSF_OPEN) | DSF_CLOSE);
}
RE_HOOK(0x004DDF60, Dsphere_SetFlag10);

void __fastcall Dsphere_SetUnkEC(ObjId id, u16 value)
{
    DsphereFx* d = Dsphere_Get(id);
    if (d != NULL)
        *(u16*)&d->hp = value;
}
RE_HOOK(0x004DDFA0, Dsphere_SetUnkEC);

u8 __fastcall Dsphere_IsState2Or3(ObjId id)
{
    DsphereFx* d = Dsphere_Get(id);
    return d != NULL && (d->state == DS_UP || d->state == DS_GROWING);
}
RE_HOOK(0x004DDFE0, Dsphere_IsState2Or3);

void __thiscall Dsphere_SetValue(ObjId id, u32 value)
{
    DsphereFx* d = Dsphere_Get(id);
    if (d != NULL) {
        *(u32*)&d->fade = value;
        *(u8*)&d->inst.flags |= INSTF_NORAY;
    }
}
RE_HOOK(0x004DE020, Dsphere_SetValue);

// Starts, fades and ends the show's sounds.
void __fastcall Dsphere_UpdateSounds(f32 dt)
{
    for (int i = 0; i < 6; i++) {
        DsphereHit* slot = &g_SlotTimes[i];
        if (!(slot->time >= 0.0f))
            continue;
        const DsphereDef* def = (const DsphereDef*)(uintptr_t)slot->id;
        long double t = (long double)slot->time / def->seconds;
        long double u = 1.0f - t;
        slot->pan = hal_Rounded(def->pan[1] * t + def->pan[0] * u);
        slot->surround = hal_Rounded(def->surround[1] * t + def->surround[0] * u);
        u8 on = 1;
        if (slot->voice == 0xFFFFFFFF) {
            const LoopSound* sound = &g_LoopSounds[def->sound];
            hwDisableIrq();
            slot->voice = sndFXStart(sound->fxId, sound->maxVol, (u8)(s32)slot->pan, 0);
            def = (const DsphereDef*)(uintptr_t)slot->id;
            sndFXVolume(slot->voice, def->volume);
            u16 doppler = (u16)(Random_Next() & 0xFF);
            def = (const DsphereDef*)(uintptr_t)slot->id;
            sndFXDoppler(slot->voice, (u16)(doppler + (def->doppler << 7)));
        } else if (sndFXCheck(slot->voice) != 0xFFFFFFFF) {
            hwDisableIrq();
            sndFXPanning(slot->voice, (u8)(s32)slot->pan);
        } else {
            slot->time = -1.0f;
            on = 0;
        }
        if (on) {
            sndFXSurroundPanning(slot->voice, (u8)(s32)slot->surround);
            hwEnableIrq();
        }
        if (!(slot->time >= 0.0f))
            continue;
        def = (const DsphereDef*)(uintptr_t)slot->id;
        long double time = (long double)dt + slot->time;
        slot->time = hal_Rounded(time);
        if (!(time < def->seconds))
            slot->time = -1.0f;
    }
}
RE_HOOK(0x004DDBD0, Dsphere_UpdateSounds);

// ---- the sphere ----

static void SphereCreate(GameObj* obj, const void* data)
{
    DsphereFx* fx = gsys_malloc(sizeof(DsphereFx), 0);
    obj->mem = fx;
    fx->state = DS_OPENING_WAITS;
    fx->flags = 0;
    fx->grow = 0.0f;
    fx->scale = 0.0f;
    fx->flash = 0.0f;
    fx->phase = 0.0f;
    fx->fade = 0.0f;
    fx->hp = -1;
    obj->inst = Model_InitSimpleInst(g_DsphereModel, (ModelInst*)&fx->inst);
    fx->inst.obj.renderFlags |= 0x11;
    memset(&fx->inst.obj.unk_14, 0xFF, 3);
    Frame_SetRotation(&fx->body.frame, 0.0f, 0.0f, 0.0f);
    fx->body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    obj->frame = &fx->body.frame;
    fx->alpha = 0xC0;
    memset(fx->ripples, 0, 4);
    if (*(const u16*)data == 0x27) {
        LevelActor* actor = (LevelActor*)data;
        fx->actor = actor;
        fx->target = 0xFFFF;
        fx->radius = hal_Rounded((long double)actor->scale.x * 300.0f);
        fx->hp = *(const s16*)&actor->condition.value;
        fx->body.frame.pos = actor->pos;
        u32 link = ((const DsphereActor*)actor)->link;
        if (link != 0 && (link & 0xFFFF) != 0xFFFF) {
            // Quirk: no test for a missing linked actor.
            const LevelActor* other = L3d_GetById((u16)link);
#ifdef RE_FIXES
            if (other == NULL)
                other = actor;
#endif
            fx->offset.x = hal_Rounded((long double)other->pos.x - actor->pos.x);
            fx->offset.y = hal_Rounded((long double)other->pos.y - actor->pos.y);
            fx->offset.z = hal_Rounded((long double)other->pos.z - actor->pos.z);
            fx->flags |= DSF_LINKED;
        }
        fx->flags |= DSF_ACTOR;
    } else {
        const DsphereParams* p = data;
        fx->target = p->parent;
        fx->radius = *(const f32*)&p->arg;
    }
    if (fx->target != 0xFFFF) {
        const GameObj* target = Obj_Get(fx->target);
        if (target != NULL && target->frame != NULL)
            fx->body.frame.pos = target->frame->pos;
    }
    Frame_ToMatrix(&fx->inst.matrix, &fx->body.frame, 1.0f);
    List_Insert(g_FadingList, obj);
    List_Insert(g_HitList, obj);
}

// The size of the model on screen: it pulses once while growing or shrinking.
static void SphereScale(DsphereFx* fx)
{
    long double pulse = (__builtin_cosl((long double)fx->grow * 6.2831854820251465) + 1.0f) * 0.5f;
    pulse *= 1.0f - (long double)fx->grow;
    pulse *= fx->radius;
    fx->scale = hal_Rounded((fx->radius - pulse) * *(const f32*)&g_DsphereModel->unk_3c * 0.0033333332f);
}

// The object of the actor this one is linked to, or NULL. known: 0 if the link names no actor.
static GameObj* LinkedObject(const DsphereFx* fx, u8* known)
{
    const LevelActor* other = L3d_GetById((u16)((const DsphereActor*)fx->actor)->link);
    *known = other != NULL;
    if (other == NULL || other->objId == 0xFFFF)
        return NULL;
    return Obj_Get(other->objId);
}

static void SphereUpdate(GameObj* obj, DsphereFx* fx, const f32* dt)
{
    GameObj* target = NULL;
    if (fx->flags & DSF_ACTOR) {
        if (fx->state == DS_OPENING_WAITS) {
            u32 link = ((const DsphereActor*)fx->actor)->link;
            u8 ready = 1;
            if (link != 0 && (link & 0xFFFF) != 0xFFFF) {
                u8 known;
                target = LinkedObject(fx, &known);
                ready = target != NULL;
            }
            if (ready) {
                fx->state = DS_GROWING;
                fx->grow = 0.0f;
            }
        } else if (fx->flags & DSF_LINKED) {
            u8 known;
            target = LinkedObject(fx, &known);
            if (target != NULL) {
                const ObjFrame* f = target->frame;
                HalVec3 side;
                hal_VecCross(&side, &f->up, &f->fwd);
                HalVec3* pos = &fx->body.frame.pos;
                pos->x = hal_Rounded((long double)side.x * fx->offset.x + f->pos.x);
                pos->y = hal_Rounded((long double)side.y * fx->offset.x + f->pos.y);
                pos->z = hal_Rounded((long double)side.z * fx->offset.x + f->pos.z);
                pos->x = hal_Rounded((long double)fx->offset.y * f->up.x + pos->x);
                pos->y = hal_Rounded((long double)fx->offset.y * f->up.y + pos->y);
                pos->z = hal_Rounded((long double)fx->offset.y * f->up.z + pos->z);
                pos->x = hal_Rounded((long double)fx->offset.z * f->fwd.x + pos->x);
                pos->y = hal_Rounded((long double)fx->offset.z * f->fwd.y + pos->y);
                pos->z = hal_Rounded((long double)fx->offset.z * f->fwd.z + pos->z);
            } else if (fx->state == DS_UP) {
                fx->flash = 0.0f;
                fx->state = DS_BURSTING;
            }
        }
    } else {
        target = Obj_Get(fx->target);
        if (target == NULL || target->inst == NULL) {
            Obj_Delete(obj->id);
            return;
        }
    }
    switch (fx->state) {
    case DS_OPENING_WAITS:
        if (fx->flags & DSF_OPEN) {
            fx->state = DS_GROWING;
            fx->flags &= ~DSF_OPEN;
            fx->grow = 0.0f;
        }
        break;
    case DS_GROWING: {
        long double grow = (long double)*dt + *dt + fx->grow;
        fx->grow = hal_Rounded(grow);
        if (grow >= 1.0f) {
            fx->state = DS_UP;
            fx->grow = 1.0f;
            // Quirk: no test for a missing model.
#ifdef RE_FIXES
            if (target != NULL && target->inst != NULL)
                ((ModelInst*)target->inst)->flags |= 0x10;
#else
            if (target != NULL)
                ((ModelInst*)target->inst)->flags |= 0x10;
#endif
        }
        SphereScale(fx);
        break;
    }
    case DS_UP:
        fx->phase = hal_Rounded((long double)*dt + fx->phase);
        fx->flash = hal_Rounded((long double)*dt * 4.0415926f + fx->flash);
        if ((fx->flags & DSF_ACTOR) && !Actor_CheckCondition(fx->actor)) {
            fx->flash = 0.0f;
            fx->state = DS_BURSTING;
        } else if (fx->flags & DSF_CLOSE) {
            fx->state = DS_SHRINKING;
            fx->flags &= ~DSF_CLOSE;
            fx->grow = 1.0f;
        }
        break;
    case DS_SHRINKING: {
        long double grow = fx->grow - ((long double)*dt + *dt);
        fx->grow = hal_Rounded(grow);
        if (!(grow > 0.0f)) {
            fx->state = DS_OPENING_WAITS;
            fx->grow = 0.0f;
            if (target != NULL)
                ((ModelInst*)target->inst)->flags &= ~0x10;
        }
        SphereScale(fx);
        break;
    }
    case DS_BURSTING: {
        fx->phase = hal_Rounded((long double)*dt + fx->phase);
        fx->alpha = (u8)(s32)((1.5707964f - (long double)hal_Rounded(fx->flash)) * 0.63661975f * 192.0f);
        long double flash = (long double)*dt * 1.0103981f + fx->flash;
        fx->flash = hal_Rounded(flash);
        if (!(flash < 1.5707964f))
            Obj_Delete(obj->id);
        break;
    }
    }
    if (fx->fade > 0.0f) {
        long double fade = fx->fade - (long double)*dt * 30.0f;
        fx->fade = hal_Rounded(fade);
        if (!(fade > 0.0f)) {
            *(u8*)&fx->inst.flags &= ~INSTF_NORAY;
            fx->fade = 0.0f;
        }
    }
    if (fx->flags & DSF_RIPPLES) {
        if (!Dsphere_UpdateRipples(fx->ripples, dt))
            fx->flags &= ~DSF_RIPPLES;
    }
}

static void SphereDraw(GameObj* obj, DsphereFx* fx, ModelView* view)
{
    if (!(fx->scale >= 0.001f)) {
        obj->inst = NULL;
        return;
    }
    obj->inst = &fx->inst;
    s32 wave = (s32)(__builtin_cosl((long double)fx->flash) * -63.0f);
    ((u8*)&fx->inst.obj.unk_14)[3] = (u8)(fx->alpha - (u8)wave);
    HalMatrix* m = &fx->inst.matrix;
    hal_MtxSetScale(m, fx->scale, fx->scale, fx->scale);
    hal_MtxRotateY(m, hal_Rounded(__builtin_sinl((long double)fx->phase * 4.141592741012573) * 5.0f));
    hal_MtxRotateX(m, hal_Rounded(__builtin_cosl((long double)fx->phase * 3.1415927410125732) * 5.0f));
    hal_MtxAddTranslation(m, fx->body.frame.pos.x, fx->body.frame.pos.y, fx->body.frame.pos.z);
    if (Model_Draw(view, obj->inst, NULL, fx->radius, 3) && (fx->flags & DSF_RIPPLES))
        Dsphere_DrawRipples(fx->ripples, &fx->body.frame.pos, view);
}

// The shield sphere: round an object, or placed by the level.
s32 __fastcall Dsphere_Handler(GameObj* obj, s32 msg, void* data)
{
    DsphereFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        SphereCreate(obj, data);
        break;
    case MSG_DESTROY: {
        Model_FreeInst((ModelInst*)&fx->inst);
        GameObj* target = Obj_Get(fx->target);
        if (target != NULL && target->inst != NULL)
            ((ModelInst*)target->inst)->flags &= ~0x10;
        break;
    }
    case MSG_UPDATE:
        SphereUpdate(obj, fx, data);
        break;
    case MSG_4:
        SphereDraw(obj, fx, data);
        break;
    case 5:       // damaged
        if (fx->hp > 0) {
            const DamageMsg* damage = data;
            if (Dsphere_AddRipple(fx->ripples, &fx->body.frame.pos, fx->radius, damage))
                fx->flags |= DSF_RIPPLES;
            if (fx->hp < 0) {
                fx->flash = 0.0f;
            } else if (fx->hp > 0) {
                fx->flash = 0.0f;
                fx->hp = (s16)(fx->hp - damage->damage);
                if (fx->hp <= 0)
                    fx->state = DS_BURSTING;
            }
            if (damage->hit != NULL)
                Sfx_DamageEffect(damage, 0);
        }
        break;
    }
    return 1;
}
RE_HOOK(0x004DE060, Dsphere_Handler);

// ---- the ripples ----

// A ripple on the sphere towards the hit of a damage message. 0 without a hit or a free slot.
u8 __fastcall Dsphere_AddRipple(u8* slots, const HalVec3* center, f32 radius, const DamageMsg* damage)
{
    const ShotHit* hit = damage->hit;
    if (hit == NULL)
        return 0;
    int left = 4;
    while (left > 0 && *slots != 0) {
        left--;
        slots++;
    }
    if (left <= 0)
        return 0;
    Ripple* e = g_DspherePool;
    left = 4;
    while (left > 0 && e->used != 0) {
        left--;
        e++;
    }
    if (left <= 0)
        return 0;
    *slots = (u8)(5 - left);
    hit = damage->hit;
    ObjFrame frame;
    frame.fwd.x = hal_Rounded((long double)hit->pos.x - center->x);
    frame.fwd.y = hal_Rounded((long double)hit->pos.y - center->y);
    frame.fwd.z = hal_Rounded((long double)hit->pos.z - center->z);
    hal_VecNormalize(&frame.fwd);
    frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    if (__builtin_fabsf(frame.fwd.y) > 0.8999999761581421)
        frame.up = (HalVec3){1.0f, 0.0f, 0.0f};
    Frame_Orthonormalize(&frame);
    frame.pos = *center;
    Frame_ToMatrix(&e->link.matrix, &frame, g_StartLevel == 6 ? 13.333333f : 1.3333333f);
    long double half = (long double)radius * 0.5f;
    e->offset.x = hal_Rounded(frame.fwd.x * half);
    e->offset.y = hal_Rounded(frame.fwd.y * half);
    e->offset.z = hal_Rounded(frame.fwd.z * half);
    e->used = 1;
    e->life = 1.0f;
    return 1;
}
RE_HOOK(0x004DEAA0, Dsphere_AddRipple);

// Fades the ripples and frees the finished ones. 1 while any is left.
u8 __fastcall Dsphere_UpdateRipples(u8* slots, const f32* dt)
{
    f32 step = *dt;
    u8 any = 0;
    for (int i = 0; i < 4; i++) {
        if (slots[i] == 0)
            continue;
        Ripple* e = g_DspherePool + (slots[i] - 1);
        long double life = (long double)e->life - step;
        e->life = hal_Rounded(life);
        if (!(life > 0.0f)) {
            e->used = 0;
            slots[i] = 0;
            continue;
        }
        u8* color = (u8*)&e->link.obj.unk_14;
        color[2] = 0xFF;
        color[1] = 0xFF;
        color[0] = 0xFF;
        color[3] = (u8)(s32)(life * 255.0f);
        any = 1;
    }
    return any;
}
RE_HOOK(0x004DEC80, Dsphere_UpdateRipples);

void __fastcall Dsphere_DrawRipples(u8* slots, const HalVec3* pos, void* view)
{
    for (int i = 0; i < 4; i++) {
        if (slots[i] == 0)
            continue;
        Ripple* e = g_DspherePool + (slots[i] - 1);
        e->link.matrix.t.x = hal_Rounded((long double)e->offset.x + pos->x);
        e->link.matrix.t.y = hal_Rounded((long double)e->offset.y + pos->y);
        e->link.matrix.t.z = hal_Rounded((long double)e->offset.z + pos->z);
        e->link.next = ((FxView*)view)->instances;
        ((FxView*)view)->instances = &e->link;
    }
}
RE_HOOK(0x004DED40, Dsphere_DrawRipples);
