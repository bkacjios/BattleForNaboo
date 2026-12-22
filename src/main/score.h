// HUD: the display object, weapon indicators and helpers of the score screen.
// ghidra: 87
#pragma once
#include "hal/hal.h"

typedef struct HudSprite {
    struct HudSprite* next; // +00
    u8 unk_04[0x10];
    f32 x;                  // +14
    f32 y;                  // +18
    u8 unk_1c[4];
    f32 scaleX;             // +20
    f32 scaleY;             // +24
    u8 color[3];            // +28
    u8 unk_2b[0x11];
} HudSprite;                // 0x3c

void __thiscall Hud_ScaleSprite(HudSprite* sprite, f32 scale);
u8 __fastcall Hud_AddShadow(HudSprite* sprite, HudSprite* shadow, u32 unused);
void __cdecl Hud_Create(void);
void __cdecl Hud_Reset(void);
void __thiscall Hud_SetValue(const u32* value, u32 param);
x87_ret __fastcall Hud_GetHealth(u32 player);
u16 __fastcall Hud_FindIcon(u32 key);
