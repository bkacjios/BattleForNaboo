// The engines of the craft that flies out of the hangar: at each "eng_a" to "eng_d" of its model a set of particles
// behind a sprite.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/hangar_engines.h"
#include "main/random.h"

#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
RE_VAR(0x00559B84, u16* P32, g_ParticleTex);

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x004684A0, void, __fastcall, Node_WorldMatrix, (HalMatrix* out, const ModelInstNode* node));

enum { ENGINES = 4, EMITTERS = 4, PARTICLES = 32 };

typedef struct EngineParticle {
    s16 x, y, z;
    u8 kind, unk_07;
} EngineParticle;

typedef struct ParticleLife {
    u16 age, life;
    u8 unk_04[4];
} ParticleLife;

typedef struct Emitter {
    u32 unk_00;                     // 0xffffffff
    u8 unk_04[4];
    struct Emitter* P32 next;           // +08
    ParticleLife* P32 lives;            // +0c
    s16 (* P32 velocities)[4];           // +10
    u32 unk_14;
    EngineParticle particles[PARTICLES];   // +18
} Emitter;                          // 0x118
_Static_assert(sizeof(Emitter) == 0x118, "Emitter");

typedef struct EnginePrim {
    u32 flags;                      // 0x223
    u16 material;                   // +04
    u16 unk_06;
    f32 width, height;              // +08
    u8 color[4];                    // +10
    u32 uv;                         // +14
    u16 (* P32 indices)[2];              // +18
    u16 unk_1c, unk_1e;             // +1c
    f32 size, sizeY;                // +20
    Emitter* P32 emitters;              // +28
    f32 frameTime;                  // +2c
    u16 unk_30, unk_32, unk_34;
    u8 unk_36[0x12];
    u16 unk_48, unk_4a, unk_4c, unk_4e, unk_50, unk_52, unk_54;
    u8 unk_56[2];
} EnginePrim;                       // 0x58

typedef struct Engine {
    struct Engine* P32 next;            // +00 in ModelView
    u8 unk_04[8];
    HalObject* P32* P32 objectPtr;          // +0c
    HalObject* P32 object;              // +10
    HalMatrix matrix;               // +14
    u8 obj[0x50];                   // +44 HalObject
    EnginePrim prim;                // +94
    u8 unk_ec[8];
    Emitter emitters[EMITTERS];     // +f4
    ParticleLife lives[EMITTERS][PARTICLES];   // +554
    u16 indices[4][2];              // +954
    s16 velocities[PARTICLES][4];   // +964
} Engine;                           // 0xa64
_Static_assert(sizeof(Engine) == 0xa64, "Engine");
_Static_assert(__builtin_offsetof(Engine, obj) == 0x44, "Engine");
_Static_assert(__builtin_offsetof(Engine, prim) == 0x94, "Engine");
_Static_assert(__builtin_offsetof(Engine, emitters) == 0xf4, "Engine");
_Static_assert(__builtin_offsetof(Engine, lives) == 0x554, "Engine");
_Static_assert(__builtin_offsetof(Engine, velocities) == 0x964, "Engine");

typedef struct HangarEngines {
    ModelInst* P32 inst;
    ObjFrame frame;                 // +04 scratch: where an engine is
    u8 unk_28[0xc];                 // the frame is copied as a body, 0x30 bytes
    u32 craft;                      // +34
    Engine engines[ENGINES];        // +38
    ModelInstNode* P32 nodes[ENGINES];  // +29c8
    s16 centres[ENGINES][4];        // +29d8
    u8 count;                       // +29f8
    u8 closing;                     // +29f9 frames until freed
    u8 unk_29fa[2];
} HangarEngines;
_Static_assert(sizeof(HangarEngines) == 0x29fc, "HangarEngines");

RE_VAR(0x0055D27C, HangarEngines* P32, g_Engines);
RE_VAR_DEF(0x0055D27C, 4, HangarEngines* P32, g_Engines);

static void InitEmitters(Engine* e)
{
    for (int j = 0; j < EMITTERS; j++) {
        Emitter* m = &e->emitters[j];
        for (int k = 0; k < PARTICLES; k++) {
            f32 x = (f32)(((long double)Random_Float() - 0.5f) * 512.0f);
            f32 y = (f32)(((long double)Random_Float() - 0.5f) * 512.0f);
            long double z = (long double)Random_Float() * 256.0f;
            EngineParticle* p = &m->particles[k];
            p->x = (s16)(s32)x;
            p->y = (s16)(s32)y;
            p->z = (s16)(s32)z;
            p->unk_07 = 0;
            p->kind = Random_Next() & 3;
            ParticleLife* l = &e->lives[j][k];
            l->age = Random_Next() & 0x3FF;
            l->life = (Random_Next() & 0x5FF) + 0x600;
            l->unk_04[0] = 0;
        }
        m->velocities = e->velocities;
        m->unk_14 = 0;
        m->unk_00 = 0xFFFFFFFF;
        m->lives = e->lives[j];
        m->next = j + 1 < EMITTERS ? &e->emitters[j + 1] : NULL;
    }
    for (int k = 0; k < 4; k++) {
        e->indices[k][0] = 0x7FFF;
        e->indices[k][1] = 0x7FFF;
    }
    for (int k = 0; k < PARTICLES; k++) {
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
        EnginePrim* p = &e->prim;
        p->flags = 0x223;
        p->material = g_ParticleTex[0x1C / 2];
        p->unk_06 = 0x80;
        p->height = 10.0f;
        p->width = 10.0f;
        p->color[2] = 0xFF;
        p->color[1] = 0xFF;
        p->color[0] = 0xFF;
        p->color[3] = 0x80;
        p->uv = RE_ADDR(0x00559DC4);
        p->indices = e->indices;
        p->unk_1e = 4;
        p->unk_1c = 0x40;
        p->size = 1.5f;
        p->sizeY = (f32)((long double)p->size * (4.0f / 3.0f));
        p->emitters = e->emitters;
        p->unk_34 = 0;
        p->unk_32 = 0;
        p->unk_30 = 0;
        p->unk_48 = 0x1FF;
        p->unk_4a = 0x1FF;
        p->unk_4c = 0x1F;
        p->unk_50 = 0xFF01;
        p->unk_52 = 0xFF01;
        p->unk_54 = 0xF;
        HalObject* object = (HalObject*)e->obj;
        hal_ClearObjectViewFlags(object);
        e->objectPtr = &e->object;
        e->object = object;
        *(u32*)(e->obj + 8) = 0x320200;
        *(EnginePrim* P32*)(e->obj + 0x20) = p;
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
        HalObject* P32 own;
        ModelObjectName* o = Model_GetObject(g_Engines->inst, name, &own);
        if (o == NULL)
            break;
        g_Engines->nodes[i] = &g_Engines->inst->nodes[(u8)o->name[7]];
        g_Engines->count++;
        const s16* v = *(const s16* P32 const*)((const u8*)o->object + 0x24);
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
        Node_WorldMatrix(&world, g_Engines->nodes[i]);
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
        e->prim.frameTime = *(const f32*)((const u8*)views + 0x290);
        Frame_ToMatrixScaled(&e->matrix, &g_Engines->frame, &scale);
        Engine* P32* head = (Engine* P32*)((u8*)views + 0x14);
        e->next = *head;
        *head = e;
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
