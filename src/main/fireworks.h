// Fireworks: the spark table, the colour ramps and the objects' spawn functions.
// ghidra: 83
#pragma once
#include "hal/hal.h"
#include "main/gameloop.h"
#include "main/object.h"

typedef struct FireworkSparks {
    u16 ramp[64][2];
    s16 dir[32][4];         // +100, 4096 = 1.0, [3] unused
    s16 drift[32][4];       // +200
    u16 count;              // +300
} FireworkSparks;           // 0x302

typedef struct FireworkParams {
    HalVec3 pos;
    u32 owner;              // +0c ObjId the effect ends with, 0xffff: none
    u32 lift;               // +10 f32, added to the height
    u32 width;              // +14 f32
    u32 height;             // +18 f32
} FireworkParams;           // 0x1c

typedef struct FireworkBurstParams {
    const ObjBody* body;
    const u32* colors;      // +04 64 RGBA colours, the last first
    HalVec3 scale;          // +08
    u32 seconds;            // +14 f32
    u32 size;               // +18 f32
    f32 quadSize;             // 5.0
    const HalVec3* unk_20;  // not read
    const u32* colors2;     // = colors
} FireworkBurstParams;      // 0x28
RE_LAYOUT32(FireworkBurstParams, 0x28);

typedef struct FireworkState {
    u8* ramps;              // 16 ramps of 64 RGBA colours
    f32 timer;              // +04 until the next random burst
    f32 period;             // +08 between them, 5 falling to 1
    u8 loaded;              // +0c
    u8 unk_0d[3];
    struct { f32 time; u8 kind; u8 unk_05[3]; } entries[15]; // +10 the planned bursts, kind 0xff: done
    f32 time;               // +88 since the show began, from -4
} FireworkState;            // 0x8c
RE_LAYOUT32(FireworkState, 0x8c);

u8 __cdecl Fireworks_InitSparks(void);
void __cdecl Fireworks_FreeSparks(void);
u32 __fastcall Fireworks_Spawn(const HalVec3* pos, u32 a, u32 b, u32 c, u32 d);
void __cdecl Fireworks_SendMsg2000(void);
void __cdecl Fireworks_Init(void);
void __cdecl Fireworks_ClearSlots(void);
void __fastcall Fireworks_SampleRamp(u8* out, const u8* palette, f32 index);
void __cdecl Fireworks_Free(void);
u32 __fastcall Fireworks_SpawnBurst(const ObjBody* body, const HalVec3* scale, u32 seconds, const HalVec3* unused,
                                    u32 size, const u32* colors);
s32 __fastcall Fireworks_SparkHandler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Fireworks_BurstHandler(GameObj* obj, s32 msg, void* data);
void __fastcall Fireworks_UpdateShow(const UpdateMsg* msg);
