// The options menu: records, codes, sound, display, controls, credits and back, with the sound volumes and the toggles on it.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "frontend/save.h"
#include "main/random.h"
#include "main/speech.h"
#include "main/hal_helper.h"
#include "musyx/lib.h"
#ifdef RE_MODERN_RENDERER
#include "frontend/graphics_page.h"
#include "main/game_flags.h"
#endif

#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x004B6650, u8, __fastcall, Records_Run, (u8 afterGame));
RE_FUNC(0x004B7F60, u8, __cdecl, Codes_Run, (void));
RE_FUNC(0x004B9380, u8, __cdecl, Controls_Run, (void));
RE_FUNC(0x004C4120, void, __fastcall, Gallery_Run, (u32 mode));

enum {
    OPTIONS_SLIDE_IN, OPTIONS_CHOOSE, OPTIONS_SLIDE_SIDE, OPTIONS_SLIDE_UP, OPTIONS_TEXTS_AWAY, OPTIONS_TEXTS_BACK,
    OPTIONS_ASK_FADE, OPTIONS_ASK, OPTIONS_SLIDER_IN, OPTIONS_SLIDER_OUT, OPTIONS_SLIDER
};
enum { PAGE_MAIN, PAGE_TOGGLES, PAGE_SOUND, PAGE_GRAPHICS };    // g_OptionsPage; the last one is not original
enum { TOGGLES_ITEMS = 6 };
#ifdef RE_MODERN_RENDERER
enum { ITEM_RECORDS, ITEM_CODES, ITEM_SOUND, ITEM_DISPLAY, ITEM_GRAPHICS, ITEM_CONTROLS, ITEM_CREDITS, MAIN_ITEMS };
#else
enum { ITEM_RECORDS, ITEM_CODES, ITEM_SOUND, ITEM_DISPLAY, ITEM_CONTROLS, ITEM_CREDITS, MAIN_ITEMS };
#endif
enum { ROW_PITCH = 36 };
enum { LINE_TITLE, LINE_ITEMS, LINE_CHOSEN, LINE_EFFECTS, LINE_MUSIC, LINE_ASK, LINE_YES, LINE_NO };
enum { ANIM_ASK_PICTURES = 19, ANIM_GLOW = 20 };
enum { MENU_START = 0x1000, KEY_UP = 0x800, KEY_DOWN = 0x400, KEY_LEFT = 0x200, KEY_RIGHT = 0x100 };

