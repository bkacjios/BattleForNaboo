// The pool of sprite objects behind the sprays. main/fx_misc.c allocates and frees it; the points are never freed.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/random.h"
#include "main/sfx_local.h"
#include "main/spray.h"

enum { SPRAYS = 32, SPRAY_POINTS = 32 };

typedef struct SprayObj {
    u8 unk_00[8];
    FxLink link;                    // +08
    HalHeightmap prim;              // +9c
    u8 unk_fc[0x20];
} SprayObj;                         // 0x11c
RE_CHECK_LAYOUT32(sizeof(SprayObj) == 0x11c, "SprayObj");

typedef s16 SprayPoint[4];
RE_VAR(0x0055D280, SprayPoint*, g_SprayPoints);
RE_VAR_DEF(0x0055D280, 4, SprayPoint*, g_SprayPoints);

void __fastcall Spray_RandomPoints(s16 (*points)[4], s32 count, f32 low, f32 high)
{
    if (count <= 0)
        return;
    f32 span = (f32)((long double)high - low);
    for (s32 i = 0; i < count; i++) {
        HalVec3 v;
        v.x = (f32)((long double)(s16)(Random_Next() & 0xFF) * 0.0039f - 0.5f);
        v.y = (f32)((long double)(s16)(Random_Next() & 0xFF) * 0.0039f - 0.5f);
        v.z = (f32)((long double)(s16)(Random_Next() & 0xFF) * 0.0039f - 0.5f);
        hal_VecNormalize(&v);
        points[i][0] = (s16)(s32)(((long double)span * v.x + low) * 256.0f);
        points[i][1] = (s16)(s32)(((long double)span * v.y + low) * 256.0f);
        points[i][2] = (s16)(s32)(((long double)span * v.z + low) * 256.0f);
        u16 high8 = Random_Next() & 0xC;
        points[i][3] = (s16)(high8 << 8 | (Random_Next() & 0xC));
    }
}
RE_HOOK(0x004EF7A0, Spray_RandomPoints);

void* __cdecl Spray_Alloc(void)
{
    SprayObj* pool = gsys_malloc(SPRAYS * sizeof(SprayObj) + 4, 0);
    memset(pool, 0, SPRAYS * sizeof(SprayObj) + 4);
    for (int i = 0; i < SPRAYS; i++) {
        SprayObj* s = &pool[i];
        s->link.unk_0c = &s->link.object;
        s->link.object = &s->link.obj;
        s->link.obj.prims = &s->prim;
        s->link.obj.flags = FXOBJ_POINTS;
    }
    g_SprayPoints = gsys_malloc(SPRAY_POINTS * sizeof(SprayPoint), 0);
    Spray_RandomPoints(g_SprayPoints, SPRAY_POINTS, 0.0f, 10.0f);
    return pool;
}
RE_HOOK(0x004EF6B0, Spray_Alloc);
