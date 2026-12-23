// The credits, a script in the EXE: pages that fade in and out, and one long page that scrolls.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/backdrop.h"
#include "frontend/credits.h"
#include "frontend/queue.h"
#include "main/hal_helper.h"
#include "musyx/lib.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(Credits) == 0x60 && offsetof(Credits, scroll) == 0x58, "Credits");

x87_ret __cdecl Frontend_GetFrameDelta(void);
x87_ret __stdcall Math_EaseInOut(f32 t);
RE_FUNC(0x004BFF20, void, __fastcall, Menu_Open, (u32 page, s32 resGroup, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h));
RE_FUNC(0x004C03F0, void, __cdecl, Menu_Close, (void));
RE_FUNC(0x004C04B0, void, __fastcall, Menu_StartMusic, (s32 song));
RE_FUNC(0x004C6C10, u8, __fastcall, Save_IsSeen, (u8 item));
RE_FUNC(0x004C6CB0, void, __fastcall, Save_SetSeen, (u8 item));

RE_FUNC(0x0040CF70, u8, __fastcall, hal_SetDefaultRenderMode, (u8 mode));
RE_FUNC(0x0040CFA0, u8, __fastcall, hal_Stub_40cfa0, (u8 mode));
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));

RE_VAR(0x00555F20, BitmapList* P32, g_MenuBitmaps);
RE_VAR_DEF(0x00555F20, 4, BitmapList* P32, g_MenuBitmaps);
#define g_MenuScaleX        RE_GLOBAL(0x00555F30, f32)          // screen pixels per pixel of the 640 x 480 layout
#define g_MenuScaleY        RE_GLOBAL(0x00555F34, f32)
#define g_MenuView          RE_GLOBAL(0x00555F58, HalView)
#define g_MenuDelta         RE_GLOBAL(0x0055604C, f32)
RE_VAR(0x00555C28, BitmapList* P32, g_CreditsOverlays);
RE_VAR_DEF(0x00555C28, 4, BitmapList* P32, g_CreditsOverlays);
RE_VAR(0x00555C2C, HalBitmap* P32, g_CreditsShade);
RE_VAR_DEF(0x00555C2C, 4, HalBitmap* P32, g_CreditsShade);
#define g_CreditsDone       RE_GLOBAL(0x00555C30, u8)
RE_VAR(0x00555C34, Backdrop* P32, g_CreditsBackdrop);
RE_VAR_DEF(0x00555C34, 4, Backdrop* P32, g_CreditsBackdrop);
#define g_CreditsColour     RE_ARRAY(0x0052BD7C, u8)
#define g_CreditsScript     RE_GLOBAL(0x0052BE24, char* P32)
#define g_TextSets          RE_ARRAY(0x005233D8, TextSet* P32)

enum { SET = 3, NUM_TEXTS = 18, PAGE_TEXTS = 16, SEEN_CREDITS = 0x42 };

