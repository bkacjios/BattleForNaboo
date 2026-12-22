// Fireworks: the spark table, the colour ramps and the objects' spawn functions.
// ghidra: 83
#pragma once
#include "hal/hal.h"

typedef struct FireworkSparks {
    u16 ramp[64][2];
    s16 dir[32][4];         // +100, 4096 = 1.0, [3] unused
    s16 drift[32][4];       // +200
    u16 count;              // +300
} FireworkSparks;           // 0x302

typedef struct FireworkParams {
    HalVec3 pos;
    u32 unk_0c;
    u32 unk_10;
    u32 unk_14;
    u32 unk_18;
} FireworkParams;           // 0x1c

typedef struct FireworkBurstParams {
    u32 unk_00;
    u32 unk_04;
    HalVec3 pos;            // +08
    u32 unk_14;
    u32 unk_18;
    f32 unk_1c;             // 5.0
    u32 unk_20;
    u32 unk_24;             // = unk_04
} FireworkBurstParams;      // 0x28

typedef struct FireworkState {
    u8* ramps;              // 16 ramps of 64 RGBA colours
    u32 unk_04;
    f32 unk_08;             // 5.0
    u8 loaded;              // +0c
    u8 unk_0d[3];
    struct { u32 unk_00; u8 unk_04; u8 unk_05[3]; } entries[15]; // +10
    f32 unk_88;             // -4.0
} FireworkState;            // 0x8c

u8 __cdecl Fireworks_InitSparks(void);
void __cdecl Fireworks_FreeSparks(void);
u32 __fastcall Fireworks_Spawn(const HalVec3* pos, u32 a, u32 b, u32 c, u32 d);
void __cdecl Fireworks_SendMsg2000(void);
void __cdecl Fireworks_Init(void);
void __cdecl Fireworks_ClearSlots(void);
void __fastcall Fireworks_SampleRamp(u8* out, const u8* palette, f32 index);
void __cdecl Fireworks_Free(void);
u32 __fastcall Fireworks_SpawnBurst(u32 a, const HalVec3* pos, u32 b, u32 c, u32 d, u32 e);
