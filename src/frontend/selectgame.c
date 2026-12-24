// The page that chooses a saved game: three cards on a turning drum, a name for a new one, and deleting one.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "frontend/save.h"
#include "frontend/wheel.h"
#include "main/speech.h"
#include "musyx/lib.h"
#include "main/hal_helper.h"

#include <string.h>

RE_VAR_DEF(0x00556048, 4, HalBitmap*, g_MenuPictures);

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040BE30, u8, __fastcall, hal_SetUnk5394F8, (HalRectList* rects));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));


// What a card of the drum shows. The one at the front is g_Cards[g_DrumAngle / 120 + 1].
typedef struct SaveCard {
    u8  slot;                       /* +0x00 */
    u8  unk_01[3];
    SaveSlot* save;                 /* +0x04 NULL: empty */
    char name[4];                   /* +0x08 */
    char picture[16];               /* +0x0c of the last level that is open */
    char counts[4][3];              /* +0x1c medals of each kind */
} SaveCard;                         /* 0x28 */
RE_CHECK_LAYOUT32(sizeof(SaveCard) == 0x28, "SaveCard");

enum {
    SELECT_SLIDE_IN, SELECT_CHOOSE, SELECT_SLIDE_UP, SELECT_APPEAR, SELECT_WHEEL_IN, SELECT_WHEEL_OUT, SELECT_NAME,
    SELECT_ASK_UP, SELECT_ASK_DOWN, SELECT_ASK, SELECT_TURN_RIGHT, SELECT_TURN_LEFT, SELECT_DELETE
};
enum { CARD_START, CARD_DELETE, CARD_BACK, NUM_CHOICES };          // g_Choice
enum { LINE_TITLE, LINE_DELETE, LINE_BACK, LINE_ASK, LINE_SURE, LINE_YES, LINE_NO, LINE_NAME,
       LINE_COUNTS = 10, NUM_COUNTS = 4 };                          // lines 7-9 are the names of the three cards
enum { ANIM_GLOW = 6, MENU_START = 0x1000, KEY_UP = 0x800, KEY_DOWN = 0x400, KEY_LEFT = 0x200, KEY_RIGHT = 0x100 };

