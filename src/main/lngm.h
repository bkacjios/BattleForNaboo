// The text table: translated texts by key.
// ghidra: 70
#pragma once
#include "gsys/base.h"

s32 __fastcall TextTable_Unescape(char* dst, const char* src);
u32 __fastcall TextTable_Load(const char* fileName);
void __cdecl TextTable_Free(void);
char* __fastcall TextTable_Find(const char* key);
