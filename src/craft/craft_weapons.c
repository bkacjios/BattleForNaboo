// The weapons of a player craft: what they aim at and firing them.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/model.h"
#include "main/light_set.h"
#include "main/controller.h"
#include "sound/sound.h"
#include "craft/craft_vars.h"
#include "craft/secondary.h"
#include "weapons/shot.h"
#include "weapons/weapons.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_ConfigFlags    RE_GLOBAL(0x0054C694, u8)

// Per craft type.
#define g_AimGun         RE_ARRAY(0x0052B894, u8)             // the gun the aim is taken from
#define g_Guns           RE_ARRAY(0x0052B8A4, u8)             // two guns of the primary weapon
#define g_SecondaryGuns  RE_ARRAY(0x0052B8C0, u8)             // two guns of the secondary weapon
#define g_ShotDamage     RE_ARRAY(0x0052B610, f32)
#define g_ShotSpeed      RE_ARRAY(0x0052B6DC, f32)
#define g_AimFraction    RE_ARRAY(0x0052B70C, f32)
#define g_AimAngle       RE_ARRAY(0x0052B73C, f32)            // degrees
// Three tables of {size, size, range} by type: levels with rooms, open levels with ground, the rest.
#define g_ShotRooms      RE_ARRAY(0x0052B8E0, f32)
#define g_ShotGround     RE_ARRAY(0x0052B970, f32)
#define g_ShotOther      RE_ARRAY(0x0052BA00, f32)
#define g_DamageFactor   RE_ARRAY(0x0054C698, f32)            // by player, 12 apart

RE_FUNC(0x0048DEB0, void, __fastcall, Craft_GetGunFrame, (CraftVars* c, u32 gun, ObjBody* out));

void __fastcall Players_FindAim(CraftVars* c, u8* v);
void __fastcall Players_FirePrimary(CraftVars* c);
void __thiscall Players_FireSecondary(CraftVars* c, f32 dt);

#define VF(off)  RE_AT(v + (off), f32)
#define VU(off)  RE_AT(v + (off), u32)
#define VB(off)  RE_AT(v + (off), u8)
#define VEC(p, off) RE_AT((u8*)(p) + (off), HalVec3)
#define CU(off)  RE_AT((u8*)c + (off), u32)

static inline u8* Players_Vars(const CraftVars* c)
{
    return *(u8* P32 const*)((const u8*)c + 0x6c);
}

static inline const f32* Craft_ShotTable(u32 type)
{
    const f32* t = g_LevelHasRooms ? g_ShotRooms : g_HasGround ? g_ShotGround : g_ShotOther;
    return t + type * 3;
}

// Looks for what the guns can lock on to, into vars +0x2fc (the object) and +0x300 (where).
void __fastcall Players_FindAim(CraftVars* c, u8* v)
{
    ObjBody frame;
    Craft_GetGunFrame(c, g_AimGun[c->type], &frame);
    if (c->type == 8 && !Secondary_IsBusy(0) && __builtin_fabsl((long double)VF(0x2d0)) > 2.0)
        Craft_GetGunFrame(c, g_Guns[(VB(0x14c) & 1) + c->type * 2], &frame);

    f32 range = Craft_ShotTable(c->type)[2];
    long double angle = g_AimAngle[c->type];
    if (g_LevelHasRooms && c->type == 3)
        angle = 1.0f;
    f32 minCos = hal_Rounded(__builtin_cosl(angle * 0.017453292f));
    f32 speed = g_ShotSpeed[c->type];
    if (c->type == 3 && g_HasGround)
        speed = 300.0f;
    u32 lists[4] = { 1, 2, 3, 0xffff };
    u8 mode = (CU(0x120) & 8) ? 3 : 0;
    u32 room = RE_AT(RE_AT(v + 0x30, u8* P32) + 0xe, u16);
    VU(0x2fc) = Craft_FindAimTarget(room, &frame, (HalVec3*)(v + 0x300), VU(0x2fc), range, minCos, speed, lists,
                                    mode);
}
RE_HOOK(0x0048FE80, Players_FindAim);

static u32 Craft_Shoot(u32 weapon, const u8* v, const ObjBody* frame, const HalVec3* size, f32 speed, f32 damage)
{
    return Weapon_Fire(weapon, RE_AT(v + 0x2f8, u32), (const ObjFrame*)frame, size, 0, speed, damage);
}

static void Craft_ShotLight(const ObjBody* frame, u32 shot)
{
    LightSet_AddFlicker((const HalVec3*)frame, 1, 10.0f, 60.0f, shot, 4, 0.35f);
}

