// Values the launcher stores under HKLM\Software\LucasArts Entertainment Company LLC\Battle For Naboo\Retail.
// ghidra: 80
#pragma once
#include "gsys/gsys.h"

u8 __fastcall PcRegistry_ReadValue(void* out, const char* name, u32 size);
