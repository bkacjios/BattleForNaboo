// The projectile package and firing. The handlers of the projectiles are still the original ones.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "main/room.h"
#include "craft/players.h"
#include "weapons/explosions.h"
#include "weapons/weapons.h"

#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)
#define g_OptionFlags      RE_GLOBAL(0x00543074, u32)   // bit 16: damage against the player favoured, bit 30: 1000
#define g_LevelResGroup    RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId     RE_GLOBAL(0x00543298, u32)
#define g_PlayerShots      RE_GLOBAL(0x00543810, u32)
#define g_ObjLists         RE_ARRAY(0x005430A8, ObjId)
RE_VAR(0x0054C558, Players, g_Players);
#define g_PlayerCraft      g_Players.craft
#define g_PlayerObjIds     g_Players.objId
RE_VAR(0x0054CA58, ModelDef* [14], g_WeaponModels);         // by type; never read
RE_VAR_DEF(0x0054CA58, 0x38, ModelDef* [14], g_WeaponModels);
#define g_BombSpriteId     RE_GLOBAL(0x0054CA90, u16)
RE_VAR(0x0054CA94, u8*, g_WeaponLightsPal);
RE_VAR_DEF(0x0054CA94, 4, u8*, g_WeaponLightsPal);
RE_VAR(0x0054CA98, WeaponInfo*, g_WeaponInfo);
RE_VAR_DEF(0x0054CA98, 4, WeaponInfo*, g_WeaponInfo);
#define g_LaserSlotCount   RE_GLOBAL(0x0054CAB0, u8)
#define g_LaserSlots       RE_ARRAY(0x0054CBD8, u8)     // 4
#define g_LoopSoundBits    RE_GLOBAL(0x0054CCC0, u8)     // bits of the two explosion sounds playing
#define g_WeaponModelNames RE_IMAGE(0x0052BB78, u32)       // 14, for RE_IMAGE_PTR; 0 = none

RE_FUNC(0x004E4BC0, void, __fastcall, Fx_MuzzleFlashA,
        (const HalVec3* pos, u32 type, f32 length, f32 unk, u32 objId, u32 flags, f32 scale));
RE_FUNC(0x004E4CB0, void, __fastcall, Fx_MuzzleFlashB,
        (const HalVec3* pos, u32 type, f32 length, f32 unk, u32 flags, f32 scale));

// Entries 2, 3 and 5 are for types of their own; the others share one, with another for the player's shots.
u16 __fastcall Weapon_GetDamage(u32 type, u8 player)
{
    switch (type) {
    case 7: case 8: case 13: return g_WeaponInfo[2].damage;
    case 9: case 10: case 12: return g_WeaponInfo[3].damage;
    case 11: return g_WeaponInfo[5].damage;
    default: return g_WeaponInfo[player != 0 ? 7 : 0].damage;
    }
}
RE_HOOK(0x0049B750, Weapon_GetDamage);

void __cdecl Bomb_LoadSprite(void)
{
    g_BombSpriteId = Texture_LoadResource("weapon_spr/tie_bomb", NULL, 0);
}
RE_HOOK(0x0049B7E0, Bomb_LoadSprite);

void __cdecl Weapons_Init(void)
{
    Model_LoadPackage("weapons", NULL, 0, 0, 0, 0, 0);
    for (int i = 0; i < 14; i++) {
        u32 name = g_WeaponModelNames[i];
        g_WeaponModels[i] = name != 0 ? Model_FindSimple(RE_IMAGE_PTR(name)) : NULL;
    }
    Bomb_LoadSprite();
    g_WeaponLightsPal = gsys_malloc(0x400, 0);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, "lights_PAL", 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, 0x400, g_WeaponLightsPal);
    gsys_UnloadResource(g_GameThreadId, slot);
    g_WeaponInfo = Data_LoadResourceEx("weapon_info", 0);
    Explosions_Init();
}
RE_HOOK(0x0049B810, Weapons_Init);

void __cdecl Weapons_Shutdown(void)
{
    gsys_free(g_WeaponLightsPal);
    g_WeaponLightsPal = NULL;
    gsys_free(g_WeaponInfo);
    g_WeaponInfo = NULL;
}
RE_HOOK(0x0049B900, Weapons_Shutdown);

static inline bool IsPlayerId(u32 id)
{
    return g_PlayerObjIds[0] == id || g_PlayerObjIds[1] == id;
}

