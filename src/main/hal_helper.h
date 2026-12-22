// Loading resources and turning bitmap resources into materials.
// ghidra: 90
#pragma once
#include "hal/hal.h"

// A resource that holds one bitmap. The pointers in tex are offsets from tex until Bitmap_Relocate.
typedef struct BitmapRes {
    u32        size;            /* +0x00 bytes of the record after this word, padded to 4 in a set */
    HalTexInfo tex;             /* +0x04 */
} BitmapRes;

// Called on every bitmap of a set before its material is created.
typedef void (__fastcall* BitmapPrepareFn)(HalTexInfo* tex);

void* __fastcall Data_LoadResourceEx(const char* name, u32 memFlags);
void __fastcall Bitmap_Relocate(HalTexInfo* tex, u32 base);
u16 __fastcall Texture_LoadResource(const char* resName, const char* texName, u32 flags);
u16* __fastcall Texture_LoadSet(const char* resName, const char* nameFmt, u16* ids, u32 flags, s32 shareEvery,
                                BitmapPrepareFn prepare);
void __fastcall Texture_LoadStrip(const char* resName, const char* baseName, u16 frameHeight, u16* ids, s32 maxFrames,
                                  u32 flags);
