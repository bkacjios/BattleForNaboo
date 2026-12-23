// Pictures that fill the screen or a part of it: a bitmap whose tiles are materials, and its drop shadow.
// ghidra: 95
#pragma once
#include "frontend/jpeg.h"
#include "main/textset.h"

typedef struct BackdropFile {
    u32 flags;                      /* +0x00 of the texture; bits 0-2 are the kind, bit 31: palette with alpha */
    u32 unk_04;
    u16 width, height;              /* +0x08 0 = not known yet */
    u32 unk_0c;
    u8  data[4];                    /* +0x10 the palette, then the pixels */
} BackdropFile;                     /* 0x14 */

/* Two strips with a gradient, at the lower and at the right edge of a bitmap. */
typedef struct DropShadow {
    HalBitmap* P32 bottom;              /* +0x00 */
    HalBitmap* P32 right;               /* +0x04 */
    HalBitmap* P32 owner;               /* +0x08 */
    f32 size;                       /* +0x0c */
    u16 width, height;              /* +0x10 of the owner, pixels */
} DropShadow;                       /* 0x14 */

typedef struct Backdrop {
    u16 tileW, tileH;               /* +0x00 */
    u16 nibbles;                    /* +0x04 per pixel */
    u16 unk_06;
    u32 numTiles;                   /* +0x08 */
    HalBitmap* P32 bitmap;              /* +0x0c */
    BackdropFile* P32 file;             /* +0x10 */
    u16* P32 tiles;                     /* +0x14 */
    u8  letter;                     /* +0x18 in the names of the materials */
    u8  unk_19[3];
    DropShadow shadow;              /* +0x1c */
    u16 scaledW, scaledH;           /* +0x30 size on the screen, 0 = that of the image */
} Backdrop;                         /* 0x34 */

/* While the tiles are made. */
typedef struct BackdropLoader {
    u32 next;                       /* +0x00 tile */
    HalMaterial material;           /* +0x04 */
    HalTexInfo texture;             /* +0x28 */
    JpegDec* P32 jpeg;                  /* +0x60 */
    u32 unk_64;
} BackdropLoader;                   /* 0x68 */

void __cdecl Backdrop_ClearHeights(void);
void __fastcall Backdrop_SetHeights(const u16* heights);
Backdrop* __fastcall Backdrop_Load(const char* name, u32 flags, u32 tileW, u32 tileH, u32 width, u32 height);
void __fastcall Backdrop_Open(Backdrop* b, BackdropLoader* loader, const char* name);
void __fastcall Backdrop_DecodeTiles(Backdrop* b, BackdropLoader* loader, u32 count);
void __fastcall Backdrop_Close(BackdropLoader* loader);
Backdrop* __fastcall Backdrop_Alloc(u32 flags, u16 tileW, u32 tileH);
Backdrop* __fastcall Backdrop_LoadRaw(const char* name, u16 tileW, u32 tileH, u32 flag29);
void __stdcall Shadow_CreateMaterials(f32 darkest);
void __fastcall Backdrop_AddShadow(BitmapList* list, Backdrop* b, f32 size, u32 priority);
void __fastcall DropShadow_Create(BitmapList* list, DropShadow* s, HalBitmap* owner, u32 width, u32 height, f32 size, u32 priority);
void __fastcall Backdrop_UpdateShadow(BitmapList* ownerList, BitmapList* list, Backdrop* b, f32 offset);
void __fastcall Shadow_Update(BitmapList* ownerList, BitmapList* list, DropShadow* s, f32 offset);