// Creates the projectile object of the type and, except for bombs, the flashes at the muzzle. Returns its id.
u32 __fastcall Weapon_Fire(u32 type, u32 ownerId, const ObjFrame* frame, const HalVec3* size, u16 flags, f32 speed,
                           f32 damageScale)
{
    ProjectileParams p;
    p.speed = speed;
    p.frame = frame;
    p.type = type;
    p.ownerId = ownerId;
    p.flags = flags;

    u8 player = 0;
    if (ownerId != 0xffff && IsPlayerId(ownerId)) {
        player = 1;
        g_PlayerShots++;
    }
    p.damage = Weapon_GetDamage(type, player);
    if (size != NULL)
        p.size = *size;
    else
        p.size = (HalVec3){ 1.0f, 1.0f, 1.0f };

    u32 mods = g_OptionFlags;
    if (mods & 0x10000) {
        if (!player)
            p.damage = p.damage * 2 > 0xffff ? 0xffff : p.damage * 2;
        else
            p.damage = (u16)(s32)((long double)(s32)p.damage * 0.8f);
    }
    if (mods & 0x40000000)
        p.damage = 1000;
    p.damage = (u16)(s32)((long double)(s32)p.damage * damageScale);

    u32 id;
    switch (type) {
    case 4: case 5:   id = Obj_Create((void*)RE_CODE(0x00401811), &p, 1, 0xc); break;
    case WEAPON_BOMB: case WEAPON_BOMB_13:
                      id = Obj_Create((void*)RE_CODE(0x00401F05), &p, 4, 0x23); break;
    case WEAPON_BOMB_8: id = Obj_Create((void*)RE_CODE(0x00401F05), &p, 4, 0xc); break;
    case WEAPON_MISSILE: case WEAPON_TORPEDO: case WEAPON_TORPEDO_SPLIT:
                      id = Obj_Create((void*)RE_CODE(0x004015AF), &p, 4, 0x23); break;
    case WEAPON_MISSILE_10: id = Obj_Create((void*)RE_CODE(0x004015AF), &p, 4, 0xc); break;
    default:          id = Obj_Create((void*)RE_CODE(0x00401811), &p, 1, type == 0 || type == 1 ? 0x23 : 0xc); break;
    }

    if (type < WEAPON_BOMB || (type > WEAPON_BOMB_8 && type != WEAPON_BOMB_13)) {
        f32 scale = 0.7f;
        f32 length = 10.0f;
        if (ownerId != 0xffff && IsPlayerId(ownerId)) {
            u32 n = g_PlayerObjIds[0] == ownerId ? 0 : 1;
            if (g_PlayerCraft[n]->unk_120 & 8)
                scale = 0.35f;
        } else {
            scale = 0.35f;
        }
        if (g_LevelHasRooms)
            length = 20.0f;
        HalVec3 pos = frame->pos;
        Fx_MuzzleFlashA(&pos, type, length, 60.0f, id, 4, scale);
        Fx_MuzzleFlashB(&pos, type, length, 60.0f, 0, scale);
    }
    return id;
}
RE_HOOK(0x0049B940, Weapon_Fire);

