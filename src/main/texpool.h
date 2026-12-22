// The texture pool of a level ("tpoolNN"): materials made from it on demand, and smaller versions of textures.
// ghidra: 78
#pragma once
#include "hal/hal.h"

typedef struct TexDesc {
    u16 id;                 // +00 0 ends a list
    u8  width;              // +02 0 = 256
    u8  height;             // +03 0 = 256
    u32 flags;              // +04 HalTexInfo.flags; 0x8000 = has a colour key
    u32 offset;             // +08 in the pool
    u32 colourKey;          // +0c
    u8  colour[3];          // +10 used without a colour key
    u8  mips;               // +13 in bits 4-6
    u8  palette[1];         // +14 16 or 256 colours for kinds 0 and 1
} TexDesc;

void __cdecl TexPool_Init(void);
u16 __fastcall TexPool_Get(const TexDesc* desc);
const TexDesc* __fastcall TexDesc_Next(const TexDesc* desc);
u16 __fastcall TexPool_GetMaterial(u16 slot);
u8 __fastcall TexPool_IsTransparent(u16 slot);

u8 __fastcall Texture_MakeMips(HalTexInfo* tex);
void __fastcall Texture_Downscale16(u8* out, const u8* in, s32 width, s32 height, s32 shift);
void __fastcall Texture_Halve24(u8* out, const u8* in, s32 width, s32 height, s32 r, s32 g, s32 b);
u8 __fastcall Texture_ReduceColours(HalTexInfo* tex);
u8 __fastcall Texture_HalveSize(HalTexInfo* tex);
void __fastcall Texture_Halve16(u8* out, const u8* in, s32 width, s32 height);

// Empty in the released game.
void __cdecl Nop_439B60(void);
void __cdecl Nop_439B80(void);
void __cdecl Nop_439BA0(void);
void __cdecl Nop_439BC0(void);