// Fires the primary weapon.
void __fastcall Players_FirePrimary(CraftVars* c)
{
    u8* v = Players_Vars(c);
    const f32* table = Craft_ShotTable(c->type);
    HalVec3 size = { table[0], table[0], table[1] };

    ObjBody frame;
    Craft_GetGunFrame(c, g_Guns[(VB(0x14c) & 1) + c->type * 2], &frame);
    f32 speed = Craft_ShotTable(c->type)[2];
    f32 fraction = g_AimFraction[c->type];
    if (g_LevelHasRooms && c->type == 3)
        fraction = 0.85f;

    HalVec3 aim = VEC(v, 0x300);
    if (VU(0x2fc) != 0xffff)
        Frame_TurnToward((ObjFrame*)&frame, &aim, fraction);

    long double factor = (g_ConfigFlags & 1) ? g_DamageFactor[VU(0x140) * 12] : 1.0f;
    f32 damage = hal_Rounded(factor * g_ShotDamage[c->type]);

    u32 type = c->type;
    switch (type) {
    case 1:
        Craft_Shoot(0, v, &frame, &size, speed, damage);
        break;
    case 2: case 5: case 8: case 9: {
        // Both guns at once.
        u32 weapon = type == 2 || type == 9;
        Craft_Shoot(weapon, v, &frame, &size, speed, damage);
        Craft_GetGunFrame(c, g_Guns[(~VB(0x14c) & 1) + c->type * 2], &frame);
        if (VU(0x2fc) != 0xffff)
            Frame_TurnToward((ObjFrame*)&frame, &aim, fraction);
        Craft_Shoot(weapon, v, &frame, &size, speed, damage);
        break;
    }
    case 3: {
        u32 shot = Craft_Shoot(1, v, &frame, &size, speed, damage);
        Craft_ShotLight(&frame, shot);
        VF(0x398) = 0.3f;
        VF(0x39c) = 0.35f;
        if (g_LevelHasRooms)
            VF(0x39c) = 0.175f;
        break;
    }
    case 4: case 6: case 7: case 11:
        Craft_Shoot(type != 11, v, &frame, &size, speed, damage);
        break;
    default: {
        u32 shot = Craft_Shoot(1, v, &frame, &size, speed, damage);
        Craft_ShotLight(&frame, shot);
        break;
    }
    }

    u32 sound;
    switch (c->type) {
    case 1: sound = 0xb; break;
    case 2: sound = 0x33; break;
    case 3: sound = 0x2d; break;
    case 5: sound = 0x34; break;
    case 6: sound = 0x6e; break;
    case 7: sound = 0x58; break;
    case 8: sound = 0x1; break;
    case 9: sound = 0x75; break;
    case 10: sound = 0x70; break;
    case 11: sound = 0x36; break;
    default: sound = 0x59; break;
    }
    Sfx_PlayAt((const HalVec3*)&frame, sound);
    VB(0x14c)++;
}
RE_HOOK(0x00490060, Players_FirePrimary);

// Puts a push of the recoil into a free one of the five slots at +0x3b4.
static void Craft_AddKick(u8* v, const HalVec3* kick, f32 time)
{
    for (s32 i = 0; i < 5; i++) {
        u8* slot = v + 0x3b4 + i * 0x14;
        if (!(RE_AT(slot + 0xc, f32) > 0.0f) && !RE_AT(slot + 0x10, u8)) {
            RE_AT(slot + 0x10, u8) = 1;
            RE_AT(slot, HalVec3) = *kick;
            RE_AT(slot + 0xc, f32) = time;
            RE_AT(slot + 0x11, u8) = 0;
            return;
        }
    }
}

// Lets the secondary weapon take its input; nonzero when it fires now.
static u8 Craft_SecondaryReady(u8* v, ObjBody* frame, f32 dt)
{
    f32 held = Ctrl_IsActionPressed(0, 0xe) ? 1.0f : 0.0f;
    return Secondary_Update(0, frame, dt, (u8)(s32)held, &VU(0x2fc));
}

static u32 Craft_SecondaryShot(CraftVars* c, u8* v, ObjBody* frame)
{
    return Secondary_Fire(0, VU(0x2f8), (ObjBody*)v, frame, c->unk_110, VU(0x2fc));
}

static void Craft_TurnToTarget(u8* v, ObjBody* frame, f32 fraction)
{
    if (VU(0x2fc) != 0xffff)
        Frame_TurnToward((ObjFrame*)frame, (const HalVec3*)(v + 0x300), fraction);
}

static void Craft_UseRound(u8* v)
{
    VB(0x14d)++;
    VU(0x150)--;
}

