// Projected shadows: the shadow records and the objects that keep one on the ground.
// ghidra: 89
#pragma once
#include "main/object.h"
#include "hal/hal.h"

typedef struct Shadow {
    u32 unk_00;             // 0
    u32 unk_04;             // 0
    u32 width;              // +008 passed through as given
    u32 length;             // +00c
    f32 unk_010;
    f32 unk_014;            // 100.0
    f32 alpha;              // +018 0..1
    u16 unk_01c;            // 0xff
    u8 unk_01e;
    u8 unk_01f[0x39];
    u32 position[3];        // +058
    u8 unk_064[8];
    u32 flags;              // +06c
    u8 geometry[0x160];
} Shadow;                   // 0x1d0

void __fastcall Shadow_LoadTexture(u32 kind);
Shadow* __thiscall Shadow_Create(u8 kind, u32 width, u32 length);
void __fastcall ShadowObj_Create(const f32* position, u16 kind, u32 width, u32 length);
u32 __thiscall ShadowObj_CreateFading(u16 kind, f32 x, f32 z, u32 width, u32 length, f32 rate);
s32 __fastcall ShadowObj_Handler(GameObj* obj, u16 msg, void* data);
s32 __fastcall ShadowObj_FadingHandler(GameObj* obj, u16 msg, void* data);
