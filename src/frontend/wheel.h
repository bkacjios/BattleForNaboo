// The wheel of letters that the pages with a name to type turn: a drum of 29 quads, one for each letter.
// ghidra: 141
#pragma once

#include "hal/hal.h"

enum { WHEEL_LETTERS = 29 };

typedef struct WheelPoly {
    u32 type;                   // +0x00
    u32 mode;
    u32 texture;                // +0x08 material << 16
    u16 vertex[4];              // +0x0c
    u16 uv[4][2];               // +0x14
    u32 colour[4];              // +0x24
    u16 normal;                 // +0x34
    u16 unk_36;
} WheelPoly;
RE_CHECK_LAYOUT32(sizeof(WheelPoly) == 0x38, "WheelPoly");

// Everything of the wheel in one block: two nodes with one object each, the front and the back of the letters.
typedef struct Wheel {
    HalNode     node[2];                // +0x000
    HalNodeData data[2];                // +0x020
    HalObject   object[2];              // +0x088
    HalMesh     mesh[2];                // +0x128
    WheelPoly   poly[2][WHEEL_LETTERS];       // +0x148
    s16         vertex[WHEEL_LETTERS * 4][4]; // +0xdf8 in 1/256
    HalVec3     normal[WHEEL_LETTERS];        // +0x1198
    f32         speed;                  // +0x12f4 degrees a second
    f32         angle;                  // +0x12f8
    f32         pulse;                  // +0x12fc time of the chosen letter's swelling
    f32         x, y, tilt, scale;      // +0x1300
    u8          letter;                 // +0x1310 the one at the front, 0xff: none yet
    u8          unk_1311[3];
} Wheel;
RE_CHECK_LAYOUT32(sizeof(Wheel) == 0x1314, "Wheel");

void __stdcall Wheel_Create(f32 x, f32 y, f32 tilt, f32 scale);
void __cdecl Wheel_Free(void);
void __fastcall Wheel_PlaceLetter(u8 letter, f32 scale);
void __stdcall Wheel_SetPlace(f32 x, f32 y, f32 tilt, f32 scale);
u8 __fastcall Wheel_Update(u8 input, u8 pulse, f32 visibility);
void __stdcall Wheel_SetAlpha(f32 alpha);
