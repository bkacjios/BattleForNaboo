// Setting up the effect system: models, textures, primitives and pools.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "craft/secondary.h"
#include "main/sfx_bursts.h"
#include "main/hal_helper.h"
#include "main/particle.h"
#include "main/fireworks.h"
#include "main/model.h"
#include "main/random.h"
#include "main/sfx.h"

#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)
#define g_Gravity          RE_GLOBAL(0x005423F0, f32)
RE_VAR(0x00559B84, u16* P32, g_ParticleTex);
#define g_ExplosionFrames  RE_ARRAY(0x0054CD70, u16)
#define g_ShockModelNames  RE_ARRAY(0x00532550, const char* P32)
RE_VAR(0x005587AC, ModelDef* P32[4], g_ShockModels);
RE_VAR_DEF(0x005587AC, 0x10, ModelDef* P32[4], g_ShockModels);
RE_VAR(0x005587BC, HalObject* P32[20], g_ShockFrames);
RE_VAR_DEF(0x005587BC, 0x50, HalObject* P32[20], g_ShockFrames);
#define g_WaterLoaded      RE_GLOBAL(0x00559728, u8)
RE_VAR(0x00559720, ModelDef* P32, g_WaterModel);
RE_VAR_DEF(0x00559720, 4, ModelDef* P32, g_WaterModel);
RE_VAR(0x0055986C, ModelDef* P32, g_WakeModel);
#define g_WaterFrames      RE_ARRAY(0x00559730, u16)
RE_VAR(0x005598BC, HalObject* P32[6], g_WaterCopies);
RE_VAR_DEF(0x005598BC, 0x18, HalObject* P32[6], g_WaterCopies);
RE_VAR(0x005598D4, HalObject* P32[6], g_WakeCopies);
#define g_SmokeForce       RE_GLOBAL(0x00559848, ParticleForce)
#define g_DustForce        RE_GLOBAL(0x00559870, ParticleForce)
#define g_WakeShadowTime   RE_GLOBAL(0x00559894, f32)
#define g_SplashForce      RE_GLOBAL(0x00559898, ParticleForce)
RE_VAR(0x00558590, GlowTable* P32, g_GlowData);
RE_VAR_DEF(0x00558590, 4, GlowTable* P32, g_GlowData);

// The strip of seven polygons that all effects of one kind share.
typedef struct StripPoly {
    u32 flags;                  // HALPOLY_
    u32 layout;
    u32 material;               // +08 in the upper half
    u16 index[4];               // +0c
    s16 uv[4][2];               // +14
    u8 rgba[4][4];              // +24
} StripPoly;                    // 0x34

typedef struct Strip {
    HalNode node;
    HalNodeData data;           // +10
    HalObject object;           // +44
    HalMesh mesh;               // +94
    StripPoly polys[7];         // +a4
} Strip;
_Static_assert(__builtin_offsetof(Strip, polys) == 0xa4, "Strip");
_Static_assert(sizeof(Strip) == 0x210, "Strip");

#define g_Strip            RE_GLOBAL(0x00558598, Strip)

#define g_GlowStamp        RE_GLOBAL(0x00559318, u32)
#define g_GlowFrameFreeCount   RE_GLOBAL(0x0055931C, u16)
RE_VAR(0x00559320, u16* P32, g_GlowFrameFree);
#define g_Unk559324        RE_GLOBAL(0x00559324, u32)
#define g_GlowSetCount   RE_GLOBAL(0x00559328, u32)
#define g_GlowFree         RE_ARRAY(0x0055932C, u8)
#define g_GlowFreeCount    RE_GLOBAL(0x00558810, u8)
RE_VAR(0x00558594, void* P32, g_GlowFrames);
RE_VAR_DEF(0x00558594, 4, void* P32, g_GlowFrames);

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject * obj));
RE_FUNC(0x004DDD90, void, __cdecl, Sfx_Unk_4DDD90, (void));

// The pools of the model glows (main/glows.c).
void __cdecl Sfx_InitPools(void)
{
    g_GlowStamp = 0xFFFFFFFF;
    g_GlowFrameFreeCount = 0x80;
    for (u32* e = RE_ARRAY(0x00532908, u32); e < RE_ARRAY(0x00532998, u32); e += 6) {
        e[0] = e[-4];
        e[1] = 0;
    }
    for (s32 i = 0; i < 0x40; i++)
        g_GlowFree[i] = (u8)i;
    g_GlowFreeCount = 0x40;
    g_GlowFrames = gsys_malloc(0x1800, 0);
    g_GlowFrameFree = gsys_malloc(g_GlowFrameFreeCount * 2, 0);
    for (s32 i = 0; i < g_GlowFrameFreeCount; i++)
        g_GlowFrameFree[i] = (u16)i;
    g_GlowSetCount = 0;
}
RE_HOOK(0x004D5D30, Sfx_InitPools);

// A random component in -256..255.
static f32 RandomComponent(s32 mask)
{
    return (f32)((double)(s16)(Random_Next() & mask) - 256.0f);
}