#define g_LoadedSlot        RE_GLOBAL(0x005430A4, u8)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_Medals            RE_ARRAY(0x00543088, u8)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
#define g_Alphabet          ((const char*)RE_IMAGE_PTR(*RE_IMAGE(0x00531374, u32)))
RE_VAR(0x00556EE0, Wheel*, g_Wheel);
#define WHEEL_SPEED         (g_Wheel->speed)
RE_VAR_DATA(0x00530108, 0x198, Picture [17], g_SelectGamePictures,
{
    { 24, 0, "backdrop/bgS", 64, 32, 0x0, NULL, 0, 0 },
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 42, 0, "backdrop/ls00", 32, 32, 0x4000000, "backdrop/ls_alpha", 0, 0 },
    { 42, 0, NULL, 32, 32, 0x4000000, "backdrop/ls_alpha", 0, 0 },
    { 42, 0, NULL, 32, 32, 0x4000000, "backdrop/ls_alpha", 0, 0 },
    { 42, 0, NULL, 32, 32, 0x4000000, "backdrop/ls_alpha", 0, 0 },
    { 1, 0, "backdrop/ls_shadow0", 64, 64, 0x20000005, NULL, 0, 0 },
    { 1, 0, "backdrop/ls_shadow1", 64, 64, 0x20000005, NULL, 0, 0 },
    { 1, 0, "backdrop/ls_shadow2", 32, 128, 0x20000005, NULL, 0, 0 },
    { 4, 0, "backdrop/msMedals", 0, 0, 0x0, NULL, 0, 0 },
    { 7, 0, "backdrop/fs05", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/fs06", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/msC15", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/msS70", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonA", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonB", 0, 0, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_SelectGameRects   RE_ARRAY(0x005302A0, MenuRect)      // [10]
#define g_SelectGameAnims   RE_ARRAY(0x00530340, MenuAnim)      // [7]
#define g_SelectGameLines   RE_ARRAY(0x00530408, MenuLine)      // [17]
#define g_SelectGamePos     RE_ARRAY(0x005306B8, s16)           // [12]
#define g_SelectGameBorder  RE_ARRAY(0x005306D0, u8)            // [3]
#define g_SelectGameResult  RE_GLOBAL(0x00555DD8, u8)           // nonzero: a game was chosen
#define g_FirstQuestion     RE_GLOBAL(0x00555DDC, u32)          // the first question and the choices change places
#define g_DrumAngle         RE_GLOBAL(0x00555DE0, s32)          // -120, 0 or 120 degrees
#define g_ConfirmName       RE_GLOBAL(0x00555DE4, u8)           // the question is about a new name
#define g_DrumNamesDue      RE_GLOBAL(0x00555DE5, u8)           // the names are changed halfway round
#define g_DeletePictureDue  RE_GLOBAL(0x00555DE6, u8)
#define g_NameLength        RE_GLOBAL(0x00555DE8, u32)
#define g_SelectAnswer      RE_GLOBAL(0x00555DEC, u32)          // 0 yes, 1 no
#define g_WheelFade         RE_GLOBAL(0x00555DF0, f32)
#define g_AskFade           RE_GLOBAL(0x00555DF4, f32)
RE_VAR(0x00555DF8, SaveCard [3], g_Cards);  // [3]
RE_VAR_DEF(0x00555DF8, 0x78, SaveCard [3], g_Cards);
#define g_DrumTime          RE_GLOBAL(0x00555E70, f32)          // of the turn or the deleting
#define g_Choice            RE_GLOBAL(0x00555E74, u32)

u8 __cdecl SelectGame_Run(void);
void __fastcall SelectGame_UpdateMenu(u32* state);
void __fastcall SelectGame_UpdateChoice(u32* state);
void __stdcall SelectGame_Appear(f32 alpha);
void __fastcall SelectGame_FadeWheel(u32 state, f32 fade);
void __fastcall SelectGame_FadeQuestion(u32 state, f32 fade);
void __fastcall SelectGame_UpdateName(u32* state);
void __fastcall SelectGame_UpdateQuestion(u32* state);
void __cdecl SelectGame_InitCards(void);
void __fastcall SelectGame_Turn(u32* state, f32 alpha);
void __fastcall SelectGame_UpdateDelete(u32* state);
void __fastcall SelectGame_ShowCard(s8 card);
void __cdecl SelectGame_InitTexts(void);
void __cdecl SelectGame_InitPictures(void);

static void Print(u32 line, const char* text, f32 scale)
{
    Text_PrintLine(line, text, scale, -1);
}

static void SetTextAlpha(u32 line, u8 alpha)
{
    g_Texts[line]->alpha = alpha;
}

static SaveCard* FrontCard(void)
{
    return &g_Cards[g_DrumAngle / 120 + 1];
}

static u16* TilesOf(u32 picture)
{
    return &g_PictureTiles[g_SelectGamePictures[picture].firstTile];
}

// The text of a line moves down by what its font is taller than 6.
static void LowerText(u32 line)
{
    const s32 lower = (s32)g_HudFont->table->unk_800[8] - 6;
    HudSprite* text = g_Texts[line];
    text->y = hal_Rounded((long double)lower * g_SelectGameLines[line].scaleY * 0.100000024f * g_MenuScaleY + text->y);
}

u8 __cdecl SelectGame_Run(void)
{
    SelectGame_InitCards();
    Menu_Open(1, 0x33, 0x10, 0x11, 10, 7, g_SelectGamePictures, g_SelectGameLines, g_SelectGameRects, g_SelectGameAnims);
    Wheel_Create(0.0f, 0.453f, -6.448f, 0.241f);
    SelectGame_InitTexts();
    SelectGame_InitPictures();
    g_MenuView.zNear = 0.390625f;
    Menu_AnimateIn();
    g_Choice = 0;
    u32 state = SELECT_SLIDE_IN;
    g_Time = 0.0f;
    g_ConfirmName = 0;
    f32 value = 0.0f;
    for (;;) {
        const long double delta = Frontend_GetFrameDelta();
        g_MenuDelta = (f32)delta;
        g_Time = hal_Rounded(delta + g_Time);
        gsys_PollInput();
        Input_Poll();
        g_MenuView.root = NULL;

        switch (state) {
        case SELECT_SLIDE_IN:
            if (Menu_Animate(0, &g_MenuPictures[1].x, g_MenuScaleX)) {
                if (!g_MenuForward)
                    goto leave;
                state = SELECT_SLIDE_UP;
            }
            break;
        case SELECT_SLIDE_UP:
            Menu_Animate(3, &g_MenuPictures[11].x, g_MenuScaleX);
            Menu_Animate(4, &g_MenuPictures[12].x, g_MenuScaleX);
            Menu_Animate(1, &g_MenuPictures[9].x, g_MenuScaleX);
            if (Menu_Animate(2, &g_MenuPictures[10].x, g_MenuScaleX))
                state = SELECT_APPEAR;
            break;
        case SELECT_CHOOSE:
            SelectGame_UpdateMenu(&state);
            break;
        case SELECT_APPEAR:
            if (Menu_Animate(5, &value, 1.0f)) {
                if (g_MenuForward) {
                    Menu_AnimateOut();
                    state = SELECT_CHOOSE;
                } else {
                    hal_SetUnk5394F8(NULL);
                    state = SELECT_SLIDE_IN;
                }
            }
            SelectGame_Appear(value);
            break;
        case SELECT_WHEEL_IN: {
            const long double fade = (long double)g_MenuDelta + g_MenuDelta + g_WheelFade;
            g_WheelFade = fade < 1.0f ? (f32)fade : 1.0f;
            SelectGame_FadeWheel(SELECT_WHEEL_IN, hal_Rounded((long double)g_WheelFade * 255.0f));
            if (g_WheelFade == 1.0f)
                state = SELECT_NAME;
            break;
        }
        case SELECT_WHEEL_OUT: {
            const long double fade = g_WheelFade - ((long double)g_MenuDelta + g_MenuDelta);
            g_WheelFade = fade > 0.0f ? (f32)fade : 0.0f;
            SelectGame_FadeWheel(SELECT_WHEEL_OUT, hal_Rounded((long double)g_WheelFade * 255.0f));
            if (g_WheelFade == 0.0f)
                state = SELECT_ASK;
            break;
        }
        case SELECT_NAME:
            SelectGame_UpdateName(&state);
            break;
        case SELECT_ASK_UP: {
            const long double fade = (long double)g_MenuDelta + g_MenuDelta + g_AskFade;
            g_AskFade = fade < 1.0f ? (f32)fade : 1.0f;
            SelectGame_FadeQuestion(SELECT_ASK_UP, hal_Rounded((long double)g_AskFade * 255.0f));
            if (g_AskFade == 1.0f)
                state = g_FirstQuestion ? SELECT_ASK : SELECT_CHOOSE;
            break;
        }
        case SELECT_ASK_DOWN: {
            const long double fade = g_AskFade - ((long double)g_MenuDelta + g_MenuDelta);
            g_AskFade = fade > 0.0f ? (f32)fade : 0.0f;
            SelectGame_FadeQuestion(SELECT_ASK_DOWN, hal_Rounded((long double)g_AskFade * 255.0f));
            if (g_AskFade == 0.0f)
                state = g_FirstQuestion ? SELECT_CHOOSE : SELECT_ASK;
            break;
        }
        case SELECT_ASK:
            SelectGame_UpdateQuestion(&state);
            break;
        case SELECT_TURN_RIGHT:
        case SELECT_TURN_LEFT:
            g_DrumTime = hal_Rounded((long double)g_DrumTime + g_MenuDelta);
            SelectGame_Turn(&state, 1.0f);
            break;
        case SELECT_DELETE:
            g_DrumTime = hal_Rounded((long double)g_DrumTime + g_MenuDelta);
            SelectGame_UpdateDelete(&state);
            break;
        }
        hal_Nop_406990();
        g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
        g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
        hal_BeginFrame();
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }
leave:
    hal_BackendEndScene();
    Wheel_Free();
    Save_Load(g_LoadedSlot);
    return g_SelectGameResult;
}
RE_HOOK(0x004BB0E0, SelectGame_Run);

// Turning the drum and choosing what to do with the card at the front.
void __fastcall SelectGame_UpdateMenu(u32* state)
{
#ifdef RE_ENHANCEMENTS
    // the two words, the card at the front, and the cards beside it, which a click turns to the front
    s32 over = pointer_Text(LINE_DELETE, 1) == 0 ? CARD_DELETE : pointer_Text(LINE_BACK, 1) == 0 ? CARD_BACK : -1;
    const int left = pointer_In(-210.0f, -95.0f, -86.0f, 95.0f), right = pointer_In(86.0f, -95.0f, 210.0f, 95.0f);
    if (over < 0 && (left || right || pointer_In(-86.0f, -110.0f, 86.0f, 95.0f)))
        over = CARD_START;
    u32 pointed = g_Choice;
    if (pointer_Choose(over, &pointed)) {
        Menu_SoundMove();
        g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
        g_Choice = pointed;
    }
    if ((left || right) && pointer_Clicked())
        pointer_Press(left ? MENU_LEFT : MENU_RIGHT);
#endif
    SelectGame_UpdateChoice(state);
    if (*state != SELECT_CHOOSE)
        return;
    u8 turning = 0;
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        g_SelectGameResult = 0;
        *state = SELECT_APPEAR;
        turning = 1;
    }
    if (!turning && (Input_Buttons(0) & (0x800000 | KEY_LEFT)) && g_Choice == CARD_START) {
        sndFXStart(0x9a, 0x80, 0x40, 0);
        g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
        g_DrumTime = 0.0f;
        *state = SELECT_TURN_LEFT;
        turning = 1;
    }
    if (!turning && (Input_Buttons(0) & (0x400000 | KEY_RIGHT)) && g_Choice == CARD_START) {
        sndFXStart(0x9a, 0x80, 0x40, 0);
        g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
        g_DrumTime = 0.0f;
        *state = SELECT_TURN_RIGHT;
        turning = 1;
    }
    if (!turning) {
        u32 step = 0;
        if (Input_Buttons(0) & (0x200000 | KEY_UP))
            step = 2;
        else if (Input_Buttons(0) & (0x100000 | KEY_DOWN))
            step = 1;
        if (step) {
            Menu_SoundMove();
            g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
            g_Choice = (g_Choice + step) % NUM_CHOICES;
        }
    }
    if (*state == SELECT_CHOOSE && g_Choice == CARD_START)
        return;
    g_MenuPictures[6].rgba[0][0] = 0;
    g_MenuPictures[7].rgba[0][0] = 0;
    g_MenuPictures[8].rgba[0][0] = 0;
}
RE_HOOK(0x004BB680, SelectGame_UpdateMenu);

// The three choices under the card: the glow on the chosen one, and choosing it.
void __fastcall SelectGame_UpdateChoice(u32* state)
{
    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);

    u8 glowDelete = 0, glowBack = 0;
    f32 scaleDelete = 1.0f, scaleBack = 1.0f;
    switch (g_Choice) {
    case CARD_START:
        g_MenuPictures[7 + g_DrumAngle / 120].rgba[0][0] = (u8)(s32)glow;
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundConfirm();
            if (FrontCard()->save) {
                sndVolume(0, 1500, 0xfd);
                sndVolume(0, 1500, 0xfe);
                g_SelectGameResult = 1;
                g_LoadedSlot = FrontCard()->slot;
                *state = SELECT_APPEAR;
            } else {
                Wheel_SetPlace(0.0f, 0.453f, -6.448f, 0.241f);
                g_NameLength = 0;
                g_WheelFade = 0.0f;
                *state = SELECT_WHEEL_IN;
            }
        }
        break;
    case CARD_DELETE:
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            if (!FrontCard()->save) {
                Menu_SoundCancel();
            } else {
                Menu_SoundConfirm();
                Print(LINE_YES, Text_Get(0x13c, 0), 1.0f);
                Print(LINE_NO, Text_Get(0x13d, 0), 1.0f);
                SetTextAlpha(LINE_YES, 0);
                SetTextAlpha(LINE_NO, 0);
                g_AskFade = 0.0f;
                g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
                g_SelectAnswer = 1;
                g_FirstQuestion = 1;
                g_ConfirmName = 0;
                *state = SELECT_ASK_UP;
                glow = 255.0f;
            }
        }
        glowDelete = (u8)(s32)glow;
        scaleDelete = 1.2f;
        break;
    case CARD_BACK:
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundCancel();
            g_SelectGameResult = 0;
            *state = SELECT_APPEAR;
        }
        glowBack = (u8)(s32)glow;
        scaleBack = 1.2f;
        break;
    }
    Print(LINE_DELETE, Text_Get(0x130, 0), scaleDelete);
    Print(LINE_BACK, Text_Get(0x125, 0), scaleBack);
    TEXT_GLOW(LINE_DELETE) = glowDelete;
    TEXT_GLOW(LINE_BACK) = glowBack;
    if (g_Choice != CARD_START)
        LowerText(g_Choice);
}
RE_HOOK(0x004BB830, SelectGame_UpdateChoice);

