// The height under a player craft and the slope of the ground there, which the craft rides on.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/room.h"
#include "main/frame.h"
#include "craft/players.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);
#define g_DefaultHeight  g_Players.defaultHeight             // the height where there is no ground at all

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_SurfaceHeight, (CollideHit* out, f32 x, f32 z));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, CollideHit* hit,
                                                       u32 flags));

static inline CraftVars* Craft_OfPlayer(u32 n)
{
    return n < 2 ? g_PlayerCraft[n] : NULL;
}

// The mean of four or five points of ground around the craft, for a level of hills (craft flag 0x100: `Terrain`) or
// with the collision of the ground, which also finds water and the ceiling.
static long double Craft_SampleTerrain(CraftObj* v, CollideHit* out)
{
    CollideHit hit;
    long double h = Terrain_SurfaceHeight(&hit, v->body.frame.pos.x, v->body.frame.pos.z);
    v->groundNormal = hit.normal;
    v->ground = (f32)h;
    long double k = Craft_OfPlayer(v->player)->craftType == CRAFT_GUNBOAT ? 0.5 : 0.0;
    f32 lift = hal_Rounded(k);
    f32 sum = hal_Rounded(k + h);
    if (!(hit.type == HITTYPE_WATER && hit.normal.y >= 0.9f)) {
        out->normal = v->floorNormal;
        out->pos = v->body.frame.pos;
        out->pos.y = sum;
        return sum;
    }

    HalVec3 n = hit.normal;
    f32 count = 1.0f;
    // two points ahead and behind, two to the sides
    for (s32 i = 0; i < 4; i++) {
        const HalVec3* axis = i < 2 ? &v->body.frame.fwd : &v->right;
        HalVec3 p;
        if (!(i & 1)) {
            p.x = hal_Rounded((long double)axis->x + axis->x + v->body.frame.pos.x);
            p.y = hal_Rounded((long double)axis->y + axis->y + v->body.frame.pos.y);
            p.z = hal_Rounded((long double)axis->z + axis->z + v->body.frame.pos.z);
        } else {
            p.x = hal_Rounded(v->body.frame.pos.x - ((long double)axis->x + axis->x));
            p.y = hal_Rounded(v->body.frame.pos.y - ((long double)axis->y + axis->y));
            p.z = hal_Rounded(v->body.frame.pos.z - ((long double)axis->z + axis->z));
        }
        f32 sample = hal_Rounded(Terrain_SurfaceHeight(&hit, p.x, p.z) + lift);
        if (hit.type == HITTYPE_WATER && hit.normal.y > 0.9f) {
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
    out->pos = v->body.frame.pos;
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

static long double Craft_SampleGround(CraftObj* v, CollideHit* out)
{
    Slope s = { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f };
    // Quirk: the wet flag is always the first player's.
    g_PlayerCraft[0]->statusFlags &= ~(u32)CRAFTST_UNDER_BRIDGE;
    CollideHit hit;
    long double first = Ground_Height(&v->body.frame.pos, v->inst->room, &hit);
    v->groundNormal = hit.normal;
    v->ground = (f32)first;

    u8 wet = 0;
    f32 waterY = 0.0f;
    HalVec3 fwd = v->body.frame.fwd;
    long double inv = 1.0f / __builtin_sqrtl((long double)fwd.y * fwd.y + (long double)fwd.x * fwd.x +
                                             (long double)fwd.z * fwd.z);
    f32 dx = hal_Rounded(inv * fwd.x), dz = hal_Rounded(inv * fwd.z);
    // four segments up and ahead, for water and whatever else is overhead
    for (s32 i = 0; i < 4; i++) {
        HalVec3 move;
        move.x = hal_Rounded((long double)dx * i * 60.0f);
        move.y = 20.0f;
        move.z = hal_Rounded((long double)dz * i * 60.0f);
        if (!Ground_HitSegment(&v->body.frame.pos, &move, &hit, 0xff))
            continue;
        if (!(hit.type == HITTYPE_LEVEL || hit.type == HITTYPE_STATIC) || hit.normal.y >= -0.8f || hit.dist > 30.0f)
            continue;
        if (hit.type == HITTYPE_STATIC) {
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
        g_PlayerCraft[0]->statusFlags |= CRAFTST_UNDER_BRIDGE;
    } else {
        // two points to each side
        HalVec3 side = v->right;
        side.y = 20.0f;
        for (s32 pass = 0; pass < 2; pass++) {
            for (s32 i = 1; i < 3; i++) {
                HalVec3 p;
                long double px = (long double)side.x * i;
                p.x = hal_Rounded(px + px);
                long double pz = (long double)i * side.z;
                p.x = hal_Rounded((long double)p.x + v->body.frame.pos.x);
                p.y = hal_Rounded((long double)side.y + v->body.frame.pos.y);
                p.z = hal_Rounded((pz + pz) + v->body.frame.pos.z);
                f32 h = hal_Rounded(Terrain_SurfaceHeight(&hit, p.x, p.z));
                if (!(hit.normal.y > 0.8f))
                    continue;
                long double z = (long double)p.z - v->body.frame.pos.z, y = (long double)h - v->body.frame.pos.y,
                            x = (long double)p.x - v->body.frame.pos.x;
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
        return Ground_Height(&v->body.frame.pos, v->inst->room, out);
    long double share = 1.0f / (long double)s.count;
    s.n.x = hal_Rounded(share * s.n.x);
    s.n.y = hal_Rounded((long double)s.n.y * share);
    s.n.z = hal_Rounded((long double)s.n.z * share);
    long double height = share * s.height;
    if (wet)
        height = waterY;
    out->normal = s.n;
    out->pos = v->body.frame.pos;
    out->pos.y = (f32)height;
    return height;
}

// The height the craft rides at: of the ground or floor under it, or of the highest mount points of a craft with
// several. `out` gets the contact and its normal; the craft keeps the height and the normal.
x87_ret __fastcall Craft_GetHeight(CraftObj* v, CollideHit* out)
{
    if (!g_LevelHasRooms) {
        CraftVars* first = g_PlayerCraft[0];
        if (first->statusFlags & CRAFTST_FLIES) {
            if ((u32)first->numMounts <= 1) {
                long double h = Ground_Height(&v->body.frame.pos, v->inst->room, out);
                v->ground = (f32)h;
                v->groundNormal = out->normal;
                return h;
            }
            HalMatrix m;
            Frame_ToMatrix(&m, &v->body.frame, 1.0f);
            f32 best = -9999999.0f;
            HalVec3 pt = { 0.0f, 0.0f, 0.0f };
            for (u32 i = 0; i < (u32)first->numMounts; i++) {
                hal_MtxTransformPoint(&m, &first->mount[i], &pt);
                CollideHit hit;
                long double h = Ground_Height(&pt, v->inst->room, &hit);
                // Quirk: the last mount point wins, not the highest.
                if (!(__builtin_fabsl(h - pt.y) >= 9999999.0)) {
                    best = (f32)h;
                    v->floorNormal = hit.normal;
                    if (out)
                        *out = hit;
                }
            }
            v->ground = best;
            v->groundNormal = v->floorNormal;
            return best;
        }
        if (Craft_OfPlayer(v->player)->statusFlags & CRAFTST_GROUND) {
            if (!g_HasGround) {
                if (out) {
                    out->normal.x = 0.0f;
                    out->normal.y = 1.0f;
                    out->normal.z = 0.0f;
                }
                v->ground = g_DefaultHeight;
                v->groundNormal = (HalVec3){ 0.0f, 1.0f, 0.0f };
                return g_DefaultHeight;
            }
            if (Craft_OfPlayer(v->player)->statusFlags & CRAFTST_WATER)
                return Craft_SampleTerrain(v, out);
            return Craft_SampleGround(v, out);
        }
    }

    long double h = Ground_Height(&v->body.frame.pos, v->inst->room, out);
    if (!(h < -690000.0f || h > -690000.0f)) {
        if (g_LevelHasRooms && (Craft_OfPlayer(v->player)->statusFlags & CRAFTST_GROUND)) {
            HalVec3 pos;
            pos.x = (f32)((long double)v->body.frame.pos.x * 0.1f + g_LevelData->header->origin.x);
            pos.y = (f32)((long double)v->body.frame.pos.z * 0.1f + g_LevelData->header->origin.y);
            pos.z = (f32)(g_LevelData->header->origin.z - (long double)v->body.frame.pos.y * 0.1f);
            v->inst->room = Room_Find(&pos, v->inst->room);
            return v->floor;
        }
        h = g_DefaultHeight;
    }
    v->ground = (f32)h;
    v->groundNormal = out->normal;
    return h;
}
RE_HOOK(0x00487D80, Craft_GetHeight);
