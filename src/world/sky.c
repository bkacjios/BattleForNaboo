// The sky: its fog and light settings, the chain of the segments in view and a direction from three angles.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "world/ground.h"
#include "world/level_params.h"
#include "world/terrain_local.h"
#include "world/weather.h"

#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_DetailLevel     RE_GLOBAL(0x00542FB4, u8)
#define g_SkyColour       RE_ARRAY(0x00521BC0, u8)             // [4]
#define g_ShadeScale      RE_GLOBAL(0x00521BBC, f32)
#define g_FlareSettings   ((FogSettings*)RE_ADDR(0x0054A1A8))

// The level table as far as the sky reads it.
typedef struct SkyParams {
    u8 unk_00[8];
    f32 distance[5];            /* +0x08 five fog distances */
    u32 sink;
    u8 colour[4];               /* +0x20 */
    f32 shadeScale;
    u8 unk_28[0x38];
} SkyParams;                    /* 0x60, a LevelParams */

#define g_SkyParams       RE_ARRAY(0x00528130, const SkyParams)

RE_FUNC(0x00478010, void, __fastcall, Flare_Init_478010, (void* settings));

// Links the segments the view looks at (all eight when it looks nearly straight up or down).
void __fastcall Sky_LinkVisible(const ObjFrame* view, Sky* sky)
{
    const HalVec3* fwd = &view->fwd;
    s32 a, b;
    if (__builtin_fabsf(fwd->y) > (double)0.7f) {
        a = 0;
        b = 7;
    } else {
        a = ((s32)((long double)Math_Atan2(fwd->x, fwd->z) * 1.2732395f) & 7) - 2;
        b = a + 4;
    }
    for (s32 i = a; i <= b; i++) {
        s32 n = i & 7;
        sky->sectors[n].next = &sky->sectors[SKY_SECTORS + n];
        sky->sectors[SKY_SECTORS + n].next = i == b ? NULL : &sky->sectors[(i + 1) & 7];
    }
    // Behind the object of the dome model, which has the matrix.
    sky->inst->nodes[0].node.data->objects = &sky->sectors[a & 7];
}
RE_HOOK(0x0047F210, Sky_LinkVisible);

// (0, 0, 1) turned about x, then z, then y. The first angle is not used.
void __fastcall Vec_FromAngles(HalVec3* out, u32 unused, f32 unused2, f32 pitch, f32 yaw, f32 roll)
{
    HalVec3 v = { 0.0f, 0.0f, 1.0f };
    HalMatrix m;
    hal_MtxSetScale(&m, 1000.0f, 1000.0f, 1000.0f);
    hal_MtxRotateX(&m, pitch);
    hal_MtxRotateZ(&m, roll);
    hal_MtxRotateY(&m, yaw);
    hal_MtxRotateVector(&m, &v, out);
}
RE_HOOK(0x0047F2E0, Vec_FromAngles);

// Sets the distances of a level and its fog up; with the detail level 2 everything is 5 farther.
void __fastcall Sky_Create(GroundNode* node)
{
    for (s32 i = 0; i < 5; i++) {
        s32 extra = g_DetailLevel == 2 ? 5 : 0;
        node->distance[i] = hal_Rounded((long double)extra + g_SkyParams[g_StartLevel].distance[i]);
    }
    const SkyParams* p = &g_SkyParams[g_StartLevel];
    *(u32*)&node->sink = p->sink;
    for (s32 i = 0; i < 4; i++)
        g_SkyColour[i] = p->colour[i];
    g_ShadeScale = p->shadeScale;
    FogSettings* f = g_FlareSettings;
    f->red = 0x7d;
    f->green = 0x65;
    f->blue = 0x64;
    f->start = 4.0f;
    f->amount = 0x32;
    f->farRgb[0] = 0x7d;
    f->farRgb[1] = 0x5a;
    f->farRgb[2] = 0xb2;
    f->end = 50.0f;
    f->farAmount = 0x51;
    f->smooth = 1;
    *(u32*)&f->time = 0;
    Flare_Init_478010(g_FlareSettings);
}
RE_HOOK(0x00480140, Sky_Create);

// Two entries of a table that do nothing.
u32 __cdecl Sky_Nothing_47FFD0(void)
{
    return 0;
}
RE_HOOK(0x0047FFD0, Sky_Nothing_47FFD0);

u32 __cdecl Sky_Nothing_47FFF0(void)
{
    return 0;
}
RE_HOOK(0x0047FFF0, Sky_Nothing_47FFF0);