// Quirk: the page, its texts and the backdrop are not freed.
void __cdecl Credits_Run(void)
{
    Menu_Open(5, -1, 0, 0, 0, 0, 0, 0, 0, 0);
    hal_SetDefaultRenderMode(0);
    hal_Stub_40cfa0(0);
    g_CreditsOverlays = BitmapList_Create(8);

    g_CreditsBackdrop = Backdrop_Load("credits", 2, 64, 30, 0, 0);
    HalBitmap* picture = g_CreditsBackdrop->bitmap;
    picture->flags |= HALBM_COLOUR;
    picture->x = hal_Rounded((long double)g_MenuScaleX * 640.0f * -0.5f);
    picture->y = hal_Rounded((long double)g_MenuScaleY * 300.0f * -0.5f);
    picture->scaleX *= g_MenuScaleX;
    picture->scaleY *= g_MenuScaleY;
    BitmapList_Add(g_MenuBitmaps, picture, 10);
    BitmapList_SetVisible(g_MenuBitmaps, picture, 1);

    HalBitmap* shade = Backdrop_LoadRaw("medal_sh", 64, 64, 1)->bitmap;
    g_CreditsShade = shade;
    shade->flags |= 0x2400000 | HALBM_COLOUR | HALBM_TRANS;
    shade->rgba[0][0] = shade->rgba[0][1] = shade->rgba[0][2] = 0;
    shade->rgba[0][3] = 0xff;
    BitmapList_Add(g_CreditsOverlays, shade, 15);

    const u8 maySkip = Save_IsSeen(SEEN_CREDITS);
    Credits* c = Credits_Create();
    Menu_StartMusic(0x45);
    f32 fade = 1.0f;
    f32 shadeSize = 1.0f;
    u8 dark = 0, leaving = 0;
    g_CreditsDone = 0;
    for (;;) {
        g_MenuDelta = hal_Rounded(Frontend_GetFrameDelta());
        gsys_PollInput();
        Input_Poll();
        if (!leaving) {
            shadeSize = hal_Rounded((long double)shadeSize - (long double)g_MenuDelta * 1.5f);
            if (shadeSize < 0.0f)
                shadeSize = 0.0f;
            Credits_Update(c, fade, g_MenuDelta);
            if (maySkip && Input_Buttons(0) & (MENU_CONFIRM | 0x1000))
                g_CreditsDone = 1;
            if (g_CreditsDone) {
                sndVolume(0, 1500, 0xfd);
                sndVolume(0, 1500, 0xfe);
                leaving = 1;
            }
        } else {
            fade = hal_Rounded((long double)fade - g_MenuDelta);
            if (fade < 0.0f) {
                fade = 0.0f;
                dark = 1;
            }
            const long double level = (long double)fade * 255.0f;
            const u8 grey = (s32)(level < 255.0f ? level : 255.0f);
            picture->rgba[0][0] = picture->rgba[0][1] = picture->rgba[0][2] = grey;
            Credits_Update(c, fade, g_MenuDelta);
        }

        const u8 shaded = shadeSize > 0.05f;
        if (shaded) {
            shade = g_CreditsShade;
            shade->scaleX = shade->scaleY = hal_Rounded(Math_EaseInOut(shadeSize) * ((long double)g_MenuScaleX * 3.2f));
            shade->x = shade->y = hal_Rounded((long double)shade->scaleY * -128.0f);
        }
        BitmapList_SetVisible(g_CreditsOverlays, g_CreditsShade, shaded);
        if (dark)
            break;
        hal_Nop_406990();
        g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
        g_MenuView.overlays = BitmapList_Link(g_CreditsOverlays, -1);
        hal_BeginFrame();
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }
    Save_SetSeen(SEEN_CREDITS);
    Menu_Close();
}
RE_HOOK(0x004AFD80, Credits_Run);

Credits* __cdecl Credits_Create(void)
{
    Credits* c = gsys_malloc(sizeof(Credits), 0);
    memset(c, 0, sizeof(Credits));
    TextSet_Create(g_MenuBitmaps, SET, NUM_TEXTS, 0x1000);
    TextSet_AddToList(SET, 20);
    for (u32 i = 0; i < NUM_TEXTS; i++)
        memcpy(g_TextSets[SET]->texts[i].rgba[0], g_CreditsColour, 3);
    c->script = g_CreditsScript;
    c->next = g_CreditsScript;
    return c;
}
RE_HOOK(0x004B01E0, Credits_Create);

void __thiscall Credits_Update(Credits* c, f32 fade, f32 dt)
{
    switch (c->state) {
    case CREDITS_READ:
        c->used = Credits_ReadPage(c);
        if (c->used != 0) {
            for (u32 i = 0; i < PAGE_TEXTS; i++)
                if (!(c->used & 1u << i))
                    BitmapList_SetVisible(g_MenuBitmaps, &g_TextSets[SET]->texts[i], 0);
            c->alpha = 0.0f;
            c->state = CREDITS_FADEIN;
        } else if (c->mode == 1) {
            Credits_AllocLines(c);
            c->alpha = 0.0f;
            c->state = CREDITS_SCROLL;
            break;
        }
        // fall through
    case CREDITS_FADEIN: {
        const long double alpha = (long double)dt * 3.0f + c->alpha;
        c->alpha = alpha;
        if (alpha > 1.0f) {
            c->hold = 7.5f;
            c->alpha = 1.0f;
            c->state = CREDITS_HOLD;
        }
        break;
    }
    case CREDITS_HOLD: {
        const long double hold = (long double)c->hold - dt;
        c->hold = hold;
        if (hold < 0.0f) {
            if (c->last)
                g_CreditsDone = 1;
            else
                c->state = CREDITS_FADEOUT;
        }
        break;
    }
    case CREDITS_FADEOUT: {
        const long double alpha = (long double)c->alpha - (long double)dt * 3.0f;
        c->alpha = alpha;
        if (alpha < 0.0f) {
            c->alpha = 0.0f;
            c->state = CREDITS_READ;
        }
        break;
    }
    case CREDITS_SCROLL: {
        const long double alpha = (long double)dt * 0.333f + c->alpha;
        c->alpha = alpha;
        if (alpha > 1.0f)
            c->alpha = 1.0f;
        if (Credits_Scroll(c, dt)) {
            while (*c->next++ != '~')
                ;
            c->alpha = 0.0f;
            c->state = CREDITS_READ;
        }
        break;
    }
    }
    const u8 alpha = (s32)((long double)fade * c->alpha * 255.0f);
    for (u32 i = 0; i < PAGE_TEXTS; i++)
        if (c->used & 1u << i)
            TextSet_SetAlpha(SET, i, alpha);
}
RE_HOOK(0x004B0300, Credits_Update);