#define g_Unk_543074        RE_GLOBAL(0x00543074, u32)
#define g_Volumes           RE_ARRAY(0x0054307C, u8)            // [3] effects, music, speech
#define g_SliderMaterial    RE_GLOBAL(0x00555F44, u16)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
#define g_SliderFillColour  RE_GLOBAL(0x0052BD68, u32)
#define g_BackColour      RE_GLOBAL(0x0052BD5C, u32)
RE_VAR_DATA(0x0052E490, 0x120, Picture [12], g_OptionsPictures,
{
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 7, 0, "backdrop/fs05", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/fs06", 0, 0, 0x0, NULL, 0, 0 },
    { 6, 0, "backdrop/msC01", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msC14", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msC18", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/msC19", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/msC15", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonA", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonB", 0, 0, 0x0, NULL, 0, 0 },
    { 28, 0, "backdrop/bgC", 64, 32, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_OptionsRects      RE_ARRAY(0x0052E5B0, MenuRect)      // [14]
#define g_OptionsAnims      RE_ARRAY(0x0052E690, MenuAnim)      // [21]
#define g_OptionsLines      RE_ARRAY(0x0052E8E0, MenuLine)      // [10]
#define g_OptionsFramePos   RE_ARRAY(0x0052EA70, s16)           // [6][2]
#define g_SliderSounds      RE_ARRAY(0x0052EA90, u16)           // [4]
#define g_SliderSpeech      RE_ARRAY(0x0052EA98, u16)           // [3]
RE_VAR(0x00555CB8, struct Slider*, g_Slider);
RE_VAR_DEF(0x00555CB8, 4, struct Slider*, g_Slider);
#define g_HasExtraItem      RE_GLOBAL(0x00555CBC, u8)           // the credits are on the list
#define g_OptionsPage       RE_GLOBAL(0x00555CC0, u32)
#define g_OptionsResult     RE_GLOBAL(0x00555CC4, u8)           // nonzero: on to the game
#define g_OptionsLeave      RE_GLOBAL(0x00555CC5, u8)
#define g_NumItems          RE_GLOBAL(0x00555CC8, u32)
#define g_SliderFade        RE_GLOBAL(0x00555CCC, f32)
#define g_SliderVoice       RE_GLOBAL(0x00555CD0, s32)          // the speech that shows its volume
#define g_OptionsAnswer     RE_GLOBAL(0x00555CD4, u32)          // 0 yes, 1 no
#define g_HeardSpeech       RE_GLOBAL(0x00555CD8, u8)           // volumes that were last played
#define g_OptionsAsking     RE_GLOBAL(0x00555CD9, u8)
#define g_HeardEffects      RE_GLOBAL(0x00555CDA, u8)
#define g_OptionsItem       RE_GLOBAL(0x00555CDC, u32)
#define g_ItemText          RE_ARRAY(0x00555CE0, char)

u32 __fastcall SpeechPlayer_Play(u32 index, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 auxA, u8 auxB);
u8 __fastcall SpeechPlayer_IsPlaying(s32 id);

// A volume bar: the filled part over the whole one.
typedef struct Slider {
    HalBitmap bitmaps[2];           /* +0x00 */
    u8  unk_78;
    u8  unk_79;
    u16 material;                   /* +0x7a */
} Slider;                           /* 0x7c */
RE_CHECK_LAYOUT32(sizeof(Slider) == 0x7c && __builtin_offsetof(Slider, material) == 0x7a, "Slider");

u8 __cdecl Options_Run(void);
void __fastcall Options_UpdateMenu(u32* state);
void __fastcall Options_ChooseItem(u32* state);
const char* __fastcall Options_ItemName(u32 item);
void __fastcall Options_FadeTextsAway(u32* state);
void __fastcall Options_FadeTextsBack(u32* state);
void __fastcall Options_FadeQuestion(u32* state);
void __fastcall Options_UpdateQuestion(u32* state);
void __cdecl Options_InitTexts(void);
void __cdecl Options_CountItems(void);
void __cdecl Options_PrintMenu(void);
void __fastcall Options_UpdateSlider(u32* state);
void __cdecl Options_InitPictures(void);
Slider* __fastcall Slider_Create(BitmapList* list, s32 x, u8 priority);
Slider* __fastcall Slider_Alloc(s16 x, s16 y);
void __fastcall Slider_Update(BitmapList* list, Slider* slider, f32 alpha, f32 y, u8 value);
s32 __fastcall Options_SpeechVolume(u8 volume);
void __cdecl Options_SetVolumes(void);

static void Print(u32 line, const char* text, f32 scale)
{
    Text_PrintLine(line, text, scale, -1);
}

static void SetTextAlpha(u32 line, f32 alpha)
{
    g_Texts[line]->alpha = (u8)(s32)alpha;
}

#ifdef RE_MODERN_RENDERER
// With both the graphics and the credits the main list has eight items, one more than fits. They are set closer then.
enum { ROW_PITCH_EIGHT = 31, PICTURE_ROW_EIGHT = 23 };

static int EightRows(void)
{
    return g_OptionsPage == PAGE_MAIN && g_NumItems == 8;
}

static s32 RowPitch(void)
{
    return EightRows() ? ROW_PITCH_EIGHT : ROW_PITCH;
}

// Before the list is printed. Its letters have half their size, so a pixel less is two of the font.
static void SetLineSpacing(void)
{
    static s8 normal;
    static int known;
    if (!known) {
        normal = g_OptionsLines[LINE_ITEMS].lineSpacing;
        known = 1;
    }
    g_OptionsLines[LINE_ITEMS].lineSpacing = (s8)(normal - 2 * (ROW_PITCH - RowPitch()));
}

// After the pictures of the seven rows were moved.
static void MoveRowsCloser(void)
{
    if (!EightRows())
        return;
    const f32 less = (ROW_PITCH - ROW_PITCH_EIGHT) * g_MenuScaleY;
    g_MenuPictures[PICTURE_ROW_EIGHT].y = g_MenuPictures[21].y + ROW_PITCH * g_MenuScaleY - 7 * less;
    for (int i = 0; i < 7; i++)
        g_MenuPictures[15 + i].y -= i * less;
}

static void SetRowEightAlpha(u8 alpha)
{
    g_MenuPictures[PICTURE_ROW_EIGHT].cols = EightRows();
    g_MenuPictures[PICTURE_ROW_EIGHT].rgba[0][3] = alpha;
}
#endif

u8 __cdecl Options_Run(void)
{
    for (;;) {
        Options_CountItems();
        Menu_Open(1, 0x33, 0x18, 10, 0xe, 0x15, g_OptionsPictures, g_OptionsLines, g_OptionsRects, g_OptionsAnims);
        Options_InitTexts();
        Options_InitPictures();
        g_Slider = Slider_Create(g_MenuBitmaps, -41, 15);
        Menu_AnimateIn();

        u32 state = OPTIONS_SLIDE_IN;
        g_OptionsPage = PAGE_MAIN;
        g_OptionsItem = 0;
        g_SliderVoice = -1;
        f32 sound = 1000000000.0f;
        g_OptionsAsking = 0;
        g_OptionsLeave = 0;
        u8 done = 0;
        for (;;) {
            g_MenuDelta = hal_Rounded(Frontend_GetFrameDelta());
            gsys_PollInput();
            Input_Poll();
            if (g_SliderVoice != -1 && !SpeechPlayer_IsPlaying(g_SliderVoice))
                g_SliderVoice = -1;

            HalBitmap* pictures;
            switch (state) {
            case OPTIONS_SLIDE_IN:
                if (Menu_Animate(0, &g_MenuPictures[1].x, g_MenuScaleX)) {
                    if (!g_MenuForward)
                        done = 1;
                    else
                        state = OPTIONS_SLIDE_SIDE;
                }
                break;
            case OPTIONS_SLIDE_SIDE:
                Menu_Animate(5, &g_MenuPictures[7].x, g_MenuScaleX);
                pictures = g_MenuPictures;
                pictures[8].x = pictures[7].x;
                Menu_Animate(1, &g_MenuPictures[3].x, g_MenuScaleX);
                Menu_Animate(2, &g_MenuPictures[4].x, g_MenuScaleX);
                Menu_Animate(3, &g_MenuPictures[5].x, g_MenuScaleX);
                if (Menu_Animate(4, &g_MenuPictures[6].x, g_MenuScaleX)) {
                    sound = 0.1f;
                    state = OPTIONS_SLIDE_UP;
                }
                break;
            case OPTIONS_SLIDE_UP:
                Menu_Animate(6, &g_MenuPictures[9].y, g_MenuScaleY);
                Menu_Animate(7, &g_MenuPictures[10].y, g_MenuScaleY);
                Menu_Animate(8, &g_MenuPictures[11].y, g_MenuScaleY);
                pictures = g_MenuPictures;
                pictures[12].y = pictures[9].y;
                pictures[13].y = pictures[10].y;
                pictures[14].y = pictures[11].y;
                for (u32 i = 0; i < 6; i++)
                    Menu_Animate(9 + i, &g_MenuPictures[15 + i].y, g_MenuScaleY);
                if (Menu_Animate(15, &g_MenuPictures[21].y, g_MenuScaleY))
                    state = OPTIONS_CHOOSE;
#ifdef RE_MODERN_RENDERER
                MoveRowsCloser();
#endif
                break;
            case OPTIONS_CHOOSE:
                Options_UpdateMenu(&state);
                break;
            case OPTIONS_TEXTS_AWAY:
                Options_FadeTextsAway(&state);
                break;
            case OPTIONS_TEXTS_BACK:
                Options_FadeTextsBack(&state);
                break;
            case OPTIONS_ASK_FADE:
                Options_FadeQuestion(&state);
                break;
            case OPTIONS_ASK:
                Options_UpdateQuestion(&state);
                break;
            case OPTIONS_SLIDER_IN:
            case OPTIONS_SLIDER_OUT: {
                if (state == OPTIONS_SLIDER_IN) {
                    const long double fade = (long double)g_MenuDelta * 3.0f + g_SliderFade;
                    g_SliderFade = hal_Rounded(fade);
                    if (fade > 1.0f) {
                        g_SliderFade = 1.0f;
                        state = OPTIONS_SLIDER;
                    }
                } else {
                    const long double fade = g_SliderFade - (long double)g_MenuDelta * 3.0f;
                    g_SliderFade = hal_Rounded(fade);
                    if (!(fade >= 0.0f)) {
                        g_SliderFade = 0.0f;
                        state = OPTIONS_CHOOSE;
                    }
                }
                const u32 item = g_OptionsItem & 0xff;
                Slider_Update(g_MenuBitmaps, g_Slider, g_SliderFade,
                              hal_Rounded(((long double)(g_OptionsItem * 36) - 88.0f) * g_MenuScaleY), g_Volumes[item]);
                g_Texts[LINE_CHOSEN]->alpha = (u8)(s32)((1.0L - g_SliderFade) * 255.0f);
                g_Texts[LINE_EFFECTS]->alpha = (u8)(s32)((long double)g_SliderFade * 255.0f);
                g_Texts[LINE_MUSIC]->alpha = (u8)(s32)((long double)g_SliderFade * 255.0f);
                const long double y = (long double)(s32)(item * 36) - 73.0f;
                g_Texts[LINE_EFFECTS]->y = hal_Rounded(y * g_MenuScaleY);
                g_Texts[LINE_MUSIC]->y = hal_Rounded(y * g_MenuScaleY);
                break;
            }
            case OPTIONS_SLIDER:
                Options_UpdateSlider(&state);
                break;
            }
            Menu_SoundDelayed(&sound);
            if (done)
                break;
            hal_Nop_406990();
            g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
            g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
            g_MenuView.root = NULL;
            hal_BeginFrame();
            hal_RenderView(&g_MenuView);
            hal_TerminateFrameDL();
            hal_EndFrame();
        }

        Save_StoreOptions();
        hal_BackendEndScene();
        gsys_free(g_Slider);
        if (g_OptionsLeave)
            return g_OptionsResult;
        switch (g_OptionsItem) {
        case ITEM_RECORDS:  g_OptionsResult = Records_Run(0); break;
        case ITEM_CODES:    g_OptionsResult = Codes_Run(); break;
        case ITEM_CONTROLS: g_OptionsResult = Controls_Run(); break;
        case ITEM_CREDITS:
            Menu_Close();
            Gallery_Run(2);
            break;
        }
        if (g_OptionsResult)
            return g_OptionsResult;
    }
}
RE_HOOK(0x004B48E0, Options_Run);

// The list of items: up and down, choosing and going back.
void __fastcall Options_UpdateMenu(u32* state)
{
    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    TEXT_GLOW(LINE_CHOSEN) = (u8)(s32)glow;

#ifdef RE_ENHANCEMENTS
    u32 pointed = g_OptionsItem;
    if (pointer_Choose(pointer_Row(LINE_ITEMS, g_NumItems, -100.0f, 200.0f), &pointed)) {
        Menu_SoundMove();
        g_OptionsItem = pointed;
    }
#endif
    if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
        Menu_SoundConfirm();
        if (g_OptionsPage != PAGE_MAIN) {
            if (g_OptionsItem != g_NumItems - 1) {
#ifdef RE_MODERN_RENDERER
                if (g_OptionsPage == PAGE_GRAPHICS) {
                    Graphics_Change(g_OptionsItem, 1);
                    goto print;
                }
#endif
                Options_ChooseItem(state);
                return;
            }
            goto back;
        }
#ifdef RE_MODERN_RENDERER
        if (g_OptionsItem == ITEM_GRAPHICS) {
            Menu_AnimateIn();
            g_NumItems = GRAPHICS_ITEMS;
            g_OptionsPage = PAGE_GRAPHICS;
            *state = OPTIONS_TEXTS_AWAY;
            return;
        }
#endif
        if (g_OptionsItem == ITEM_SOUND || g_OptionsItem == ITEM_DISPLAY) {
            Menu_AnimateIn();
            g_NumItems = g_OptionsItem != ITEM_SOUND ? 6 : TOGGLES_ITEMS;
            g_OptionsPage = g_OptionsItem != ITEM_SOUND ? PAGE_SOUND : PAGE_TOGGLES;
            *state = OPTIONS_TEXTS_AWAY;
            return;
        }
        if (g_OptionsItem == g_NumItems - 1)
            goto leave;
        Menu_AnimateOut();
        *state = OPTIONS_SLIDE_IN;
    } else if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        if (g_OptionsPage == PAGE_MAIN)
            goto leave;
        goto back;
    } else if (Input_Buttons(0) & (MENU_UP | KEY_UP)) {
        Menu_SoundMove();
        g_OptionsItem = (g_NumItems + g_OptionsItem - 1) % g_NumItems;
    } else if (Input_Buttons(0) & (MENU_DOWN | KEY_DOWN)) {
        Menu_SoundMove();
        g_OptionsItem = (g_OptionsItem + 1) % g_NumItems;
    }
#ifdef RE_MODERN_RENDERER
    else if (g_OptionsPage == PAGE_GRAPHICS && g_OptionsItem != GRAPHICS_BACK &&
             Input_Buttons(0) & (MENU_LEFT | KEY_LEFT | MENU_RIGHT | KEY_RIGHT)) {
        Menu_SoundMove();
        Graphics_Change(g_OptionsItem, Input_Buttons(0) & (MENU_LEFT | KEY_LEFT) ? -1 : 1);
    }
#endif
    goto print;
leave:
    Menu_AnimateOut();
    g_OptionsResult = 0;
    g_OptionsLeave = 1;
    *state = OPTIONS_SLIDE_IN;
print:;
    // All items in one text, with a gap for the chosen one, which is printed larger over it.
#ifdef RE_MODERN_RENDERER
    char list[0x200], chosen[0x40];
#else
    char list[0xc0], chosen[0x20];
#endif
#ifdef RE_MODERN_RENDERER
    SetLineSpacing();
    const s32 pitch = RowPitch();
#else
    const s32 pitch = ROW_PITCH;
#endif
    list[0] = 0;
    for (u32 i = 0; i < g_NumItems; i++) {
        if (i == g_OptionsItem) {
            crt_sprintf(list, "%s\n", list);
            crt_sprintf(chosen, "%s", Options_ItemName(i));
        } else {
            crt_sprintf(list, "%s%s\n", list, Options_ItemName(i));
        }
    }
    Print(LINE_ITEMS, list, 1.0f);
    Print(LINE_CHOSEN, chosen, 1.0f);
    TEXT_GLOW(LINE_CHOSEN) = (u8)(s32)glow;
    const s32 height = g_HudFont->table->unk_800[8] - 6;
    const s32 step = ((const u8*)g_HudFont->table)[0x809] + g_OptionsLines[LINE_ITEMS].lineSpacing;
    g_Texts[LINE_CHOSEN]->y = hal_Rounded(
        ((long double)height * ((long double)g_OptionsLines[LINE_CHOSEN].scaleY - g_OptionsLines[LINE_ITEMS].scaleY) * 0.5f +
         (long double)step * (s32)g_OptionsItem * g_OptionsLines[LINE_ITEMS].scaleY + g_OptionsLines[LINE_ITEMS].y) *
        g_MenuScaleY);
    g_MenuPictures[22].y = hal_Rounded(((long double)(s32)(g_OptionsItem * pitch) - 98.0f) * g_MenuScaleY);
    return;
back:
    Menu_AnimateIn();
    g_OptionsPage = PAGE_MAIN;
    g_NumItems = g_HasExtraItem != 0 ? MAIN_ITEMS + 1 : MAIN_ITEMS;
    *state = OPTIONS_TEXTS_AWAY;
}
RE_HOOK(0x004B5040, Options_UpdateMenu);

// An item of a sub page was chosen.
void __fastcall Options_ChooseItem(u32* state)
{
    switch (g_OptionsPage) {
    case PAGE_TOGGLES:
        if (g_OptionsItem <= 3) {
            const u32 bit = g_OptionsItem + 1;
            (&g_Unk_543074)[bit >> 5] ^= 1u << (bit & 31);
            return;
        }
        break;
    case PAGE_SOUND:
        if (g_OptionsItem <= 2) {
            g_SliderFade = 0.0f;
            g_HeardEffects = g_Volumes[1];
            g_HeardSpeech = g_Volumes[2];
            *state = OPTIONS_SLIDER_IN;
            return;
        }
        if (g_OptionsItem <= 3) {
            g_Unk_543074 ^= OPT_MONO;
            return;
        }
        break;
    default:
        return;
    }
    Menu_AnimateIn();                       // the last item: "defaults?"
    g_OptionsAsking = 1;
    *state = OPTIONS_TEXTS_AWAY;
}
RE_HOOK(0x004B53F0, Options_ChooseItem);

const char* __fastcall Options_ItemName(u32 item)
{
    switch (g_OptionsPage) {
    case PAGE_MAIN:
#ifdef RE_MODERN_RENDERER
        if (item == ITEM_GRAPHICS)
            return "GRAPHICS";
        if (item > ITEM_GRAPHICS)
            item--;                         // the original's numbers
#endif
        if (!g_HasExtraItem && item == 5)
            item = 6;
        return Text_Get(0x11f + item, 0);
    case PAGE_TOGGLES: {
        if (item >= 4)
            return Text_Get(0xdc + item, 0);
        const u32 bit = item + 1;
        const char* value = Text_Get((&g_Unk_543074)[bit >> 5] & (1u << (bit & 31)) ? 0x13f : 0x140, 0);
        const char* label = Text_Get(0xdc + item, 0);
        crt_sprintf(g_ItemText, "%s %s", label, value);
        break;
    }
    case PAGE_SOUND:
        if (item != 3)
            return Text_Get(0xe2 + item, 0);
        return Text_Get(0xe8 | (g_Unk_543074 & OPT_MONO), 0);
#ifdef RE_MODERN_RENDERER
    case PAGE_GRAPHICS:
        return item == GRAPHICS_BACK ? Text_Get(0xe1, 0) : Graphics_ItemName(item);     // "back" of the toggles
#endif
    }
    return g_ItemText;
}
RE_HOOK(0x004B54B0, Options_ItemName);

// The texts of the page that is left fade away; then those of the next page are printed.
void __fastcall Options_FadeTextsAway(u32* state)
{
    f32 rest, chosen;
    Menu_Animate(16, &rest, 1.0f);
    if (Menu_Animate(17, &chosen, 1.0f)) {
        if (g_OptionsAsking) {
            Print(LINE_YES, Text_Get(0x13c, 0), 1.0f);
            Print(LINE_NO, Text_Get(0x13d, 0), 1.0f);
            g_Texts[LINE_YES]->alpha = 0;
            g_Texts[LINE_NO]->alpha = 0;
            g_OptionsAnims[ANIM_GLOW].time = 0.0f;
            g_OptionsAnswer = 1;
            *state = OPTIONS_ASK_FADE;
        } else {
            Options_PrintMenu();
            *state = OPTIONS_TEXTS_BACK;
        }
        g_MenuPictures[21].cols = g_NumItems >= 7;          // in the original only the main list, with the credits
    }
    if (!g_OptionsAsking)
        SetTextAlpha(LINE_TITLE, chosen);
    SetTextAlpha(LINE_ITEMS, rest);
    SetTextAlpha(LINE_CHOSEN, chosen);
    for (u32 i = 0; i < 7; i++)
        g_MenuPictures[15 + i].rgba[0][3] = (u8)(s32)(i == g_OptionsItem ? chosen : rest);
#ifdef RE_MODERN_RENDERER
    SetRowEightAlpha((u8)(s32)(g_OptionsItem == 7 ? chosen : rest));
#endif
    g_MenuPictures[22].rgba[0][3] = (u8)(s32)chosen;
    TEXT_GLOW(LINE_CHOSEN) = 255;
}
RE_HOOK(0x004B55C0, Options_FadeTextsAway);

// The next page slides in.
void __fastcall Options_FadeTextsBack(u32* state)
{
    g_MenuPictures[22].y = hal_Rounded((long double)g_MenuScaleY * -300.0f);
    g_OptionsItem = 0;
    g_MenuPictures[22].rgba[0][3] = 255;
    for (u32 i = 0; i < 7; i++) {
        g_MenuPictures[15 + i].rgba[0][3] = 255;
        Menu_Animate(9 + i, &g_MenuPictures[15 + i].y, g_MenuScaleY);
    }
#ifdef RE_MODERN_RENDERER
    SetRowEightAlpha(255);
    MoveRowsCloser();
#endif
    f32 alpha;
    if (Menu_Animate(18, &alpha, 1.0f))
        *state = OPTIONS_CHOOSE;
    if (!g_OptionsAsking)
        SetTextAlpha(LINE_TITLE, alpha);
    SetTextAlpha(LINE_ITEMS, alpha);
    if (*state == OPTIONS_CHOOSE)
        g_OptionsAsking = 0;
}
RE_HOOK(0x004B57C0, Options_FadeTextsBack);

void __fastcall Options_FadeQuestion(u32* state)
{
    f32 alpha;
    if (Menu_Animate(ANIM_ASK_PICTURES, &alpha, 1.0f)) {
        if (g_MenuForward) {
            Menu_AnimateOut();
            *state = OPTIONS_ASK;
        } else {
            Menu_AnimateIn();
            Options_PrintMenu();
            g_Texts[LINE_ITEMS]->alpha = 0;
            g_OptionsAnims[ANIM_GLOW].time = 0.0f;
            *state = OPTIONS_TEXTS_BACK;
        }
    }
    SetTextAlpha(LINE_ASK, alpha);
    SetTextAlpha(LINE_YES, alpha);
    SetTextAlpha(LINE_NO, alpha);
}
RE_HOOK(0x004B58D0, Options_FadeQuestion);

// "Back to the defaults?"
void __fastcall Options_UpdateQuestion(u32* state)
{
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        *state = OPTIONS_ASK_FADE;
        return;
    }
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_OptionsAnswer;
    if (pointer_Choose(pointer_Text(LINE_YES, 2), &pointed)) {
        Menu_SoundMove();
        g_OptionsAnswer = pointed;
    }
#endif
    if (Input_Buttons(0) & (MENU_LEFT | KEY_LEFT)) {
        Menu_SoundMove();
        g_OptionsAnswer = (g_OptionsAnswer - 1) & 1;
    } else if (Input_Buttons(0) & (MENU_RIGHT | KEY_RIGHT)) {
        Menu_SoundMove();
        g_OptionsAnswer = (g_OptionsAnswer - 1) & 1;
    }

    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    const u32 answer = g_OptionsAnswer;
    f32 yesScale, noScale;
    u8 yesGlow, noGlow;
    if (answer == 0) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundConfirm();
            if (g_OptionsPage == PAGE_TOGGLES)
                Options_SetDefaultFlags();
            else
                Options_SetDefaultSound();
            Save_StoreOptions();
            glow = 255.0f;
            *state = OPTIONS_ASK_FADE;
        }
        yesScale = 1.2f;
        noScale = 1.0f;
        yesGlow = (u8)(s32)glow;
        noGlow = 0;
    } else {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundCancel();
            glow = 255.0f;
            *state = OPTIONS_ASK_FADE;
        }
        yesScale = 1.0f;
        noScale = 1.2f;
        yesGlow = 0;
        noGlow = (u8)(s32)glow;
    }
    Print(LINE_YES, Text_Get(0x13c, 0), yesScale);
    Print(LINE_NO, Text_Get(0x13d, 0), noScale);
    TEXT_GLOW(LINE_YES) = yesGlow;
    TEXT_GLOW(LINE_NO) = noGlow;
    const s32 height = g_HudFont->table->unk_800[8] - 6;
    HudSprite* text = g_Texts[LINE_YES + answer];
    text->y = hal_Rounded((long double)height * g_OptionsLines[LINE_YES + answer].scaleY * 0.100000024f + text->y);
}
RE_HOOK(0x004B59A0, Options_UpdateQuestion);

