// Bitmap fonts: one material per character, and text laid out as a HalBitmap with a position per tile.
// ghidra: 93
#pragma once
#include "hal/hal.h"

typedef struct FontGlyph {
    u16 offset;                 /* +0x00 of the pixels behind the table, in the resource */
    u8  width;                  /* +0x02 */
    u8  height;                 /* +0x03 */
    s8  yOffset;                /* +0x04 taken off the line's y; -1 = no such character */
    s8  advance;                /* +0x05 */
    u8  material;               /* +0x06 from Font.firstMaterial */
    u8  unk_07;
} FontGlyph;

typedef struct FontTable {
    FontGlyph glyphs[256];
    u8 unk_800[8];
    u8 height;                  /* +0x808 of a letter, with 6 pixels of space (3 in the small font) */
    u8 lineHeight;              /* +0x809 */
} FontTable;                    /* 0x80a; the glyph pixels follow in the resource */

typedef struct Font {
    char name[0x20];            /* +0x00 of the resource */
    u32  flags;                 /* +0x20 */
    FontTable* table;           /* +0x24 */
    u32  texelBytes;            /* +0x28 of all glyphs */
    u16  firstMaterial;         /* +0x2c */
    s8   spacing;               /* +0x2e between characters */
    s8   lineSpacing;           /* +0x2f */
} Font;                         /* 0x30 */

// Text to be drawn: a bitmap with one tile per character. The positions and tile materials follow it.
typedef struct TextBitmap {
    HalBitmap bm;               /* bm.cols = characters set */
    u16  maxChars;              /* +0x3c */
    u16  unk_3e;
    s16* positions;             /* +0x40 */
    u16* tiles;                 /* +0x44 */
} TextBitmap;                   /* 0x48 */

enum {
    TEXT_CENTRE     = 0x01,     /* lines centred on x */
    TEXT_ALIGN      = 0x04,     /* lines end at x (with TEXT_CENTRE, centred) */
    TEXT_ORIGIN     = 0x10,     /* at the middle of the screen, x and y are ignored */
    TEXT_FIXEDWIDTH = 0x20,     /* every character takes the font's spacing */
};

u16 __fastcall Image_LoadMaterial(const char* resName, u8 flagA, u8 flagB);
Font* __fastcall Font_Load(const char* name, u8 size, u32 flags);
u32 __fastcall Font_UpdateTextures(Font* font, u32 previous);
void __fastcall Font_AdjustAdvances(Font* font, const char* pairs);
void __fastcall Text_SetColour(TextBitmap* text, const u32* rgba);
void __fastcall Text_SetCornerColours(TextBitmap* text, const u8* colours);
void __fastcall Font_SetSpacing(Font* font, u8 spacing, u8 lineSpacing);
TextBitmap* __fastcall Text_Create(s32 maxChars, u8 shadow, u8 shadowDx, u8 shadowDy);
// ghidra: off
void __thiscall Text_SetScale(TextBitmap* text, f32 x, f32 y);
void __thiscall Text_SetPosition(TextBitmap* text, f32 x, f32 y);
// ghidra: on
s32 __fastcall Font_GetAdvance(Font* font, u8 c);
s32 __fastcall Font_GetMaterialAdvance(Font* font, u16 material);
u16 __fastcall Font_GetMaterial(Font* font, u8 c);
u8 __fastcall Font_HasChar(Font* font, u8 c);
// ghidra: off
x87_ret __fastcall Text_Layout(const char* s, Font* font, f32 x, f32 y, TextBitmap* text, u8 flags);
// ghidra: on
