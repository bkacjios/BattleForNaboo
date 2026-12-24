// The page of the controls: what each action is bound to on the keyboard, the mouse or the joystick.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "frontend/save.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "pc/pad.h"

#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));

typedef struct Slider Slider;
Slider* __fastcall Slider_Create(BitmapList* list, s32 x, u8 priority);
void __fastcall Slider_Update(BitmapList* list, Slider* slider, f32 alpha, f32 y, u8 value);
u8 __cdecl Keys_DefaultForceFeedback(void);
u8 __cdecl Keys_DefaultThrottle(void);

// A line of the page that can be changed.
typedef struct ControlItem {
    u32 type;                       /* +0x00 ITEM_ */
    u16 id;                         /* +0x04 what it stands for, and the text of its name */
    u8  value;                      /* +0x06 */
    u8  unk_07;
} ControlItem;                      /* 8 */

enum { ITEM_EMPTY, ITEM_KEY, ITEM_BUTTON, ITEM_AXIS, ITEM_TOGGLE, ITEM_SLIDER };
enum { DEVICE_KEYBOARD, DEVICE_MOUSE, DEVICE_JOYSTICK, NUM_DEVICES };
// Rows 0-6 are in two columns, 7-10 across the middle: row 7 resets, 8 and 9 turn to the other devices, 10 leaves.
enum {
    COLUMN_ROWS = 7, ROW_RESET = 7, ROW_DEVICE_A = 8, ROW_DEVICE_B = 9, ROW_BACK = 10, NUM_ROWS = 11,
    DEVICE_ITEMS = 2 * COLUMN_ROWS, NUM_ITEMS = NUM_DEVICES * DEVICE_ITEMS, BOTTOM_ITEMS = 4,
    ITEM_FORCE_FEEDBACK = 41, ITEM_THROTTLE = 37
};
enum {
    CONTROLS_SLIDE_IN, CONTROLS_CHOOSE, CONTROLS_PICTURES, CONTROLS_TEXTS, CONTROLS_PROMPT, CONTROLS_READ,
    CONTROLS_RESET_ASK, CONTROLS_YES_NO, CONTROLS_SLIDER_IN, CONTROLS_SLIDER_OUT, CONTROLS_SLIDER
};
// The texts of the page.
enum {
    LINE_TITLE, LINE_NAMES_0, LINE_NAMES_1, LINE_NAME, LINE_VALUES_0, LINE_VALUES_1, LINE_VALUE, LINE_BOTTOM,
    LINE_PROMPT, LINE_HINT_0, LINE_HINT_1, LINE_QUESTION, LINE_YES, LINE_NO
};
enum {
    MENU_START = 0x1000,
    KEY_UP = 0x800, KEY_DOWN = 0x400, KEY_LEFT = 0x200, KEY_RIGHT = 0x100
};