// The page comes in or goes out: the drum turns into place while everything fades.
void __stdcall SelectGame_Appear(f32 alpha)
{
    const f32 t = hal_Rounded((long double)alpha * 0.003921569f);
    g_DrumTime = 0.0f;
    const f32 eased = hal_Rounded(Math_EaseInOut(t));
    u32 state = SELECT_TURN_RIGHT;
    u32 shown = 0;
    if (eased > 0.05f) {
        shown = 1;
        SelectGame_Turn(&state, eased);
        g_MenuPictures[13].tiles = TilesOf(12);
    }

    const u8 a = (u8)(s32)alpha;
    SetTextAlpha(14, a);
    SetTextAlpha(15, a);
    if (g_ConfirmName) {
        SetTextAlpha(LINE_ASK, a);
        SetTextAlpha(LINE_YES, a);
        SetTextAlpha(LINE_NO, a);
    } else {
        SetTextAlpha(LINE_DELETE, a);
        SetTextAlpha(LINE_BACK, a);
    }
    for (u32 i = 0; i < NUM_COUNTS; i++)
        SetTextAlpha(LINE_COUNTS + i, a);
    SetTextAlpha(7, (u8)(((u32)g_SelectGameLines[7].rgba[3] * a) >> 8));
    SetTextAlpha(8, a);
    SetTextAlpha(9, (u8)(((u32)g_SelectGameLines[9].rgba[3] * a) >> 8));
    g_MenuPictures[15].rgba[0][3] = a;
    g_MenuPictures[2].rgba[0][3] = a;
    for (u32 i = 3; i < 9; i++)
        g_MenuPictures[i].cols = (u16)(shown * (i < 6 ? 6 : 3));
}
RE_HOOK(0x004BBC40, SelectGame_Appear);

