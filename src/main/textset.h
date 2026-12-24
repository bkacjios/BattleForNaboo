// Text in one of nine fonts, one bitmap per line of text, and lists of bitmaps to draw. Used by the
// menus, the credits and the title pages.
// ghidra: 74
#pragma once
#include "hal/hal.h"
#include "frontend/fonts.h"

typedef struct BitmapEntry {
    HalBitmap* bm;
    u8   priority;              /* +0x04 ascending in the list */
    u8   visible;               /* +0x05 */
    u16  unk_06;
} BitmapEntry;

typedef struct BitmapList {
    BitmapEntry* entries;
    u16  count;                 /* +0x04 */
    u16  max;                   /* +0x06 never checked */
} BitmapList;

typedef struct TextSet {
    const char* fontName;
    u8   size;                  /* +0x04 also the line height */
    s8   spacing;               /* +0x05 */
    s8   lineSpacing;           /* +0x06 */
    u8   unk_07;
    u32  used;                  /* +0x08 bit per text */
    s16* positions;             /* +0x0c maxChars (x, y) per text */
    s16* origins;               /* +0x10 (x, y) per text */
    HalBitmap* texts;           /* +0x14 */
    BitmapList* list;           /* +0x18 NULL = none */
    u16* tiles;                 /* +0x1c maxChars per text */
    u16  maxChars;              /* +0x20 */
    u8   count;                 /* +0x22 texts */
    u8   unk_23;
    s16* tabs;                  /* +0x24 x of the tab stops */
    s16  numTabs;               /* +0x28 */
    u16  unk_2a;
    Font* font;                 /* +0x2c */
} TextSet;                      /* 0x30 */
RE_CHECK_LAYOUT32(sizeof(TextSet) == 0x30, "TextSet");

RE_VAR(0x005233D8, TextSet* [9], g_TextSets);

/* Two texts at one place, one fading into the other. */
typedef struct TextFade {
    u8   current;               /* +0x00 0 or 1 */
    s8   direction;             /* +0x01 0 = not fading */
    u16  unk_02;
    f32  level;                 /* +0x04 alpha of the second text, 0-255 */
    u8   set;                   /* +0x08 */
    u8   index;                 /* +0x09 of the first text */
    s16  x;                     /* +0x0a */
    s16  y;                     /* +0x0c */
    u8   speed;                 /* +0x0e alpha steps per 1/30 s */
    u8   unk_0f;
    char* text;                 /* +0x10 the current one */
    BitmapList* list;           /* +0x14 */
} TextFade;

enum {
    TEXTSET_CENTRE = 0x02,
    TEXTSET_WRAP   = 0x04,
    TEXTSET_LEFTFN = 0x08,      /* the left edge of a line comes from TextSet_SetLeftEdgeFn's function */
    TEXTSET_RIGHT  = 0x10
};

typedef s16 (__fastcall *TextLeftEdgeFn)(s32 y);

void __cdecl TextSet_ResetAll(void);
void __fastcall TextSet_Create(BitmapList* list, u16 set, u16 count, u16 maxChars);
void __fastcall TextSet_SetCornerColour(u16 set, u16 index, u8 corner, const u8* rgb);
void __fastcall TextSet_SetAlpha(u16 set, u16 index, u8 alpha);
// ghidra: off
x87_ret __fastcall TextSet_SetScale(u16 set, u16 index, f32 scale);
// ghidra: on
void __fastcall TextSet_AddToList(u16 set, u8 priority);
void __fastcall TextSet_SetShadow(u16 set, u8 dx, u8 dy, const u32* rgba, u8 alpha);
HalBitmap* __fastcall TextSet_SetText(u16 set, char* text, u16 index, f32 x, f32 y);
void __fastcall TextSet_Layout(u16 set, HalBitmap* bm, u16 maxChars, char* text, f32 x, f32 y);
void __fastcall TextSet_SetLayout(u8 flags, s16 alignWidth, s16 wrapWidth);
TextFade* __fastcall TextFade_Create(u16 set, char* text, u8 speed, u16 index, s16 x, s16 y);
u8 __fastcall TextFade_SetText(TextFade* fade, char* text);
void __thiscall TextFade_Update(TextFade* fade, f32 alpha, f32 dt);
void __fastcall TextSet_SetLeftEdgeFn(TextLeftEdgeFn fn);
s32 __fastcall TextSet_GetHeight(u16 set, u16 index);
BitmapList* __fastcall BitmapList_Create(u16 max);
void __fastcall BitmapList_Free(BitmapList* list);
void __fastcall BitmapList_Add(BitmapList* list, HalBitmap* bm, u8 priority);
void __fastcall BitmapList_Remove(BitmapList* list, HalBitmap* bm);
void __fastcall BitmapList_SetVisible(BitmapList* list, HalBitmap* bm, u8 visible);
u8 __fastcall BitmapList_IsVisible(BitmapList* list, HalBitmap* bm);
void __fastcall BitmapList_SetPriority(BitmapList* list, HalBitmap* bm, u8 priority);
HalBitmap* __fastcall BitmapList_Link(BitmapList* list, s32 alpha);