#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_Keys              RE_ARRAY(0x00543049, u8)            // [NUM_ITEMS]
#define g_JoystickEnabled   RE_GLOBAL(0x00533260, u8)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
#define g_DefaultKeys       RE_ARRAY(0x0052FC70, u8)            // [NUM_ITEMS]
#define g_ControlItems      RE_ARRAY(0x0052FCA0, ControlItem)   // [NUM_ITEMS], then [3][BOTTOM_ITEMS] of the bottom
RE_VAR_DATA(0x0052F888, 0x78, Picture [5], g_ControlPictures,
{
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 7, 0, "backdrop/fs05", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/fs06", 0, 0, 0x0, NULL, 0, 0 },
    { 27, 0, "backdrop/bgD", 32, 64, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_ControlRects      RE_ARRAY(0x0052F900, MenuRect)      // [6]
#define g_ControlAnims      RE_ARRAY(0x0052F960, MenuAnim)      // [8]
#define g_ControlLines      RE_ARRAY(0x0052FA40, MenuLine)      // [14]
#define g_BlankLine         RE_ARRAY(0x0052F214, char)          // one space
#define g_Device            RE_GLOBAL(0x00555D60, u32)          // DEVICE_
#define g_ControlsResult    RE_GLOBAL(0x00555D64, u8)
RE_VAR(0x00555D68, Slider*, g_ValueSlider);
RE_VAR_DEF(0x00555D68, 4, Slider*, g_ValueSlider);
#define g_ValueText         RE_ARRAY(0x00555D6C, char)
#define g_Column            RE_GLOBAL(0x00555D8C, u32)
#define g_Answer            RE_GLOBAL(0x00555D90, u32)          // 0 yes
#define g_Leaving           RE_GLOBAL(0x00555D94, u8)           // the texts fade to leave the page
#define g_NoName            RE_ARRAY(0x00555D98, char)
#define g_ValueFade         RE_GLOBAL(0x00555DB8, f32)          // from the list to the slider
#define g_Row               RE_GLOBAL(0x00555DBC, u32)

u8 __cdecl Controls_Run(void);
void __fastcall Controls_UpdateChoose(u32* state);
void __stdcall Controls_FadeToPrompt(f32 alpha);
void __fastcall Controls_UpdateRead(u32* state);
void __cdecl Controls_Print(void);
const char* __fastcall Controls_ItemName(u32 column, u32 row);
const char* __fastcall Controls_ValueName(u32 column, u32 row);
void __stdcall Controls_FadeTexts(f32 alpha);
void __fastcall Controls_UpdateResetAsk(u32* state);
void __fastcall Controls_UpdateYesNo(u32* state);
void __fastcall Controls_UpdateSlider(u32* state);
void __cdecl Controls_InitTexts(void);
void __cdecl Controls_InitPictures(void);

static void SetAlpha(u32 line, u8 alpha)
{
    g_Texts[line]->alpha = alpha;
}

static u8 Byte(long double value)
{
    return (u8)(s32)value;
}

static ControlItem* Selected(void)
{
    return &g_ControlItems[(g_Device * 2 + g_Column) * COLUMN_ROWS + g_Row];
}

// Restarts the animations; the last one keeps its place.
static void AnimateInAgain(void)
{
    const f32 time = g_ControlAnims[7].time;
    Menu_AnimateIn();
    g_ControlAnims[7].time = time;
}

static void DrawFrame(void)
{
    hal_Nop_406990();
    g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
    g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
    hal_BeginFrame();
    hal_RenderView(&g_MenuView);
    hal_TerminateFrameDL();
    hal_EndFrame();
}

u8 __cdecl Controls_Run(void)
{
    for (u32 i = 0; i < NUM_ITEMS; i++)
        g_ControlItems[i].value = g_Keys[i];

    Menu_Open(1, 0x33, 6, 14, 6, 8, g_ControlPictures, g_ControlLines, g_ControlRects, g_ControlAnims);
    g_Device = g_JoystickEnabled ? DEVICE_JOYSTICK : DEVICE_KEYBOARD;
    Menu_AnimateIn();
    Controls_InitTexts();
    Controls_InitPictures();
    g_ValueSlider = Slider_Create(g_MenuBitmaps, 20, 15);
    g_Column = 0;
    g_Row = ROW_BACK;
    u32 state = CONTROLS_SLIDE_IN;
    g_Leaving = 1;
    g_Time = 0.0f;
    f32 alpha = 0.0f;

    for (;;) {
        const long double delta = Frontend_GetFrameDelta();
        g_MenuDelta = (f32)delta;
        g_Time = hal_Rounded(delta + g_Time);
        gsys_PollInput();
        Input_Poll();
        g_MenuView.root = NULL;

        switch (state) {
        case CONTROLS_SLIDE_IN:
            if (Menu_Animate(0, &g_MenuPictures[1].x, g_MenuScaleX)) {
                if (!g_MenuForward)
                    goto leave;
                state = CONTROLS_PICTURES;
            }
            break;
        case CONTROLS_PICTURES:
            Menu_Animate(3, &g_MenuPictures[4].x, g_MenuScaleX);
            Menu_Animate(4, &g_MenuPictures[5].x, g_MenuScaleX);
            Menu_Animate(1, &g_MenuPictures[2].x, g_MenuScaleX);
            if (Menu_Animate(2, &g_MenuPictures[3].x, g_MenuScaleX))
                state = CONTROLS_TEXTS;
            break;
        case CONTROLS_TEXTS:
            if (Menu_Animate(5, &alpha, 1.0f)) {
                if (g_MenuForward) {
                    state = CONTROLS_CHOOSE;
                } else if (g_Leaving) {
                    state = CONTROLS_SLIDE_IN;
                } else {
                    AnimateInAgain();
                    Controls_InitTexts();
                    g_Column = 0;
                    g_Row = ROW_BACK;
                }
            }
            Controls_FadeTexts(alpha);
            break;
        case CONTROLS_CHOOSE:
            Controls_UpdateChoose(&state);
            break;
        case CONTROLS_PROMPT:
            if (Menu_Animate(5, &alpha, 1.0f)) {
                if (g_MenuForward) {
                    Menu_AnimateOut();
                    state = CONTROLS_READ;
                } else {
                    AnimateInAgain();
                    state = CONTROLS_CHOOSE;
                }
            }
            Controls_FadeToPrompt(alpha);
            break;
        case CONTROLS_READ:
            Controls_UpdateRead(&state);
            break;
        case CONTROLS_RESET_ASK:
            Controls_UpdateResetAsk(&state);
            break;
        case CONTROLS_YES_NO:
            Controls_UpdateYesNo(&state);
            break;
        case CONTROLS_SLIDER_IN:
        case CONTROLS_SLIDER_OUT: {
            if (state == CONTROLS_SLIDER_IN) {
                const long double fade = (long double)g_MenuDelta * 3.0f + g_ValueFade;
                g_ValueFade = hal_Rounded(fade);
                if (fade > 1.0f) {
                    g_ValueFade = 1.0f;
                    state = CONTROLS_SLIDER;
                }
            } else {
                const long double fade = (long double)g_ValueFade - (long double)g_MenuDelta * 3.0f;
                g_ValueFade = hal_Rounded(fade);
                if (fade < 0.0f) {
                    g_ValueFade = 0.0f;
                    state = CONTROLS_CHOOSE;
                }
            }
            Slider_Update(g_MenuBitmaps, g_ValueSlider, g_ValueFade,
                          hal_Rounded((long double)g_MenuScaleY * 28.0f), Selected()->value);
            SetAlpha(LINE_NAME, Byte((1.0f - (long double)g_ValueFade) * 255.0f));
            SetAlpha(LINE_HINT_0, Byte((long double)g_ValueFade * 255.0f));
            SetAlpha(LINE_HINT_1, Byte((long double)g_ValueFade * 255.0f));
            break;
        }
        case CONTROLS_SLIDER:
            Controls_UpdateSlider(&state);
            break;
        }
        DrawFrame();
    }

leave:
    // Quirk: the page is left without Menu_Close
    hal_BackendEndScene();
    gsys_free(g_ValueSlider);
    for (u32 i = 0; i < NUM_ITEMS; i++)
        g_Keys[i] = g_ControlItems[i].value;
    Save_StoreOptions();
    return g_ControlsResult;
}
RE_HOOK(0x004B9380, Controls_Run);

// Moving about in the list and choosing a line.
void __fastcall Controls_UpdateChoose(u32* state)
{
    // the second column of the row, if there is one
    #define HAS_SECOND(row) (g_ControlItems[g_Device * DEVICE_ITEMS + COLUMN_ROWS + (row)].type != ITEM_EMPTY)
#ifdef RE_ENHANCEMENTS
    // items: the first column, the second, the rows at the bottom
    s32 over = pointer_Row(LINE_NAMES_0, COLUMN_ROWS, -210.0f, -5.0f);
    if (over < 0 && (over = pointer_Row(LINE_NAMES_1, COLUMN_ROWS, -5.0f, 210.0f)) >= 0)
        over = HAS_SECOND(over) ? over + COLUMN_ROWS : -1;
    if (over < 0 && (over = pointer_Row(LINE_BOTTOM, BOTTOM_ITEMS, -130.0f, 130.0f)) >= 0)
        over += 2 * COLUMN_ROWS;
    u32 item = g_Row < COLUMN_ROWS ? g_Column * COLUMN_ROWS + g_Row : g_Row + COLUMN_ROWS;
    if (over >= 0 && over < COLUMN_ROWS && g_ControlItems[g_Device * DEVICE_ITEMS + over].type == ITEM_EMPTY)
        over = -1;
    if (pointer_Choose(over, &item)) {
        Menu_SoundMove();
        g_Column = item >= COLUMN_ROWS && item < 2 * COLUMN_ROWS;
        g_Row = item < COLUMN_ROWS ? item : item - COLUMN_ROWS;
    }
    if (Input_Buttons(0) & MENU_START)
        pointer_Press(MENU_CONFIRM);
#endif
    if ((Input_Buttons(0) & (0x800000 | KEY_LEFT)) && g_Row < COLUMN_ROWS && HAS_SECOND(g_Row)) {
        Menu_SoundMove();
        g_Column = (g_Column - 1) & 1;
    } else if ((Input_Buttons(0) & (0x400000 | KEY_RIGHT)) && g_Row < COLUMN_ROWS && HAS_SECOND(g_Row)) {
        Menu_SoundMove();
        g_Column = (g_Column - 1) & 1;
    } else if (Input_Buttons(0) & (0x200000 | KEY_UP)) {
        Menu_SoundMove();
        g_Row = (g_Row + 10) % NUM_ROWS;
        if (g_Row == ROW_BACK)
            g_Column = 0;
    } else if (Input_Buttons(0) & (0x100000 | KEY_DOWN)) {
        Menu_SoundMove();
        g_Row = (g_Row + 1) % NUM_ROWS;
        // Quirk: from row 8 on this looks at items of the next device, past the last one at the bottom's
#ifdef RE_FIXES
        if (g_Row >= COLUMN_ROWS || !HAS_SECOND(g_Row))
#else
        if (g_Row == ROW_RESET || !HAS_SECOND(g_Row))
#endif
            g_Column = 0;
    }
    #undef HAS_SECOND
    Controls_Print();

    if (!(Input_Buttons(0) & (MENU_CONFIRM | MENU_CANCEL)))
        return;
    if ((Input_Buttons(0) & MENU_CANCEL) || g_Row == ROW_BACK) {
        Menu_SoundCancel();
        Menu_AnimateOut();
        g_Leaving = 1;
        g_ControlsResult = 0;
        *state = CONTROLS_TEXTS;
        return;
    }
    if (g_Row == ROW_DEVICE_A || g_Row == ROW_DEVICE_B) {
        Menu_SoundConfirm();
        Menu_AnimateOut();
        s32 device = (s32)g_Row - ROW_DEVICE_A;
        if (device >= (s32)g_Device)
            device++;
        g_Device = device;
        g_Leaving = 0;
        *state = CONTROLS_TEXTS;
        return;
    }
    if (g_Row == ROW_RESET) {
        Menu_SoundConfirm();
        AnimateInAgain();
        g_Leaving = 0;
        *state = CONTROLS_RESET_ASK;
        return;
    }
    const u32 type = Selected()->type;
    if (type == ITEM_TOGGLE) {
        Menu_SoundConfirm();
        ControlItem* item = Selected();
        item->value = item->value == 0;
    } else if (type == ITEM_SLIDER) {
        g_ValueFade = 0.0f;
        *state = CONTROLS_SLIDER_IN;
    } else {
        Menu_SoundConfirm();
        AnimateInAgain();
        Text_PrintLine(LINE_PROMPT, Text_Get(Selected()->type + 0x17f, 0), 1.0f, -1);
        g_Leaving = 0;
        *state = CONTROLS_PROMPT;
        if (g_Device == DEVICE_MOUSE)
            Bind_StartMouse();
        else if (g_Device == DEVICE_JOYSTICK)
            Bind_StartJoystick();
        else
            Bind_StartKeyboard();
    }
}
RE_HOOK(0x004B9970, Controls_UpdateChoose);

// The name of the chosen line gives way to the question for a key.
void __stdcall Controls_FadeToPrompt(f32 alpha)
{
    const u8 a = Byte(alpha);
    SetAlpha(LINE_BOTTOM, 255 - a);
    SetAlpha(LINE_PROMPT, a);
    Menu_Animate(7, &alpha, 1.0f);
    TEXT_GLOW(LINE_NAME) = Byte(alpha);
    TEXT_GLOW(LINE_VALUE) = Byte(alpha);
    TEXT_GLOW(LINE_PROMPT) = Byte(alpha);
}
RE_HOOK(0x004B9D20, Controls_FadeToPrompt);

// Waits for the key, button or axis that the chosen line is to have.
void __fastcall Controls_UpdateRead(u32* state)
{
    f32 glow;
    Menu_Animate(7, &glow, 1.0f);
    TEXT_GLOW(LINE_NAME) = Byte(glow);
    TEXT_GLOW(LINE_VALUE) = Byte(glow);
    TEXT_GLOW(LINE_PROMPT) = Byte(glow);

    const u32 type = Selected()->type;
    u8 read;
    u8 cancelled;
    if (type == ITEM_AXIS) {
        read = g_Device == DEVICE_MOUSE ? Bind_ReadMouseAxis() : Bind_ReadJoyAxis();
        cancelled = Bind_CancelPressed();
        if (!cancelled && read == BIND_AXIS_NONE)
            return;
    } else if (type == ITEM_BUTTON) {
        read = g_Device == DEVICE_MOUSE ? Bind_ReadMouseButton() : Bind_ReadJoyButton();
        cancelled = Bind_CancelPressed();
        if (!cancelled && read == BIND_BUTTON_NONE)
            return;
    } else if (type == ITEM_KEY) {
        read = Bind_ReadKey();
        if (read == BIND_KEY_NONE)
            return;
        cancelled = Bind_CancelPressed();
    } else {
        return;
    }
    if (!cancelled)
        Selected()->value = read;
    Controls_Print();
    SetAlpha(LINE_BOTTOM, 0);
    *state = CONTROLS_PROMPT;
}
RE_HOOK(0x004B9DC0, Controls_UpdateRead);

// Writes the two columns and the lines below them, the chosen one apart and larger.
void __cdecl Controls_Print(void)
{
    char name[0x80] = "", value[0x80] = "";
    for (u32 column = 0; column < 2; column++) {
        char names[0x400] = "", values[0x400] = "";
        for (u32 row = 0; row < COLUMN_ROWS; row++) {
            if (column == g_Column && row == g_Row) {
                strcat(names, "\n");
                strcat(values, "\n");
                strcat(name, Controls_ItemName(column, row));
                strcat(value, Controls_ValueName(column, row));
                hal_MemCopy(&g_ControlLines[LINE_NAME], &g_ControlLines[LINE_NAMES_0 + column], sizeof(MenuLine));
                hal_MemCopy(&g_ControlLines[LINE_VALUE], &g_ControlLines[LINE_VALUES_0 + column], sizeof(MenuLine));
                for (u32 line = LINE_NAME; line <= LINE_VALUE; line += LINE_VALUE - LINE_NAME) {
                    MenuLine* l = &g_ControlLines[line];
                    l->scaleX = hal_Rounded((long double)l->scaleX * 1.3f);
                    l->scaleY = hal_Rounded((long double)l->scaleY * 1.3f);
                }
            } else {
                strcat(names, Controls_ItemName(column, row));
                strcat(names, "\n");
                strcat(values, Controls_ValueName(column, row));
                strcat(values, "\n");
            }
        }
        Text_PrintLine(LINE_NAMES_0 + column, names, 1.0f, -1);
        Text_PrintLine(LINE_VALUES_0 + column, values, 1.0f, -1);
    }

    char bottom[0x400] = "";
    for (u32 row = COLUMN_ROWS; row < NUM_ROWS; row++) {
        if (row == g_Row) {
            strcat(bottom, "\n");
            strcat(name, Controls_ItemName(0, row));
            hal_MemCopy(&g_ControlLines[LINE_NAME], &g_ControlLines[LINE_BOTTOM], sizeof(MenuLine));
            MenuLine* l = &g_ControlLines[LINE_NAME];
            l->scaleX = hal_Rounded((long double)l->scaleX * 1.3f);
            l->scaleY = hal_Rounded((long double)l->scaleY * 1.3f);
            g_Texts[LINE_VALUE]->count = 0;
        } else {
            strcat(bottom, Controls_ItemName(0, row));
            strcat(bottom, "\n");
        }
    }
    Text_PrintLine(LINE_BOTTOM, bottom, 1.0f, -1);
    f32 glow;
    Menu_Animate(7, &glow, 1.0f);
    Text_PrintLine(LINE_NAME, name, 1.0f, -1);
    TEXT_GLOW(LINE_NAME) = Byte(glow);

    // where the large line goes: in place of the small one in its list
    s32 rows = (s32)g_Row - COLUMN_ROWS;
    const MenuLine* line = &g_ControlLines[LINE_BOTTOM];
    if (value[0]) {
        rows = (s32)g_Row;
        line = &g_ControlLines[LINE_NAMES_0];
        Text_PrintLine(LINE_VALUE, value, 1.0f, -1);
        TEXT_GLOW(LINE_VALUE) = Byte(glow);
    }
    const FontTable* font = g_HudFont->table;
    const s32 height = (s32)font->lineHeight + line->lineSpacing;
    g_Texts[LINE_NAME]->y = hal_Rounded(
        ((long double)(height * rows) * line->scaleY
         + (long double)((s32)font->unk_800[8] - 6)
               * ((long double)g_ControlLines[LINE_NAME].scaleY - line->scaleY) * 0.5f
         + line->y)
        * g_MenuScaleY);
    g_Texts[LINE_VALUE]->y = g_Texts[LINE_NAME]->y;
}
RE_HOOK(0x004B9F40, Controls_Print);

const char* __fastcall Controls_ItemName(u32 column, u32 row)
{
    if (row >= COLUMN_ROWS)
        return Text_Get(g_ControlItems[NUM_ITEMS + g_Device * BOTTOM_ITEMS + row - COLUMN_ROWS].id, 0);
    const ControlItem* item = &g_ControlItems[(g_Device * 2 + column) * COLUMN_ROWS + row];
    if (item->type == ITEM_EMPTY) {
        g_NoName[0] = 0;
        return g_NoName;
    }
    return Text_Get(item->id, 0);
}
RE_HOOK(0x004BA570, Controls_ItemName);

// What the line is set to.
const char* __fastcall Controls_ValueName(u32 column, u32 row)
{
    const ControlItem* item = &g_ControlItems[(g_Device * 2 + column) * COLUMN_ROWS + row];
    const u8 value = item->value;
    switch (item->type) {
    case ITEM_EMPTY:
        g_ValueText[0] = 0;
        break;
    case ITEM_KEY:
        if (value)
            return Text_Get(value + 0x183, 0);
        crt_sprintf(g_ValueText, "---");
        break;
    case ITEM_BUTTON:
        if (value == BIND_BUTTON_CLEAR)
            crt_sprintf(g_ValueText, "---");
        else if (value >= 12 && value <= 15)          // the hat
            crt_sprintf(g_ValueText, "%s", Text_Get(0x17c + value - 12, 0));
        else
            crt_sprintf(g_ValueText, "%s %d", Text_Get(0x174, 0), value + 1);
        break;
    case ITEM_AXIS:
        if (value != BIND_AXIS_CLEAR)
            return Text_Get(value + 0x175, 0);
        crt_sprintf(g_ValueText, "---");
        break;
    case ITEM_TOGGLE:
        return Text_Get(value ? 0x13c : 0x13d, 0);
    case ITEM_SLIDER:
        crt_sprintf(g_ValueText, g_BlankLine);
        break;
    }
    return g_ValueText;
}
RE_HOOK(0x004BA600, Controls_ValueName);

void __stdcall Controls_FadeTexts(f32 alpha)
{
    static const u8 lines[] = { LINE_NAMES_0, LINE_VALUES_0, LINE_NAMES_1, LINE_VALUES_1, LINE_BOTTOM, LINE_NAME,
                                LINE_VALUE };
    if (!g_Leaving)
        SetAlpha(LINE_TITLE, Byte(alpha));
    for (u32 i = 0; i < sizeof lines; i++)
        SetAlpha(lines[i], Byte(alpha));
}
RE_HOOK(0x004BA810, Controls_FadeTexts);

// The question whether to reset appears.
void __fastcall Controls_UpdateResetAsk(u32* state)
{
    f32 alpha;
    if (Menu_Animate(6, &alpha, 1.0f)) {
        if (g_MenuForward) {
            Menu_AnimateOut();
            g_Column = 2;               // nothing chosen
            g_Row = NUM_ROWS;
            Controls_Print();
            g_Answer = 1;
            *state = CONTROLS_YES_NO;
        } else {
            AnimateInAgain();
            Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), 1.0f, -1);
            Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), 1.0f, -1);
            SetAlpha(LINE_YES, 0);
            SetAlpha(LINE_NO, 0);
            g_ControlAnims[7].time = 0.0f;
            g_Row = ROW_BACK;
            g_Column = 0;
            *state = CONTROLS_CHOOSE;
        }
    }
    const u8 a = Byte(alpha);
    SetAlpha(LINE_QUESTION, a);
    SetAlpha(LINE_YES, a);
    SetAlpha(LINE_NO, a);
    SetAlpha(LINE_NAME, 255 - a);
    SetAlpha(LINE_BOTTOM, 255 - a);
}
RE_HOOK(0x004BA8B0, Controls_UpdateResetAsk);

