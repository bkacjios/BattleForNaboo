// The sky: its fog and light settings, the chain of the segments in view and a direction from three angles.
#include "re/hook.h"
#include "hal/hal.h"
#include "world/level_params.h"

#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_DetailLevel     RE_GLOBAL(0x00542FB4, u8)
#define g_SkyColour       RE_ARRAY(0x00521BC0, u8)             // [4]
#define g_SkyUnk_521bbc   RE_GLOBAL(0x00521BBC, u32)
#define g_FlareSettings   ((u8*)RE_ADDR(0x0054A1A8))

// The level table as far as the sky reads it.
typedef struct SkyParams {
    u8 unk_00[8];
    f32 distance[5];            /* +0x08 five fog distances */
    u32 unk_1c;
    u8 colour[4];               /* +0x20 */
    u32 unk_24;
    u8 unk_28[0x38];
} SkyParams;                    /* 0x60, a LevelParams */

#define g_SkyParams       RE_ARRAY(0x00528130, const SkyParams)

RE_FUNC(0x00478010, void, __fastcall, Flare_Init_478010, (void* settings));


typedef struct SkyLink {
    struct SkyLink* P32 next;       /* +0x00 */
    u8 unk_04[0x4c];
} SkyLink;                      /* 0x50 */

typedef struct SkyRing {
    u8 unk_00[0x1c];
    u8* P32 head;                   /* +0x1c the chain starts at *(head + 0x1c) */
    SkyLink first[8];           /* +0x20 */
    SkyLink second[8];          /* +0x2a0 */
} SkyRing;

// Links the segments the view looks at (all eight when it looks nearly straight up or down).
void __fastcall Sky_LinkVisible(const u8* view, SkyRing* ring)
{
    const HalVec3* fwd = (const HalVec3*)(view + 0xc);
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
        ring->first[n].next = &ring->second[n];
        ring->second[n].next = i == b ? NULL : &ring->first[(i + 1) & 7];
    }
    // Behind the object of the dome model, which has the matrix.
    **(SkyLink* P32* P32*)(ring->head + 0x1c) = &ring->first[a & 7];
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

// Sets the sky node of a level up; with the detail level 2 everything is 5 farther.
void __fastcall Sky_Create(u8* node)
{
    for (s32 i = 0; i < 5; i++) {
        s32 extra = g_DetailLevel == 2 ? 5 : 0;
        RE_AT(node + 0x94 + i * 4, f32) = hal_Rounded((long double)extra + g_SkyParams[g_StartLevel].distance[i]);
    }
    const SkyParams* p = &g_SkyParams[g_StartLevel];
    RE_AT(node + 0xa8, u32) = p->unk_1c;
    for (s32 i = 0; i < 4; i++)
        g_SkyColour[i] = p->colour[i];
    g_SkyUnk_521bbc = p->unk_24;
    u8* f = (u8*)g_FlareSettings;
    f[2] = 0x7d;
    f[3] = 0x65;
    f[0x10] = 0x64;
    RE_AT(f + 4, f32) = 4.0f;
    f[0x11] = 0x32;
    f[0x12] = 0x7d;
    f[0x13] = 0x5a;
    f[0x14] = 0xb2;
    RE_AT(f + 8, f32) = 50.0f;
    f[0x15] = 0x51;
    f[0x16] = 1;
    RE_AT(f + 0xc, u32) = 0;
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
