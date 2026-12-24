// The craft's secondary weapons: two units (the player's ammunition display, lock sound and HUD elements).
// ghidra: 86
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "musyx/types.h"

// Secondary.type and CraftVars.unk_110.
enum {
    SECONDARY_CHARGED        = 1,
    SECONDARY_MISSILE        = 2,
    SECONDARY_HOMING_MISSILE = 3,
    SECONDARY_BOMB           = 4,
    SECONDARY_TORPEDO        = 5,
    SECONDARY_CLUSTER        = 7,
    SECONDARY_HOMING_TORPEDO = 8,
    SECONDARY_HOMING_CLUSTER = 9,
    SECONDARY_LOBBED_BOMB    = 10   // thrown further ahead than SECONDARY_BOMB
};

// Secondary.state: of the button and of the lock indicator.
enum {
    SECST_IDLE = 0,
    SECST_OPENING = 1,          // or the button is held
    SECST_OPEN = 2,             // aiming; or fully charged
    SECST_CLOSING = 3,
    SECST_WAIT_RELEASE = 4
};

typedef struct Secondary {
    u8 type;                // +000 SECONDARY_
    u8 state;               // +001 SECST_
    u8 ammoShown;           // +002
    u8 ammo;                // +003
    u8 upgraded;            // +004
    u8 showSights;
    u8 fireOnRelease;
    u8 armed;               // +007 the button was released since the state began
    u8 level;               // +008 of the lock indicator
    u8 unk_009;
    u16 textures[10];       // +00a
    u8 unk_01e[2];
    f32 timer;              // +020 of the current state
    f32 alphaScale;            // 1.0
    HalBitmap hud[10];      // +028
    u32 target;             // +280 0xffff = none
    f32 lockTimer;          // +284
    u8 locked;              // +288
    u8 tapped;
    u8 unk_28a[2];
    u32 lastTarget;         // +28c
    f32 seeTimer;           // +290 how long another target than the current one was best
    f32 heldTime;           // +294
    HalVec3 aim;            // +298
    u8 aimFound;            // +2a4
    u8 unk_2a5[3];
    f32 charge;             // +2a8 seconds
    SND_EMITTER emitter;    // +2ac
    u8 emitterOn;           // +2f4
    u8 unk_2f5[3];
} Secondary;                // 0x2f8
RE_CHECK_LAYOUT32(sizeof(Secondary) == 0x2f8, "Secondary");
RE_CHECK_LAYOUT32(__builtin_offsetof(Secondary, emitter) == 0x2ac, "Secondary");
RE_CHECK_LAYOUT32(__builtin_offsetof(Secondary, aim) == 0x298, "Secondary");
RE_VAR(0x0055AEF8, Secondary [2], g_Secondaries);

// secondary_fire.c
u32 __fastcall Secondary_FindTarget(const ObjBody* body, u32 current, HalVec3* out, Secondary* s, u8* listOut, f32 dt);
u8 __fastcall Secondary_ArcShort(HalVec3* hit, const ObjBody* body, const HalVec3* start);
u8 __fastcall Secondary_ArcLong(HalVec3* hit, const ObjBody* body, const HalVec3* start);
u8 __fastcall Secondary_Update(u8 unit, ObjBody* body, f32 dt, u8 fire, u32* targetOut);
u32 __fastcall Secondary_Fire(u32 unit, u32 owner, ObjBody* body, ObjBody* frame, u32 type, u32 target);

// secondary.c
void __cdecl Secondary_InitPalette(void);
void __fastcall Secondary_SampleRamp(u8* out, const u8* palette, f32 index);
u8 __fastcall Secondary_IsBusy(u32 unit);
x87_ret __fastcall Secondary_GetCharge(u32 unit);
u8 __fastcall Secondary_Init(u8 unit, u8 type, u8 ammo, u8 upgraded, u8 loadTextures);
void __fastcall Secondary_Reset(Secondary* s);
void __fastcall Secondary_InitFromConfig(u8 unit, u32 loadTextures);
void __cdecl Secondary_StopAll(void);
void __cdecl Secondary_ResetAll(void);
void __cdecl Secondary_LatchAmmo(void);
void __fastcall Secondary_LockColor(u8* color, u8 level, u8 locked, u8 fading, u8 lockedFading, f32 scale);
void __cdecl Secondary_RemoveEmitters(void);