void __cdecl Options_InitTexts(void)
{
    g_OptionsPage = PAGE_MAIN;
    Options_PrintMenu();
    Print(LINE_EFFECTS, Text_Get(0x137, 0), 1.0f);
    Print(LINE_MUSIC, Text_Get(0x138, 0), 1.0f);
    g_Texts[LINE_EFFECTS]->alpha = 0;
    g_Texts[LINE_MUSIC]->alpha = 0;
    Print(LINE_ASK, Text_Get(0x13a, 0), 1.0f);
    Print(LINE_YES, Text_Get(0x13c, 0), 1.0f);
    Print(LINE_NO, Text_Get(0x13d, 0), 1.0f);
    g_Texts[LINE_ASK]->alpha = 0;
    g_Texts[LINE_YES]->alpha = 0;
    g_Texts[LINE_NO]->alpha = 0;
}
RE_HOOK(0x004B5BF0, Options_InitTexts);

void __cdecl Options_CountItems(void)
{
    if (g_Unk_543074 & (OPT_SHOWROOM | OPT_SHOWROOM_ART)) {
        g_HasExtraItem = 1;
        g_NumItems = MAIN_ITEMS + 1;
    } else {
        g_HasExtraItem = 0;
        g_NumItems = MAIN_ITEMS;
    }
}
RE_HOOK(0x004B5D20, Options_CountItems);

