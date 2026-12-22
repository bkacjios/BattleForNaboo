// What the menu pages share: pictures and texts at fixed places, and values that run back and forth over time.
// ghidra: 99
#pragma once
#include "frontend/picture.h"
#include "main/score.h"
#include "main/textset.h"

typedef struct MenuRect {
    f32 x, y;                       /* +0x00 from the middle of the 640 x 480 layout */
    f32 scaleX, scaleY;             /* +0x08 */
} MenuRect;

// How a text of a page is printed.
typedef struct MenuLine {
    u32 font;                       /* +0x00 from g_SmallFont on */
    f32 x, y;                       /* +0x04 */
    f32 scaleX, scaleY;             /* +0x0c */
    u8  rgba[4];                    /* +0x14 */
    u8  shadow;                     /* +0x18 */
    u8  unk_19;
    s16 shadowDx, shadowDy;         /* +0x1a */
    u8  shadowRgba[4];              /* +0x1e */
    u8  spacing;                    /* +0x22 */
    s8  lineSpacing;                /* +0x23 */
    u16 flags;                      /* +0x24 TEXT_ */
    u16 unk_26;
} MenuLine;                         /* 0x28 */

// A value that runs from one end to the other, or swings.
typedef struct MenuAnim {
    u8  type;                       /* +0x00 low 4 bits: MENUANIM_ */
    u8  unk_01[3];
    f32 from, to;                   /* +0x04 */
    f32 delay;                      /* +0x0c seconds before it starts; MENUANIM_SWING: the speed */
    f32 tail;                       /* +0x10 seconds it rests at the end; MENUANIM_SWING: the size */
    f32 length;                     /* +0x14 seconds with both */
    f32 time;                       /* +0x18 */
} MenuAnim;                         /* 0x1c */
_Static_assert(sizeof(MenuLine) == 0x28 && sizeof(MenuAnim) == 0x1c, "menu");

enum { MENUANIM_LINEAR = 0, MENUANIM_SLOWDOWN = 1, MENUANIM_BOUNCE = 3, MENUANIM_SWING = 4 };

#define g_MenuBitmaps       RE_GLOBAL(0x00555F20, BitmapList*)
#define g_MenuScaleX        RE_GLOBAL(0x00555F30, f32)          // screen pixels per pixel of the 640 x 480 layout
#define g_MenuScaleY        RE_GLOBAL(0x00555F34, f32)
#define g_Texts             RE_GLOBAL(0x00555F4C, HudSprite**)  // [19], one per MenuLine
#define g_MenuView          RE_GLOBAL(0x00555F58, HalView)
#define g_PictureTiles      RE_GLOBAL(0x00556044, u16*)         // materials
#define g_MenuPictures      RE_GLOBAL(0x00556048, HalBitmap*)   // [32], placed by Menu_PlacePicture
#define g_MenuDelta         RE_GLOBAL(0x0055604C, f32)
#define g_MenuForward       RE_GLOBAL(0x00556054, u8)           // the direction of the animations

// ghidra: off
x87_ret __cdecl Frontend_GetFrameDelta(void);
x87_ret __stdcall Math_EaseInOut(f32 t);
RE_FUNC(0x004BFF20, void, __fastcall, Menu_Open, (u32 mode, s32 song, u32 numPictures, u32 numLines, u32 numRects, u32 numAnims,
        const Picture* pictures, const MenuLine* lines, const MenuRect* rects, MenuAnim* anims));
RE_FUNC(0x004C03F0, void, __cdecl, Menu_Close, (void));
RE_FUNC(0x004C0540, void, __fastcall, Menu_SoundDelayed, (f32* delay));
RE_FUNC(0x004C0590, void, __cdecl, Menu_SoundCancel, (void));
RE_FUNC(0x004C05F0, void, __cdecl, Menu_SoundConfirm, (void));
RE_FUNC(0x004C0650, void, __cdecl, Menu_SoundMove, (void));
RE_FUNC(0x004C0E30, void, __fastcall, Menu_PlacePicture, (u32 index, u32 picture, u32 rect, u32 priority, u16 cols, u16 rows,
        u32 flags, s16* positions));
RE_FUNC(0x004C1020, void, __fastcall, Text_PrintLine, (s32 line, const char* text, f32 scale, s32 appendTo));
RE_FUNC(0x004C1270, HudSprite*, __cdecl, Text_LinkLines, (void));
RE_FUNC(0x004C12F0, void, __cdecl, Menu_AnimateIn, (void));
RE_FUNC(0x004C1380, void, __cdecl, Menu_AnimateOut, (void));
RE_FUNC(0x004C13F0, u8, __fastcall, Menu_Animate, (u32 anim, f32* out, f32 scale));
// ghidra: on

// The shadow of the chosen text glows.
#define TEXT_GLOW(line)     (g_Texts[line]->unk_2c[8])

u8 __cdecl Title_Run(void);
u8 __cdecl Results_Run(void);