// The secondary weapon of one frame.
void __thiscall Players_FireSecondary(CraftVars* c, f32 dt)
{
    u8* v = Players_Vars(c);
    ObjBody frame;
    Craft_GetGunFrame(c, g_SecondaryGuns[(VB(0x14d) & 1) + c->type * 2], &frame);
    f32 fraction = g_AimFraction[c->type];
    u8 noTurn = c->unk_110 == 3 || c->unk_110 == 8 || c->unk_110 == 9;

    switch (c->type) {
    case 2: {
        if (!Craft_SecondaryReady(v, &frame, dt))
            return;
        if (!noTurn)
            Craft_TurnToTarget(v, &frame, fraction);
        u32 shot = Craft_SecondaryShot(c, v, &frame);
        VB(0x14d)++;
        Craft_ShotLight(&frame, shot);
        return;
    }
    case 9: {
        if (!Craft_SecondaryReady(v, &frame, dt))
            return;
        if (!noTurn)
            Craft_TurnToTarget(v, &frame, fraction);
        u32 shot = Craft_SecondaryShot(c, v, &frame);
        Craft_ShotLight(&frame, shot);
        VB(0x14d)++;
        // Quirk: the count has moved on, so the other side of it names the same gun again.
        Craft_GetGunFrame(c, g_SecondaryGuns[(~VB(0x14d) & 1) + c->type * 2], &frame);
        // Quirk: the second shot turns to the target whatever the weapon.
        Craft_TurnToTarget(v, &frame, fraction);
        shot = Craft_SecondaryShot(c, v, &frame);
        Craft_ShotLight(&frame, shot);
        return;
    }
    case 4: case 6:
        if (!Craft_SecondaryReady(v, &frame, dt))
            return;
        if (!noTurn)
            Craft_TurnToTarget(v, &frame, fraction);
        Craft_SecondaryShot(c, v, &frame);
        Craft_UseRound(v);
        return;
    case 5: case 7:
        if (!Craft_SecondaryReady(v, &frame, dt))
            return;
        Craft_SecondaryShot(c, v, &frame);
        Craft_UseRound(v);
        return;
    case 8: {
        if (!Craft_SecondaryReady(v, &frame, dt))
            return;
        Craft_SecondaryShot(c, v, &frame);
        Craft_UseRound(v);
        if (c->unk_120 & 0x40000000)
            return;
        VF(0x39c) = 0.1f;
        VF(0x398) = 0.3f;
        HalVec3 kick = VEC(&frame, 0xc);
        kick.x = (f32)((long double)kick.x * -20.0f);
        kick.y = (f32)((long double)kick.y * -20.0f);
        kick.z = (f32)((long double)kick.z * -20.0f);
        Craft_AddKick(v, &kick, 0.5f);
        return;
    }
    case 3:
        if (!Craft_SecondaryReady(v, &frame, dt))
            break;
        if (!noTurn) {
            if (VU(0x2fc) != 0xffff) {
                Craft_TurnToTarget(v, &frame, fraction);
            } else {
                // Nothing locked: aim the way the primary gun points.
                s32 locator = RE_AT(v + 0x2d4 + g_AimGun[c->type], u8);
                ObjBody gun;
                Model_GetLocatorFrameEx(RE_AT(v + 0x30, ModelInst* P32), NULL, 0, &locator, (ObjFrame*)&gun, NULL, 0);
                HalVec3 at = VEC(&gun, 0);
                HalVec3 far = VEC(&gun, 0xc);
                far.x = hal_Rounded((long double)far.x * 200.0f);
                far.y = hal_Rounded((long double)far.y * 200.0f);
                far.z = hal_Rounded((long double)far.z * 200.0f);
                at.x = (f32)((long double)at.x + far.x);
                at.y = (f32)((long double)at.y + far.y);
                at.z = (f32)((long double)at.z + far.z);
                Frame_TurnToward((ObjFrame*)&frame, &at, 1.0f);
            }
        }
        u32 shot = Craft_SecondaryShot(c, v, &frame);
        if (shot == 0xffff)
            break;
        u8 msg[0x20] = { 0 };
        RE_AT(msg, u16) = 6;
        RE_AT(msg + 0x1c, f32) = 10.0f;
        msg_SendToList((ObjId)shot, 8, msg);
        Craft_UseRound(v);
        if (c->unk_120 & 0x40000000)
            break;
        {
            HalVec3 kick = VEC(&frame, 0xc);
            kick.y = 0.0f;
            if (__builtin_fabsl((long double)kick.x) >= 9.999999747378752e-05 ||
                __builtin_fabsl((long double)kick.z) >= 9.999999747378752e-05) {
                hal_VecNormalize(&kick);
                kick.x = (f32)((long double)kick.x * -10.0f);
                kick.y = (f32)((long double)kick.y * -10.0f);
                kick.z = (f32)((long double)kick.z * -10.0f);
                Craft_AddKick(v, &kick, 0.2f);
            }
        }
        break;
    }

    // Also the way of types 1, 10 and 11; type 3 comes here after its own shot.
    if (!Craft_SecondaryReady(v, &frame, dt))
        return;
    if (!noTurn)
        Craft_TurnToTarget(v, &frame, fraction);
    Craft_SecondaryShot(c, v, &frame);
    Craft_UseRound(v);
}
RE_HOOK(0x004906F0, Players_FireSecondary);
