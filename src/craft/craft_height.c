// The height under a player craft and the slope of the ground there, which the craft rides on.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/room.h"
#include "main/frame.h"
#include "craft/players.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_LevelData      RE_GLOBAL(0x00544914, RoomLevel* P32)
#define g_PlayerCraft    RE_ARRAY(0x0054C700, CraftVars* P32)
#define g_DefaultHeight  RE_GLOBAL(0x0054C690, f32)    // the height where there is no ground at all

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (WorldHit* out, f32 x, f32 z));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, WorldHit* hit,
                                                       u32 flags));

#define VF(off)  RE_AT(v + (off), f32)
#define VU(off)  RE_AT(v + (off), u32)
#define V3(off)  RE_AT(v + (off), HalVec3)
#define ROOM     RE_AT(RE_AT(v + 0x30, u8* P32) + 0xe, u16)

static inline CraftVars* Craft_OfPlayer(u32 n)
{
    return n < 2 ? g_PlayerCraft[n] : NULL;
}

// The mean of four or five points of ground around the craft, for a level of hills (craft flag 0x100: `Terrain`) or
// with the collision of the ground, which also finds water and the ceiling.
static long double Craft_SampleTerrain(u8* v, WorldHit* out)
{
    WorldHit hit;
    long double h = Terrain_Height2(&hit, VF(0), VF(8));
    V3(0x134) = hit.normal;
    VF(0x130) = (f32)h;
    long double k = Craft_OfPlayer(VU(0x140))->type == 5 ? 0.5 : 0.0;
    f32 lift = hal_Rounded(k);
    f32 sum = hal_Rounded(k + h);
    if (!(hit.unk_00 == 3 && hit.normal.y >= 0.9f)) {
        out->normal = V3(0x120);
        out->pos = V3(0);
        out->pos.y = sum;
        return sum;
    }

    HalVec3 n = hit.normal;
    f32 count = 1.0f;
    // two points ahead and behind, two to the sides
    for (s32 i = 0; i < 4; i++) {
        const HalVec3* axis = (const HalVec3*)(v + (i < 2 ? 0xc : 0x44));
        HalVec3 p;
        if (!(i & 1)) {
            p.x = hal_Rounded((long double)axis->x + axis->x + VF(0));
            p.y = hal_Rounded((long double)axis->y + axis->y + VF(4));
            p.z = hal_Rounded((long double)axis->z + axis->z + VF(8));
        } else {
            p.x = hal_Rounded(VF(0) - ((long double)axis->x + axis->x));
            p.y = hal_Rounded(VF(4) - ((long double)axis->y + axis->y));
            p.z = hal_Rounded(VF(8) - ((long double)axis->z + axis->z));
        }
        f32 sample = hal_Rounded(Terrain_Height2(&hit, p.x, p.z) + lift);
        if (hit.unk_00 == 3 && hit.normal.y > 0.9f) {
            sum = hal_Rounded((long double)sample + sum);
            n.x = hal_Rounded((long double)hit.normal.x + n.x);
            n.y = hal_Rounded((long double)n.y + hit.normal.y);
            // the last sum is not stored before the division
            long double z = (long double)hit.normal.z + n.z;
            long double c = (long double)count + 1.0f;
            if (i == 3) {
                long double inv = 1.0f / c;
                sum = hal_Rounded(inv * sum);
                n.x = hal_Rounded(inv * n.x);
                n.y = hal_Rounded((long double)n.y * inv);
                n.z = hal_Rounded(z * inv);
                goto normalize;
            }
            n.z = hal_Rounded(z);
            count = hal_Rounded(c);
        }
    }
    {
        long double inv = 1.0f / (long double)count;
        sum = hal_Rounded(inv * sum);
        n.x = hal_Rounded(inv * n.x);
        n.y = hal_Rounded((long double)n.y * inv);
        n.z = hal_Rounded((long double)n.z * inv);
    }
normalize:
    hal_VecNormalize(&n);
    out->normal = n;
    out->pos = V3(0);
    out->pos.y = sum;
    return sum;
}

typedef struct {
    HalVec3 n;
    f32 count, height;
} Slope;

static inline void Slope_Add(Slope* s, const HalVec3* n)
{
    s->n.x = hal_Rounded((long double)n->x + s->n.x);
    s->n.y = hal_Rounded((long double)s->n.y + n->y);
    s->n.z = hal_Rounded((long double)n->z + s->n.z);
    s->count = hal_Rounded((long double)s->count + 1.0f);
}

