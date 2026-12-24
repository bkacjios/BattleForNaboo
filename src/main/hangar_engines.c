// The engines of the craft that flies out of the hangar: at each "eng_a" to "eng_d" of its model a set of particles
// behind a sprite.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/gameloop.h"
#include "main/hangar_engines.h"
#include "main/random.h"

#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
RE_VAR(0x00559B84, u16*, g_ParticleTex);

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x004684A0, void, __fastcall, ModelNode_WorldMatrix, (HalMatrix* out, const ModelInstNode* node));

RE_VAR(0x0055D27C, HangarEngines*, g_Engines);
RE_VAR_DEF(0x0055D27C, 4, HangarEngines*, g_Engines);

static void InitEmitters(Engine* e)
{
    for (int j = 0; j < ENGINE_EMITTERS; j++) {
        HalHeightCell* m = &e->emitters[j];
        for (int k = 0; k < ENGINE_PARTICLES; k++) {
            f32 x = (f32)(((long double)Random_Float() - 0.5f) * 512.0f);
            f32 y = (f32)(((long double)Random_Float() - 0.5f) * 512.0f);
            long double z = (long double)Random_Float() * 256.0f;
            HalPoint* p = &m->points[k];
            p->pos[0] = (s16)(s32)x;
            p->pos[1] = (s16)(s32)y;
            p->pos[2] = (s16)(s32)z;
            p->colour = 0;
            p->size = Random_Next() & 3;
            HalPointState* l = &e->lives[j][k];
            l->age = Random_Next() & 0x3FF;
            l->rate = (Random_Next() & 0x5FF) + 0x600;
            l->velocityA = 0;
        }
        m->velocityA = e->velocities;
        m->velocityB = NULL;
        m->enabled = 0xFFFFFFFF;
        m->state = e->lives[j];
        m->next = j + 1 < ENGINE_EMITTERS ? &e->emitters[j + 1] : NULL;
    }
    for (int k = 0; k < 4; k++) {
        e->sizes[k][0] = 0x7FFF;
        e->sizes[k][1] = 0x7FFF;
    }
    for (int k = 0; k < ENGINE_PARTICLES; k++) {
        e->velocities[k][0] = (s16)((Random_Next() & 0x7FF) - 0x3FF);
        e->velocities[k][1] = (s16)((Random_Next() & 0x7FF) - 0x3FF);
        e->velocities[k][2] = 0x1000;
    }
}

void __cdecl HangarEngines_InitParticles(void)
{
    for (int i = 0; i < ENGINES; i++) {
        Engine* e = &g_Engines->engines[i];
        InitEmitters(e);
        HalHeightmap* p = &e->prim;
        p->flags = 0x223;
        p->material = g_ParticleTex[0x1C / 2];
        p->size = 0x80;
        p->height = 10.0f;
        p->width = 10.0f;
        p->rgba[2] = 0xFF;
        p->rgba[1] = 0xFF;
        p->rgba[0] = 0xFF;
        p->rgba[3] = 0x80;
        p->colours = (const u8 (*)[4])RE_ADDR(0x00559DC4);
        p->sizes = e->sizes;
        p->numSizes = 4;
        p->numColours = 0x40;
        p->maxWidth = 1.5f;
        p->maxHeight = (f32)((long double)p->maxWidth * (4.0f / 3.0f));
        p->cells = e->emitters;
        p->velocity[2] = 0;
        p->velocity[1] = 0;
        p->velocity[0] = 0;
        p->respawnBox[0] = 0x1FF;
        p->respawnBox[1] = 0x1FF;
        p->respawnBox[2] = 0x1F;
        p->respawnBox[4] = -0xFF;
        p->respawnBox[5] = -0xFF;
        p->respawnBox[6] = 0xF;
        HalObject* object = &e->obj;
        hal_ClearObjectViewFlags(object);
        e->node.data = &e->draw;
        e->draw.objects = object;
        e->obj.flags = 0x320200;
        e->obj.prims = p;
    }
}
RE_HOOK(0x004EEF50, HangarEngines_InitParticles);

void __fastcall HangarEngines_Create(ModelInst* inst, const ObjFrame* frame, u32 craft)
{
    if (g_LowMemory || g_StartLevel == 6 || g_StartLevel == 0x10) {
        g_Engines = NULL;
        return;
    }
    HangarEngines* h = gsys_malloc(sizeof *h, 0);
    g_Engines = h;
    if (h == NULL)
        return;
    memset(h, 0, sizeof *h);
    memcpy(&g_Engines->frame, frame, 0x30);
    g_Engines->inst = inst;
    g_Engines->craft = craft;
    HangarEngines_InitParticles();
    for (u8 i = 0; i < ENGINES; i++) {
        char name[16];
        crt_sprintf(name, (const char*)RE_ADDR(0x0053253C), 'a' + i);    // "eng_%c"
        HalObject* own;
        ModelObjectName* o = Model_GetObject(g_Engines->inst, name, &own);
        if (o == NULL)
            break;
        g_Engines->nodes[i] = &g_Engines->inst->nodes[(u8)o->name[7]];
        g_Engines->count++;
        const s16* v = o->object->verts;
        s32 x = 0, y = 0, z = 0;
        for (int k = 0; k < 4; k++, v += 4) {
            x += v[0];
            y += v[1];
            z += v[2];
        }
        g_Engines->centres[i][0] = (s16)(s32)((long double)x * 0.25f);
        g_Engines->centres[i][1] = (s16)(s32)((long double)y * 0.25f);
        g_Engines->centres[i][2] = (s16)(s32)((long double)z * 0.25f);
    }
}
RE_HOOK(0x004EED30, HangarEngines_Create);

void __fastcall HangarEngines_Draw(ModelView* views)
{
    HangarEngines* h = g_Engines;
    if (h == NULL)
        return;
    if (h->closing) {
        u8 before = h->closing;
        h->closing = before + 1;
        if (before == 3) {
            gsys_free(g_Engines);
            g_Engines = NULL;
        }
        return;
    }
    const HalVec3 scale = { 0.3f, 0.3f, 1.2f };
    for (int i = 0; i < (s8)g_Engines->count; i++) {
        HalMatrix world;
        ModelNode_WorldMatrix(&world, g_Engines->nodes[i]);
        Frame_FromMatrix(&g_Engines->frame, &world);
        h = g_Engines;
        HalVec3 centre;
        centre.x = (f32)((long double)h->centres[i][0] * 0.00390625f);
        centre.y = (f32)((long double)h->centres[i][1] * 0.00390625f);
        centre.z = (f32)((long double)h->centres[i][2] * 0.00390625f);
        hal_MtxTransformPoint(&world, &centre, &h->frame.pos);
        h = g_Engines;
        Frame_Rotate(&h->frame, &h->frame.up, 180.0f, 0);
        Engine* e = &g_Engines->engines[i];
        e->prim.frameTime = ((const DrawMsg*)views)->dt;
        Frame_ToMatrixScaled(&e->draw.local, &g_Engines->frame, &scale);
        e->node.next = views->lists[3];
        views->lists[3] = &e->node;
    }
}
RE_HOOK(0x004EF4D0, HangarEngines_Draw);

void __fastcall HangarEngines_Nop(const HalVec3* pos, u32 unused, f32 dt)
{
    (void)pos;
    (void)unused;
    (void)dt;
}
RE_HOOK(0x004EF4B0, HangarEngines_Nop);
