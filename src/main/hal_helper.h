// Loading resources and turning bitmap resources into materials.
// ghidra: 90
#pragma once
#include "hal/hal.h"

// A resource that holds one bitmap. The offsets in tex count from tex.
typedef struct BitmapRes {
    u32        size;            /* +0x00 bytes of the record after this word, padded to 4 in a set */
    HalTexInfoFile tex;         /* +0x04 */
} BitmapRes;
RE_LAYOUT(BitmapRes, 0x3c);

// Called on every bitmap of a set before its material is created.
typedef void (__fastcall* BitmapPrepareFn)(HalTexInfo* tex);

void* __fastcall Data_LoadResourceEx(const char* name, u32 memFlags);
// Turns offsets into pointers in place, which only a build with 32-bit pointers can do. Bitmap_Native serves every build.
void __fastcall Bitmap_Relocate(HalTexInfo* tex, uintptr_t base);

// The description of a bitmap in a file, with pointers to its data there: the record itself, or a copy in *copy where
// pointers are larger than the record's offsets. To be called once for a record.
static inline HalTexInfo* Bitmap_Native(HalTexInfoFile* file, HalTexInfo* copy)
{
#if UINTPTR_MAX > 0xffffffffu
    return HalTexInfo_FromFile(copy, file, file);
#else
    (void)copy;
    Bitmap_Relocate((HalTexInfo*)file, (uintptr_t)file);
    return (HalTexInfo*)file;
#endif
}

u16 __fastcall Texture_LoadResource(const char* resName, const char* texName, u32 flags);
u16* __fastcall Texture_LoadSet(const char* resName, const char* nameFmt, u16* ids, u32 flags, s32 shareEvery,
                                BitmapPrepareFn prepare);
void __fastcall Texture_LoadStrip(const char* resName, const char* baseName, u16 frameHeight, u16* ids, s32 maxFrames,
                                  u32 flags);
