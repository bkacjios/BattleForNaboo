// The title screen with the main menu: start, options, quit.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "main/hal_helper.h"
#include "main/speech.h"

#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040D8E0, void, __fastcall, hal_MaterialClearFlag30, (u16 material));
RE_FUNC(0x004B48E0, u8, __cdecl, Options_Run, (void));                  // nonzero: on to the game
RE_FUNC(0x004BB0E0, u8, __cdecl, SelectGame_Run, (void));               // 0: back
RE_FUNC(0x004BDCE0, u8, __fastcall, SelectLevel_Run, (u8 level));       // 0: back

// Everything of the logo that turns while the menu appears and when another item is chosen.
typedef struct TitleLogo {
    HalNode     node;               /* +0x00 */
    HalNodeData data;               /* +0x10 */
    HalObject   object;             /* +0x44 */
    HalMesh     mesh;               /* +0x94 */
    struct {
        u32 flags;                  /* +0xa4 HALPOLY_ */
        u32 mode;
        u32 material;               /* +0xac << 16 */
        u16 verts[4];               /* +0xb0 */
        u16 unk_14[3];
        s16 uv[4];                  /* +0xbe */
        u16 unk_22;
        u8  rgba[4];                /* +0xc8 */
    } poly;
    s16         verts[4][4];        /* +0xcc */
} TitleLogo;
RE_CHECK_LAYOUT32(sizeof(TitleLogo) == 0xec && __builtin_offsetof(TitleLogo, verts) == 0xcc, "TitleLogo");

typedef enum TitleState {
    TITLE_BACKGROUND, TITLE_BARS, TITLE_FRAME, TITLE_CORNERS, TITLE_FADE, TITLE_ARROW, TITLE_BUTTONS, TITLE_TEXTS,
    TITLE_LOGO,                     // it flies in
    TITLE_LOGO_START, TITLE_LOGO_OPTIONS, TITLE_LOGO_QUIT,  // it turns and shows the picture of the item
    TITLE_ASK_FADE, TITLE_ASK,      // "quit?"
    TITLE_WAIT, TITLE_LEAVE
} TitleState;

