// The opening crawl: the logo flies away, the text rises over the planet, then ships cross the screen.
// ghidra: 143
#pragma once

#include "hal/hal.h"

void __cdecl Scroller_Run(void);
HalMatrix* __stdcall Scroller_SetMatrix(f32 y);
f32 __fastcall Scroller_BuildLetters(HalNodeData* data);
void __fastcall Scroller_InitRow(HalMesh* row, u16 material, f32 x, f32 y, f32 width, f32 height, f32* verts, u32 first);
void __fastcall Scroller_UncacheLetters(HalNodeData* data);
void __fastcall Scroller_AddRow(HalObject* object, HalMesh* row);
void __fastcall Scroller_AddObject(HalNodeData* data, HalObject* object);
void __cdecl Scroller_UpdateSound(void);
void __stdcall Scroller_MoveSound(f32 y);
void __cdecl Scroller_StartFlyBy(void);
char* __fastcall Hangar_ParseLabel(const char* name);
u8 __fastcall Scroller_GetGlyphWidth(u8 c);
u16 __fastcall Scroller_GetGlyphMaterial(u8 c);
void __cdecl Scroller_InitView(void);
