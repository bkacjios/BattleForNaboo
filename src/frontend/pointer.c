// A mouse pointer for the pages with lists and questions, as Rogue Squadron's settings have one. In the original the mouse only
// works as cursor keys. The pages ask what the pointer is over and hand it to pointer_Choose.
#ifdef RE_ENHANCEMENTS
#include "re/hook.h"
#include "dx_glue/windowed.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/pointer.h"
#include "frontend/queue.h"

#ifdef RE_64
u32 __stdcall timeGetTime(void);
#define game_timeGetTime    timeGetTime
#else
typedef u32 (__stdcall* TimeGetTimeFn)(void);
#define game_timeGetTime    RE_GLOBAL(0x0062B838, TimeGetTimeFn)     // import of the EXE
#endif
#define g_Mouse             RE_GLOBAL(0x00542F58, GsysMouseState)
#define g_MenuPressed       RE_ARRAY(0x00555700, u32)
RE_VAR(0x00555F40, const MenuLine*, g_Lines);
RE_VAR_DEF(0x00555F40, 4, const MenuLine*, g_Lines);
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_ScreenWidth       RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)

enum { UP_DOWN = MENU_UP | MENU_DOWN | 0x800 | 0x400, REPEAT_MS = 350, LINGER_MS = 1500, SLIDER_WIDTH = 128, SLIDER_HEIGHT = 16 };

static u32 s_asked;             // when a page last wanted the pointer
static int s_active;
static f32 s_lastX, s_lastY;

int pointer_Active(void)
{
    if (s_active && game_timeGetTime() - s_asked > LINGER_MS)
        s_active = 0;
    return s_active;
}

int pointer_Pixels(f32* x, f32* y)
{
    s32 px, py, w, h, left, top, width, height;
    int inside;
    if (!windowed_CursorPos(&px, &py, &w, &h, &inside) || !inside)
        return 0;
    windowed_FitPicture(w, h, g_ScreenWidth, g_ScreenHeight, &left, &top, &width, &height);
    if (width <= 0 || height <= 0)
        return 0;
    *x = ((f32)(px - left) / width - 0.5f) * g_ScreenWidth;
    *y = ((f32)(py - top) / height - 0.5f) * g_ScreenHeight;
    return 1;
}

static int Position(f32* x, f32* y)
{
    if (g_MenuScaleX <= 0.0f || g_MenuScaleY <= 0.0f || !pointer_Pixels(x, y))
        return 0;
    *x /= g_MenuScaleX;
    *y /= g_MenuScaleY;
    return 1;
}

int pointer_In(f32 left, f32 top, f32 right, f32 bottom)
{
    f32 x, y;
    return Position(&x, &y) && x >= left && x < right && y >= top && y < bottom;
}

// A text's y is the line that its letters stand on.
static f32 LetterHeight(u32 line)
{
    const u32 font = g_Lines[line].font;
    return (g_Fonts[font]->table->unk_800[8] - (font == 0 ? 3 : 6)) * g_Lines[line].scaleY;
}

s32 pointer_Text(u32 firstLine, u32 count)
{
    enum { MARGIN_X = 8, LAST_LETTER = 20 };
    for (u32 i = 0; i < count; i++) {
        const HudSprite* text = g_Texts[firstLine + i];
        if (text->count == 0)
            continue;
        s32 first = text->verts[0][0], last = first;
        for (u32 k = 1; k < text->count; k++) {
            if (text->verts[k][0] < first)
                first = text->verts[k][0];
            if (text->verts[k][0] > last)
                last = text->verts[k][0];
        }
        const f32 margin = g_Lines[firstLine + i].font == 0 ? 2.0f : 6.0f;      // the small ones are closer together
        const f32 x = text->x / g_MenuScaleX, scale = text->scaleX / g_MenuScaleX, y = g_Lines[firstLine + i].y;
        if (pointer_In(x + first * scale - MARGIN_X, y - LetterHeight(firstLine + i) - margin,
                       x + (last + LAST_LETTER) * scale + MARGIN_X, y + margin))
            return (s32)i;
    }
    return -1;
}

s32 pointer_Row(u32 line, u32 rows, f32 left, f32 right)
{
    const MenuLine* l = &g_Lines[line];
    const f32 pitch = (g_Fonts[l->font]->table->lineHeight + l->lineSpacing) * l->scaleY;
    const f32 top = l->y - LetterHeight(line) * 0.5f - pitch * 0.5f;
    for (u32 i = 0; i < rows; i++)
        if (pointer_In(left, top + i * pitch, right, top + (i + 1) * pitch))
            return (s32)i;
    return -1;
}

int pointer_Clicked(void)
{
    return g_Mouse.valid == 1 && (g_Mouse.buttons & 1) && (Input_Buttons(0) & MENU_CONFIRM);
}

void pointer_Press(u32 button)
{
    g_MenuPressed[0] = (g_MenuPressed[0] & ~MENU_CONFIRM) | button;
}

// Where it lies when a page opens does not count as moved.
int pointer_Ask(void)
{
    const int before = pointer_Active();
    f32 x = s_lastX, y = s_lastY;
    s_active = 1;
    s_asked = game_timeGetTime();
    windowed_ShowPointer(1);
    if (!pointer_Pixels(&x, &y))
        return 0;
    const int moved = before && (x != s_lastX || y != s_lastY);
    s_lastX = x;
    s_lastY = y;
    return moved;
}

int pointer_Choose(s32 over, u32* item)
{
    const int moved = pointer_Ask();
    if (over < 0) {
        if (pointer_Clicked())
            pointer_Press(0);
        return 0;
    }
    if (!(moved || pointer_Clicked()) || *item == (u32)over)
        return 0;
    *item = (u32)over;
    return 1;
}

int pointer_Slider(f32 x, f32 y, u8* value)
{
    static int dragging;
    f32 px, py;
    pointer_Ask();
    if (g_Mouse.valid != 1 || !(g_Mouse.buttons & 1)) {
        dragging = 0;
        return 0;
    }
    if (pointer_Clicked() && pointer_In(x - 8, y - 8, x + SLIDER_WIDTH + 8, y + SLIDER_HEIGHT + 8)) {
        dragging = 1;
        pointer_Press(0);
    }
    if (!dragging || !Position(&px, &py))
        return 0;
    const f32 at = (px - x) * 127.0f / SLIDER_WIDTH;
    *value = (u8)(at < 0.0f ? 0.0f : at > 127.0f ? 127.0f : at + 0.5f);
    return 1;
}

void pointer_Poll(u32 held, u32* pressed)
{
    static u32 last, since;
    const int active = pointer_Active();
    windowed_ShowPointer(active);
    const u32 now = game_timeGetTime();
    held &= UP_DOWN;
    if (held != last || !active) {
        last = held;
        since = now;
    } else if (held && now - since >= REPEAT_MS) {
        since = now;
        *pressed |= held;
    }
}
#endif
