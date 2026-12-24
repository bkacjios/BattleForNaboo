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

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_SurfaceHeight, (void* out, f32 x, f32 z));
RE_FUNC(0x00492C60, u8, __thiscall, Players_IsLinedUp, (Players* p, u32 n, const void* frame));
RE_FUNC(0x00492DC0, u8, __thiscall, Players_IsNear, (Players* p, u32 n, const HalVec3* pos));
RE_FUNC(0x00492E40, void, __thiscall, Players_Follow, (Players* p, u32 n, const HalVec3* lead, f32 dt));

u8 __thiscall Players_UpdateHangar(Players* p, u32 n, f32 dt);
u8 __fastcall Craft_ProbeGround(const CraftObj* v, const HalVec3* dir, HalVec3* out);

// The flight of craft n into and out of a hangar: a craft that flies up to an open door is taken in (0x800000),
// comes back as the chosen craft (0x1000000) and flies out on its own (0x2000000). Returns 1 while the hangar
// has the craft.
u8 __thiscall Players_UpdateHangar(Players* p, u32 n, f32 dt)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = (n < 2 ? p->craft[n] : NULL)->obj;
    if (!Hangar_Count() || (u8)GameLoop_IsEnding())
        return 0;
    u8 block[0x30];
    Hangar_GetPlace(0, block);    // the copy is not used
    u32 flags = c->statusFlags;
    if ((flags & CRAFTST_DYING) || (flags & CRAFTST_EXPLODED))
        return 0;

    if (flags & CRAFTST_LEAVES_HANGAR) {
        v->speed = g_StartLevel == 0xd ? 15.0f : 20.0f;
        v->body.vel = v->body.frame.fwd;
        long double speed = v->speed;
        v->body.vel.x = hal_Rounded(speed * v->body.vel.x);
        v->body.vel.y = hal_Rounded(speed * v->body.vel.y);
        v->body.vel.z = hal_Rounded(speed * v->body.vel.z);
        v->body.frame.pos.x = hal_Rounded((long double)dt * v->body.vel.x + v->body.frame.pos.x);
        v->body.frame.pos.y = hal_Rounded((long double)dt * v->body.vel.y + v->body.frame.pos.y);
        v->body.frame.pos.z = hal_Rounded((long double)dt * v->body.vel.z + v->body.frame.pos.z);
        long double left = (long double)g_HangarTimer - dt;
        g_HangarTimer = hal_Rounded(left);
        if (!(left > 0.0f))
            c->statusFlags &= ~(CRAFTST_IN_HANGAR | CRAFTST_LEAVES_HANGAR);
        return 1;
    }

    if (flags & CRAFTST_CHANGES_CRAFT) {
        u8 choice = Hangar_GetChoice();
        u8 other = choice == 0;
        if (!Hangar_CraftFits(c, other))
            other = choice;
        v->hangarChoice = choice;
        v->hangarOther = other;
        void* door[2];
        Hangar_GetLocators(v->hangar, c->craftType, &door[0], &door[1]);
        const void* from = door[other];
        if (!from)
            from = door[choice];
        u32* kept = (u32*)&v->door;
        for (s32 i = 0; i < 12; i++)
            kept[i] = ((const u32*)from)[i];
        HalMatrix m;
        HalQuat q;
        Frame_ToMatrix(&m, &v->door.frame, 1.0f);
        hal_QuatFromMtx(&m, &q);
        v->quat = q;
        Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
        v->body.frame.pos = v->door.frame.pos;
        c->statusFlags = (c->statusFlags & ~(u32)CRAFTST_CHANGES_CRAFT) | CRAFTST_LEAVES_HANGAR;
        g_HangarTimer = 10.0f;
        return 1;
    }

    if ((flags & CRAFTST_IN_HANGAR) && Players_IsNear(p, n, &v->door.frame.pos)) {
        c->statusFlags |= CRAFTST_CHANGES_CRAFT;
        Hangar_Open(v->hangar, v->doorSide, 0);
        return 1;
    }

    if (!(c->statusFlags & CRAFTST_IN_HANGAR)) {
        u32 i = 0;
        u32 frame[12];
        u8 which = 0;
        u8 found = 0;
        for (; i < Hangar_Count(); i++) {
            if (!Hangar_IsOpen(i))
                continue;
            void* door0;
            void* door1;
            Hangar_GetLocators(i, c->craftType, &door0, &door1);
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
        long double z = (long double)at[2] - v->body.frame.pos.z, y = (long double)at[1] - v->body.frame.pos.y,
                    x = (long double)at[0] - v->body.frame.pos.x;
        if (!(__builtin_sqrtl(x * x + y * y + z * z) < 80.0f) && !(g_HangarTimer >= 2.0f))
            return 0;
        c->statusFlags |= CRAFTST_IN_HANGAR;
        __builtin_memcpy(&v->door, frame, sizeof frame);
        v->doorSide = which;
        v->hangar = i;
        Camera_StartFlyby(n, v->id, &v->door);
    }
    if (c->statusFlags & CRAFTST_IN_HANGAR)
        Players_Follow(p, n, &v->door.frame.pos, dt);
    return 1;
}
RE_HOOK(0x00493370, Players_UpdateHangar);

// Looks at the ground at one point. Where it is no floor to stand on, takes its normal into `out`; returns 1 when
// the ground there also rises against `dir`, which ends the probes with its level part in `out`.
static u8 Probe_At(f32 x, f32 z, const HalVec3* dir, HalVec3* out, u8* steep, u8 both)
{
    CollideHit hit;
    Terrain_SurfaceHeight(&hit, x, z);
    u8 other = hit.type != 3, flat = !(hit.normal.y >= 0.9f);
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
u8 __fastcall Craft_ProbeGround(const CraftObj* v, const HalVec3* dir, HalVec3* out)
{
    u8 steep = 0;
    if (Probe_At(v->body.frame.pos.x, v->body.frame.pos.z, dir, out, &steep, 0))
        return steep;
    if (Probe_At(hal_Rounded((long double)v->body.frame.fwd.x * 4.0f + v->body.frame.pos.x),
                 hal_Rounded((long double)v->body.frame.fwd.z * 4.0f + v->body.frame.pos.z), dir, out, &steep, 0))
        return steep;
    if (Probe_At(hal_Rounded((long double)v->body.frame.pos.x - (long double)v->body.frame.fwd.x * 3.0f),
                 hal_Rounded((long double)v->body.frame.pos.z - (long double)v->body.frame.fwd.z * 3.0f), dir, out, &steep, 0))
        return steep;
    // Quirk: this side only counts when it is both something else than a floor and sloped.
    if (Probe_At(hal_Rounded((long double)v->right.x * 3.0f + v->body.frame.pos.x),
                 hal_Rounded((long double)v->right.z * 3.0f + v->body.frame.pos.z), dir, out, &steep, 1))
        return steep;
    Probe_At(hal_Rounded((long double)v->body.frame.pos.x - (long double)v->right.x * 3.0f),
             hal_Rounded((long double)v->body.frame.pos.z - (long double)v->right.z * 3.0f), dir, out, &steep, 0);
    return steep;
}
RE_HOOK(0x00493AD0, Craft_ProbeGround);
