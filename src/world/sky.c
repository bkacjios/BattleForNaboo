// The chain of the sky segments in view, and a direction from three angles.
#include "re/hook.h"
#include "hal/hal.h"

typedef struct SkyLink {
    struct SkyLink* next;       /* +0x00 */
    u8 unk_04[0x4c];
} SkyLink;                      /* 0x50 */

typedef struct SkyRing {
    u8 unk_00[0x1c];
    u8* head;                   /* +0x1c the chain starts at *(head + 0x1c) */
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
    *(SkyLink**)(ring->head + 0x1c) = &ring->first[a & 7];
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
