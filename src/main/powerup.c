// The power-ups lying about a level: they bob, swing and turn until the player flies through them.
#include <math.h>
#include "re/hook.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/model.h"
#include "sound/sound.h"
#include "world/l3d.h"
#include "main/frame_step.h"

#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_Unk54381B         RE_GLOBAL(0x0054381B, u8)       // the weapon picked up
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]
#define k_HalfPi            RE_GLOBAL(0x0051B610, double)
#define k_Pi                RE_GLOBAL(0x0051A968, double)
#define k_TwoPi             RE_GLOBAL(0x0051A958, double)


// The level record: a LevelActor, then from +80 the power-up's own values.
typedef struct PowerUpDef {
    u8 actor[0x80];
    u32 kind;                       // +80
    f32 bobSize;                    // +84
    f32 bobRate;                    // +88
    f32 swingSize;                  // +8c
    f32 swingRate;                  // +90
} PowerUpDef;

typedef struct PowerUpMem {
    ModelInst* P32 inst;
    PowerUpDef* P32 def;                // +04
    ObjFrame frame;                 // +08
    HalVec3 velocity;               // +2c
    ModelInstNode* P32 node;            // +38 "PwrUp", turns and pulses
    ModelNode* P32 nodeDef;             // +3c
    f32 radius;                     // +40
    f32 scale;                      // +44
    f32 bobSize;                    // +48
    f32 bobTime;                    // +4c 0 to 1, rising in
    f32 bobRate;                    // +50
    f32 rise;                       // +54
    f32 swing;                      // +58
    f32 swingRate;                  // +5c
    f32 angle;                      // +60
    f32 pulse;                      // +64 0 to 1
    f32 shrink;                     // +68 per frame, once taken
    u8 frames;                      // +6c since the player was near
    u8 taken;                       // +6d
} PowerUpMem;

static void Take(PowerUpMem* m)
{
    static const u8 weapons[9] = { 1, 3, 5, 6, 8, 2, 4, 7, 9 };
    Sfx_PlayAt(&m->frame.pos, 0x6F);
    Song_Play(0xD, 1, 0x7F);
    g_Unk54381B = 0;
    if (m->def->kind <= 8)
        g_Unk54381B = weapons[m->def->kind];
    m->shrink = (f32)((long double)m->scale * 0.5f);
    m->taken = 1;
}

static void Update(GameObj* obj, PowerUpMem* m, f32 dt)
{
    if (!m->taken) {
        long double off = 0.0f;
        if (m->bobSize != 0.0f) {
            long double t = (long double)dt * m->bobRate + m->bobTime;
            m->bobTime = hal_Rounded((f32)t);
            if (t > 1.0f) {
                m->bobTime = 1.0f;
                m->swingRate = m->def->swingRate;
            }
            off = (1.0f - cosl((long double)m->bobTime * k_HalfPi)) * m->bobSize;
            m->rise = (f32)off;
        }
        long double phase = (long double)dt * m->swingRate + m->swing;
        m->swing = hal_Rounded((f32)phase);
        if (phase > 1.0f)
            m->swing = (f32)(phase - 2.0f);
        off += sinl((long double)m->swing * k_Pi) * m->def->swingSize;
        const HalVec3* home = (const HalVec3*)((const u8*)m->def + 0x10);
        long double y = home->y - off;
        m->frame.pos.y = (f32)y;

        const f32* player = *(const f32* P32 const*)(g_GameConfig + 0x6C);
        f32 dx = hal_Rounded((f32)((long double)player[0] - m->frame.pos.x));
        long double dy = player[1] - y;
        long double dz = (long double)player[2] - m->frame.pos.z;
        long double dist = dy * dy + dz * dz + (long double)dx * dx;
        long double reach = (long double)m->radius * m->radius;
        if (reach >= dist)
            Take(m);
    } else {
#ifdef RE_ENHANCEMENTS
        long double s = (long double)m->scale - (long double)m->shrink * g_FrameSteps;
#else
        long double s = (long double)m->scale - m->shrink;
#endif
        m->scale = (f32)s;
        if (!(s > 0.0f)) {
            Obj_Delete(obj->id);
            return;
        }
    }
    m->angle = (f32)fmodl((long double)dt * 90.0f + m->angle, 360.0);
    long double pulse = (long double)dt + m->pulse;
    m->pulse = (f32)pulse;
    if (!(pulse < 1.0f))
        m->pulse = 0.0f;
    if (Spawn_IsNear(&m->frame.pos))
        m->frames = 0;
#ifdef RE_ENHANCEMENTS
    else if ((s8)(m->frames += (u8)g_FrameTicks) > 20)
#else
    else if ((s8)++m->frames > 20)
#endif
        Obj_Delete(obj->id);
}