// The page's name, its items and "back".
void __cdecl Options_PrintMenu(void)
{
    u32 title;
    switch (g_OptionsPage) {
    case PAGE_MAIN:    title = 0x11d; break;
    case PAGE_TOGGLES: title = 0x121; break;
    default:           title = 0x122; break;    // the original has no other case
    }
#ifdef RE_MODERN_RENDERER
    SetLineSpacing();
    Print(LINE_TITLE, g_OptionsPage == PAGE_GRAPHICS ? "GRAPHICS" : Text_Get(title, 0), 1.0f);
    char list[0x200];
#else
    Print(LINE_TITLE, Text_Get(title, 0), 1.0f);
    char list[0x80];
#endif
    list[0] = 0;
    for (u32 i = 0; i < g_NumItems; i++)
        crt_sprintf(list, "%s%s\n", list, Options_ItemName(i));
    Print(LINE_ITEMS, list, 1.0f);
    Print(LINE_CHOSEN, Text_Get(0x129, 0), 1.0f);
}
RE_HOOK(0x004B5D60, Options_PrintMenu);

// A volume bar is open: left and right change it, and a sound or a sentence plays at the new volume.
void __fastcall Options_UpdateSlider(u32* state)
{
    const u32 item = g_OptionsItem;
    const f32 y = hal_Rounded(((long double)(item * 36) - 88.0f) * g_MenuScaleY);
    if (g_HeardEffects != g_Volumes[1] && !(Input_ReadDevices(0) & 0xc00300)) {
        sndFXStart(g_SliderSounds[Random_Next() & 3], 0x80, 0x40, 0);
        g_HeardEffects = g_Volumes[1];
    }
    if (g_HeardSpeech != g_Volumes[2] && !(Input_ReadDevices(0) & 0xc00300) && g_SliderVoice == -1) {
        const u8 volume = Options_SpeechVolume(0x7f);
        g_SliderVoice = SpeechPlayer_Play(g_SliderSpeech[(s16)Random_Next() % 3], 0, 0x80, volume, 0x40, 0x40, 0, 0);
        g_HeardSpeech = g_Volumes[2];
    }
    u8* value = &g_Volumes[item & 0xff];
#ifdef RE_ENHANCEMENTS
    if (pointer_Slider(-41.0f, (f32)(s32)(item * 36) - 88.0f, value))
        Options_SetVolumes();
#endif
    if (Input_ReadDevices(0) & (MENU_LEFT | KEY_LEFT) && *value > 0) {
        (*value)--;
        Options_SetVolumes();
    }
    if (Input_ReadDevices(0) & (MENU_RIGHT | KEY_RIGHT) && *value < 0x7f) {
        (*value)++;
        Options_SetVolumes();
    }
    Slider_Update(g_MenuBitmaps, g_Slider, 1.0f, y, *value);
    if (Input_Buttons(0) & (MENU_CANCEL | MENU_CONFIRM | MENU_START)) {
        Menu_SoundConfirm();
        *state = OPTIONS_SLIDER_OUT;
    }
}
RE_HOOK(0x004B5E50, Options_UpdateSlider);

