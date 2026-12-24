// The banners of the levels.
#include <string.h>
#include "ai/banner.h"
#include "ai/handler_local.h"
#include "gsys/gsys.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/gameloop.h"
#include "main/model.h"
#include "main/texpool.h"
#include "world/l3d.h"

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));

// 27 vertices of s16[4]: the cloth is columns of 3.
enum { BANNER_VERT_BYTES = 0xd8, BANNER_ROWS = 3 };
#define BANNER_TURN     6.2831855f

u32 __fastcall LevelBanner_Handler(GameObj* obj, u16 msg, void* data)
{
    LevelBanner* b = obj->mem;
    switch (msg) {
    case MSG_LOAD:
        Actor_LoadCraftModel("banner");
        break;
    case MSG_CREATE: {
        LevelActor* actor = data;
        b->actor = actor;
        ModelInst* inst = Model_CreateInst(Actor_Model(actor), NULL);
        b->inst = inst;
        obj->inst = inst;
        obj->frame = &b->body.frame;
        inst->flags |= INSTF_FADE | 0x10;
        List_Insert(g_FadingList, obj);
        const ModelDef* def = ((const ModelInst*)obj->inst)->def;
        long double scale = (long double)*(const f32*)&def->scale * b->actor->scale.x;
        b->scale = (f32)scale;
        b->radius = (f32)(scale * def->drawScale);
        ((ModelInst*)obj->inst)->lodDist = (f32*)b->actor->range;
        Frame_SetRotation(&b->body.frame, actor->euler.x, actor->euler.y, actor->euler.z);
        b->body.frame.pos = actor->pos;
        b->body.vel.z = 0.0f;
        b->body.vel.y = 0.0f;
        b->body.vel.x = 0.0f;
        Frame_ToMatrix(&b->inst->nodes[0].draw.local, &b->body.frame, b->scale);

        b->source = ((ModelInst*)obj->inst)->nodes[0].draw.objects->source;
        b->cloth = gsys_malloc(sizeof(HalObject), 0);
        hal_MemCopy(b->cloth, b->source, sizeof(HalObject));
        b->cloth->next = NULL;
        b->cloth->verts = gsys_malloc(BANNER_VERT_BYTES, 0);
        hal_MemCopy(b->cloth->verts, b->source->verts, BANNER_VERT_BYTES);
        ((ModelInst*)obj->inst)->nodes[0].draw.objects->source = b->cloth;
        b->cloth->flags |= 0x108;
        b->cloth->flags &= ~(u32)0x10;
        hal_ClearObjectViewFlags(b->cloth);

        b->kind = strcmp(Actor_Model(b->actor), "banner_new03") == 0 ? 1 : 2;
        b->wave = (f32)((long double)(s16)(Random_Next() & 0xfff) * 0.0030679617f);
        b->unk_4c = (f32)((long double)(s16)(Random_Next() & 0xfff) * 0.0030679617f);
        b->sway = (f32)((long double)(s16)(Random_Next() & 0xfff) * 0.0030679617f);
        break;
    }
    case MSG_DESTROY:
        Nop_439BA0();
        hal_UncacheObject(b->cloth);
        Nop_439BC0();
        gsys_free(b->cloth->verts);
        gsys_free(b->cloth);
        ((ModelInst*)obj->inst)->nodes[0].draw.objects->source = b->source;
        Model_FreeInst(obj->inst);
        Spawn_AddToGrid(b->actor);
        break;
    case MSG_UPDATE:
        if (!Spawn_IsNear(&b->body.frame.pos))
            Obj_Delete(obj->id);
        break;
    case MSG_DRAW:
        if (Model_Draw(data, obj->inst, NULL, b->radius, 3))
            LevelBanner_Wave(b, ((const DrawMsg*)data)->dt);
        break;
    default:
        return 0;
    }
    return 1;
}
RE_HOOK(0x00462DF0, LevelBanner_Handler);

// Moves the depth of the vertices by two sine waves, along the columns and along all the vertices.
void __thiscall LevelBanner_Wave(LevelBanner* b, f32 seconds)
{
    u32 columns;
    f32 colAmp, allAmp, turnRate;
    long double rate;
    const f32 amplitude = ((const BannerFields*)&b->actor->condition)->amplitude;
    if (b->kind == 1) {
        columns = 8;
        colAmp = hal_Rounded((long double)amplitude * 495.00003f);
        allAmp = hal_Rounded((long double)amplitude * 435.60004f);
        rate = 4.0f;
        turnRate = hal_Rounded(Ai_Fcos(b->sway) * 0.134f);
        long double sway = (long double)seconds * 0.1f + b->sway;
        b->sway = (f32)sway;
        if (sway > BANNER_TURN)
            b->sway = (f32)(sway - BANNER_TURN);
    } else if (b->kind == 2) {
        columns = 4;
        colAmp = hal_Rounded((long double)amplitude * 4800.0f);
        allAmp = hal_Rounded((long double)amplitude * 3600.0f);
        rate = 6.0f;
        turnRate = 4.3f;
    } else {
        // There is no other kind: the original would use values it never set.
        return;
    }

    u32 k = 0;
    for (u32 i = 0; i < columns; i++) {
        long double column = Ai_Fsin((long double)i * 37.699112f / columns + b->wave) * colAmp;
        for (u32 row = 0; row < BANNER_ROWS; row++, k++) {
            const s16* from = (const s16*)b->source->verts + k * 4;
            long double z = Ai_Fsin((long double)k * BANNER_TURN / columns + b->wave) * allAmp + from[2] + column;
            ((s16*)b->cloth->verts)[k * 4 + 2] = (s16)(s64)z;
        }
    }

    long double wave = rate * seconds + b->wave;
    b->wave = (f32)wave;
    if (wave > BANNER_TURN)
        b->wave = (f32)(wave - BANNER_TURN);
    long double other = (long double)turnRate * seconds + b->unk_4c;
    b->unk_4c = (f32)other;
    if (other > BANNER_TURN)
        b->unk_4c = (f32)(other - BANNER_TURN);
}
RE_HOOK(0x00463150, LevelBanner_Wave);
