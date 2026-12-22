// The craft's secondary weapons: two units (the player's ammunition display, lock sound and HUD elements).
// ghidra: 86
#pragma once
#include "hal/hal.h"

typedef struct HudElement {
    u16 unk_00;
    u16 unk_02;
    u16 unk_04;             // 1
    u16 unk_06;             // 1
    u16* texture;           // +08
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
    u8 unk_007[3];
    u16 textures[10];       // +00a
    u8 unk_01e[6];
    f32 unk_024;            // 1.0
    HudElement hud[10];     // +028
    u32 target;             // +280 0xffff = none
    u8 unk_284[4];
    u8 unk_288;
    u8 unk_289;
    u8 unk_28a[0x22];
    u8 emitter[0x48];       // +2ac SND_EMITTER
    u8 emitterOn;           // +2f4
    u8 unk_2f5[3];
} Secondary;                // 0x2f8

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
