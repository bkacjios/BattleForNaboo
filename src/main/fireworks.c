// Fireworks: the spark table, the colour ramps and the objects' spawn functions. The object handlers (0x4DC4D0,
// 0x4DCEA0, 0x4DD2B0) are still the original ones.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/fireworks.h"
#include "main/random.h"

#include <string.h>

#define g_Sparks        RE_GLOBAL(0x005598F0, FireworkSparks*)
#define g_AppUnk_543418 RE_GLOBAL(0x00543418, u8)
#define g_Fireworks     RE_GLOBAL(0x00559740, FireworkState)
#define g_Unk_559718    RE_GLOBAL(0x00559718, u32)
#define g_SlotTimes     RE_ARRAY(0x005597D0, f32)       // 6 slots of 0x14 bytes
#define g_EntryInit     RE_ARRAY(0x0051C060, u32)       // [15]

RE_FUNC(0x0042FB70, s32, __fastcall, msg_SendToList, (u32 list, s32 msg, void* data));
RE_FUNC(0x0042FE60, u32, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));
RE_FUNC(0x00484A80, void*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));

static f32 RandomByte(void)
{
    return (f32)(s32)(Random_Next() & 0xFF);
}

// The colour ramp of the sparks and 32 random directions. Returns 0 without memory, or if g_AppUnk_543418 is set.
u8 __cdecl Fireworks_InitSparks(void)
{
    if (g_AppUnk_543418 != 0) {
        g_Sparks = NULL;
        return 0;
    }
    g_Sparks = gsys_malloc(sizeof(FireworkSparks), 0);
    if (g_Sparks == NULL)
        return 0;
    for (int i = 0; i < 64; i++) {
        g_Sparks->ramp[i][1] = (u16)(0x6000 - i * 0x82);
        g_Sparks->ramp[i][0] = g_Sparks->ramp[i][1];
    }
    for (int i = 0; i < 32; i++) {
        HalVec3 v;
        v.x = (f32)((s32)(Random_Next() & 0xFF) * (double)0.0039f - 0.5);
        v.y = 0.0f;
        v.z = (f32)((s32)(Random_Next() & 0xFF) * (double)0.0039f - 0.5);
        hal_VecNormalize(&v);
        v.x = (f32)((double)RandomByte() * 0.0039f * v.x * 0.7f);
        v.y = (f32)((double)RandomByte() * 0.0039f * -0.25f);
        v.z = (f32)((double)RandomByte() * 0.0039f * v.z * 0.7f);
        g_Sparks->dir[i][0] = (s16)(s32)(v.x * 4096.0f);
        g_Sparks->dir[i][1] = (s16)(s32)(v.y * 4096.0f);
        g_Sparks->dir[i][2] = (s16)(s32)(v.z * 4096.0f);
        g_Sparks->drift[i][0] = 0;
        g_Sparks->drift[i][1] = (s16)(s32)((i * (double)0.03125f - 0.4f) * 4096.0f);
        g_Sparks->drift[i][2] = 0;
    }
    g_Sparks->count = 0;
    return 1;
}
RE_HOOK(0x004DC190, Fireworks_InitSparks);

void __cdecl Fireworks_FreeSparks(void)
{
    if (g_Sparks != NULL) {
        gsys_free(g_Sparks);
        g_Sparks = NULL;
    }
}
RE_HOOK(0x004DC410, Fireworks_FreeSparks);

u32 __fastcall Fireworks_Spawn(const HalVec3* pos, u32 a, u32 b, u32 c, u32 d)
{
    if (g_Sparks == NULL)
        return 0xFFFF;
    FireworkParams params = {*pos, a, d, b, c};
    u32 id = Obj_Create((void*)RE_CODE(0x004DC4D0), &params, 4, 10);
    g_Sparks->count++;
    return id;
}
RE_HOOK(0x004DC440, Fireworks_Spawn);

void __cdecl Fireworks_SendMsg2000(void)
{
    msg_SendToList(0, 0x2000, NULL);
}
RE_HOOK(0x004DCA70, Fireworks_SendMsg2000);

// Loads the colour ramps from "firework_PAL". The alpha of every ramp is the red of the first one.
void __cdecl Fireworks_Init(void)
{
    memset(&g_Fireworks, 0, sizeof(FireworkState));
    g_Fireworks.ramps = gsys_malloc(0x1000, 0);
    g_Fireworks.unk_08 = 5.0f;
    u8* palette = Data_LoadResourceEx("firework_PAL", 0);
    const u8* row = palette;
    for (int base = 0; base < 0x1000; base += 0x100) {
        f32 t = 0.0f;
        for (int i = 0; i < 64; i++) {
            Fireworks_SampleRamp(g_Fireworks.ramps + base + i * 4, row, t);
            t += 0.23809524f;
        }
        for (int i = 0; i < 64; i++)
            g_Fireworks.ramps[base + i * 4 + 3] = g_Fireworks.ramps[i * 4];
        row += 0x40;
    }
    gsys_free(palette);
    g_Fireworks.unk_88 = -4.0f;
    for (int i = 0; i < 15; i++) {
        g_Fireworks.entries[i].unk_00 = g_EntryInit[i];
        g_Fireworks.entries[i].unk_04 = 0;
    }
    g_Fireworks.loaded = 1;
    Fireworks_ClearSlots();
}
RE_HOOK(0x004DCBB0, Fireworks_Init);

void __cdecl Fireworks_ClearSlots(void)
{
    g_Unk_559718 = 0;
    for (int i = 0; i < 6; i++)
        g_SlotTimes[i * 5] = -1.0f;
}
RE_HOOK(0x004DCCE0, Fireworks_ClearSlots);

// The RGB colour at a position in a ramp of RGBA entries, interpolated.
void __fastcall Fireworks_SampleRamp(u8* out, const u8* palette, f32 index)
{
    s32 i = (s32)index;
    s32 frac = (s32)((index - (double)i) * 256.0f);
    const u8* a = palette + i * 4;
    if (frac == 0) {
        out[0] = a[0];
        out[1] = a[1];
        out[2] = a[2];
        return;
    }
    for (int c = 0; c < 3; c++)
        out[c] = (u8)(a[c] + (((a[c + 4] - a[c]) * frac) >> 8));
}
RE_HOOK(0x004DCD10, Fireworks_SampleRamp);

void __cdecl Fireworks_Free(void)
{
    g_Fireworks.loaded = 0;
    gsys_free(g_Fireworks.ramps);
}
RE_HOOK(0x004DCDF0, Fireworks_Free);

u32 __fastcall Fireworks_SpawnBurst(u32 a, const HalVec3* pos, u32 b, u32 c, u32 d, u32 e)
{
    FireworkBurstParams params = {a, e, *pos, b, d, 5.0f, c, e};
    return Obj_Create((void*)RE_CODE(0x004DCEA0), &params, 4, 10);
}
RE_HOOK(0x004DCE20, Fireworks_SpawnBurst);
