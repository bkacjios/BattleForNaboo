// The bomb: falls, explodes on what it runs into or on the ground and damages everything near.
#include "re/hook.h"
#include "craft/players.h"
#include "gsys/gsys.h"
#include "main/model.h"
#include "main/sfx.h"
#include "weapons/shot.h"
#include "weapons/weapons.h"
#include "main/frame_step.h"

#define g_BombSpriteId   RE_GLOBAL(0x0054CA90, u16)
#define g_BombList       RE_GLOBAL(0x005430D8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_PlayerHits     RE_GLOBAL(0x00543814, u32)
RE_VAR(0x0054C558, Players, g_Players);
#define g_PlayerObjIds   g_Players.objId

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x0045A240, void, __fastcall, StaticActor_DamageFromHit, (DamageMsg* msg));

typedef struct BombVars {
    HalSprite sprite[3];        /* +0x00 the bomb and two fainter ones behind it */
    HalVec3 pos;                /* +0x84 */
    HalVec3 trail1, trail2;     /* +0x90 */
    HalVec3 vel;                /* +0xa8 */
    HalVec3 scale;              /* +0xb4 */
    u32 unk_c0;
    f32 radius;                 /* +0xc4 of the blast */
    u32 ownerId;                /* +0xc8 */
    u16 damage;                 /* +0xcc */
    u8 type;                    /* +0xce */
    u8 exploded;                /* +0xcf */
} BombVars;                     /* 0xd0 */
RE_CHECK_LAYOUT32(sizeof(BombVars) == 0xd0, "BombVars");

// Data of the message 8, as far as a bomb reads it.
typedef struct BombModifyMsg {
    s16 kind;                   /* WMOD_DAMAGE or WMOD_BLAST_RADIUS */
    u8 unk_02[0x1a];
    union {
        f32 factor;
        u32 radius;
    } value;                    /* +0x1c */
} BombModifyMsg;

static inline bool IsPlayerId(u32 id)
{
    return g_PlayerObjIds[0] == id || g_PlayerObjIds[1] == id;
}

static inline void Sprite_Place(HalSprite* s, const HalVec3* pos, const ModelView* view)
{
    s->pos[0] = (s16)(s32)(((long double)pos->x - view->camera->pos.x) * 16.0f);
    s->pos[1] = (s16)(s32)(((long double)pos->y - view->camera->pos.y) * 16.0f);
    s->pos[2] = (s16)(s32)(((long double)pos->z - view->camera->pos.z) * 16.0f);
}

static inline void Sprite_Link(HalSprite* s, ModelView* view)
{
    HalSprite** head = (HalSprite**)&view->farObject.prims;
    s->next = *head;
    *head = s;
}

static void Bomb_Create(GameObj* obj, const ProjectileParams* p)
{
    BombVars* b = gsys_malloc(sizeof(BombVars), 0);
    obj->mem = b;
    HalSprite* s = &b->sprite[0];
    s->pos[2] = 0;
    s->pos[1] = 0;
    s->pos[0] = 0;
    s->pivotY = 0;
    s->pivotX = 0;
    s->flags = HALSPR_TRANS | HALSPR_OWNCOLOUR;
    ((u8*)&s->rgba)[0] = ((u8*)&s->rgba)[1] = ((u8*)&s->rgba)[2] = ((u8*)&s->rgba)[3] = 0xff;
    s->material = g_BombSpriteId;
    f32 size = p->size.x;
    s->height = size;
    s->width = size;
    const ObjBody* from = (const ObjBody*)p->frame;
    b->vel = from->vel;
    b->scale.x = size;
    b->pos.x = hal_Rounded((long double)b->vel.x * (1.0f / 30) + from->frame.pos.x);
    b->pos.y = hal_Rounded((long double)b->vel.y * (1.0f / 30) + from->frame.pos.y);
    b->pos.z = hal_Rounded((long double)b->vel.z * (1.0f / 30) + from->frame.pos.z);
    b->sprite[1] = *s;
    b->sprite[1].width = hal_Rounded((long double)s->width * 1.1f);
    ((u8*)&b->sprite[1].rgba)[3] = 0xc0;
    b->sprite[2] = *s;
    ((u8*)&b->sprite[2].rgba)[3] = 0x60;
    b->trail1 = b->pos;
    b->trail2 = b->pos;
    b->scale.y = b->scale.x;
    b->scale.z = b->scale.x;
    b->sprite[1].height = hal_Rounded((long double)s->height * 1.1f);
    b->sprite[2].width = hal_Rounded((long double)s->width * 1.2f);
    b->sprite[2].height = hal_Rounded((long double)s->height * 1.2f);
    b->damage = p->damage;
    b->ownerId = p->ownerId;
    b->unk_c0 = 0;
    b->type = (u8)p->type;
    b->radius = p->ownerId != 0xffff && IsPlayerId(p->ownerId) ? 48.75f : 39.0f;
    b->exploded = 0;
    List_Insert(g_BombList, obj);
}

