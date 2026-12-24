// The lights on models: the "glw" locators of a model drawn as sprites that pulse and dim by the angle they are seen at.
// ghidra: 103
#pragma once
#include "hal/hal.h"
#include "main/model.h"

// The glows of a model, found once and shared by its instances.
typedef struct GlowSet {
    u8 count;               // +00
    u8 type[8];             // +01 in g_GlowTypes
    u8 locator[8];          // +09 group of the model
} GlowSet;                  // 0x11
RE_CHECK_LAYOUT32(sizeof(GlowSet) == 0x11, "GlowSet");

// An instance's glows: the cached frames of the locators.
typedef struct GlowSlot {
    u8 set;                 // +00
    u8 frame[8];            // +01 one more than the index in g_GlowFrames, 0 = not cached
} GlowSlot;                 // 9

// A kind of glow, chosen by the fourth letter of the locator's name.
typedef struct GlowType {
    char letter;            // +00 0 ends the table
    u8 pulse;               // +01 in g_GlowPulses
    u8 pad_02[2];
    f32 size;               // +04
    f32 near;               // +08 moved this far towards the camera
    f32 facing;             // +0c
    u8 rgba[4];             // +10
} GlowType;                 // 0x14
RE_CHECK_LAYOUT32(sizeof(GlowType) == 0x14, "GlowType");

// A blinking pattern.
typedef struct GlowPulse {
    f32 start;              // +00
    f32 speed;              // +04
    f32 offset;             // +08
    f32 width;              // +0c
    f32 phase;              // +10 0 to 2, up and down
    f32 value;              // +14
} GlowPulse;                // 0x18
RE_CHECK_LAYOUT32(sizeof(GlowPulse) == 0x18, "GlowPulse");

u8 __fastcall ModelGlow_Alloc(ModelInst* inst);
void __fastcall ModelGlow_Free(ModelInst* inst);
void __fastcall ModelGlow_Draw(ModelView* views, ModelInst* inst);