void __cdecl Sfx_Init(void)
{
    Model_LoadPackage("genrc/sfx", NULL, 0, 0, 0, 0, 0);
    if (g_StartLevel == 0x14)
        Model_LoadPackage("genrc/sfx2", NULL, 0, 0, 0, 0, 0);
    for (s32 i = 0; i < 4; i++)
        g_ShockModels[i] = Model_FindSimple(g_ShockModelNames[i]);
    Sfx_CreateColorCopies(g_ShockFrames, g_ShockModelNames[2], g_ExplosionFrames, 0x14);
    g_Strip.node.children = NULL;
    g_Strip.node.prev = NULL;
    g_Strip.node.next = NULL;
    g_Strip.data.objects = &g_Strip.object;
    hal_MtxIdentity(&g_Strip.data.local);
    g_Strip.object.next = NULL;
    g_Strip.object.source = NULL;
    g_Strip.object.flags = 0x100000;
    g_Strip.object.renderFlags = 0;
    g_Strip.object.lights = NULL;
    g_Strip.object.prims = &g_Strip.mesh;
    g_Strip.object.verts = NULL;
    g_Strip.object.normals = NULL;
    g_Strip.object.numVerts = 0x10;
    hal_ClearObjectViewFlags(&g_Strip.object);
    u32 material = (u32)g_ParticleTex[17] << 16;
    g_Strip.mesh.unk_04 = 0;
    g_Strip.mesh.next = NULL;
    g_Strip.mesh.polys = (u32*)g_Strip.polys;
    g_Strip.mesh.numPolys = 0;
    StripPoly* e = g_Strip.polys;
    for (s32 v = 0x6000; v > -0x1000; v -= 0x1000, e++) {
        s16 upper = (s16)((v + 0x1000) / 7);
        s16 lower = (s16)(v / 7);
        e->material = material;
        e->flags = 0x9E;
        e->layout = 0x0D0C9005;
        e->uv[3][0] = 0;
        e->uv[1][1] = upper;
        e->uv[0][1] = upper;
        e->uv[0][0] = 0;
        e->rgba[0][0] = 0xFF;
        e->uv[3][1] = lower;
        e->uv[2][1] = lower;
        e->uv[2][0] = 0x1000;
        e->uv[1][0] = 0x1000;
        for (s32 i = 1; i < 16; i++)
            ((u8*)e->rgba)[i] = 0xFF;
    }
    g_Unk559324 = 0;
    Sfx_InitPools();
    Sfx_Unk_4DDD90();
    Secondary_InitPalette();

    // Vertices of the glows: 128 directions, then the same number with a random length.
    g_GlowData = gsys_malloc(sizeof(GlowTable), 0);
    s16* unit = g_GlowData->dirs[0];
    s16* scaled = g_GlowData->points[0];
    for (s32 n = 0; n < 0x80; n++, unit += 4, scaled += 4) {
        HalVec3 v;
        v.x = RandomComponent(0x1FF);
        v.y = RandomComponent(0x1FF);
        v.z = RandomComponent(0xFF);
        hal_VecNormalize(&v);
        unit[0] = (s16)(s32)((double)v.x * 256.0f);
        unit[1] = (s16)(s32)((double)v.y * 256.0f);
        unit[2] = (s16)(s32)((double)v.z * 256.0f);
        ((u8*)unit)[7] = Random_Next() & 0xC;
        ((u8*)unit)[6] = Random_Next() & 0xC;
        v.x = RandomComponent(0x1FF);
        v.y = RandomComponent(0x1FF);
        v.z = RandomComponent(0x1FF);
        hal_VecNormalize(&v);
        double len = (double)(s32)((Random_Next() & 0x7F) + 0x80);
        scaled[0] = (s16)(s32)(len * v.x);
        scaled[1] = (s16)(s32)(len * v.y);
        scaled[2] = (s16)(s32)(len * v.z);
        ((u8*)scaled)[7] = Random_Next() & 0xC;
        ((u8*)scaled)[6] = Random_Next() & 0xC;
    }
    // Four grey vertex colours and four texture coordinates.
    for (s32 i = 0; i < 4; i++) {
        g_GlowData->colors[i][2] = (u8)(0xFF - (Random_Next() & 0x3F));
        g_GlowData->colors[i][1] = g_GlowData->colors[i][2];
        g_GlowData->colors[i][0] = g_GlowData->colors[i][1];
        g_GlowData->colors[i][3] = 0xFF;
        g_GlowData->uv[i][1] = (u16)(0x7FFF - (Random_Next() & 0x7FF));
        g_GlowData->uv[i][0] = g_GlowData->uv[i][1];
    }
}
RE_HOOK(0x004D5810, Sfx_Init);

void __cdecl Sfx_InitWater(void)
{
    g_WakeShadowTime = 0.0f;
    g_DustForce.isPoint = 0;
    g_DustForce.accel.x = 0.0f;
    g_DustForce.accel.z = 0.0f;
    g_SplashForce.isPoint = 0;
    g_SplashForce.accel.x = 0.0f;
    g_DustForce.accel.y = (f32)((double)g_Gravity + g_Gravity);
    g_SplashForce.accel.z = 0.0f;
    g_SmokeForce.isPoint = 0;
    g_SmokeForce.accel.x = 0.0f;
    g_SmokeForce.accel.z = 0.0f;
    g_SplashForce.accel.y = (f32)((double)g_Gravity * 1.5f);
    g_SmokeForce.accel.y = (f32)((double)g_Gravity * 0.5f);
    Sfx_InitBurstQuads();
    Model_LoadPackage("genrc/wtrspr", NULL, 0, 0, 0, 0, 0);
    g_WaterModel = Model_FindSimple("wtrspray");
    Texture_LoadSet("genrc/wtrspr_ANM", "waterspray", g_WaterFrames, 0, 0, NULL);
    Sfx_CreateColorCopies(g_WaterCopies, "wtrspray", g_WaterFrames, 6);
    g_WakeModel = Model_FindSimple("wake");
    Sfx_CreateColorCopies(g_WakeCopies, "wake", g_WaterFrames, 6);
    g_WaterLoaded = 1;
    if (g_StartLevel == 1 || g_StartLevel == 0xF)
        Fireworks_InitSparks();
}
RE_HOOK(0x004D5E00, Sfx_InitWater);
