// HUD: the display object, weapon indicators and helpers of the score screen.
// ghidra: 87
#pragma once
#include "hal/hal.h"
#include "main/model.h"

typedef struct HudSprite {
    struct HudSprite* next; // +00
    u16 count;              // +04 quads
    u16 unk_06;
    u16* indices;           // +08
    s16 (*verts)[2];        // +0c x, y of each quad
    u32 flags;              // +10
    f32 x;                  // +14
    f32 y;                  // +18
    u32 unk_1c;
    f32 scaleX;             // +20
    f32 scaleY;             // +24
    u8 color[3];            // +28
    u8 alpha;               // +2b
    u8 unk_2c[0x10];
} HudSprite;                // 0x3c
_Static_assert(sizeof(HudSprite) == 0x3c, "HudSprite");

// How a line of the pause menu is printed.
typedef struct HudLine {
    f32 unk_00;
    f32 unk_04;
    f32 y;                  // +08
    f32 scaleX;             // +0c
    f32 scaleY;             // +10
    u8 rgba[4];             // +14
    u8 unk_18;
    u8 unk_19;
    u16 unk_1a;
    u16 unk_1c;
    u8 unk_1e[3];
    u8 unk_21;
    u8 unk_22;
    s8 unk_23;              // height of the line
    u16 unk_24;
    u16 unk_26;
} HudLine;                  // 0x28
_Static_assert(sizeof(HudLine) == 0x28, "HudLine");

// An entry of a page of the pause menu; the list ends at flags 0xffff.
typedef struct HudMenuItem {
    u16 flags;              // HUDITEM_
    s16 text;               // text id; for an objective its index, for a spacer its height in half lines
    u16 arg;                // page, cheat, loop flag or volume
} HudMenuItem;

enum {
    HUDITEM_SELECTABLE = 0x0001,
    HUDITEM_LOOPFLAG   = 0x0002,    // on / off, a bit of g_LoopFlags
    HUDITEM_CHEAT      = 0x0004,    // on / off, a cheat
    HUDITEM_OBJECTIVE  = 0x0010,
    HUDITEM_SUBMENU    = 0x0020,
    HUDITEM_RESUME     = 0x0040,
    HUDITEM_QUIT       = 0x0080,
    HUDITEM_INVERT     = 0x0100,
    HUDITEM_VOLUME     = 0x0200,
    HUDITEM_HELP       = 0x0400,
    HUDITEM_BAR        = 0x0800,    // a volume bar or its frame
    HUDITEM_SPACE      = 0x1000,
    HUDITEM_DIM        = 0x4000,
    HUDITEM_WHITE      = 0x8000
};

// The variables of the display object. The in-game part is filled by the object's handler (0x4C76F0).
typedef struct Hud {
    u8 unk_000[0x38];
    u16 barIndex;           // +038
    u8 unk_03a[0xa];
    HudSprite sprites[14];  // +044
    u8 unk_38c[0x18];
    u8 colors[18][4];       // +3a4 rgba of the sprites
    u32 player;             // +3ec
    f32 healthPhase;        // +3f0 of the pulse at low health
    f32 healthFlash;        // +3f4
    f32 health;             // +3f8
    u8 unk_3fc[0xc];
    ModelInst* screen;      // +408 "ps"
    ModelInst* overlay;     // +40c "ps_over"
    ModelObjectName* chrome; // +410
    u32 unk_414;
    u8 state;               // +418 0 closed, 1 opening, 2 closing, 3 open
    u8 unk_419[3];
    f32 open;               // +41c
    f32 spin;               // +420
    u8 unk_424[0x54];
    f32 unk_478;            // +478 height of the first page without objectives
    u8 unk_47c[0x368];
    u16 savedButtons[3];    // +7e4
    u8 unk_7ea[6];
    u8 unk_7f0;
    u8 unk_7f1;
    s16 selected;           // +7f2 among the selectable items
    u8 page;                // +7f4
    u8 held;                // +7f5 a button is still down
    u8 cheatTimer;          // +7f6 frames until the cheats are checked again
    u8 unk_7f7;
    f32 blink;              // +7f8
    f32 unk_7fc;
    f32 repeat;             // +800
    f32 unk_804;
    f32 unk_808;
    HudLine* lines;         // +80c [16]
    u8 unk_810[4];
    u8 unk_814;             // chosen by the craft
    u8 unk_815;
} Hud;
_Static_assert(__builtin_offsetof(Hud, player) == 0x3ec, "Hud");
_Static_assert(__builtin_offsetof(Hud, savedButtons) == 0x7e4, "Hud");
_Static_assert(__builtin_offsetof(Hud, unk_814) == 0x814, "Hud");

void __thiscall Hud_ScaleSprite(HudSprite* sprite, f32 scale);
u8 __fastcall Hud_AddShadow(HudSprite* sprite, HudSprite* shadow, u32 unused);
void __cdecl Hud_Create(void);
void __cdecl Hud_Reset(void);
void __thiscall Hud_SetValue(const u32* value, u32 param);
x87_ret __fastcall Hud_GetHealth(u32 player);
u16 __fastcall Hud_FindIcon(u32 key);
void __fastcall Hud_SetSprite(Hud* hud, u32 index, u16* indices, s16 (*verts)[2], f32 x, f32 y, f32 scale, u32 flags);
void __thiscall Hud_UpdateHealth(Hud* hud, f32 dt);
void __fastcall Hud_UpdateCharge(Hud* hud);
void __fastcall Hud_ChooseCraftIcons(Hud* hud);
u8 __fastcall Hud_Button(u32 player, u32 which);
void __thiscall Hud_UpdateMenu(Hud* hud, f32 dt);
void __fastcall Hud_Draw(ModelView* views, Hud* hud);
