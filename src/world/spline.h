// The camera and movement splines of a level, "<level>/spl": records of 0x6c bytes, kept whole in memory or read one by
// one into a small cache.
// ghidra: 92
#pragma once
#include "gsys/base.h"

typedef struct SplineRecord {
    u8 data[0x6c];
    u32 offset;                 /* +0x6c in the file */
} SplineRecord;

void* __fastcall Spline_Get(const void *set, void *user, s32 index);
void __fastcall Spline_LoadFile(const char *level);
void __cdecl Spline_CloseFile(void);