// Yes or no to resetting the device that is shown.
void __fastcall Controls_UpdateYesNo(u32* state)
{
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        *state = CONTROLS_RESET_ASK;
        return;
    }
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_Answer;
    if (pointer_Choose(pointer_Text(LINE_YES, 2), &pointed)) {
        Menu_SoundMove();
        g_Answer = pointed;
    }
#endif
    if (Input_Buttons(0) & (0x800000 | KEY_LEFT)) {
        Menu_SoundMove();
        g_Answer = (g_Answer - 1) & 1;
    } else if (Input_Buttons(0) & (0x400000 | KEY_RIGHT)) {
        Menu_SoundMove();
        g_Answer = (g_Answer - 1) & 1;
    }

    f32 glow;
    Menu_Animate(7, &glow, 1.0f);
    const u32 answer = g_Answer;
    f32 yesScale = 1.0f, noScale = 1.0f;
    u8 yesGlow = 0, noGlow = 0;
    if (answer == 1) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundCancel();
            glow = 255.0f;
            *state = CONTROLS_RESET_ASK;
        }
        noScale = 1.3f;
        noGlow = Byte(glow);
    } else if (answer == 0) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundConfirm();
            const u32 first = g_Device * DEVICE_ITEMS;
            for (u32 row = 0; row < COLUMN_ROWS; row++)
                for (u32 column = 0; column < 2; column++) {
                    const u32 i = first + column * COLUMN_ROWS + row;
                    g_ControlItems[i].value = g_DefaultKeys[i];
                }
            g_ControlItems[ITEM_FORCE_FEEDBACK].value = Keys_DefaultForceFeedback();
            g_ControlItems[ITEM_THROTTLE].value = Keys_DefaultThrottle();
