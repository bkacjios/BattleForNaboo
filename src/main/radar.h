// The radar: a scrolling map of the terrain around the player and the blips on it.
// ghidra: 88
#pragma once
#include "hal/hal.h"

typedef struct Radar {
    u8 pixels[0x800];       // +000 64 rows of 32
    u8* texture;            // +800
    u8 unk_804[0x5a4];
    u16 unk_da8;
    u8 unk_daa[2];
    f32 heading;            // +dac degrees
    u8 unk_db0[4];
    f32 pointing;           // +db4 0: nothing to point at
    u16 unk_db8;
    u8 unk_dba[2];
    f32 fade;               // +dbc 0..1
    f32 unk_dc0;
    f32 unk_dc4;
    u8 unk_dc8[0x10];
    s32 row;                // +dd8 map position, even
    s32 column;             // +ddc
    u8 unk_de0[0xc];
    u8 unk_dec;
} Radar;

u8 __fastcall Radar_GetFlag(const Radar* radar);
x87_ret __fastcall Radar_GetAlignment(const Radar* radar);
void __thiscall Radar_UpdateTimers(Radar* radar, f32 dt);
void __cdecl Radar_Reset(void);
void __cdecl Radar_ClearList(void);
void __fastcall Radar_AddToList(u32 obj);
void __fastcall Radar_Alert(const u8* data);
void __fastcall Radar_SwizzleTexture(u8* dst, const u8* src);