// The wheel of letters comes in (SELECT_WHEEL_IN) or goes, and the texts that it covers the other way round.
void __fastcall SelectGame_FadeWheel(u32 state, f32 fade)
{
    Wheel_Update(0, 0, hal_Rounded(Math_EaseInOut(hal_Rounded((long double)fade * 0.003921569f))));
    const u8 a = (u8)(s32)(255.0L - fade);
    if (state == SELECT_WHEEL_OUT) {
        SetTextAlpha(LINE_ASK, a);
        SetTextAlpha(LINE_YES, a);
        SetTextAlpha(LINE_NO, a);
    } else {
        SetTextAlpha(LINE_DELETE, a);
        SetTextAlpha(LINE_BACK, a);
    }
    SetTextAlpha(15, a);
    SetTextAlpha(16, (u8)(0xff - a));
}
RE_HOOK(0x004BBE70, SelectGame_FadeWheel);

// Cross-fades of the questions. With g_FirstQuestion the choices and the first question change places, without it
// SELECT_ASK_UP brings the choices back from the second one and SELECT_ASK_DOWN goes from the first to the second.
void __fastcall SelectGame_FadeQuestion(u32 state, f32 fade)
{
    const u8 a = (u8)(s32)(255.0L - fade);
    const u8 b = (u8)(0xff - a);
    if (!g_FirstQuestion) {
        if (state == SELECT_ASK_UP) {
            SetTextAlpha(LINE_DELETE, b);
            SetTextAlpha(LINE_BACK, b);
            SetTextAlpha(LINE_SURE, a);
            SetTextAlpha(LINE_YES, a);
            SetTextAlpha(LINE_NO, a);
        } else {
            SetTextAlpha(LINE_ASK, b);
            SetTextAlpha(LINE_SURE, a);
        }
    } else {
        SetTextAlpha(LINE_DELETE, a);
        SetTextAlpha(LINE_BACK, a);
        SetTextAlpha(LINE_ASK, b);
        SetTextAlpha(LINE_YES, b);
        SetTextAlpha(LINE_NO, b);
    }
}
RE_HOOK(0x004BBF40, SelectGame_FadeQuestion);

