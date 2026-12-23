// Landing in a hangar in flight (to change craft) and the probes of the ground around a landed craft.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/frame.h"
#include "main/hangar.h"
#include "main/gameloop.h"
#include "main/fx_misc.h"
#include "camera/camera_update.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "world/move.h"

#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_HangarTimer    RE_GLOBAL(0x0054CA44, f32)

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x00492C60, u8, __thiscall, Players_IsLinedUp, (Players* p, u32 n, const void* frame));
RE_FUNC(0x00492DC0, u8, __thiscall, Players_IsNear, (Players* p, u32 n, const HalVec3* pos));
RE_FUNC(0x00492E40, void, __thiscall, Players_Follow, (Players* p, u32 n, const HalVec3* lead, f32 dt));

u8 __thiscall Players_UpdateHangar(Players* p, u32 n, f32 dt);
u8 __fastcall Craft_ProbeGround(const u8* v, const HalVec3* dir, HalVec3* out);

// The flight of craft n into and out of a hangar: a craft that flies up to an open door is taken in (0x800000),
// comes back as the chosen craft (0x1000000) and flies out on its own (0x2000000). Returns 1 while the hangar
// has the craft.
u8 __thiscall Players_UpdateHangar(Players* p, u32 n, f32 dt)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    u8* v = Players_Vars(n < 2 ? p->craft[n] : NULL);
    if (!Hangar_Count() || (u8)GameLoop_IsEnding())
        return 0;
    u8 block[0x30];
    Unk_4E8FD0_CopyPlayer(0, block);    // the copy is not used
    u32 flags = c->unk_120;
    if ((flags & 0x100000) || (flags & 0x80000))
        return 0;

    if (flags & 0x2000000) {
        VF(0x78) = g_StartLevel == 0xd ? 15.0f : 20.0f;
        V3(0x24) = V3(0xc);
        long double speed = VF(0x78);
        VF(0x24) = hal_Rounded(speed * VF(0x24));
        VF(0x28) = hal_Rounded(speed * VF(0x28));
        VF(0x2c) = hal_Rounded(speed * VF(0x2c));
        VF(0) = hal_Rounded((long double)dt * VF(0x24) + VF(0));
        VF(4) = hal_Rounded((long double)dt * VF(0x28) + VF(4));
        VF(8) = hal_Rounded((long double)dt * VF(0x2c) + VF(8));
        long double left = (long double)g_HangarTimer - dt;
        g_HangarTimer = hal_Rounded(left);
        if (!(left > 0.0f))
            c->unk_120 &= 0xfd7fffff;
        return 1;
    }

    if (flags & 0x1000000) {
        u8 choice = Hangar_GetChoice();
        u8 other = choice == 0;
        if (!Hangar_CraftFits((const u8*)c, other))
            other = choice;
        v[0x37e] = choice;
        v[0x37d] = other;
        void* P32 door[2];
        Hangar_GetLocators(VU(0x378), c->type, &door[0], &door[1]);
        const void* from = door[other];
        if (!from)
            from = door[choice];
        u32* kept = (u32*)(v + 0x348);
        for (s32 i = 0; i < 12; i++)
            kept[i] = ((const u32*)from)[i];
        HalMatrix m;
        HalQuat q;
        Frame_ToMatrix(&m, (const ObjFrame*)(v + 0x348), 1.0f);
        hal_QuatFromMtx(&m, &q);
        *(HalQuat*)(v + 0x68) = q;
        Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
        V3(0) = V3(0x348);
        c->unk_120 = (c->unk_120 & 0xfeffffff) | 0x2000000;
        g_HangarTimer = 10.0f;
        return 1;
    }

    if ((flags & 0x800000) && Players_IsNear(p, n, (const HalVec3*)(v + 0x348))) {
        c->unk_120 |= 0x1000000;
        Hangar_Open(VU(0x378), VB(0x37c), 0);
        return 1;
    }

    if (!(c->unk_120 & 0x800000)) {
        u32 i = 0;
        u32 frame[12];
        u8 which = 0;
        u8 found = 0;
        for (; i < Hangar_Count(); i++) {
            if (!Hangar_IsOpen(i))
                continue;
            void* P32 door0;
            void* P32 door1;
            Hangar_GetLocators(i, c->type, &door0, &door1);
            if (!door0 && !door1)
                return 0;
            if (door0) {
                found = Players_IsLinedUp(p, n, door0);
                __builtin_memcpy(frame, door0, sizeof frame);
                which = 0;
            }
            if (door1 && !(door0 && found)) {
                found = Players_IsLinedUp(p, n, door1);
                __builtin_memcpy(frame, door1, sizeof frame);
                which = 1;
            }
            if (found)
                break;
        }
        if (!found) {
            g_HangarTimer = 0.0f;
            return 0;
        }
        g_HangarTimer = hal_Rounded((long double)g_HangarTimer + dt);
        const f32* at = (const f32*)frame;
        long double z = (long double)at[2] - VF(8), y = (long double)at[1] - VF(4), x = (long double)at[0] - VF(0);
        if (!(__builtin_sqrtl(x * x + y * y + z * z) < 80.0f) && !(g_HangarTimer >= 2.0f))
            return 0;
        c->unk_120 |= 0x800000;
        __builtin_memcpy(v + 0x348, frame, sizeof frame);
        v[0x37c] = which;
        VU(0x378) = i;
        Camera_StartFlyby(n, VU(0x2f8), (const ObjBody*)(v + 0x348));
    }
    if (c->unk_120 & 0x800000)
        Players_Follow(p, n, (const HalVec3*)(v + 0x348), dt);
    return 1;
}
RE_HOOK(0x00493370, Players_UpdateHangar);

