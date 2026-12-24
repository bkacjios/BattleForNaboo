// HUD: the display object, weapon indicators and helpers of the score screen.
// ghidra: 87
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"

typedef struct HudSprite {
    struct HudSprite* next; // +00
    u16 count;              // +04 quads
    u16 rows;
    u16* indices;           // +08
    s16 (* verts)[2];        // +0c x, y of each quad
    u32 flags;              // +10
    f32 x;                  // +14
    f32 y;                  // +18
    u32 depth;
    f32 scaleX;             // +20
    f32 scaleY;             // +24
    u8 color[3];            // +28
    u8 alpha;               // +2b
    u8 cornerRgba[0x10];
} HudSprite;                // 0x3c
RE_CHECK_LAYOUT32(sizeof(HudSprite) == 0x3c, "HudSprite");

// How a line of a menu, of the pause menu or of the hangar is printed (Text_CreateLines).
typedef struct MenuLine {
    u32 font;               // +00 from g_SmallFont on
    f32 x, y;               // +04
    f32 scaleX, scaleY;     // +0c
    u8 rgba[4];             // +14
    u8 shadow;              // +18
    u8 unk_19;
    s16 shadowDx, shadowDy; // +1a
    u8 shadowRgba[4];       // +1e
    u8 spacing;             // +22
    s8 lineSpacing;         // +23 added to the height of a line
    u16 flags;              // +24 TEXT_
    u16 unk_26;
} MenuLine;                 // 0x28
RE_CHECK_LAYOUT(sizeof(MenuLine) == 0x28, "MenuLine");

// An entry of a page of the pause menu; the list ends at flags 0xffff.
typedef struct HudMenuItem {
    u16 flags;              // HUDITEM_
    s16 text;               // text id; for an objective its index, for a spacer its height in half lines
    u16 arg;                // page, cheat, loop flag or volume
} HudMenuItem;

enum {
    HUDITEM_SELECTABLE = 0x0001,
    HUDITEM_LOOPFLAG   = 0x0002,    // on / off, a bit of g_LoopFlags
    HUDITEM_OPTION     = 0x0004,    // on / off, a bit of g_OptionFlags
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

// Messages to the display object besides those of all objects.
enum {
    HUDMSG_WIPE       = 5,      // data: f32* speed
    HUDMSG_SHOW_LIVES = 9
};

// Hud.state: the pause menu
enum { HUD_CLOSED, HUD_OPENING, HUD_CLOSING, HUD_OPEN };

// Hud_Button
enum { HUDKEY_UP, HUDKEY_DOWN, HUDKEY_LEFT, HUDKEY_RIGHT, HUDKEY_CANCEL, HUDKEY_START, HUDKEY_CONFIRM, HUDKEYS };

// The variables of the display object. The in-game part is filled by the object's handler (hud.c).
typedef struct Hud {
    u16 radarTiles[2];      // +000 "ovradar2"
    u16 playerId;           // +004 "ov_player_id"
    u16 radarHalo;          // +006
    u8 unk_008[4];
    u16 craftIcon;          // +00c
    u16 weaponIcon;         // +00e
    u8 unk_010[2];
    u16 ammoDigits[2];      // +012 tens, ones
    u16 pictures[3];        // +016 g_PictureTiles: craft, weapon, weapon 5; 0xffff not made yet
    u8 unk_01c[4];
    u8* pictureBuffer;      // +020
    u16 digits[10];         // +024 "ovsecfont"
    u16 barIndex;           // +038 "ov_wb"
    u16 wipeIndex;          // +03a "ov_wp"
    u16 halos[3];           // +03c "ovih1" to 3
    u8 unk_042[2];
    HudSprite sprites[14];  // +044
    u16 unk_38c[4];
    u8 unk_394[0x10];
    u8 colors[14][4];       // +3a4 rgba of the sprites
    u16 livesTime;          // +3dc 1/256 s since the lives were shown, 0xffff: hidden
    u8 unk_3de[2];
    HalNode* radarNode;     // +3e0
    struct Radar* radar;    // +3e4
    s32 craftType;          // +3e8 of the craft icon
    u32 player;             // +3ec
    f32 healthPhase;        // +3f0 of the pulse at low health
    f32 healthFlash;        // +3f4
    f32 health;             // +3f8
    f32 unk_3fc;
    f32 wipeSpeed;          // +400
    f32 wipe;               // +404 1 to 0, 0: none
    ModelInst* screen;      // +408 "ps"
    ModelInst* overlay;     // +40c "ps_over"
    ModelObjectName* chrome; // +410
    u32 unk_414;
    u8 state;               // +418 HUD_
    u8 unk_419[3];
    f32 open;               // +41c
    f32 spin;               // +420
    u8 unk_424[0x54];
    f32 firstPageHeight;            // +478 height of the first page without objectives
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
    MenuLine* lines;         // +80c [16]
    f32 radarAlignment;     // +810
    u8 weaponIconIndex;             // weapon icon, chosen by the craft
    u8 weaponColour;             // and its colour
    u8 wipeBit;             // a random bit, never read here
    u8 unk_817;
} Hud;
RE_CHECK_LAYOUT32(__builtin_offsetof(Hud, sprites) == 0x44, "Hud");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hud, player) == 0x3ec, "Hud");
RE_CHECK_LAYOUT32(sizeof(Hud) == 0x818, "Hud");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hud, savedButtons) == 0x7e4, "Hud");
RE_CHECK_LAYOUT32(__builtin_offsetof(Hud, weaponIconIndex) == 0x814, "Hud");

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
u32 __fastcall Hud_CopyName(char* dst, const char* src, u32 unused);
s32 __fastcall Hud_Handler(GameObj* obj, u16 event, void* data);