// Typing the three letters of a new game's name on the wheel.
void __fastcall SelectGame_UpdateName(u32* state)
{
    const s8 letter = (s8)Wheel_Update(1, 1, 1.0f);
    if (WHEEL_SPEED == 0.0f) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            SaveCard* card = FrontCard();
            card->name[g_NameLength] = g_Alphabet[letter];
            g_NameLength++;
            Print(8, card->name, 1.0f);
            Menu_SoundConfirm();
            if (g_NameLength == 3) {
                Print(LINE_YES, Text_Get(0x13c, 0), 1.0f);
                Print(LINE_NO, Text_Get(0x13d, 0), 1.0f);
                SetTextAlpha(LINE_YES, 0);
                SetTextAlpha(LINE_NO, 0);
                g_AskFade = 1.0f;
                g_SelectAnswer = 0;
                g_ConfirmName = 1;
                *state = SELECT_WHEEL_OUT;
            }
        }
        if (Input_Buttons(0) & MENU_CANCEL) {
            if (g_NameLength > 0) {
                g_NameLength--;
                FrontCard()->name[g_NameLength] = '-';
                Menu_SoundErase();
                Print(8, FrontCard()->name, 1.0f);
                Input_ClearButtons(0, 0xc04300, 0);
                return;
            }
            Menu_SoundCancel();
        }
    }
    Input_ClearButtons(0, 0xc04300, 0);
}
RE_HOOK(0x004BC050, SelectGame_UpdateName);

// "Is this name right?" and "delete the game?".
void __fastcall SelectGame_UpdateQuestion(u32* state)
{
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_SelectAnswer;
    if (pointer_Choose(pointer_Text(LINE_YES, 2), &pointed)) {
        Menu_SoundMove();
        g_SelectAnswer = pointed;
    }
#endif
    if (Input_Buttons(0) & (0x800000 | KEY_LEFT)) {
        Menu_SoundMove();
        g_SelectAnswer = (g_SelectAnswer - 1) & 1;
    } else if (Input_Buttons(0) & (0x400000 | KEY_RIGHT)) {
        Menu_SoundMove();
        g_SelectAnswer = (g_SelectAnswer - 1) & 1;
    }

    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    const u32 answer = g_SelectAnswer;

    u8 glowYes = 0, glowNo = 0;
    f32 scaleYes = 1.0f, scaleNo = 1.0f;
    u8 no = (Input_Buttons(0) & MENU_CANCEL) != 0;
    if (!no && g_SelectAnswer == 1 && (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)))
        no = 1;
    if (no) {
        Menu_SoundCancel();
        g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
        TEXT_GLOW(LINE_DELETE) = 0;
        glow = 255.0f;
        if (g_ConfirmName) {
            SaveCard* card = FrontCard();
            strcpy(card->name, "---");
            Print(8, card->name, 1.0f);
            g_FirstQuestion = 1;
            *state = SELECT_ASK_DOWN;
        } else {
            *state = g_FirstQuestion ? SELECT_ASK_DOWN : SELECT_ASK_UP;
        }
    }
    if (no || g_SelectAnswer != 0) {
        scaleNo = 1.2f;
        glowNo = (u8)(s32)glow;
    } else {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            if (g_ConfirmName) {
                Menu_SoundConfirm();
                SaveCard* card = FrontCard();
                g_LoadedSlot = card->slot;
                if (!card->save) {
                    Profile_Reset(card->slot, card->name);
                    Save_Store(g_LoadedSlot);
                }
                sndVolume(0, 1500, 0xfd);
                sndVolume(0, 1500, 0xfe);
                TEXT_GLOW(LINE_YES) = 0xff;
                g_SelectGameResult = 1;
                *state = SELECT_APPEAR;
            } else if (!g_FirstQuestion) {
                sndFXStart(0x9a, 0xa0, 0x40, 0);
                Save_DeleteSlot(FrontCard()->slot);
                FrontCard()->save = NULL;
                Print(LINE_DELETE, Text_Get(0x130, 0), 1.0f);
                SetTextAlpha(LINE_DELETE, 0);
                TEXT_GLOW(LINE_DELETE) = 0;
                g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
                g_DrumTime = 0.0f;
                *state = SELECT_DELETE;
            } else {
                Menu_SoundConfirm();
                g_SelectGameAnims[ANIM_GLOW].time = 0.0f;
                TEXT_GLOW(LINE_SURE) = 0;
                TEXT_GLOW(LINE_YES) = 0xff;
                g_SelectAnswer = 1;
                g_FirstQuestion = 0;
                *state = SELECT_ASK_DOWN;
            }
            glow = 255.0f;
        }
        scaleYes = 1.2f;
        glowYes = (u8)(s32)glow;
    }
    Print(LINE_YES, Text_Get(0x13c, 0), scaleYes);
    Print(LINE_NO, Text_Get(0x13d, 0), scaleNo);
    TEXT_GLOW(LINE_YES) = glowYes;
    TEXT_GLOW(LINE_NO) = glowNo;
    LowerText(LINE_YES + answer);
}
RE_HOOK(0x004BC2A0, SelectGame_UpdateQuestion);

