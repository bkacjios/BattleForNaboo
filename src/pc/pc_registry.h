// Values the launcher stores under HKLM\Software\LucasArts Entertainment Company LLC\Battle For Naboo\Retail.
// ghidra: 80
#pragma once
#include "gsys/gsys.h"

u8 __fastcall PcRegistry_ReadValue(void* out, const char* name, u32 size);
#ifdef RE_MODERN_RENDERER
void PcRegistry_WriteValue(const char* name, const char* text);     // not in the original
#endif