void __cdecl Options_InitPictures(void)
{
    Menu_PlacePicture(0, 10, 0, 0, 4, 7, 0x2400000, NULL);
    hal_SetBorderColor(0x3a, 0x34, 0x30);
    Menu_PlacePicture(1, 0, 1, 255, 1, 1, 0x2400000 | HALBM_TRANS | HALBM_COLOUR, NULL);
    memcpy(g_MenuPictures[1].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    Menu_PlacePicture(2, 3, 2, 20, 1, 6, 0x2400010, g_OptionsFramePos);
    Menu_PlacePicture(3, 4, 3, 30, 1, 1, 0x2400000, NULL);
    Menu_PlacePicture(4, 4, 4, 30, 1, 1, 0x2400000, NULL);
    Menu_PlacePicture(5, 1, 5, 40, 1, 7, 0x2400000, NULL);
    Menu_PlacePicture(6, 1, 6, 40, 1, 7, 0x2402000, NULL);
    Menu_PlacePicture(7, 2, 7, 40, 4, 1, 0x2400000, NULL);
    Menu_PlacePicture(8, 2, 8, 40, 4, 1, 0x2404000, NULL);
    for (u32 i = 0; i < 6; i++) {
        Menu_PlacePicture(9 + i, 7, i < 3 ? 9 : 10, 40, 1, 4, 0x2401003 | (i < 3 ? 0 : 0x2000), NULL);
        u8* rgba = g_MenuPictures[9 + i].rgba[0];
        rgba[0] = rgba[1] = rgba[2] = 255;
        rgba[3] = i == 1 || i == 4 ? 0xff : 0x7f;
    }
    for (u32 i = 0; i < 7; i++) {
        Menu_PlacePicture(15 + i, 5, 11, 40, 1, 1, 0x2401003, NULL);
        memset(g_MenuPictures[15 + i].rgba[0], 255, 4);
    }
    if (g_NumItems < 7)
        g_MenuPictures[21].cols = 0;
#ifdef RE_MODERN_RENDERER
    Menu_PlacePicture(PICTURE_ROW_EIGHT, 5, 11, 40, 1, 1, 0x2401003, NULL);
    memset(g_MenuPictures[PICTURE_ROW_EIGHT].rgba[0], 255, 4);
    SetRowEightAlpha(255);
#endif
    Menu_PlacePicture(22, 6, 12, 40, 1, 1, 0x2401003, NULL);
    memset(g_MenuPictures[22].rgba[0], 255, 4);
}
RE_HOOK(0x004B6050, Options_InitPictures);

Slider* __fastcall Slider_Create(BitmapList* list, s32 x, u8 priority)
{
    Slider* slider = Slider_Alloc(x, 0x50);
    BitmapList_Add(list, &slider->bitmaps[0], priority - 1);
    BitmapList_Add(list, &slider->bitmaps[1], priority);
    slider->unk_78 = 0;
    return slider;
}
RE_HOOK(0x004B63A0, Slider_Create);

Slider* __fastcall Slider_Alloc(s16 x, s16 y)
{
    Slider* slider = gsys_malloc(sizeof *slider, 0);
    memset(slider, 0, sizeof *slider);
    slider->material = g_SliderMaterial;
    const f32 sx = hal_Rounded((long double)x * g_MenuScaleX);
    const f32 sy = hal_Rounded((long double)y * g_MenuScaleY);
    for (u32 i = 0; i < 2; i++) {
        HalBitmap* bm = &slider->bitmaps[i];
        bm->x = sx;
        bm->y = sy;
        bm->scaleX = g_MenuScaleX;
#ifdef RE_FIXES
        bm->scaleY = g_MenuScaleY;
#else
        bm->scaleY = g_MenuScaleX;          // Quirk: not the y scale
#endif
        bm->flags |= HALBM_TRANS | HALBM_COLOUR;
        bm->tiles = &slider->material;
        bm->cols = 1;
        bm->rows = 1;
        memcpy(bm->rgba[0], i == 0 ? (const void*)&g_SliderFillColour : (const void*)&g_BackColour, 4);
    }
    return slider;
}
RE_HOOK(0x004B63F0, Slider_Alloc);

void __fastcall Slider_Update(BitmapList* list, Slider* slider, f32 alpha, f32 y, u8 value)
{
    HalBitmap* fill = &slider->bitmaps[0];
    HalBitmap* track = &slider->bitmaps[1];
    fill->scaleX = hal_Rounded((long double)value * 0.007874016f * g_MenuScaleX);
    track->rgba[0][3] = fill->rgba[0][3] = (u8)(s32)((long double)alpha * 255.0f);
    fill->y = track->y = y;
    BitmapList_SetVisible(list, fill, alpha != 0.0f && !__builtin_isunordered(alpha, 0.0f) && fill->scaleX != 0.0f);
    BitmapList_SetVisible(list, track, alpha != 0.0f && !__builtin_isunordered(alpha, 0.0f));
}
RE_HOOK(0x004B64E0, Slider_Update);

s32 __fastcall Options_SpeechVolume(u8 volume)
{
    return g_Volumes[2] * volume / 127;
}
RE_HOOK(0x004B65D0, Options_SpeechVolume);

void __cdecl Options_SetVolumes(void)
{
    sndMasterVolume(g_Volumes[0], 0, 1, 0);
    sndMasterVolume(g_Volumes[1], 0, 0, 1);
    sndOutputMode(g_Unk_543074 & OPT_MONO);
}
RE_HOOK(0x004B6610, Options_SetVolumes);