// The three cards: the game that was used last is at the front, the two others follow it.
void __cdecl SelectGame_InitCards(void)
{
    u32 slot = Save_GetLastSlot();
    // Quirk: a damaged save with medals of kind 5 to 7 is counted past the four (in the original over the loop's
    // counter, here into the spare room)
    u8 counts[8];
    for (u32 n = 1; n <= 3; n++) {
        SaveCard* card = &g_Cards[n % 3];
        card->slot = (u8)slot;
        card->save = Save_GetSlot((u8)slot);
        u16 level = 0;
        if (card->save) {
            level = card->save->lastLevel;
            // Quirk: level 13 has no picture of its own, so the later ones are one lower
            if (level > 13)
                level--;
        }
        crt_sprintf(card->picture, "backdrop/ls%02d", level);
        if (card->save) {
            Name_Unpack(card->save->name, card->name);
            Medals_Unpack(card->save->medals, g_Medals, counts);
        } else {
            crt_sprintf(card->name, "---");
        }
        for (u32 i = 0; i < NUM_COUNTS; i++)
            if (card->save)
                crt_sprintf(card->counts[i], "%d", counts[i]);
        slot = (slot + 1) % 3;
    }
    for (u32 i = 0; i < 3; i++)
        g_SelectGamePictures[3 + i].name = g_Cards[i].picture;
    g_DrumAngle = 0;
}
RE_HOOK(0x004BC790, SelectGame_InitCards);

// One frame of the drum turning a third of the way round, to the right or (SELECT_TURN_LEFT) to the left.
// alpha below 1 while the page appears, when it does not get to the end.
void __fastcall SelectGame_Turn(u32* state, f32 alpha)
{
    const long double time = (long double)g_DrumTime * 1.25f;
    const f32 eased = hal_Rounded(Math_EaseInOut(time < 1.0f ? hal_Rounded(time) : 1.0f));
    const f32 turn = hal_Rounded((long double)(*state == SELECT_TURN_RIGHT ? 120.0f : -120.0f) * eased);

    for (s32 i = 120, n = 0; n < 3; i -= 120, n++) {
        HalMatrix m;
        const HalVec3 in = { 0.0f, 0.0f, -1.0f };
        HalVec3 out;
        hal_MtxSetRotY(&m, hal_Rounded((long double)i + g_DrumAngle + turn));
        hal_MtxTransformPoint(&m, &in, &out);
        const long double depth = (long double)out.z - -3.0f;
        long double across = (long double)out.x / depth;
        const f32 centre = hal_Rounded(across + across);
        across = ((long double)out.x - 0.5f) / depth;
        long double size = (centre - (across + across)) * alpha;
        size += size;

        HalBitmap* card = &g_MenuPictures[3 + n];
        HalBitmap* frame = &g_MenuPictures[6 + n];
        card->x = hal_Rounded((long double)g_MenuScaleX * 300.0f * centre
                              - (long double)g_MenuScaleX * 1.14f * size * 96.0f);
        card->y = hal_Rounded(-4.0f - (long double)g_MenuScaleY * 1.2f * size * 112.0f);
        card->scaleX = hal_Rounded((long double)g_MenuScaleX * 1.14f * size);
        card->scaleY = hal_Rounded((long double)g_MenuScaleY * 1.2f * size);
        frame->x = hal_Rounded(size * 3.0f + card->x);
        frame->y = hal_Rounded(size * 6.0f + card->y);
        frame->scaleX = card->scaleX;
        frame->scaleY = card->scaleY;
    }

    // the card at the front darkens and the one that comes lightens
    const s32 index = (s8)(g_DrumAngle / 120);
    const u8 back = (u8)(0xff - (u8)(s32)((long double)eased * 127.0f));
    const u8 front = (u8)(0x80 - (u8)(s32)((long double)eased * -127.0f));
    g_MenuPictures[4 + index].rgba[0][0] = back;
    g_MenuPictures[4 + index].rgba[0][1] = back;
    g_MenuPictures[4 + index].rgba[0][2] = back;
    g_MenuPictures[4 + index].rgba[0][3] = 0xff;
    const s32 next = *state == SELECT_TURN_RIGHT ? (index + 2) % 3 - 1 : (index + 3) % 3 - 1;
    g_MenuPictures[4 + next].rgba[0][0] = front;
    g_MenuPictures[4 + next].rgba[0][1] = front;
    g_MenuPictures[4 + next].rgba[0][2] = front;
    g_MenuPictures[4 + next].rgba[0][3] = 0xff;

    u8 a;
    if (g_DrumTime < 0.4f) {
        a = (u8)(s32)(((long double)0.4f - g_DrumTime) * 637.5f);
        g_DrumNamesDue = 1;
    } else {
        if (g_DrumNamesDue) {
            g_DrumNamesDue = 0;
            const s32 dir = turn > 0.0f ? 1 : 2;
            const s32 n = (s8)(dir + g_DrumAngle / 120);
            const s32 p0 = (n + 1) % 3 - 1;
            const s32 p1 = (p0 + 3) % 3 - 1;
            const s32 p2 = (p0 + 2) % 3 - 1;
            Print(7, g_Cards[p1 + 1].name, 1.0f);
            Print(8, g_Cards[p0 + 1].name, 1.0f);
            Print(9, g_Cards[p2 + 1].name, 1.0f);
            BitmapList_SetPriority(g_MenuBitmaps, &g_MenuPictures[4 + p1], 20);
            BitmapList_SetPriority(g_MenuBitmaps, &g_MenuPictures[4 + p0], 30);
            BitmapList_SetPriority(g_MenuBitmaps, &g_MenuPictures[4 + p2], 20);
            SelectGame_ShowCard((s8)p0);
        }
        if (g_DrumTime < 0.8f)
            a = (u8)(s32)(255.0f - ((long double)0.8f - g_DrumTime) * 637.5f);
        else
            a = 0xff;
    }
    SetTextAlpha(7, (u8)(((u32)g_SelectGameLines[7].rgba[3] * a) >> 8));
    SetTextAlpha(8, a);
    SetTextAlpha(9, (u8)(((u32)g_SelectGameLines[9].rgba[3] * a) >> 8));
    for (u32 i = 0; i < NUM_COUNTS; i++)
        SetTextAlpha(LINE_COUNTS + i, a);
    g_MenuPictures[2].rgba[0][3] = a;
    g_MenuPictures[*state == SELECT_TURN_RIGHT ? 13 : 14].tiles = TilesOf(13);

    if (g_DrumTime > 0.8f) {
        g_DrumAngle += (s32)turn;
        if (g_DrumAngle > 120)
            g_DrumAngle -= 360;
        if (g_DrumAngle < -120)
            g_DrumAngle += 360;
        g_MenuPictures[13].tiles = TilesOf(12);
        g_MenuPictures[14].tiles = TilesOf(12);
        *state = SELECT_CHOOSE;
    }
}
RE_HOOK(0x004BC910, SelectGame_Turn);