// Looks at the ground at one point. Where it is no floor to stand on, takes its normal into `out`; returns 1 when
// the ground there also rises against `dir`, which ends the probes with its level part in `out`.
static u8 Probe_At(f32 x, f32 z, const HalVec3* dir, HalVec3* out, u8* steep, u8 both)
{
    WorldHit hit;
    Terrain_Height2(&hit, x, z);
    u8 other = hit.unk_00 != 3, flat = !(hit.normal.y >= 0.9f);
    if (both ? !(other && flat) : !(other || flat))
        return 0;
    *out = hit.normal;
    out->y = 0.0f;
    if (!(__builtin_fabsl((long double)out->x) < 9.999999747378752e-05 &&
          __builtin_fabsl((long double)out->z) < 9.999999747378752e-05)) {
        *steep = 1;
        hal_VecNormalize(out);
        if ((long double)dir->z * out->z + (long double)dir->y * out->y + (long double)dir->x * out->x > 0.0f)
            return 1;
    }
    *out = hit.normal;
    return 0;
}

// Probes the ground under a craft, ahead of and behind it and to its sides. Returns 1 when some of it is no floor.
u8 __fastcall Craft_ProbeGround(const u8* v, const HalVec3* dir, HalVec3* out)
{
    u8 steep = 0;
    if (Probe_At(VF(0), VF(8), dir, out, &steep, 0))
        return steep;
    if (Probe_At(hal_Rounded((long double)VF(0xc) * 4.0f + VF(0)), hal_Rounded((long double)VF(0x14) * 4.0f + VF(8)), dir, out,
                 &steep, 0))
        return steep;
    if (Probe_At(hal_Rounded((long double)VF(0) - (long double)VF(0xc) * 3.0f),
                 hal_Rounded((long double)VF(8) - (long double)VF(0x14) * 3.0f), dir, out, &steep, 0))
        return steep;
    // Quirk: this side only counts when it is both something else than a floor and sloped.
    if (Probe_At(hal_Rounded((long double)VF(0x44) * 3.0f + VF(0)), hal_Rounded((long double)VF(0x4c) * 3.0f + VF(8)), dir, out,
                 &steep, 1))
        return steep;
    Probe_At(hal_Rounded((long double)VF(0) - (long double)VF(0x44) * 3.0f),
             hal_Rounded((long double)VF(8) - (long double)VF(0x4c) * 3.0f), dir, out, &steep, 0);
    return steep;
}
RE_HOOK(0x00493AD0, Craft_ProbeGround);