#ifdef RE_ENHANCEMENTS
            if (first == 2 * DEVICE_ITEMS && pad_IsSelected())
                for (u32 i = 0; i < DEVICE_ITEMS; i++)
                    g_ControlItems[first + i].value = pad_DefaultKeys()[i];
#endif
            Controls_Print();
            SetAlpha(LINE_BOTTOM, 0);
            glow = 255.0f;
            *state = CONTROLS_RESET_ASK;
        }
        yesScale = 1.3f;
        yesGlow = Byte(glow);
    }
    Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), yesScale, -1);
    Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), noScale, -1);
    TEXT_GLOW(LINE_YES) = yesGlow;
    TEXT_GLOW(LINE_NO) = noGlow;
    HudSprite* text = g_Texts[LINE_YES + answer];
    text->y = hal_Rounded((long double)((s32)g_HudFont->table->unk_800[8] - 6)
                              * g_ControlLines[LINE_YES + answer].scaleY * 0.14999998f * g_MenuScaleY
                          + text->y);
}
RE_HOOK(0x004BAA40, Controls_UpdateYesNo);

// Left and right change the value of a slider.
void __fastcall Controls_UpdateSlider(u32* state)
{
    const f32 y = hal_Rounded((long double)g_MenuScaleY * 28.0f);
    u8 value = Selected()->value;
#ifdef RE_ENHANCEMENTS
    pointer_Slider(20.0f, 28.0f, &value);
#endif
    if ((Input_ReadDevices(0) & (0x800000 | KEY_LEFT)) && value > 0)
        value--;
    if ((Input_ReadDevices(0) & (0x400000 | KEY_RIGHT)) && value < 127)
        value++;
    Selected()->value = value;
    Slider_Update(g_MenuBitmaps, g_ValueSlider, 1.0f, y, value);
    if (Input_Buttons(0) & (MENU_CONFIRM | MENU_CANCEL | MENU_START)) {
        Menu_SoundConfirm();
        *state = CONTROLS_SLIDER_OUT;
    }
}
RE_HOOK(0x004BAD00, Controls_UpdateSlider);