// The card of a deleted game shrinks away, and an empty one grows in its place.
void __fastcall SelectGame_UpdateDelete(u32* state)
{
    const s32 card = g_DrumAngle / 120 + 4;
    long double size;
    u8 alpha;
    if (g_DrumTime < 0.4f) {
        const long double t = (long double)g_DrumTime * 2.5f;
        size = 1.0f - (long double)Math_EaseInOut(t < 1.0f ? hal_Rounded(t) : 1.0f);
        long double a = 1.0f - (long double)g_DrumTime * 2.5f;
        if (!(a > 0.0f))
            a = 0.0f;
        alpha = (u8)(s32)(a * 255.0f);
        g_DeletePictureDue = 1;
        g_MenuPictures[2].rgba[0][3] = alpha;
        for (u32 i = 0; i < NUM_COUNTS; i++)
            SetTextAlpha(LINE_COUNTS + i, alpha);
    } else {
        const long double t = ((long double)g_DrumTime - 0.4f) * 2.5f;
        size = Math_EaseInOut(t < 1.0f ? hal_Rounded(t) : 1.0f);
        const f32 stored = hal_Rounded(size);
        long double a = ((long double)g_DrumTime - 0.4f) * 2.5f;
        if (!(a < 1.0f))
            a = 1.0f;
        alpha = (u8)(s32)(a * 255.0f);
        if (g_DeletePictureDue) {
            Print(8, "---", 1.0f);
            g_DeletePictureDue = 0;
            strcpy(FrontCard()->name, "---");
            size = stored;
            g_MenuPictures[card].tiles = TilesOf(2);
        }
        g_MenuPictures[2].cols = 0;
        for (u32 i = 0; i < NUM_COUNTS; i++)
            g_Texts[LINE_COUNTS + i]->count = 0;
    }
    if (!(size > 0.01f))
        size = 0.01f;

    long double fade = 1.0f - (long double)g_DrumTime * 1.25f;
    if (!(fade > 0.0f))
        fade = 0.0f;
    const u8 a = (u8)(s32)(fade * 255.0f);
    SetTextAlpha(8, alpha);
    SetTextAlpha(LINE_YES, a);
    SetTextAlpha(LINE_NO, a);
    SetTextAlpha(LINE_SURE, a);
    SetTextAlpha(LINE_DELETE, (u8)(0xff - a));
    SetTextAlpha(LINE_BACK, (u8)(0xff - a));

    HalBitmap* picture = &g_MenuPictures[card];
    picture->x = hal_Rounded((long double)g_MenuScaleX * 1.14f * size * -96.0f);
    picture->y = hal_Rounded(-4.0f - (long double)g_MenuScaleY * 1.2f * size * 112.0f);
    picture->scaleX = hal_Rounded((long double)g_MenuScaleX * 1.14f * size);
    picture->scaleY = hal_Rounded((long double)g_MenuScaleY * 1.2f * size);
    HalBitmap* frame = &g_MenuPictures[card + 3];
    frame->x = hal_Rounded(size * 3.0f + picture->x);
    frame->y = hal_Rounded(size * 6.0f + picture->y);
    frame->scaleX = picture->scaleX;
    frame->scaleY = picture->scaleY;

    if (g_DrumTime > 0.8f) {
        g_Choice = CARD_START;
        *state = SELECT_CHOOSE;
    }
}
RE_HOOK(0x004BD0C0, SelectGame_UpdateDelete);