enum { ITEM_START, ITEM_OPTIONS, ITEM_QUIT, NUM_ITEMS };
enum { LINE_QUESTION = 3, LINE_YES, LINE_NO };
enum { TEXT_START = 0x11c, TEXT_QUIT_QUESTION = 0x13a, TEXT_YES = 0x13c, TEXT_NO = 0x13d };
enum { ANIM_ASK = 11, ANIM_GLOW = 12 };
enum { PIC_BUTTONS = 7, PIC_LOGO = 8, MENU_START = 0x1000, OFFSCREEN = 0x800, NUM_DEMOS = 5 };
enum { LOOP_CUTSCENES = 0x10000, LOOP_UNK20000 = 0x20000 };

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_SelectedLevel     RE_GLOBAL(0x005430A5, u8)
#define g_LastLevel         RE_GLOBAL(0x0054309C, u8)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_SmallFont g_Fonts[0]
#define g_HudFont g_Fonts[1]
RE_VAR_DATA(0x0052D8D8, 0x108, Picture [11], g_TitlePictures,
{
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 6, 0, "backdrop/msA07", 0, 0, 0x0, NULL, 0, 0 },
    { 6, 0, "backdrop/msA08", 0, 0, 0x0, NULL, 0, 0 },
    { 5, 0, "backdrop/fs02", 0, 0, 0x0, NULL, 0, 0 },
    { 5, 0, "backdrop/fs03", 0, 0, 0x0, NULL, 0, 0 },
    { 10, 0, "backdrop/fs01", 0, 0, 0x0, NULL, 0, 0 },
    { 6, 0, "backdrop/fs04", 0, 0, 0x0, NULL, 0, 0 },
    { 17, 0, "backdrop/msA01", 0, 0, 0x0, NULL, 0, 0 },
    { 3, 0, "backdrop/msA05", 0, 0, 0x0, NULL, 0, 0 },
    { 69, 0, "backdrop/bgA", 16, 128, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_TitleRects        RE_ARRAY(0x0052D9E0, MenuRect)      // [9]
#define g_TitleAnims        RE_ARRAY(0x0052DA70, MenuAnim)      // [13]
#define g_TitleLines        RE_ARRAY(0x0052DBE0, MenuLine)      // [6]
#define g_TitlePos6         RE_ARRAY(0x0052DCD0, s16)           // [10][2]
#define g_TitlePos7         RE_ARRAY(0x0052DCF8, s16)           // [6][2]
#define g_TitlePos8         RE_ARRAY(0x0052DD10, s16)           // [14][2]
#define g_DemoLevels        RE_ARRAY(0x0052DD48, u8)            // [NUM_DEMOS]
RE_VAR(0x00555C3C, TitleLogo*, g_TitleLogo);
RE_VAR_DEF(0x00555C3C, 4, TitleLogo*, g_TitleLogo);
#define g_TitleAnswer       RE_GLOBAL(0x00555C40, u32)          // 0 yes, 1 no
#define g_TitleIdle         RE_GLOBAL(0x00555C44, f32)          // only cleared
#define g_TitleDemo         RE_GLOBAL(0x00555C48, u8)           // Quirk: never set, so no demo ever starts
#define g_TitleQuit         RE_GLOBAL(0x00555C49, u8)
#define g_TitleTime         RE_GLOBAL(0x00555C4C, f32)          // of the logo
#define g_TitleItem         RE_GLOBAL(0x00555C50, u32)
#define g_NextDemo          RE_GLOBAL(0x00555C54, u32)

void __fastcall Title_UpdateMenu(TitleState* state);
void __fastcall Title_FadeQuestion(TitleState* state);
void __fastcall Title_UpdateQuestion(TitleState* state);
void __cdecl Title_InitTexts(void);
void __cdecl Title_InitPictures(void);
void __cdecl Title_CreateLogo(void);
void __fastcall Title_DrawLogo(HalView* view, TitleState* state);

static u16* ButtonTiles(void)
{
    return &g_PictureTiles[g_TitlePictures[PIC_BUTTONS].firstTile];
}

static void SetTextAlpha(u32 line, f32 alpha)
{
    g_Texts[line]->alpha = (u8)(s32)alpha;
}

// One frame of the pictures that slide and fade in one after the other, or out again. Returns 1 when all are gone.
static u8 Title_Step(TitleState* state, f32* sound)
{
    f32 value;
    HalBitmap* pictures = g_MenuPictures;
    switch (*state) {
    case TITLE_BACKGROUND:
        if (Menu_Animate(0, &pictures[1].x, g_MenuScaleX)) {
            if (!g_MenuForward)
                return 1;
            *sound = 0.2f;
            *state = TITLE_BARS;
        }
        break;
    case TITLE_BARS:
        Menu_Animate(1, &pictures[2].y, g_MenuScaleY);
        if (Menu_Animate(2, &pictures[3].y, g_MenuScaleY))
            *state = g_MenuForward ? TITLE_FRAME : TITLE_BACKGROUND;
        break;
    case TITLE_FRAME:
        Menu_Animate(3, &pictures[4].x, g_MenuScaleX);
        if (Menu_Animate(4, &pictures[5].x, g_MenuScaleX))
            *state = g_MenuForward ? TITLE_CORNERS : TITLE_BARS;
        break;
    case TITLE_CORNERS:
        Menu_Animate(5, &pictures[6].x, g_MenuScaleX);
        if (Menu_Animate(6, &pictures[7].x, g_MenuScaleX)) {
            if (g_MenuForward) {
                *state = TITLE_FADE;
            } else {
                *sound = 0.1f;
                *state = TITLE_FRAME;
            }
        }
        break;
    case TITLE_FADE:
        if (Menu_Animate(7, &value, 1.0f))
            *state = g_MenuForward ? TITLE_ARROW : TITLE_CORNERS;
        pictures[8].rgba[0][3] = (u8)(s32)value;
        break;
    case TITLE_ARROW:
        if (Menu_Animate(8, &value, 1.0f))
            *state = g_MenuForward ? TITLE_BUTTONS : TITLE_FADE;
        g_TitlePos8[7 * 2] = (s16)(s32)value;
        if (*state != TITLE_ARROW && !g_MenuForward)
            g_TitlePos8[7 * 2] |= OFFSCREEN;
        break;
    case TITLE_BUTTONS:
        if (Menu_Animate(9, &value, 1.0f))
            *state = g_MenuForward ? TITLE_TEXTS : TITLE_ARROW;
        for (u32 i = 0; i < 4; i++)
            g_TitlePos8[(3 + i) * 2] = (s16)(i * 16 + (s32)value);
        if (*state != TITLE_BUTTONS && !g_MenuForward)
            for (u32 i = 0; i < 4; i++)
                g_TitlePos8[(3 + i) * 2] |= OFFSCREEN;
        break;
    case TITLE_TEXTS:
        if (Menu_Animate(10, &value, 1.0f)) {
            g_TitleTime = 0.5f;
            *state = TITLE_LOGO;
            Menu_AnimateOut();
        }
        pictures[8].rgba[1][3] = (u8)(s32)value;
        pictures[8].rgba[2][3] = (u8)(s32)((long double)value * 0.5f);
        for (u32 i = 0; i < NUM_ITEMS; i++)
            SetTextAlpha(i, value);
        break;
    case TITLE_WAIT:
        g_TitleTime = hal_Rounded((long double)g_MenuDelta + g_TitleTime);
        Title_UpdateMenu(state);
        break;
    case TITLE_LEAVE: {
        const long double time = (long double)g_MenuDelta + g_TitleTime;
        g_TitleTime = hal_Rounded(time);
        if (!(time > 0.3f))
            break;
        if (Menu_Animate(10, &value, 1.0f))
            *state = TITLE_BUTTONS;
        g_TitleLogo->poly.rgba[3] = (u8)(s32)value;
        pictures[8].rgba[1][3] = (u8)(s32)value;
        pictures[8].rgba[3][3] = (u8)(s32)value;
        for (u32 i = 0; i < NUM_ITEMS; i++)
            SetTextAlpha(i, value);
        break;
    }
    case TITLE_ASK_FADE:
        Title_FadeQuestion(state);
        break;
    case TITLE_ASK:
        Title_UpdateQuestion(state);
        break;
    default:
        break;
    }
    return 0;
}

// Returns 1 to leave the game, 0 to start a level.
u8 __cdecl Title_Run(void)
{
    for (;;) {
        Menu_Open(1, 0x33, 9, 6, 9, 13, g_TitlePictures, g_TitleLines, g_TitleRects, g_TitleAnims);
        u16 saved[8];
        memcpy(saved, ButtonTiles() + 8, sizeof saved);
        Title_InitTexts();
        Title_InitPictures();
        Title_CreateLogo();
        Menu_AnimateIn();

        TitleState state = TITLE_BACKGROUND;
        f32 sound = 1000000000.0f;
        g_TitleItem = ITEM_START;
        g_TitleIdle = 0.0f;
        g_TitleTime = 0.0f;
        g_TitleDemo = 0;
        for (;;) {
            g_MenuDelta = hal_Rounded(Frontend_GetFrameDelta());
            gsys_PollInput();
            Input_Poll();
            const u8 done = Title_Step(&state, &sound);
            Menu_SoundDelayed(&sound);
            if (done)
                break;
            hal_Nop_406990();
            g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
            g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
            g_MenuView.root = NULL;
            Title_DrawLogo(&g_MenuView, &state);
            hal_BeginFrame();
            hal_RenderView(&g_MenuView);
            hal_TerminateFrameDL();
            hal_EndFrame();
        }

        hal_BackendEndScene();
        memcpy(ButtonTiles() + 8, saved, sizeof saved);
        gsys_free(g_TitleLogo);
        if (g_TitleDemo) {
            g_LoopFlags = (g_LoopFlags & ~LOOP_UNK20000) | LOOP_CUTSCENES;
            Menu_Close();
            g_SelectedLevel = g_DemoLevels[g_NextDemo++];
            if (g_NextDemo >= NUM_DEMOS)
                g_NextDemo = 0;
            return 0;
        }
        if (g_TitleItem == ITEM_OPTIONS) {
            if (!Options_Run())
                continue;
            g_TitleItem = ITEM_START;
        }
        if (g_TitleItem == ITEM_QUIT) {
            Menu_Close();
            return 1;
        }
        if (g_TitleItem != ITEM_START)
            return 0;
        while (SelectGame_Run()) {
            Menu_Close();
            if (SelectLevel_Run(g_LastLevel))
                return 0;
        }
    }
}
RE_HOOK(0x004B10E0, Title_Run);

static void PrintGlowing(u32 line, s32 text, f32 scale, u8 glow)
{
    Text_PrintLine(line, Text_Get(text, 0), scale, -1);
    TEXT_GLOW(line) = glow;
}

// Start, options or quit.
void __fastcall Title_UpdateMenu(TitleState* state)
{
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_TitleItem;
    if (pointer_Choose(pointer_Text(ITEM_START, NUM_ITEMS), &pointed)) {
        Menu_SoundMove();
        g_TitleIdle = 0.0f;
        g_TitleTime = 0.0f;
        g_TitleItem = pointed;
        *state = TITLE_LOGO_START + g_TitleItem;
    }
#endif
    if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
        if (Input_Buttons(0) & MENU_START)
            g_TitleItem = ITEM_START;
        Menu_SoundConfirm();
        g_TitleTime = 0.0f;
        if (g_TitleItem == ITEM_QUIT) {
            Menu_AnimateIn();
            Text_PrintLine(LINE_YES, Text_Get(TEXT_YES, 0), 1.0f, -1);
            Text_PrintLine(LINE_NO, Text_Get(TEXT_NO, 0), 1.0f, -1);
            g_Texts[LINE_YES]->alpha = 0;
            g_Texts[LINE_NO]->alpha = 0;
            g_TitleAnswer = 1;
            *state = TITLE_ASK_FADE;
            return;
        }
        u16* tiles = ButtonTiles();
        for (u32 i = 0; i < 3; i++)
            tiles[8 + i] = tiles[14 + i];
        for (u32 i = 0; i < NUM_ITEMS; i++)
            g_MenuPictures[8].tiles[11 + i] |= 0xc000;
        *state = TITLE_LEAVE;
        return;
    }

    u32 step = 0;
    if (Input_Buttons(0) & (MENU_UP | 0x800))
        step = 2;
    else if (Input_Buttons(0) & (MENU_DOWN | 0x400))
        step = 1;
    if (step != 0) {
        Menu_SoundMove();
        g_TitleIdle = 0.0f;
        g_TitleTime = 0.0f;
        g_TitleItem = (g_TitleItem + step) % NUM_ITEMS;
        *state = TITLE_LOGO_START + g_TitleItem;
    }

    for (u32 i = 0; i < NUM_ITEMS; i++) {
        u16* tile = &g_MenuPictures[8].tiles[11 + i];
        *tile = (*tile & 0x3fff) | (i == g_TitleItem ? 0xc000 : 0x8000);
    }
    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    for (u32 i = 0; i < NUM_ITEMS; i++) {
        if (i == g_TitleItem)
            PrintGlowing(i, TEXT_START + i, 1.3f, (u8)(s32)glow);
        else
            PrintGlowing(i, TEXT_START + i, 1.0f, 0);
    }
    const s32 height = g_SmallFont->table->unk_800[8] - 3;
    HudSprite* text = g_Texts[g_TitleItem];
    text->y = hal_Rounded((long double)height * g_TitleLines[g_TitleItem].scaleY * 0.14999998f * g_MenuScaleY + text->y);
}
RE_HOOK(0x004B18E0, Title_UpdateMenu);

// "Quit?" appears, or goes away once it is answered.
void __fastcall Title_FadeQuestion(TitleState* state)
{
    f32 alpha;
    if (Menu_Animate(ANIM_ASK, &alpha, 1.0f)) {
        if (g_MenuForward) {
            Menu_AnimateOut();
            *state = TITLE_ASK;
        } else {
            g_TitleAnims[ANIM_GLOW].time = 0.0f;
            *state = g_TitleQuit ? TITLE_LEAVE : TITLE_WAIT;
        }
    }
    SetTextAlpha(LINE_QUESTION, alpha);
    SetTextAlpha(LINE_YES, alpha);
    SetTextAlpha(LINE_NO, alpha);
}
RE_HOOK(0x004B1C50, Title_FadeQuestion);

void __fastcall Title_UpdateQuestion(TitleState* state)
{
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        *state = TITLE_ASK_FADE;
        return;
    }
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_TitleAnswer;
    if (pointer_Choose(pointer_Text(LINE_YES, 2), &pointed)) {
        Menu_SoundMove();
        g_TitleAnswer = pointed;
    }
#endif
    if (Input_Buttons(0) & (MENU_LEFT | 0x200) || Input_Buttons(0) & (MENU_RIGHT | 0x100)) {
        Menu_SoundMove();
        g_TitleAnswer = (g_TitleAnswer - 1) & 1;
    }

    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    const u8 yes = g_TitleAnswer == 0;
    if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
        if (yes)
            Menu_SoundConfirm();
        else
            Menu_SoundCancel();
        g_TitleAnims[ANIM_GLOW].time = 0.0f;
        *state = TITLE_ASK_FADE;
        glow = 255.0f;
        g_TitleQuit = yes;
    }
    Text_PrintLine(LINE_YES, Text_Get(TEXT_YES, 0), yes ? 1.2f : 1.0f, -1);
    Text_PrintLine(LINE_NO, Text_Get(TEXT_NO, 0), yes ? 1.0f : 1.2f, -1);
    TEXT_GLOW(LINE_YES) = yes ? (u8)(s32)glow : 0;
    TEXT_GLOW(LINE_NO) = yes ? 0 : (u8)(s32)glow;
    const s32 height = g_HudFont->table->unk_800[8] - 6;
    HudSprite* text = g_Texts[LINE_YES + g_TitleAnswer];
    text->y = hal_Rounded((long double)height * g_TitleLines[LINE_YES + g_TitleAnswer].scaleY * 0.100000024f * g_MenuScaleY +
                          text->y);
}
RE_HOOK(0x004B1CF0, Title_UpdateQuestion);