s32 __fastcall Bomb_Handler(GameObj* obj, s32 msg, void* data)
{
    BombVars* b = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Bomb_Create(obj, data);
        break;
    case MSG_DESTROY:
        Sfx_PlayAt(&b->pos, 0x12);
        Obj_Delete(obj->id);
        break;
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        long double px = (long double)dt * b->vel.x + b->pos.x;
        b->pos.x = hal_Rounded(px);
        f32 py = hal_Rounded((long double)dt * b->vel.y + b->pos.y);
        b->pos.y = py;
        f32 pz = hal_Rounded((long double)dt * b->vel.z + b->pos.z);
        long double dx = (long double)b->trail1.x - px;
        f32 dy = hal_Rounded((long double)b->trail1.y - py);
        f32 dz = hal_Rounded((long double)b->trail1.z - pz);
        b->pos.z = pz;
        ObjBody body;
        body.frame.pos = b->pos;
#ifdef RE_ENHANCEMENTS
        const f32 keep = Frame_Factor(0.1f, g_FrameSteps);
        long double t1x = px + dx * keep;
        b->trail1.x = hal_Rounded(t1x);
        f32 t1y = hal_Rounded((long double)dy * keep + py);
        b->trail1.y = t1y;
        f32 t1z = hal_Rounded((long double)dz * keep + pz);
        b->trail1.z = t1z;
        long double ex = (long double)b->trail2.x - t1x;
        f32 ey = hal_Rounded((long double)b->trail2.y - t1y);
        f32 ez = hal_Rounded((long double)b->trail2.z - t1z);
        b->trail2.x = hal_Rounded(ex * keep + b->trail1.x);
        b->trail2.y = hal_Rounded((long double)ey * keep + b->trail1.y);
        b->trail2.z = hal_Rounded((long double)ez * keep + b->trail1.z);
#else
        long double t1x = px + dx * 0.1f;
        b->trail1.x = hal_Rounded(t1x);
        f32 t1y = hal_Rounded((long double)dy * 0.1f + py);
        b->trail1.y = t1y;
        f32 t1z = hal_Rounded((long double)dz * 0.1f + pz);
        b->trail1.z = t1z;
        long double ex = (long double)b->trail2.x - t1x;
        f32 ey = hal_Rounded((long double)b->trail2.y - t1y);
        f32 ez = hal_Rounded((long double)b->trail2.z - t1z);
        b->trail2.x = hal_Rounded(ex * 0.1f + b->trail1.x);
        b->trail2.y = hal_Rounded((long double)ey * 0.1f + b->trail1.y);
        b->trail2.z = hal_Rounded((long double)ez * 0.1f + b->trail1.z);
#endif
        b->vel.y = hal_Rounded((long double)dt * 96.0f + b->vel.y);
        body.frame.fwd = (HalVec3){ 0.0f, 0.0f, 1.0f };
        body.frame.up = (HalVec3){ 0.0f, 1.0f, 0.0f };
        body.vel = b->vel;
        u32 hitId = 0xffff;
        CollideHit hit;
        if (Shot_Sweep(0xffff, &body, dt, obj->id, b->ownerId, g_HitList, &hitId, 0xdf, &hit) && hit.type != 1) {
            if (b->ownerId != 0xffff && IsPlayerId(b->ownerId))
                g_PlayerHits++;
            DamageMsg dmg;
            dmg.sourceId = obj->id;
            dmg.ownerId = b->ownerId;
            dmg.kind = b->type;
            dmg.damage = b->damage;
            dmg.hit = &hit;
            dmg.sound = -1;
            if (hit.type == HITTYPE_STATIC)
                StaticActor_DamageFromHit(&dmg);
            else
                msg_SendToList(hitId, 5, &dmg);
            b->exploded = 1;
        } else {
            long double ground = Ground_Height(&b->pos, 0xffff, 0);
            if (ground > b->pos.y)
                break;
            b->pos.y = (f32)ground;
        }
        if (b->radius > 0.0f)
            Weapon_Blast(&b->pos, b->damage, b->radius, obj->id, b->ownerId, hitId);
        b->exploded = 1;
        Sfx_SpawnExplosionFlash(2, &body.frame.pos, &body.frame.up, NULL, 0.0f,
                                (f32)((long double)b->radius * 0.5f), 1.0f, 1.0f);
        Sfx_SpawnExplosionFlash(1, &body.frame.pos, NULL, NULL, 0.0f, (f32)((long double)b->radius * 0.625f), 1.0f,
                                1.0f);
        Obj_Delete(obj->id);
        break;
    }
    case MSG_DRAW: {
        ModelView* view = data;
        GameObj* owner = Obj_Get(b->ownerId);
        const ModelInst* inst = owner != NULL ? owner->inst : NULL;
        if (inst != NULL && (inst->flags & 8)) {
            long double dx = (long double)b->pos.x - view->camera->pos.x;
            long double dy = (long double)b->pos.y - view->camera->pos.y;
            long double dz = (long double)b->pos.z - view->camera->pos.z;
            if (!((dx * dx + dy * dy) + dz * dz < inst->lodDist[4]))
                break;
        }
        if (!Model_SphereVisibleViews(view, &b->pos, 1.0f))
            break;
        Sprite_Place(&b->sprite[0], &b->pos, view);
        Sprite_Link(&b->sprite[0], view);
        Sprite_Place(&b->sprite[1], &b->trail1, view);
        Sprite_Link(&b->sprite[1], view);
        Sprite_Place(&b->sprite[2], &b->trail2, view);
        Sprite_Link(&b->sprite[2], view);
        break;
    }
    case 8: {
        const BombModifyMsg* m = data;
        if (m->kind == WMOD_DAMAGE) {
            long double d = (long double)(s32)b->damage * m->value.factor;
            if (!(d <= 65535.0f))
                d = 65535.0f;
            b->damage = (u16)(s32)d;
        } else if (m->kind == WMOD_BLAST_RADIUS) {
            RE_AT(&b->radius, u32) = m->value.radius;
        }
        break;
    }
    }
    return 1;
}
RE_HOOK(0x0049D5A0, Bomb_Handler);