// The medals under the card at the front. An empty card has none, and one without gold shows three kinds.
void __fastcall SelectGame_ShowCard(s8 card)
{
    g_MenuPictures[2].cols = 4;
    SaveCard* c = &g_Cards[card + 1];
    Print(LINE_COUNTS, c->counts[0], 1.0f);
    SetTextAlpha(LINE_COUNTS, 0);
    for (u32 i = 1; i < NUM_COUNTS; i++)
        Text_PrintLine(LINE_COUNTS + i, c->counts[i], 1.0f, LINE_COUNTS);
    if (!c->save) {
        g_MenuPictures[2].cols = 0;
        g_Texts[LINE_COUNTS]->count = 0;
    } else if (c->counts[3][0] == '0') {
        g_MenuPictures[2].cols = 3;
        g_Texts[LINE_COUNTS]->count--;
    }
}
RE_HOOK(0x004BD550, SelectGame_ShowCard);

void __cdecl SelectGame_InitTexts(void)
{
    Print(LINE_TITLE, Text_Get(0x12f, 0), 1.0f);
    Print(LINE_DELETE, Text_Get(0x130, 0), 1.0f);
    SetTextAlpha(LINE_DELETE, 0);
    Print(LINE_BACK, Text_Get(0x125, 0), 1.0f);
    SetTextAlpha(LINE_BACK, 0);
    Print(LINE_ASK, Text_Get(0x13a, 0), 1.0f);
    SetTextAlpha(LINE_ASK, 0);
    Print(LINE_SURE, Text_Get(0x13b, 0), 1.0f);
    SetTextAlpha(LINE_SURE, 0);
    Print(LINE_YES, Text_Get(0x13c, 0), 1.0f);
    Print(LINE_NO, Text_Get(0x13d, 0), 1.0f);
    SetTextAlpha(LINE_YES, 0);
    SetTextAlpha(LINE_NO, 0);
    for (u32 i = 0; i < 3; i++)
        Print(7 + i, g_Cards[i].name, 1.0f);
    for (u32 i = 0; i < 3; i++)
        SetTextAlpha(7 + i, 0);
    SelectGame_ShowCard(0);
}
RE_HOOK(0x004BD630, SelectGame_InitTexts);

static void Colour(u32 picture, u8 r, u8 g, u8 b, u8 a)
{
    u8* rgba = g_MenuPictures[picture].rgba[0];
    rgba[0] = r;
    rgba[1] = g;
    rgba[2] = b;
    rgba[3] = a;
}

void __cdecl SelectGame_InitPictures(void)
{
    hal_SetBorderColor(g_SelectGameBorder[0], g_SelectGameBorder[1], g_SelectGameBorder[2]);
    Menu_PlacePicture(1, 1, 1, 255, 1, 1, 0x2400003, NULL);
    Colour(1, 0, 0, 0, 255);
    Menu_PlacePicture(3, 3, 0, 20, 0, 7, 0x2401003, NULL);
    Colour(3, 128, 128, 128, 255);
    Menu_PlacePicture(2, 9, 2, 0, 4, 1, 0x2401003, NULL);
    Colour(2, 255, 255, 255, 0);
    if (g_Cards[1].save) {
        if (g_Cards[1].counts[3][0] == '0')
            g_MenuPictures[2].cols = 3;
    } else {
        g_MenuPictures[2].cols = 0;
    }
    Menu_PlacePicture(4, 4, 0, 30, 0, 7, 0x2401003, NULL);
    Colour(4, 255, 255, 255, 255);
    Menu_PlacePicture(5, 5, 0, 20, 0, 7, 0x2401003, NULL);
    Colour(5, 128, 128, 128, 255);
    for (u32 i = 6; i < 9; i++) {
        Menu_PlacePicture(i, 6, 0, 19, 0, 1, 0x2401013, g_SelectGamePos);
        Colour(i, 0, 0, 0, 255);
    }
    Menu_PlacePicture(9, 10, 3, 40, 1, 7, 0x2400000, NULL);
    Menu_PlacePicture(10, 10, 4, 40, 1, 7, 0x2402000, NULL);
    Menu_PlacePicture(11, 11, 5, 40, 4, 1, 0x2402000, NULL);
    Menu_PlacePicture(12, 11, 6, 40, 4, 1, 0x2404000, NULL);
    Menu_PlacePicture(13, 12, 7, 25, 1, 4, 0x2401003, NULL);
    Colour(13, 255, 255, 255, 255);
    Menu_PlacePicture(14, 12, 8, 25, 1, 4, 0x2403003, NULL);
    Colour(14, 255, 255, 255, 255);
}
RE_HOOK(0x004BD830, SelectGame_InitPictures);