void __cdecl Controls_InitTexts(void)
{
    static const u8 hidden[] = { LINE_NAMES_0, LINE_VALUES_0, LINE_NAMES_1, LINE_VALUES_1, LINE_BOTTOM };
    Text_PrintLine(LINE_TITLE, Text_Get(g_Device + 0x171, 0), 1.0f, -1);
    g_Column = 2;                       // nothing chosen
    g_Row = NUM_ROWS;
    Controls_Print();
    for (u32 i = 0; i < sizeof hidden; i++)
        SetAlpha(hidden[i], 0);
    Text_PrintLine(LINE_QUESTION, Text_Get(0x13a, 0), 1.0f, -1);
    Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), 1.0f, -1);
    Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), 1.0f, -1);
    SetAlpha(LINE_QUESTION, 0);
    SetAlpha(LINE_YES, 0);
    SetAlpha(LINE_NO, 0);
    Text_PrintLine(LINE_HINT_0, Text_Get(0x135, 0), 1.0f, -1);
    Text_PrintLine(LINE_HINT_1, Text_Get(0x136, 0), 1.0f, -1);
}
RE_HOOK(0x004BAE20, Controls_InitTexts);

void __cdecl Controls_InitPictures(void)
{
    Menu_PlacePicture(0, 3, 0, 0, 9, 3, 0x2400000, NULL);
    hal_SetBorderColor(0x3a, 0x34, 0x30);
    Menu_PlacePicture(1, 0, 1, 255, 1, 1, 0x2400003, NULL);
    memcpy(g_MenuPictures[1].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    Menu_PlacePicture(2, 1, 2, 40, 1, 7, 0x2400000, NULL);
    Menu_PlacePicture(3, 1, 3, 40, 1, 7, 0x2402000, NULL);
    Menu_PlacePicture(4, 2, 4, 40, 4, 1, 0x2402000, NULL);
    Menu_PlacePicture(5, 2, 5, 40, 4, 1, 0x2404000, NULL);
}
RE_HOOK(0x004BAFB0, Controls_InitPictures);