static s32 ScreenWidth(void)
{
    return (s32)((long double)g_MenuScaleX * 640.0f);
}

// From the top of a text to the bottom of its last line, not scaled.
static s32 TextHeight(const HalBitmap* text)
{
    return text->positions[text->cols * 2 - 1] + g_TextSets[SET]->size;
}

// Reads a page of the script into the texts and returns which are used; 0 when it scrolls instead (Credits.mode).
// Between the commands is text. A command is '#', a letter, and for some ':' and a digit:
//   s:n  a new text in size n              p:n  skip n half lines
//   g:n  n columns begin here              e:n  what follows is column n
//   l c r  left, centred, right            q    the last page
//   m:n  Credits.mode                      #:nnn  the end of the page, and how long it stays
// Quirk: the time is not used, all pages stay 7.5 s.
u32 __fastcall Credits_ReadPage(Credits* c)
{
    f32 sizes[16] = { hal_Rounded((long double)g_MenuScaleX * 0.75f), hal_Rounded((long double)g_MenuScaleX * 0.5f),
                      hal_Rounded((long double)g_MenuScaleX * 0.4f) };
    char text[0x80];
    s32 len = -1, layer = -1;
    s32 size = 0;
    s16 columns = -1, column = 0;
    f32 y = 0.0f, columnsY = 0.0f;
    u8 done = 0;

    TextSet_SetLayout(TEXTSET_CENTRE, ScreenWidth(), 0);
    while (!done) {
        const char ch = *c->next++;
        if (ch == 0) {
            c->next = c->script;
            c->hold = hal_Rounded((long double)g_MenuScaleY * 6.6f);
            break;
        }
        if (ch != '#') {
            if (len >= 0)               // the original writes in front of the text
                text[len] = ch;
            text[++len] = 0;
            continue;
        }
        s32 oldSize = size;
        switch (*c->next++) {
        case 's':
            size = c->next[1] - '0';
            c->next += 2;
            break;
        case '#': {
            u32 seconds = 0;
            c->next++;
            while (*c->next >= '0' && *c->next <= '9')
                seconds = seconds * 10 + (u8)(*c->next++ - '0');
            c->hold = seconds;
            done = 1;
            break;
        }
        case 'p':
            y = hal_Rounded((long double)(g_TextSets[SET]->size * (s16)(c->next[1] - '0')) * 0.5f + y);
            c->next += 2;
            continue;
        case 'g':
            columnsY = y;
            columns = c->next[1] - '0';
            c->next += 2;
            continue;
        case 'e':
            column = c->next[1] - '0';
            c->next += 2;
            y = columnsY;
            continue;
        case 'l':
            TextSet_SetLayout(1, ScreenWidth(), 0);
            column = 0;
            continue;
        case 'r':
            TextSet_SetLayout(TEXTSET_RIGHT, ScreenWidth(), 0);
            column = 0;
            continue;
        case 'c':
            TextSet_SetLayout(TEXTSET_CENTRE, ScreenWidth(), 0);
            column = 0;
            continue;
        case 'q':
            c->last = 1;
            continue;
        case 'm':
            c->mode = c->next[1] - '0';
            c->next += 2;
            if (c->mode == 1)
                return 0;
            continue;
        default:
            continue;
        }

        // the text up to here is complete
        if (layer != -1) {
            const f32 width = hal_Rounded((long double)g_MenuScaleX * 640.0f);
            f32 x = hal_Rounded((long double)g_MenuScaleX * 640.0f * -0.5f);
            if (columns == 2 && column == 1)
                x = hal_Rounded((long double)x - (long double)width * 0.2f);
            else if (columns == 2 && column == 2)
                x = hal_Rounded((long double)width * 0.2f + x);
            else if (columns == 3 && column == 1)
                x = hal_Rounded((long double)x - (long double)width * 0.33333334f);
            else if (columns == 3 && column == 3)
                x = hal_Rounded((long double)width * 0.33333334f + x);
            TextSet_SetText(SET, text, layer, x, y);
            const long double middle = TextSet_SetScale(SET, layer, sizes[oldSize]) * sizes[oldSize];
            HalBitmap* bm = &g_TextSets[SET]->texts[layer];
            const long double top = (long double)bm->y - middle;
            bm->y = top;
            y = hal_Rounded((long double)TextHeight(bm) * bm->scaleY + top + (long double)sizes[size] * 30.0f);
        }
        layer++;
        len = 0;
    }

    const u32 used = layer != 0 && layer != -1 ? (1u << (layer & 31)) - 1 : 0;
    HalBitmap* texts = g_TextSets[SET]->texts;
    f32 top = 2000.0f, bottom = 0.0f;
    for (u32 i = 0; i < PAGE_TEXTS; i++) {
        if (!(used & 1u << i))
            continue;
        if (!(top < texts[i].y))
            top = texts[i].y;
        const long double end = (long double)TextHeight(&texts[i]) * texts[i].scaleY + texts[i].y;
        if (!(bottom > end))
            bottom = hal_Rounded(end);
    }
    for (u32 i = 0; i < PAGE_TEXTS; i++)
        if (used & 1u << i)
            texts[i].y = hal_Rounded((long double)texts[i].y - ((long double)bottom - top) * 0.5f);
    return used;
}
RE_HOOK(0x004B0550, Credits_ReadPage);

