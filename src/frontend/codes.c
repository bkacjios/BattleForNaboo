// The page of the codes: eight letters taken from the wheel, and the two words to enter them and to leave. A code
// that opens the gallery or shows the credits does so from here and comes back to an empty page.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/credits.h"
#include "frontend/fonts.h"
#include "frontend/gallery.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/save.h"
#include "frontend/wheel.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "musyx/lib.h"

#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));

enum { CODE_LENGTH = 8 };
enum { CODES_SLIDE_IN, CODES_TYPE, CODES_PICTURES, CODES_TEXTS };
enum { ITEM_WHEEL, ITEM_ENTER, ITEM_BACK, CODES_ITEMS };
enum { LINE_TITLE, LINE_CODE, LINE_ENTER, LINE_BACK, LINE_HINT = 5, LINE_HINT_ITEM };
// of the cheats: what the last code asked for
enum { CHEAT_GALLERY = 0x20000, CHEAT_CREDITS = 0x4000000 };
enum { KEY_UP = 0x800, KEY_DOWN = 0x400 };

RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_Cheats       RE_GLOBAL(0x00543074, u32)
#define g_Alphabet          ((const char*)RE_IMAGE_PTR(*RE_IMAGE(0x00531374, u32)))
RE_VAR(0x00556EE0, Wheel*, g_Wheel);
RE_VAR_DATA(0x0052F230, 0x168, Picture [15], g_CodePictures,
{
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 7, 0, "backdrop/fs05", 0, 0, 0x0, NULL, 0, 0 },
    { 9, 0, "backdrop/fs08", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msC14", 0, 0, 0x0, NULL, 0, 0 },
    { 2, 0, "backdrop/msE01", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msE19", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msE20", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msE21", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msE22", 0, 0, 0x0, NULL, 0, 0 },
    { 2, 0, "backdrop/msE27", 0, 0, 0x0, NULL, 0, 0 },
    { 29, 0, "backdrop/alphabet", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonA", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonB", 0, 0, 0x0, NULL, 0, 0 },
    { 33, 0, "backdrop/bgE", 32, 64, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_CodeRects         RE_ARRAY(0x0052F398, MenuRect)      // [18]
#define g_CodeAnims         RE_ARRAY(0x0052F4B8, MenuAnim)      // [9]
#define g_CodeLines         RE_ARRAY(0x0052F5B8, MenuLine)      // [7]
#define g_NoCode            RE_ARRAY(0x0052F878, char)          // eight dashes
#define g_CodesResult       RE_GLOBAL(0x00555D44, u8)
#define g_Code              RE_ARRAY(0x00555D48, char)          // [CODE_LENGTH + 1]
#define g_CodeLength        RE_GLOBAL(0x00555D51, u8)
#define g_HintFade          RE_GLOBAL(0x00555D54, f32)          // of the text about the wheel
#define g_CodeItem          RE_GLOBAL(0x00555D58, u32)

#define WHEEL_SPEED         (g_Wheel->speed)   // degrees a second

u8 __cdecl Codes_Run(void);
void __fastcall Codes_UpdateType(u32* state);
void __fastcall Codes_UpdateItem(u32* state);
void __stdcall Codes_Fade(f32 alpha);
void __cdecl Codes_InitTexts(void);
void __cdecl Codes_InitPictures(void);

static void ClearCode(void)
{
    memcpy(g_Code, g_NoCode, strlen(g_NoCode) + 1);
}

u8 __cdecl Codes_Run(void)
{
    for (;;) {
        ClearCode();
        g_CodeLength = 0;
        Menu_Open(1, 0x33, 18, 7, 18, 9, g_CodePictures, g_CodeLines, g_CodeRects, g_CodeAnims);
        Wheel_Create(0.25f, -0.0089999996f, 4.3099999f, 0.241f);
        Codes_InitTexts();
        Codes_InitPictures();
        g_MenuView.zNear = 0.390625f;
        Menu_AnimateIn();

        u32 state = CODES_SLIDE_IN;
        f32 alpha;
        g_CodeItem = ITEM_WHEEL;
        g_HintFade = 1.0f;
        g_Time = 0.0f;

        for (;;) {
            const long double delta = Frontend_GetFrameDelta();
            g_MenuDelta = (f32)delta;
            g_Time = hal_Rounded(delta + g_Time);
            gsys_PollInput();
            Input_Poll();
            g_MenuView.root = NULL;

            if (state == CODES_SLIDE_IN) {
                if (Menu_Animate(0, &g_MenuPictures[1].x, g_MenuScaleX)) {
                    if (!g_MenuForward)
                        break;
                    state = CODES_PICTURES;
                }
            } else if (state == CODES_TYPE) {
                Codes_UpdateType(&state);
            } else if (state == CODES_PICTURES) {
                Menu_Animate(1, &g_MenuPictures[3].x, g_MenuScaleX);
                Menu_Animate(2, &g_MenuPictures[4].x, g_MenuScaleX);
                Menu_Animate(5, &g_MenuPictures[7].y, g_MenuScaleY);
                Menu_Animate(6, &g_MenuPictures[8].y, g_MenuScaleY);
                Menu_Animate(3, &g_MenuPictures[5].x, g_MenuScaleX);
                if (Menu_Animate(4, &g_MenuPictures[6].x, g_MenuScaleX))
                    state = CODES_TEXTS;
            } else if (state == CODES_TEXTS) {
                if (Menu_Animate(7, &alpha, 1.0f)) {
                    if (g_MenuForward) {
                        Menu_AnimateOut();
                        state = CODES_TYPE;
                    } else {
                        state = CODES_SLIDE_IN;
                    }
                }
                Codes_Fade(alpha);
            }

            hal_Nop_406990();
            g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
            g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
            hal_BeginFrame();
            hal_RenderView(&g_MenuView);
            hal_TerminateFrameDL();
            hal_EndFrame();
        }

        hal_BackendEndScene();
        Wheel_Free();
        if (g_Cheats & CHEAT_GALLERY) {
            Menu_Close();
            Gallery_Run(0);
            g_Cheats &= ~(u32)CHEAT_GALLERY;
        } else if (g_Cheats & CHEAT_CREDITS) {
            Menu_Close();
            Credits_Run();
            g_Cheats &= ~(u32)CHEAT_CREDITS;
        } else {
            // Quirk: the page is left without Menu_Close
            return g_CodesResult;
        }
    }
}
RE_HOOK(0x004B7F60, Codes_Run);

void __fastcall Codes_UpdateType(u32* state)
{
    Codes_UpdateItem(state);
    if (*state != CODES_TYPE)
        return;
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        g_CodesResult = 0;
        *state = CODES_TEXTS;
    } else if (Input_Buttons(0) & (0x200000 | KEY_UP)) {
        Menu_SoundMove();
        g_CodeItem = (g_CodeItem + 2) % CODES_ITEMS;
    } else if (Input_Buttons(0) & (0x100000 | KEY_DOWN)) {
        Menu_SoundMove();
        g_CodeItem = (g_CodeItem + 1) % CODES_ITEMS;
    }
}
RE_HOOK(0x004B82F0, Codes_UpdateType);

// The text about the wheel goes while the two words are marked, at twice the speed of time.
static void FadeHintOut(void)
{
    const long double fade = (long double)g_HintFade - ((long double)g_MenuDelta + g_MenuDelta);
    g_HintFade = fade > 0.0f ? (f32)fade : 0.0f;
}

void __fastcall Codes_UpdateItem(u32* state)
{
    f32 glow;
    Menu_Animate(8, &glow, 1.0f);
    u8 letter = 0, enterGlow = 0, backGlow = 0;
    f32 enterScale = 1.0f, backScale = 1.0f;

    const u32 item = g_CodeItem;
    if (item == ITEM_WHEEL) {
        letter = Wheel_Update(1, 1, 1.0f);
        if (WHEEL_SPEED == 0.0f) {
            if (Input_Buttons(0) & (MENU_CONFIRM | 0x1000)) {
                if (g_CodeLength < CODE_LENGTH) {
                    g_Code[g_CodeLength++] = g_Alphabet[(s8)letter];
                    Menu_SoundConfirm();
                    Text_PrintLine(LINE_CODE, g_Code, 1.0f, -1);
                } else {
                    Menu_SoundCancel();
                }
            }
            if (Input_Buttons(0) & MENU_CANCEL) {
                if (g_CodeLength > 0) {
                    g_Code[--g_CodeLength] = '-';
                    Menu_SoundErase();
                    Text_PrintLine(LINE_CODE, g_Code, 1.0f, -1);
                } else {
                    Menu_SoundCancel();
                }
            }
        }
        // so that the page does not take the same buttons again
        Input_ClearButtons(0, 0xc04300, 0);
        const long double fade = (long double)g_MenuDelta + g_MenuDelta + g_HintFade;
        g_HintFade = fade < 1.0f ? (f32)fade : 1.0f;
    } else if (item == ITEM_ENTER) {
        letter = Wheel_Update(0, 0, 1.0f);
        FadeHintOut();
        if (Input_Buttons(0) & (MENU_CONFIRM | 0x1000)) {
            if (Cheat_Enter(g_Code)) {
                Menu_SoundType();
                if (g_Cheats & (CHEAT_GALLERY | CHEAT_CREDITS)) {
                    sndVolume(0, 1500, 0xfd);
                    sndVolume(0, 1500, 0xfe);
                    *state = CODES_TEXTS;
                }
            } else {
                Menu_SoundCancel();
            }
            ClearCode();
            g_CodeLength = 0;
            Text_PrintLine(LINE_CODE, g_Code, 1.0f, -1);
        }
        enterScale = 1.2f;
        enterGlow = (u8)(s32)glow;
    } else if (item == ITEM_BACK) {
        letter = Wheel_Update(0, 0, 1.0f);
        if (Input_Buttons(0) & (MENU_CONFIRM | 0x1000)) {
            Menu_SoundCancel();
            g_CodesResult = 0;
            *state = CODES_TEXTS;
        }
        FadeHintOut();
        backScale = 1.2f;
        backGlow = (u8)(s32)glow;
    }

    Text_PrintLine(LINE_ENTER, Text_Get(0x126, 0), enterScale, -1);
    Text_PrintLine(LINE_BACK, Text_Get(0x125, 0), backScale, -1);
    TEXT_GLOW(LINE_ENTER) = enterGlow;
    TEXT_GLOW(LINE_BACK) = backGlow;
    const u32 marked = g_CodeItem;
    if (marked != ITEM_WHEEL) {
        HudSprite* text = g_Texts[LINE_CODE + marked];
        text->y = hal_Rounded((long double)((s32)g_HudFont->table->unk_800[8] - 6)
                                  * g_CodeLines[LINE_CODE + marked].scaleY * 0.100000024f * g_MenuScaleY
                              + text->y);
    }

    g_Texts[LINE_HINT]->alpha = (u8)(s32)((long double)g_HintFade * 255.0f);
    g_Texts[LINE_HINT_ITEM]->alpha = 255 - g_Texts[LINE_HINT]->alpha;
    g_MenuPictures[16].cols = 1;
    g_MenuPictures[16].tiles = &g_PictureTiles[(u16)g_CodePictures[10].firstTile + (s8)letter];
}
RE_HOOK(0x004B83B0, Codes_UpdateItem);

// The page fades in and out, 0 to 255.
void __stdcall Codes_Fade(f32 alpha)
{
    Wheel_Update(0, 0, hal_Rounded(Math_EaseInOut(hal_Rounded((long double)alpha * 0.003921569f))));
    const u8 frame = (u8)(s32)((long double)alpha * 0.8156863f);
    for (u32 i = 12; i <= 14; i++)
        g_MenuPictures[i].rgba[0][3] = frame;
    const u8 back = (u8)(s32)((long double)alpha * 0.4392157f);
    for (u32 i = 9; i <= 11; i++)
        g_MenuPictures[i].rgba[0][3] = back;
    const u8 a = (u8)(s32)alpha;
    for (u32 line = LINE_CODE; line <= 4; line++)
        g_Texts[line]->alpha = a;
    g_Texts[g_CodeItem != ITEM_WHEEL ? LINE_HINT_ITEM : LINE_HINT]->alpha = a;
    g_MenuPictures[17].rgba[0][3] = a;
}
RE_HOOK(0x004B88B0, Codes_Fade);

void __cdecl Codes_InitTexts(void)
{
    Text_PrintLine(LINE_TITLE, Text_Get(0x120, 0), 1.0f, -1);
    Text_PrintLine(LINE_CODE, g_Code, 1.0f, -1);
    g_Texts[LINE_CODE]->alpha = 0;
    Text_PrintLine(LINE_ENTER, Text_Get(0x126, 0), 1.0f, -1);
    g_Texts[LINE_ENTER]->alpha = 0;
    Text_PrintLine(LINE_BACK, Text_Get(0x125, 0), 1.0f, -1);
    g_Texts[LINE_BACK]->alpha = 0;
}
RE_HOOK(0x004B89F0, Codes_InitTexts);

void __cdecl Codes_InitPictures(void)
{
    static const u8 hidden[4] = { 255, 255, 255, 0 };

    Menu_PlacePicture(0, 13, 0, 0, 11, 3, 0x2400000, NULL);
    hal_SetBorderColor(0x3b, 0x35, 0x31);
    Menu_PlacePicture(1, 0, 1, 255, 1, 1, 0x2400003, NULL);
    memcpy(g_MenuPictures[1].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    Menu_PlacePicture(2, 4, 2, 0, 2, 1, 0x2400000, NULL);
    Menu_PlacePicture(3, 3, 3, 30, 1, 1, 0x2400000, NULL);
    Menu_PlacePicture(4, 3, 4, 30, 1, 1, 0x2400000, NULL);
    Menu_PlacePicture(5, 1, 5, 40, 1, 7, 0x2400000, NULL);
    Menu_PlacePicture(6, 1, 6, 40, 1, 7, 0x2402000, NULL);
    Menu_PlacePicture(7, 2, 7, 40, 9, 1, 0x2402000, NULL);
    Menu_PlacePicture(8, 2, 8, 40, 9, 1, 0x2404000, NULL);
    Menu_PlacePicture(9, 5, 9, 10, 1, 1, 0x2401003, NULL);
    memcpy(g_MenuPictures[9].rgba[0], hidden, 4);
    Menu_PlacePicture(10, 5, 10, 10, 1, 1, 0x2403003, NULL);
    memcpy(g_MenuPictures[10].rgba[0], hidden, 4);
    Menu_PlacePicture(11, 6, 11, 10, 1, 1, 0x2401003, NULL);
    memcpy(g_MenuPictures[11].rgba[0], hidden, 4);
    Menu_PlacePicture(12, 7, 12, 10, 1, 1, 0x2401003, NULL);
    memcpy(g_MenuPictures[12].rgba[0], hidden, 4);
    Menu_PlacePicture(13, 7, 13, 10, 1, 1, 0x2403003, NULL);
    memcpy(g_MenuPictures[13].rgba[0], hidden, 4);
    Menu_PlacePicture(14, 8, 14, 10, 1, 1, 0x2401003, NULL);
    memcpy(g_MenuPictures[14].rgba[0], hidden, 4);
    Menu_PlacePicture(15, 9, 15, 40, 1, 2, 0x2400000, NULL);
    Menu_PlacePicture(16, 10, 16, 10, 1, 1, 0x2401003, NULL);
    memcpy(g_MenuPictures[16].rgba[0], (const u8[4]){ 255, 255, 255, 255 }, 4);
}
RE_HOOK(0x004B8AC0, Codes_InitPictures);