// The best object of the lists (ids of g_ObjLists, ended by 0xffff) to aim at: within range and the cone of the given
// minimum cosine, nearer to the middle preferred. preferId wins at once. aimPos gets its centre, or, for a shot speed
// other than 0, where it will be. mode 1: only targets not above, 2: not below, 3: a narrower cone below.
u32 __fastcall Craft_FindAimTarget(u32 room, const ObjBody* self, HalVec3* aimPos, u32 preferId, f32 range,
                                   f32 minCos, f32 shotSpeed, const u32* lists, u8 mode)
{
    const u8* visible = NULL;
    if (g_LevelHasRooms) {
        if ((u16)room == 0xffff)
            return 0xffff;
        visible = Room_GetVisible(room);
    }
    long double nearX = (long double)range * 0.1f;
    f32 near = hal_Rounded(nearX);
    u32 best = 0xffff;
    f32 bestScore = 0.0f;
    HalVec3 origin;
    origin.x = hal_Rounded((long double)self->frame.pos.x - nearX * self->frame.fwd.x);
    origin.y = hal_Rounded((long double)self->frame.pos.y - (long double)near * self->frame.fwd.y);
    origin.z = hal_Rounded((long double)self->frame.pos.z - (long double)near * self->frame.fwd.z);
    f32 maxDist = hal_Rounded((long double)range * 1.1f);

    for (; *lists != 0xffff; lists++) {
        u32 next;
        for (ObjId id = List_First(g_ObjLists[*lists], &next); id != 0xffff; id = List_Next(&next)) {
            GameObj* obj = Obj_Get(id);
            if (obj->flags & 0x800)
                continue;
            if (g_LevelHasRooms && obj->inst != NULL) {
                u16 r = ((const ModelInst*)obj->inst)->unk_0e;
                if (r != 0xffff && !(visible[r >> 3] & (1 << (r & 7))))
                    continue;
            }
            HalVec3 center = obj->inst != NULL ? *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)obj->inst) : obj->frame->pos;
            HalVec3 to = { center.x - origin.x, center.y - origin.y, center.z - origin.z };
            HalVec3 rel = { center.x - self->frame.pos.x, center.y - self->frame.pos.y, center.z - self->frame.pos.z };
            long double len = hal_VecLength(&to);
            f32 dist = hal_Rounded(len);
            if (len >= maxDist || !(dist > near) || !(hal_VecLength(&rel) > 5.0f))
                continue;
            to.x = to.x / dist;
            to.y = to.y / dist;
            to.z = to.z / dist;
            HalVec3 aim = center;
            if (shotSpeed != 0.0f) {
                long double t = (long double)dist / shotSpeed;
                const HalVec3* vel = &((const ObjBody*)obj->frame)->vel;
                aim.x = (f32)(t * vel->x + center.x);
                aim.y = (f32)(t * vel->y + center.y);
                aim.z = (f32)(t * vel->z + center.z);
                to.x = aim.x - origin.x;
                to.y = aim.y - origin.y;
                to.z = aim.z - origin.z;
                hal_VecNormalize(&to);
            }
            f32 cosine = hal_Rounded(hal_VecDot(&to, &self->frame.fwd));
            long double factor = 1.0f;
            if (mode == 3 && to.y < 0.0f)
                factor = 1.0 - __builtin_fabsl((long double)to.y) * (double)0.01f;
            if (factor * minCos >= cosine)
                continue;
            if (mode == 1) {
                if (hal_VecDot(&to, &self->frame.up) > 0.0f)
                    continue;
            } else if (mode == 2) {
                if (!(hal_VecDot(&to, &self->frame.up) >= 0.0f))
                    continue;
            }
            if (obj->id == preferId) {
                *aimPos = aim;
                return obj->id;
            }
            long double score = ((1.0f - (long double)cosine) * 180.0f + 1.0f) * dist;
            if (best == 0xffff || bestScore >= score) {
                best = obj->id;
                bestScore = hal_Rounded(score);
                *aimPos = aim;
            }
        }
    }
    return best;
}
RE_HOOK(0x0049BCD0, Craft_FindAimTarget);

// Turns the frame the given fraction of the way towards the point.
void __fastcall Frame_TurnToward(ObjFrame* frame, const HalVec3* target, f32 fraction)
{
    HalVec3 dir = { target->x - frame->pos.x, target->y - frame->pos.y, target->z - frame->pos.z };
    if (!(__builtin_fabsf(dir.x) >= (double)0.0001f) && !(__builtin_fabsf(dir.y) >= (double)0.0001f) &&
        !(__builtin_fabsf(dir.z) >= (double)0.0001f))
        return;
    hal_VecNormalize(&dir);
    long double angle = Math_Acos((f32)hal_VecDot(&dir, &frame->fwd)) * 57.29578f;
    f32 stored = hal_Rounded(angle);
    if (!(__builtin_fabsl(angle) >= (double)0.1f))
        return;
    HalVec3 axis;
    hal_VecCross(&axis, &frame->fwd, &dir);
    HalQuat q;
    hal_QuatFromAxisAngle(&q, &axis, (f32)((long double)stored * fraction));
    HalVec3 v = frame->fwd;
    hal_QuatRotateVector(&q, &v, &frame->fwd);
    v = frame->up;
    hal_QuatRotateVector(&q, &v, &frame->up);
}
RE_HOOK(0x0049C1C0, Frame_TurnToward);

void __cdecl Laser_ResetSoundSlots(void)
{
    for (int i = 0; i < 4; i++)
        g_LaserSlots[i] = (u8)i;
    g_LaserSlotCount = 4;
}
RE_HOOK(0x0049FDA0, Laser_ResetSoundSlots);

void __cdecl Weapons_ClearUnk54ccc0(void)
{
    g_LoopSoundBits = 0;
}
RE_HOOK(0x0049FDD0, Weapons_ClearUnk54ccc0);
