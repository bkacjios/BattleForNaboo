// The craft's secondary weapons: two units (the player's ammunition display, lock sound and HUD elements).
// ghidra: 86
#pragma once
#include "hal/hal.h"
#include "main/object.h"

typedef struct HudElement {
    u16 unk_00;
    u16 unk_02;
    u16 unk_04;             // 1
    u16 unk_06;             // 1
    u16* P32 texture;           // +08
    u32 unk_0c;
    u32 unk_10;             // 3
    u8 unk_14[8];
    u32 unk_1c;             // 0
    u8 unk_20[8];
    u8 color[4];            // +28
    u8 unk_2c[0x10];
} HudElement;               // 0x3c

typedef struct Secondary {
    u8 type;                // +000 1-10
    u8 state;               // +001
    u8 ammoShown;           // +002
    u8 ammo;                // +003
    u8 upgraded;            // +004
    u8 unk_005;
    u8 unk_006;
    u8 armed;               // +007 the button was released since the state began
    u8 level;               // +008 of the lock indicator
    u8 unk_009;
    u16 textures[10];       // +00a
    u8 unk_01e[2];
    f32 timer;              // +020 of the current state
    f32 unk_024;            // 1.0
    HudElement hud[10];     // +028
    u32 target;             // +280 0xffff = none
    f32 lockTimer;          // +284
    u8 locked;              // +288
    u8 unk_289;
    u8 unk_28a[2];
    u32 lastTarget;         // +28c
    f32 seeTimer;           // +290 how long another target than the current one was best
    f32 heldTime;           // +294
    HalVec3 aim;            // +298
    u8 aimFound;            // +2a4
    u8 unk_2a5[3];
    f32 charge;             // +2a8 seconds
    u8 emitter[0x48];       // +2ac SND_EMITTER
    u8 emitterOn;           // +2f4
    u8 unk_2f5[3];
} Secondary;                // 0x2f8
_Static_assert(sizeof(Secondary) == 0x2f8, "Secondary");
_Static_assert(__builtin_offsetof(Secondary, emitter) == 0x2ac, "Secondary");
_Static_assert(__builtin_offsetof(Secondary, aim) == 0x298, "Secondary");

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