// Quirk: they are never freed.
void __fastcall Credits_AllocLines(Credits* c)
{
    for (u32 i = 2; i < 16; i++)
        c->lines[i] = gsys_malloc(0x80, 0);
    c->lines[0] = gsys_malloc(0x1000, 0);
    c->lines[1] = gsys_malloc(0x1000, 0);
    c->scroll = 0.0f;
    c->speed = hal_Rounded((long double)g_MenuScaleY * 18.8f);
}
RE_HOOK(0x004B0B80, Credits_AllocLines);

static void ScaleColumn(HalBitmap* text)
{
    text->scaleX = text->scaleY = hal_Rounded((long double)g_MenuScaleY * 0.5f);
}

// Lays out the lines of the scrolling page that are on the screen and moves on. Returns 1 at its end, a '~'.
// A tab begins the right column, '#' or '!' a centred line, "qq" makes that one smaller.
u8 __thiscall Credits_Scroll(Credits* c, f32 dt)
{
    char* P32 lines[16];
    u16 len[16] = { 0 };
    f32 lineY[16];
    u8 line = 0, nextCentred = 2, numLines = 2;
    u8 inView = 0, haveTop = 0;
    f32 topY = 0.0f;
    memcpy(lines, c->lines, sizeof(lines));
    for (u32 i = 0; i < 16; i++) {
        BitmapList_SetVisible(g_MenuBitmaps, &g_TextSets[SET]->texts[i], 0);
        lines[i][0] = 0;
    }

    const long double limit = (long double)g_MenuScaleY * 300.0f * 0.5f + (long double)g_MenuScaleY * 20.0f;
    long double y = -(long double)c->scroll - limit;
    for (const char* p = c->next; *p != 0; ) {
        const char ch = *p++;
        if (ch == '~') {
            c->mode = 0;
            return 1;
        }
        if (ch == '\t') {
            line = 1;
        } else if (ch == '#' || ch == '!') {
            line = nextCentred;
            if (inView == 1)
                numLines = ++nextCentred;
            lineY[line] = hal_Rounded(y);
        } else if (ch == '\n') {
            if (inView == 1) {
                for (u32 i = 0; i < 2; i++) {
                    lines[i][len[i]++] = '\n';
                    lines[i][len[i]] = 0;
                }
            }
            line = 0;
            const TextSet* set = g_TextSets[SET];
            y += (long double)(set->font->lineSpacing + set->size) * ((long double)g_MenuScaleY * 0.5f);
            inView = !(y < -limit) && !(y > limit);
            if (inView && !haveTop) {
                topY = hal_Rounded(y);
                haveTop = 1;
            }
            if (y > limit)
                break;
        } else if (inView == 1) {
            lines[line][len[line]++] = ch;
            lines[line][len[line]] = 0;
        }
    }

    TextSet_SetLayout(TEXTSET_RIGHT, 0, 0);
    TextSet_SetText(SET, c->lines[0], 0, -7.0f, topY);
    ScaleColumn(&g_TextSets[SET]->texts[0]);
    TextSet_SetLayout(1, 0, 0);
    TextSet_SetText(SET, c->lines[1], 1, 7.0f, topY);
    ScaleColumn(&g_TextSets[SET]->texts[1]);
    TextSet_SetLayout(TEXTSET_CENTRE, ScreenWidth(), 0);
    for (u32 i = 2; i < nextCentred; i++) {
        char* text = c->lines[i];
        const u8 small = text[0] == 'q' && text[1] == 'q';
        if (small)
            text += 2;
        TextSet_SetText(SET, text, i, hal_Rounded((long double)g_MenuScaleX * 640.0f * -0.5f), lineY[i]);
        TextSet_SetScale(SET, i, hal_Rounded((long double)g_MenuScaleY * (small ? 0.5f : 0.6f)));
    }
    c->used = (1u << (numLines & 31)) - 1;
    c->scroll = hal_Rounded((long double)dt * c->speed * 1.007813f + c->scroll);
    return 0;
}
RE_HOOK(0x004B0C10, Credits_Scroll);
