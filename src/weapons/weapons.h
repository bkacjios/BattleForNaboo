// Projectiles: the weapons package, firing, and aiming.
// ghidra: 95
#pragma once
#include "hal/hal.h"
#include "main/object.h"

// Types of projectile (Weapon_Fire). 0 to 6 are laser bolts.
enum {
    WEAPON_BOMB = 7, WEAPON_BOMB_8 = 8, WEAPON_MISSILE = 9, WEAPON_MISSILE_10 = 10, WEAPON_TORPEDO = 11,
    WEAPON_TORPEDO_SPLIT = 12,  /* seven more at the end of its life */
    WEAPON_BOMB_13 = 13, NUM_WEAPONS = 14
};

// Kinds of the message 8, which changes a projectile after it was fired.
enum {
    WMOD_HOME = 0,              /* fly to a target; to a WEAPON_TORPEDO_SPLIT: what it splits into gets targets */
    WMOD_DAMAGE = 1,            /* factor */
    WMOD_SPEED = 3,             /* Quirk: the value is a factor on the damage as well */
    WMOD_ARM_TIME = 4,
    WMOD_5 = 5,
    WMOD_BLAST_RADIUS = 6
};

// Data of the message MSG_MODIFY_SHOT (lasers: LaserModifyMsg) to a projectile object.
typedef struct WeaponModifyMsg {
    u16 kind;                   /* WMOD_ */
    u16 pad_02;
    u32 targetId;               /* +0x04 */
    f32 steerPeriod;
    f32 life;
    f32 maxSpeed;
    f32 turnRate;
    u8 avoidGround;
    u8 pad_19[3];
} WeaponModifyMsg;
RE_LAYOUT(WeaponModifyMsg, 0x1c);

// Creation record of a projectile object (MSG_CREATE data).
typedef struct ProjectileParams {
    HalVec3 size;               /* +0x00 */
    const ObjFrame* frame;      /* +0x0c launch frame */
    f32 speed;                  /* +0x10 */
    s32 type;                   /* +0x14 WEAPON_ */
    s32 ownerId;                /* +0x18 object id, 0xffff = none */
    u16 flags;                  /* +0x1c */
    u16 damage;                 /* +0x1e */
} ProjectileParams;             /* 0x20 */
RE_LAYOUT32(ProjectileParams, 0x20);

// A record of the resource "weapon_info".
typedef struct WeaponInfo {
    u16 damage;                 /* +0x00 */
    u8 unk_02[6];
} WeaponInfo;                   /* 8 */
RE_LAYOUT(WeaponInfo, 8);

u16 __fastcall Weapon_GetDamage(u32 type, u8 player);
void __cdecl Bomb_LoadSprite(void);
void __cdecl Weapons_Init(void);
void __cdecl Weapons_Shutdown(void);
u32 __fastcall Weapon_Fire(u32 type, u32 ownerId, const ObjFrame* frame, const HalVec3* size, u16 flags, f32 speed,
                           f32 damageScale);
u32 __fastcall Craft_FindAimTarget(u32 room, const ObjBody* self, HalVec3* aimPos, u32 preferId, f32 range,
                                   f32 minCos, f32 shotSpeed, const u32* lists, u8 mode);
void __fastcall Frame_TurnToward(ObjFrame* frame, const HalVec3* target, f32 fraction);
s32 __fastcall Missile_PickTarget(const ObjBody* from, s32 count, f32 range, f32 coneDeg, u32* out);
void __cdecl Laser_ResetSoundSlots(void);
void __cdecl LoopSounds_Clear(void);
s32 __fastcall Bomb_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Missile_Handler(GameObj* obj, s32 msg, void* data);
