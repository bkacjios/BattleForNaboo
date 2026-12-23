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

#define g_MenuBitmaps       RE_GLOBAL(0x00555F20, BitmapList* P32)
#define g_MenuScaleX        RE_GLOBAL(0x00555F30, f32)          // screen pixels per pixel of the 640 x 480 layout
#define g_MenuScaleY        RE_GLOBAL(0x00555F34, f32)
#define g_Texts             RE_GLOBAL(0x00555F4C, HudSprite* P32* P32)  // [19], one per MenuLine
#define g_MenuView          RE_GLOBAL(0x00555F58, HalView)
#define g_PictureTiles      RE_GLOBAL(0x00556044, u16* P32)         // materials
#define g_MenuPictures      RE_GLOBAL(0x00556048, HalBitmap* P32)   // [32], placed by Menu_PlacePicture
#define g_MenuDelta         RE_GLOBAL(0x0055604C, f32)
#define g_MenuForward       RE_GLOBAL(0x00556054, u8)           // the direction of the animations

enum { MENU_SOUND_NEVER = 0x4e6e6b28 };      // 1e9f: a delayed sound that is not waiting

// ghidra: off
x87_ret __cdecl Frontend_GetFrameDelta(void);
x87_ret __stdcall Math_EaseInOut(f32 t);
// ghidra: on
void __fastcall Menu_Open(u32 mode, s32 song, u32 numPictures, u32 numLines, u32 numRects, u32 numAnims, const Picture* pictures,
                          const MenuLine* lines, const MenuRect* rects, MenuAnim* anims);
void __cdecl Menu_Close(void);
void __cdecl Menu_NopOpen(void);
void __cdecl Menu_NopClose(void);
void __fastcall Menu_StartMusic(s32 song);
void __fastcall Menu_SoundDelayed(f32* delay);
void __cdecl Menu_SoundCancel(void);
void __cdecl Menu_SoundErase(void);
void __cdecl Menu_SoundConfirm(void);
void __cdecl Menu_SoundType(void);
void __cdecl Menu_SoundMove(void);
void __cdecl Menu_SoundToggle(void);
void __cdecl Menu_SoundAccept(void);
void __fastcall Menu_LoadFonts(u8 exiting, u8 smallFont, u8 hudFont);
void __cdecl Menu_LoadPictures(void);
void __cdecl Menu_ReloadPictures(void);
void __fastcall Menu_LoadTextureSet(const char* name, u8 create, u32 unused1, u32 tile, u32 unused3, u32 unused4);
void __fastcall Menu_PlacePicture(u32 index, u32 picture, u32 rect, u32 priority, u16 cols, u16 rows, u32 flags, s16* positions);
void __fastcall Text_CreateLines(u32 count, const MenuLine* lines);
void __cdecl Text_FreeLines(void);
void __fastcall Text_PrintLine(s32 line, const char* text, f32 scale, s32 appendTo);
HudSprite* __cdecl Text_LinkLines(void);
void __cdecl Menu_AnimateIn(void);
void __cdecl Menu_AnimateOut(void);
u8 __fastcall Menu_Animate(u32 anim, f32* out, f32 scale);

// The shadow of the chosen text glows.
#define TEXT_GLOW(line)     (g_Texts[line]->unk_2c[8])

u8 __cdecl Title_Run(void);