static void PrintHidden(u32 line, s32 text)
{
    Text_PrintLine(line, Text_Get(text, 0), 1.0f, -1);
    g_Texts[line]->alpha = 0;
}

void __cdecl Title_InitTexts(void)
{
    PrintHidden(ITEM_START, TEXT_START);
    PrintHidden(ITEM_OPTIONS, TEXT_START + 1);
    PrintHidden(LINE_QUESTION, TEXT_QUIT_QUESTION);
    PrintHidden(LINE_YES, TEXT_YES);
    PrintHidden(LINE_NO, TEXT_NO);
    PrintHidden(ITEM_QUIT, TEXT_START + 2);
}
RE_HOOK(0x004B1F50, Title_InitTexts);

void __cdecl Title_InitPictures(void)
{
    static const u8 colours[4][4] = { { 255, 255, 255, 0 }, { 255, 255, 255, 0 }, { 255, 255, 255, 0 }, { 255, 255, 255, 255 } };
    Menu_PlacePicture(0, 9, 0, 0, 23, 3, 0x2400000, NULL);
    Menu_PlacePicture(1, 0, 1, 255, 1, 1, 0x2400000 | HALBM_TRANS | HALBM_COLOUR, NULL);
    Menu_PlacePicture(2, 1, 2, 40, 1, 6, 0x2400000 | HALBM_TRANS | HALBM_COLOUR, NULL);
    Menu_PlacePicture(3, 2, 3, 40, 1, 6, 0x2400000 | HALBM_TRANS | HALBM_COLOUR, NULL);
    Menu_PlacePicture(4, 3, 4, 40, 5, 1, 0x2400000, NULL);
    Menu_PlacePicture(5, 4, 5, 40, 5, 1, 0x2400000, NULL);
    Menu_PlacePicture(6, 5, 6, 40, 1, 10, 0x2400000 | HALBM_FREEPOS, g_TitlePos6);
    Menu_PlacePicture(7, 6, 7, 40, 1, 6, 0x2400000 | HALBM_FREEPOS, g_TitlePos7);
    Menu_PlacePicture(8, 7, 8, 70, 1, 14, 0x2400000 | HALBM_TRANS | HALBM_FREEPOS | HALBM_TILECOLOUR | HALBM_TILEFADE | HALBM_UNSORTED,
                      g_TitlePos8);
    HalBitmap* pictures = g_MenuPictures;
    memcpy(pictures[1].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    memset(pictures[2].rgba[0], 255, 4);
    memset(pictures[3].rgba[0], 255, 4);
    memcpy(pictures[8].rgba, colours, sizeof colours);

    // The upper 2 bits choose one of the 4 colours. Tiles 14 to 16 are what tiles 8 to 10 become when an item is taken.
    u16* tiles = ButtonTiles();
    for (s32 i = 2; i >= 0; i--) {
        tiles[14 + i] = tiles[12 + i] | 0x4000;
        tiles[8 + i] |= 0x4000;
    }
    tiles[13] = tiles[12] = tiles[11] |= 0x8000;
    for (u32 i = 0; i < 17; i++)
        hal_MaterialClearFlag30(tiles[i] & 0x3fff);
}
RE_HOOK(0x004B20B0, Title_InitPictures);

void __cdecl Title_CreateLogo(void)
{
    static const s16 verts[4][4] = { { -256, -256, 0 }, { -256, 256, 0 }, { 256, 256, 0 }, { 256, -256, 0 } };
    static const s16 uv[4] = { 0x1000, 0x1000, 0x1000, 0x1000 };
    TitleLogo* logo = gsys_malloc(sizeof *logo, 0);
    g_TitleLogo = logo;
    memset(logo, 0, sizeof *logo);
    logo->node.data = &logo->data;
    logo->data.objects = &logo->object;
    memcpy(logo->verts, verts, sizeof verts);
    logo->object.verts = logo->verts;
    logo->object.numVerts = 4;
    logo->object.prims = &logo->mesh;
    logo->object.flags = 0x160000;
    logo->mesh.polys = &logo->poly.flags;
    logo->mesh.numPolys = 1;
    hal_ClearObjectViewFlags(&logo->object);
    logo->poly.flags = HALPOLY_TRANS | HALPOLY_TEXTURED | HALPOLY_QUAD | HALPOLY_ONESIDED;
    logo->poly.mode = 0x0a0c9005;
    logo->poly.material = g_PictureTiles[g_TitlePictures[PIC_LOGO].firstTile] << 16;
    for (u32 i = 0; i < 4; i++)
        logo->poly.verts[i] = i;
    memcpy(logo->poly.uv, uv, sizeof uv);
    memset(logo->poly.rgba, 255, 3);
}
RE_HOOK(0x004B2450, Title_CreateLogo);

void __fastcall Title_DrawLogo(HalView* view, TitleState* state)
{
    TitleLogo* logo = g_TitleLogo;
    f32 scale = 0.05f, x = 0.0f, y = 0.0f, z = 0.0f;
    switch (*state) {
    case TITLE_LOGO: {
        logo->poly.rgba[3] = 255;
        const long double turn = ((Math_EaseInOut(!(g_TitleTime >= 1.0f) ? g_TitleTime : 1.0f) - 0.5f) * 2.0f - 1.0f) * 42.9f;
        x = hal_Rounded(turn * 3.0f);
        y = hal_Rounded(turn * -11.0f);
        z = hal_Rounded(turn * 5.0f);
        const long double time = (long double)g_MenuDelta * 0.6666667f + g_TitleTime;
        g_TitleTime = hal_Rounded(time);
        if (time > 1.0f)
            *state = TITLE_WAIT;
        break;
    }
    case TITLE_LOGO_START:
    case TITLE_LOGO_OPTIONS:
    case TITLE_LOGO_QUIT: {
        // Small in the middle of the turn; there the picture changes.
        f32 half = g_TitleTime + g_TitleTime;
        if (half >= 1.0f)
            half = 2.0f - half > 0.0f ? hal_Rounded(2.0L - half) : 0.0f;
        scale = hal_Rounded((1.0f - Math_EaseInOut(half) * 0.7f) * 0.05f);
        z = hal_Rounded(Math_EaseInOut(!(g_TitleTime >= 1.0f) ? g_TitleTime : 1.0f) * 720.0f);
        if (g_TitleTime > 0.5f)
            logo->poly.material = g_PictureTiles[g_TitlePictures[PIC_LOGO].firstTile + *state - TITLE_LOGO_START] << 16;
        const long double time = (long double)g_MenuDelta + g_MenuDelta + g_TitleTime;
        g_TitleTime = hal_Rounded(time);
        if (time > 1.0f)
            *state = TITLE_WAIT;
        break;
    }
    case TITLE_ASK_FADE:
    case TITLE_ASK:
    case TITLE_WAIT:
    case TITLE_LEAVE:
        break;
    default:                        // where TITLE_LOGO begins
        x = -128.70001f;
        y = 471.90002f;
        z = -214.5f;
        break;
    }
    HalMatrix* m = &logo->data.local;
    hal_MtxSetScale(m, scale, scale, 1.0f);
    hal_MtxRotateX(m, x);
    hal_MtxRotateY(m, y);
    hal_MtxRotateZ(m, z);
    hal_MtxAddTranslation(m, -0.1605f, 0.485f, 2.0f);
    logo->node.next = view->root;
    view->root = &logo->node;
}
RE_HOOK(0x004B25E0, Title_DrawLogo);