// Turns and pulses the node inside the model, then draws it.
static void Draw(PowerUpMem* m, ModelView* views)
{
    const ModelNode* d = m->nodeDef;
    HalMatrix* matrix = (HalMatrix*)(*(u8* P32*)((u8*)m->node + 0xC) + 4);
    hal_MtxIdentity(matrix);
    if (d->flags & 1)
        hal_MtxAddTranslation(matrix, -d->pivot.x, -d->pivot.y, -d->pivot.z);
    if (d->flags & 2)
        hal_MtxPreScale(matrix, d->scale.x, d->scale.y, d->scale.z);
    if (d->flags & 4)
        hal_MtxMulQuat(matrix, &d->rot);
    hal_MtxRotateY(matrix, m->angle);
    f32 lift = (f32)(sinl((long double)m->pulse * k_TwoPi) * 0.5f);
    hal_MtxAddTranslation(matrix, 0.0f, lift, 0.0f);
    if ((d->flags & 8) && (d->flags & 1))
        hal_MtxAddTranslation(matrix, d->pivot.x + d->offset.x, d->pivot.y + d->offset.y, d->pivot.z + d->offset.z);
    else if (d->flags & 8)
        hal_MtxAddTranslation(matrix, d->offset.x, d->offset.y, d->offset.z);
    else if (d->flags & 1)
        hal_MtxAddTranslation(matrix, d->pivot.x, d->pivot.y, d->pivot.z);
    Frame_ToMatrix((HalMatrix*)((u8*)m->inst + 0x24), &m->frame, m->scale);
    Model_Draw(views, m->inst, NULL, m->radius, 3);
}

s32 __fastcall PowerUp_Handler(GameObj* obj, s32 msg, void* data)
{
    PowerUpMem* m = obj->mem;
    switch ((u16)msg) {
    case 6:
        Actor_LoadCraftModel((const char*)RE_ADDR(0x0052B094));      // "powup"
        return 1;
    case 1: {
        obj->flags |= 0x840;
        obj->frame = &m->frame;
        const u8* rec = data;
        const f32* rot = (const f32*)(rec + 0x1C);
        Frame_SetRotation(&m->frame, rot[0], rot[1], rot[2]);
        m->frame.pos = *(const HalVec3*)(rec + 0x10);
        m->velocity = (HalVec3){ 0.0f, 0.0f, 0.0f };
        m->frames = 0;
        m->def = data;
        ModelInst* inst = Model_CreateInst((const char*)RE_ADDR(0x0052B094), NULL);
        m->inst = inst;
        obj->inst = inst;
        inst->flags |= 0x10;
        inst->flags |= 8;
        f32 size = ((const f32*)(rec + 0x28))[0];
        m->scale = (f32)((long double)*(const f32*)&m->inst->def->unk_3c * size);
        m->bobTime = 0.0f;
        m->bobSize = m->def->bobSize;
        m->bobRate = m->def->bobRate;
        m->rise = 0.0f;
        m->swing = 0.0f;
        m->swingRate = 0.0f;
        m->angle = 0.0f;
        m->pulse = 0.0f;
        m->taken = 0;
        Frame_ToMatrix((HalMatrix*)((u8*)inst + 0x24), &m->frame, m->scale);
        m->radius = (f32)((long double)*(const f32*)&m->inst->def->unk_3c * size * m->inst->def->drawScale);
        List_Insert(g_FadingList, obj);
        m->node = NULL;
        m->node = Model_GetNode(m->inst, (const char*)RE_ADDR(0x005331C4), &m->nodeDef);    // "PwrUp"
        Sound_LoadSongGroup(0xD);
        Audio_LoadSong(0xD);
        return 1;
    }
    case 2:
        *(u16*)((u8*)m->def + 6) = 0xFFFF;
        if (!m->taken)
            Spawn_AddToGrid((LevelActor*)m->def);
        Model_FreeInst(m->inst);
        return 1;
    case 3:
        Update(obj, m, *(const f32*)data);
        return 1;
    case 4:
        Draw(m, data);
        return 1;
    }
    return 0;
}
RE_HOOK(0x004ED410, PowerUp_Handler);