static long double Craft_SampleGround(u8* v, WorldHit* out)
{
    Slope s = { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f };
    // Quirk: the wet flag is always the first player's.
    g_PlayerCraft[0]->unk_120 &= ~0x40000000u;
    WorldHit hit;
    long double first = Ground_Height((const HalVec3*)v, ROOM, &hit);
    V3(0x134) = hit.normal;
    VF(0x130) = (f32)first;

    u8 wet = 0;
    f32 waterY = 0.0f;
    HalVec3 fwd = V3(0xc);
    long double inv = 1.0f / __builtin_sqrtl((long double)fwd.y * fwd.y + (long double)fwd.x * fwd.x +
                                             (long double)fwd.z * fwd.z);
    f32 dx = hal_Rounded(inv * fwd.x), dz = hal_Rounded(inv * fwd.z);
    // four segments up and ahead, for water and whatever else is overhead
    for (s32 i = 0; i < 4; i++) {
        HalVec3 move;
        move.x = hal_Rounded((long double)dx * i * 60.0f);
        move.y = 20.0f;
        move.z = hal_Rounded((long double)dz * i * 60.0f);
        if (!Ground_HitSegment((const HalVec3*)v, &move, &hit, 0xff))
            continue;
        if (!(hit.unk_00 == 1 || hit.unk_00 == 2) || hit.normal.y >= -0.8f || hit.dist > 30.0f)
            continue;
        if (hit.unk_00 == 2) {
            hit.normal.x = hal_Rounded((long double)hit.normal.x * -1.0f);
            wet = 1;
            waterY = hit.pos.y;
            hit.normal.y = hal_Rounded((long double)hit.normal.y * -1.0f);
            hit.normal.z = hal_Rounded((long double)hit.normal.z * -1.0f);
        }
        Slope_Add(&s, &hit.normal);
        s.height = hal_Rounded((long double)hit.pos.y + s.height);
    }

    if (wet) {
        g_PlayerCraft[0]->unk_120 |= 0x40000000;
    } else {
        // two points to each side
        HalVec3 side = V3(0x44);
        side.y = 20.0f;
        for (s32 pass = 0; pass < 2; pass++) {
            for (s32 i = 1; i < 3; i++) {
                HalVec3 p;
                long double px = (long double)side.x * i;
                p.x = hal_Rounded(px + px);
                long double pz = (long double)i * side.z;
                p.x = hal_Rounded((long double)p.x + VF(0));
                p.y = hal_Rounded((long double)side.y + VF(4));
                p.z = hal_Rounded((pz + pz) + VF(8));
                f32 h = hal_Rounded(Terrain_Height2(&hit, p.x, p.z));
                if (!(hit.normal.y > 0.8f))
                    continue;
                long double z = (long double)p.z - VF(8), y = (long double)h - VF(4), x = (long double)p.x - VF(0);
                if (x * x + y * y + z * z > 900.0f)
                    continue;
                Slope_Add(&s, &hit.normal);
                s.height = hal_Rounded((long double)h + s.height);
            }
            side.x = hal_Rounded((long double)side.x * -1.0f);
            side.z = hal_Rounded((long double)side.z * -1.0f);
        }
    }

    if (s.count == 0.0f)
        return Ground_Height((const HalVec3*)v, ROOM, out);
    long double share = 1.0f / (long double)s.count;
    s.n.x = hal_Rounded(share * s.n.x);
    s.n.y = hal_Rounded((long double)s.n.y * share);
    s.n.z = hal_Rounded((long double)s.n.z * share);
    long double height = share * s.height;
    if (wet)
        height = waterY;
    out->normal = s.n;
    out->pos = V3(0);
    out->pos.y = (f32)height;
    return height;
}

// The height the craft rides at: of the ground or floor under it, or of the highest mount points of a craft with
// several. `out` gets the contact and its normal; the craft keeps the height and the normal at +0x130.
x87_ret __fastcall Craft_GetHeight(u8* v, WorldHit* out)
{
    if (!g_LevelHasRooms) {
        CraftVars* first = g_PlayerCraft[0];
        if (first->unk_120 & 4) {
            if ((u32)first->numMounts <= 1) {
                long double h = Ground_Height((const HalVec3*)v, ROOM, out);
                VF(0x130) = (f32)h;
                V3(0x134) = out->normal;
                return h;
            }
            HalMatrix m;
            Frame_ToMatrix(&m, (const ObjFrame*)v, 1.0f);
            f32 best = -9999999.0f;
            HalVec3 pt = { 0.0f, 0.0f, 0.0f };
            for (u32 i = 0; i < (u32)first->numMounts; i++) {
                hal_MtxTransformPoint(&m, &first->mount[i], &pt);
                WorldHit hit;
                long double h = Ground_Height(&pt, ROOM, &hit);
                // Quirk: the last mount point wins, not the highest.
                if (!(__builtin_fabsl(h - pt.y) >= 9999999.0)) {
                    best = (f32)h;
                    V3(0x120) = hit.normal;
                    if (out)
                        *out = hit;
                }
            }
            VF(0x130) = best;
            V3(0x134) = V3(0x120);
            return best;
        }
        if (Craft_OfPlayer(VU(0x140))->unk_120 & 8) {
            if (!g_HasGround) {
                if (out) {
                    out->normal.x = 0.0f;
                    out->normal.y = 1.0f;
                    out->normal.z = 0.0f;
                }
                VF(0x130) = g_DefaultHeight;
                V3(0x134) = (HalVec3){ 0.0f, 1.0f, 0.0f };
                return g_DefaultHeight;
            }
            if (Craft_OfPlayer(VU(0x140))->unk_120 & 0x100)
                return Craft_SampleTerrain(v, out);
            return Craft_SampleGround(v, out);
        }
    }

    long double h = Ground_Height((const HalVec3*)v, ROOM, out);
    if (!(h < -690000.0f || h > -690000.0f)) {
        if (g_LevelHasRooms && (Craft_OfPlayer(VU(0x140))->unk_120 & 8)) {
            HalVec3 pos;
            pos.x = (f32)((long double)VF(0) * 0.1f + g_LevelData->header->origin.x);
            pos.y = (f32)((long double)VF(8) * 0.1f + g_LevelData->header->origin.y);
            pos.z = (f32)(g_LevelData->header->origin.z - (long double)VF(4) * 0.1f);
            ROOM = Room_Find(&pos, ROOM);
            return VF(0x12c);
        }
        h = g_DefaultHeight;
    }
    VF(0x130) = (f32)h;
    V3(0x134) = out->normal;
    return h;
}
RE_HOOK(0x00487D80, Craft_GetHeight);
