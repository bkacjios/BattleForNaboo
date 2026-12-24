// The page of the records: the ten best players on two sheets, with their medals. After the last level it is shown
// by itself and turns to the second sheet after a while.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/fonts.h"
#include "frontend/medal.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "frontend/save.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "musyx/lib.h"

#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));

// A player of the list, ready to print.
typedef struct RecordRow {
    const char* number;             /* +0x00 */
    char name[4];                   /* +0x04 */
    const char* level;              /* +0x08 the last one played */
    const char* rank;               /* +0x0c */
    char medals[3][3];              /* +0x10 how many of each kind */
    char platinum[3];               /* +0x19 one space when there are none */
} RecordRow;                        /* 0x1c */
RE_CHECK_LAYOUT32(sizeof(RecordRow) == 0x1c, "RecordRow");

enum { NUM_RECORDS = 10, PER_SHEET = 5, NUM_ICONS = 4, MAX_ICONS = PER_SHEET * NUM_ICONS };
enum { RECORDS_SLIDE_IN, RECORDS_SHOW, RECORDS_TURN, RECORDS_PICTURES, RECORDS_TEXTS };
// What is asked below the sheet.
enum { BOTTOM_MENU, BOTTOM_APPEAR, BOTTOM_ASK, BOTTOM_NONE };
enum {
    LINE_NAMES, LINE_LEVELS, LINE_RANKS, LINE_NUMBERS, LINE_MEDALS_0, LINE_MEDALS_1, LINE_MEDALS_2, LINE_PLATINUM,
    LINE_TITLE, LINE_ERASE, LINE_BACK, LINE_QUESTION, LINE_YES, LINE_NO, LINE_HINT
};
enum { PIC_ICONS = 6, PIC_HINT = 7 };
enum { MENU_START = 0x1000, KEY_UP = 0x800, KEY_DOWN = 0x400, KEY_LEFT = 0x200, KEY_RIGHT = 0x100 };

enum { LOOP_CUTSCENES = 0x10000, LOOP_UNK20000 = 0x20000 };  // of g_LoopFlags: the game is over

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
RE_VAR_DATA(0x0052ECA8, 0xa8, Picture [7], g_RecordPictures,
{
    { 27, 0, "backdrop/bgD", 32, 64, 0x0, NULL, 0, 0 },
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 7, 0, "backdrop/fs05", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/fs06", 0, 0, 0x0, NULL, 0, 0 },
    { 4, 0, "backdrop/msMedals", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonB", 0, 0, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_RecordRects       RE_ARRAY(0x0052ED50, MenuRect)      // [8]
#define g_RecordAnims       RE_ARRAY(0x0052EDD0, MenuAnim)      // [8]
#define g_RecordLines       RE_ARRAY(0x0052EEB0, MenuLine)      // [15]
#define g_BlankLine         RE_ARRAY(0x0052F214, char)          // one space
RE_VAR(0x00555D10, u16*, g_IconTiles);   // [MAX_ICONS]
RE_VAR_DEF(0x00555D10, 4, u16*, g_IconTiles);
#define g_SheetShown        RE_GLOBAL(0x00555D14, u32)          // the first row of the sheet on screen
RE_VAR(0x00555D18, RecordRow*, g_RecordRows);   // one for each record
RE_VAR_DEF(0x00555D18, 4, RecordRow*, g_RecordRows);
#define g_RecordsResult     RE_GLOBAL(0x00555D1C, u8)
#define g_SheetTime         RE_GLOBAL(0x00555D20, f32)          // until the sheet turns by itself
#define g_Turn              RE_GLOBAL(0x00555D24, f32)          // of the sheet: fades out to 0.5, in to 1
#define g_EraseAnswer       RE_GLOBAL(0x00555D28, u32)          // 0 yes
#define g_Unused555D2C      RE_GLOBAL(0x00555D2C, u8)
RE_VAR(0x00555D30, s16*, g_IconPositions);   // x, y of each icon
RE_VAR_DEF(0x00555D30, 4, s16*, g_IconPositions);
#define g_BottomItem        RE_GLOBAL(0x00555D34, u32)          // 0 erase, 1 back
#define g_Sheet             RE_GLOBAL(0x00555D38, u32)          // its first row: 0 or 5

u8 __fastcall Records_Run(u8 afterGame);
void __fastcall Records_UpdateShow(u8 afterGame, u32* state, u32* bottom);
void __fastcall Records_Leave(u32* state, u32* bottom);
void __fastcall Records_UpdateMenu(u32* state, u32* bottom);
void __fastcall Records_UpdateAppear(u32* bottom);
void __fastcall Records_UpdateAsk(u32* state, u32* bottom);
void __stdcall Records_FadeTitle(f32 alpha);
void __stdcall Records_FadeSheet(f32 amount);
void __cdecl Records_BuildRows(void);
void __fastcall Records_ShowSheet(u32 first);
void __cdecl Records_InitTexts(void);
void __cdecl Records_InitPictures(void);

static u8 Byte(long double value)
{
    return (u8)(s32)value;
}

// The lines are moved down while the page stands by itself after the last level.
static void MoveLines(f32 by)
{
    g_RecordRects[0].y = hal_Rounded((long double)g_RecordRects[0].y + by);
    g_RecordRects[6].y = hal_Rounded((long double)g_RecordRects[6].y + by);
    for (u32 i = 0; i < 8; i++)
        g_RecordLines[i].y = hal_Rounded((long double)g_RecordLines[i].y + by);
}

// Starts turning the sheet from where it is.
static void StartTurn(void)
{
    if (g_Turn == 0.0f)
        g_Turn = g_MenuDelta;
    else if (g_Turn > 0.5f)
        g_Turn = hal_Rounded(1.0f - (long double)g_Turn);
}

u8 __fastcall Records_Run(u8 afterGame)
{
    g_RecordRows = NULL;
    if (g_LoopFlags & LOOP_CUTSCENES)
        MoveLines(30.0f);
    Menu_Open(1, 0x33, 8, 15, 8, 8, g_RecordPictures, g_RecordLines, g_RecordRects, g_RecordAnims);
    Records_BuildRows();
    Records_InitPictures();
    Records_InitTexts();
    Menu_AnimateIn();

    u32 state = RECORDS_SLIDE_IN;
    u32 bottom = BOTTOM_NONE;
    g_BottomItem = 1;
    g_Sheet = 0;
    g_SheetShown = 0;
    g_SheetTime = 12.0f;
    g_Unused555D2C = 0;
    g_Turn = 0.0f;
    u8 done = 0;
    f32 alpha = 0.0f;

    for (;;) {
        g_MenuDelta = (f32)Frontend_GetFrameDelta();
        gsys_PollInput();
        Input_Poll();

        u8 turn = 0;
        switch (state) {
        case RECORDS_SLIDE_IN:
            if (Menu_Animate(0, &g_MenuPictures[1].x, g_MenuScaleX)) {
                if (g_MenuForward)
                    state = RECORDS_PICTURES;
                else
                    done = 1;
            }
            break;
        case RECORDS_SHOW:
            Records_UpdateShow(afterGame, &state, &bottom);
            break;
        case RECORDS_PICTURES:
            Menu_Animate(3, &g_MenuPictures[4].x, g_MenuScaleX);
            Menu_Animate(4, &g_MenuPictures[5].x, g_MenuScaleX);
            Menu_Animate(1, &g_MenuPictures[2].x, g_MenuScaleX);
            if (Menu_Animate(2, &g_MenuPictures[3].x, g_MenuScaleX)) {
                g_Turn = 0.5f;
                state = RECORDS_TEXTS;
                turn = 1;
            }
            break;
        case RECORDS_TEXTS:
            if (Menu_Animate(6, &alpha, 1.0f)) {
                if (g_MenuForward) {
                    state = RECORDS_SHOW;
                    const f32 last = alpha;
                    bottom = BOTTOM_MENU;
                    Records_FadeTitle(last);
                    break;
                }
                state = RECORDS_SLIDE_IN;
            }
            Records_FadeTitle(alpha);
            break;
        }

        if (turn || g_Turn > 0.0f) {
            const long double t = (long double)g_MenuDelta + g_Turn;
            g_Turn = hal_Rounded(t);
            if (t > 0.5f) {
                if (state == RECORDS_TEXTS) {
                    if (g_MenuForward) {
                        if (g_Turn > 1.0f)
                            g_Turn = 0.0f;
                    } else {
                        g_Turn = 0.5f;
                    }
                } else {
                    if (g_SheetShown != g_Sheet) {
                        g_SheetShown = g_Sheet;
                        Records_ShowSheet(g_Sheet);
                    }
                    if (g_Turn > 1.0f) {
                        g_Turn = 0.0f;
                        state = RECORDS_SHOW;
                    }
                }
            }
        }

        switch (bottom) {
        case BOTTOM_MENU:
            if (!(g_LoopFlags & LOOP_CUTSCENES))
                Records_UpdateMenu(&state, &bottom);
            break;
        case BOTTOM_APPEAR:
            Records_UpdateAppear(&bottom);
            break;
        case BOTTOM_ASK:
            Records_UpdateAsk(&state, &bottom);
            break;
        }
        if (done)
            break;

        hal_Nop_406990();
        g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
        g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
        g_MenuView.root = NULL;
        if (state != RECORDS_SLIDE_IN && state != RECORDS_PICTURES) {
            const long double half = g_Turn > 0.5f ? 1.0f - (long double)g_Turn : (long double)g_Turn;
            Records_FadeSheet(hal_Rounded(1.0f - (half + half)));
        }
        hal_BeginFrame();
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }

    // Quirk: the page is left without Menu_Close
    hal_BackendEndScene();
    gsys_free(g_IconTiles);
    gsys_free(g_IconPositions);
    gsys_free(g_RecordRows);
    if (g_LoopFlags & LOOP_CUTSCENES)
        MoveLines(-30.0f);
    return g_RecordsResult;
}
RE_HOOK(0x004B6650, Records_Run);

// A sheet is on screen: left and right turn it, and so does time. After the game any button ends the page.
void __fastcall Records_UpdateShow(u8 afterGame, u32* state, u32* bottom)
{
    const long double left = (long double)g_SheetTime - g_MenuDelta;
    g_SheetTime = (f32)left;
    g_SheetShown = g_Sheet;
    if (left < 0.0f) {
        if ((g_LoopFlags & LOOP_CUTSCENES) && g_Sheet == PER_SHEET) {
            Records_Leave(state, bottom);
            if (afterGame) {
                sndVolume(0, 1500, 0xfd);
                sndVolume(0, 1500, 0xfe);
            }
            g_RecordsResult = 0;
            return;
        }
    } else if (g_LoopFlags & LOOP_CUTSCENES) {
        if (Input_Buttons(0) & (0x800000 | 0x400000 | MENU_CONFIRM | MENU_CANCEL | MENU_START | KEY_LEFT | KEY_RIGHT)) {
            g_LoopFlags |= LOOP_UNK20000;
            Records_Leave(state, bottom);
            g_RecordsResult = 0;
        }
        return;
    } else {
        const u32 keys[2] = { 0x800000 | KEY_LEFT, 0x400000 | KEY_RIGHT };
        u32 i;
        for (i = 0; i < 2; i++)
            if ((Input_Buttons(0) & keys[i]) && *bottom != BOTTOM_ASK)
                break;
#ifdef RE_ENHANCEMENTS
        if (i == 2 && *bottom == BOTTOM_MENU && pointer_Clicked() && pointer_In(-210.0f, -115.0f, 210.0f, 95.0f)) {
            pointer_Press(0);
            i = 1;                          // a click on the sheet turns it
        }
#endif
        if (i == 2)
            return;
        Menu_SoundMove();
    }
    g_Turn = g_MenuDelta;
    g_Sheet = g_Sheet ? 0 : PER_SHEET;
    g_SheetTime = 8.0f;
    *state = RECORDS_TURN;
}
RE_HOOK(0x004B6B90, Records_UpdateShow);

void __fastcall Records_Leave(u32* state, u32* bottom)
{
    Menu_AnimateOut();
    StartTurn();
    g_SheetTime = 8.0f;
    *state = RECORDS_TEXTS;
    *bottom = BOTTOM_NONE;
}
RE_HOOK(0x004B6D60, Records_Leave);

// "Erase" and "back" below the sheet.
void __fastcall Records_UpdateMenu(u32* state, u32* bottom)
{
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_BottomItem;
    if (pointer_Choose(pointer_Text(LINE_ERASE, 2), &pointed)) {
        Menu_SoundMove();
        g_BottomItem = pointed;
        g_RecordAnims[7].time = 0.0f;
    }
#endif
    if (Input_Buttons(0) & (0x200000 | KEY_UP)) {
        Menu_SoundMove();
        g_BottomItem = (g_BottomItem - 1) & 1;
        g_RecordAnims[7].time = 0.0f;
    } else if (Input_Buttons(0) & (0x100000 | KEY_DOWN)) {
        Menu_SoundMove();
        g_BottomItem = (g_BottomItem - 1) & 1;
        g_RecordAnims[7].time = 0.0f;
    } else if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        Records_Leave(state, bottom);
        return;
    }

    f32 glow;
    Menu_Animate(7, &glow, 1.0f);
    const u32 item = g_BottomItem;
    f32 eraseScale = 1.0f, backScale = 1.0f;
    u8 eraseGlow = 0, backGlow = 0;
    if (item == 1) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundCancel();
            Records_Leave(state, bottom);
        }
        backScale = 1.2f;
        backGlow = Byte(glow);
    } else if (item == 0) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundConfirm();
            Menu_AnimateIn();
            Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), 1.0f, -1);
            Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), 1.0f, -1);
            g_Texts[LINE_YES]->alpha = 0;
            g_Texts[LINE_NO]->alpha = 0;
            g_EraseAnswer = 1;
            *bottom = BOTTOM_APPEAR;
        }
        eraseScale = 1.2f;
        eraseGlow = Byte(glow);
    }
    Text_PrintLine(LINE_ERASE, Text_Get(0xe0, 0), eraseScale, -1);
    Text_PrintLine(LINE_BACK, Text_Get(0x125, 0), backScale, -1);
    TEXT_GLOW(LINE_ERASE) = eraseGlow;
    TEXT_GLOW(LINE_BACK) = backGlow;
    HudSprite* text = g_Texts[LINE_ERASE + item];
    // Quirk: unlike yes and no below, not scaled to the screen
    text->y = hal_Rounded((long double)((s32)g_HudFont->table->unk_800[8] - 6)
#ifdef RE_FIXES
                              * g_RecordLines[LINE_ERASE + item].scaleY * 0.100000024f * g_MenuScaleY
#else
                              * g_RecordLines[LINE_ERASE + item].scaleY * 0.100000024f
#endif
                          + text->y);
}
RE_HOOK(0x004B6DF0, Records_UpdateMenu);

// The question whether to erase the records takes the place of the two words.
void __fastcall Records_UpdateAppear(u32* bottom)
{
    f32 alpha;
    if (Menu_Animate(5, &alpha, 1.0f)) {
        if (g_MenuForward) {
            Menu_AnimateOut();
            Text_PrintLine(LINE_ERASE, Text_Get(0xe0, 0), 1.0f, -1);
            Text_PrintLine(LINE_BACK, Text_Get(0x125, 0), 1.0f, -1);
            g_BottomItem = 1;
            *bottom = BOTTOM_ASK;
        } else {
            Menu_AnimateIn();
            g_RecordAnims[7].time = 0.0f;
            *bottom = BOTTOM_MENU;
        }
    }
    const u8 a = Byte(alpha);
    g_Texts[LINE_QUESTION]->alpha = a;
    g_Texts[LINE_YES]->alpha = a;
    g_Texts[LINE_NO]->alpha = a;
    g_Texts[LINE_ERASE]->alpha = 255 - a;
    g_Texts[LINE_BACK]->alpha = 255 - a;
}
RE_HOOK(0x004B70C0, Records_UpdateAppear);

// Yes or no to erasing.
void __fastcall Records_UpdateAsk(u32* state, u32* bottom)
{
    if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        *bottom = BOTTOM_APPEAR;
        return;
    }
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_EraseAnswer;
    if (pointer_Choose(pointer_Text(LINE_YES, 2), &pointed)) {
        Menu_SoundMove();
        g_EraseAnswer = pointed;
    }
#endif
    if (Input_Buttons(0) & (0x800000 | KEY_LEFT)) {
        Menu_SoundMove();
        g_EraseAnswer = (g_EraseAnswer - 1) & 1;
    } else if (Input_Buttons(0) & (0x400000 | KEY_RIGHT)) {
        Menu_SoundMove();
        g_EraseAnswer = (g_EraseAnswer - 1) & 1;
    }

    f32 glow;
    Menu_Animate(7, &glow, 1.0f);
    const u32 answer = g_EraseAnswer;
    f32 yesScale = 1.0f, noScale = 1.0f;
    u8 yesGlow = 0, noGlow = 0;
    if (answer == 1) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundCancel();
            TEXT_GLOW(LINE_ERASE) = 0;
            g_RecordAnims[7].time = 0.0f;
            glow = 255.0f;
            *bottom = BOTTOM_APPEAR;
        }
        noScale = 1.2f;
        noGlow = Byte(glow);
    } else if (answer == 0) {
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
            Menu_SoundConfirm();
            Ranking_Reset(0);
            Records_BuildRows();
            g_Sheet = 0;
            g_SheetShown = PER_SHEET;
            g_SheetTime = 8.0f;
            *state = RECORDS_TURN;
            StartTurn();
            TEXT_GLOW(LINE_ERASE) = 0;
            g_RecordAnims[7].time = 0.0f;
            glow = 255.0f;
            *bottom = BOTTOM_APPEAR;
        }
        yesScale = 1.2f;
        yesGlow = Byte(glow);
    }
    Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), yesScale, -1);
    Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), noScale, -1);
    TEXT_GLOW(LINE_YES) = yesGlow;
    TEXT_GLOW(LINE_NO) = noGlow;
    HudSprite* text = g_Texts[LINE_YES + answer];
    text->y = hal_Rounded((long double)((s32)g_HudFont->table->unk_800[8] - 6)
                              * g_RecordLines[LINE_YES + answer].scaleY * 0.100000024f * g_MenuScaleY
                          + text->y);
}
RE_HOOK(0x004B71E0, Records_UpdateAsk);

void __stdcall Records_FadeTitle(f32 alpha)
{
    const u8 a = Byte(alpha);
    g_Texts[LINE_HINT]->alpha = a;
    g_Texts[LINE_ERASE]->alpha = a;
    g_Texts[LINE_BACK]->alpha = a;
    g_MenuPictures[PIC_HINT].rgba[0][3] = a;
}
RE_HOOK(0x004B74F0, Records_FadeTitle);

// The texts and icons of the sheet, 0 gone to 1 there.
void __stdcall Records_FadeSheet(f32 amount)
{
    const s32 v = (s32)((long double)amount * 255.0f);
    const u8 a = v >= 255 ? 255 : v < 0 ? 0 : (u8)v;
    for (u32 line = LINE_NAMES; line <= LINE_PLATINUM; line++)
        g_Texts[line]->alpha = a;
    g_MenuPictures[PIC_ICONS].rgba[0][3] = a;
}
RE_HOOK(0x004B7540, Records_FadeSheet);

void __cdecl Records_BuildRows(void)
{
    if (!g_RecordRows)
        g_RecordRows = gsys_malloc(NUM_RECORDS * sizeof(RecordRow), 0);
    const Ranking* entry = Save_GetRanking();
    for (u32 i = 0; i < NUM_RECORDS; i++, entry++) {
        Name_Unpack(entry->name, g_RecordRows[i].name);
        const u32 bits = (u32)entry->score;
        const u8 counts[4] = { bits & 31, (bits >> 5) & 31, (bits >> 10) & 31, (bits >> 15) & 31 };
        for (u32 kind = 0; kind < 3; kind++)
            crt_sprintf(g_RecordRows[i].medals[kind], "%d", counts[kind]);
        crt_sprintf(g_RecordRows[i].platinum, counts[3] ? "%d" : g_BlankLine, counts[3]);
        const s32 level = entry->level - (entry->level > 12 ? 2 : 1);
        g_RecordRows[i].number = Text_Get(0x142 + i, 0);
        g_RecordRows[i].rank = Text_Get(Medals_RankFromCounts(counts) + 0xfe, 0);
        g_RecordRows[i].level = Text_Get(level, 0);
    }
}
RE_HOOK(0x004B75B0, Records_BuildRows);

// Prints one column of five rows.
static void PrintColumn(u32 line, const char* const column[PER_SHEET], s32 appendTo)
{
    char text[0x200];
    crt_sprintf(text, "%s\n%s\n%s\n%s\n%s", column[0], column[1], column[2], column[3], column[4]);
    Text_PrintLine(line, text, 1.0f, appendTo);
}

#define COLUMN(member) \
    (const char* const[PER_SHEET]){ rows[0].member, rows[1].member, rows[2].member, rows[3].member, rows[4].member }

// Writes the five rows from `first` on, and places an icon for each kind of medal.
void __fastcall Records_ShowSheet(u32 first)
{
    const RecordRow* rows = &g_RecordRows[first];
    PrintColumn(LINE_NAMES, COLUMN(name), -1);
    PrintColumn(LINE_LEVELS, COLUMN(level), 0);
    PrintColumn(LINE_RANKS, COLUMN(rank), 0);
    PrintColumn(LINE_NUMBERS, COLUMN(number), -1);
    PrintColumn(LINE_MEDALS_0, COLUMN(medals[0]), -1);
    PrintColumn(LINE_MEDALS_1, COLUMN(medals[1]), LINE_MEDALS_0);
    PrintColumn(LINE_MEDALS_2, COLUMN(medals[2]), LINE_MEDALS_0);
    if ((rows[2].platinum[0] | rows[4].platinum[0] | rows[1].platinum[0] | rows[3].platinum[0] | rows[0].platinum[0])
        != ' ')
        PrintColumn(LINE_PLATINUM, COLUMN(platinum), LINE_MEDALS_0);
    else
        g_Texts[LINE_PLATINUM]->count = 0;

    u32 tile = 0, count = 0;
    for (u32 row = first; row < first + PER_SHEET; row++)
        for (u32 kind = 0; kind < NUM_ICONS; kind++, tile++) {
            if (kind == 3 && g_RecordRows[row].platinum[0] == ' ')
                continue;
            g_IconTiles[(u16)count] = g_PictureTiles[(u16)(g_RecordPictures[4].firstTile + kind)];
            g_IconPositions[(u16)count * 2] = (s16)((tile & 3) * 48);
            g_IconPositions[(u16)count * 2 + 1] = (s16)((u16)((u16)tile >> 2) * 76);
            count++;
        }
    g_MenuPictures[PIC_ICONS].cols = (u16)count;
}
RE_HOOK(0x004B7780, Records_ShowSheet);

#undef COLUMN

void __cdecl Records_InitTexts(void)
{
    Text_PrintLine(LINE_TITLE, Text_Get(0x11f, 0), 1.0f, -1);
    Records_ShowSheet(0);
    Text_PrintLine(LINE_ERASE, Text_Get(0xe0, 0), 1.0f, -1);
    g_Texts[LINE_ERASE]->alpha = 0;
    Text_PrintLine(LINE_BACK, Text_Get(0x125, 0), 1.0f, -1);
    g_Texts[LINE_BACK]->alpha = 0;
    Text_PrintLine(LINE_QUESTION, Text_Get(0x13a, 0), 1.0f, -1);
    Text_PrintLine(LINE_YES, Text_Get(0x13c, 0), 1.0f, -1);
    Text_PrintLine(LINE_NO, Text_Get(0x13d, 0), 1.0f, -1);
    g_Texts[LINE_QUESTION]->alpha = 0;
    g_Texts[LINE_YES]->alpha = 0;
    g_Texts[LINE_NO]->alpha = 0;
    if (g_LoopFlags & LOOP_CUTSCENES)
        for (u32 line = LINE_ERASE; line <= LINE_HINT; line++)
            g_Texts[line]->count = 0;
}
RE_HOOK(0x004B7BE0, Records_InitTexts);

void __cdecl Records_InitPictures(void)
{
    Menu_PlacePicture(0, 0, 0, 0, 9, 3, 0x2400000, NULL);
    hal_SetBorderColor(0x39, 0x31, 0x31);
    Menu_PlacePicture(1, 1, 1, 255, 1, 1, 0x2400003, NULL);
    memcpy(g_MenuPictures[1].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    Menu_PlacePicture(2, 2, 2, 40, 1, 7, 0x2400000, NULL);
    Menu_PlacePicture(3, 2, 3, 40, 1, 7, 0x2402000, NULL);
    Menu_PlacePicture(4, 3, 4, 40, 4, 1, 0x2402000, NULL);
    Menu_PlacePicture(5, 3, 5, 40, 4, 1, 0x2404000, NULL);
    g_IconPositions = gsys_malloc(MAX_ICONS * 2 * sizeof(s16), 0);
    g_IconTiles = gsys_malloc(MAX_ICONS * sizeof(u16), 0);
    Menu_PlacePicture(PIC_ICONS, 4, 6, 10, 1, 1, 0x2401013, g_IconPositions);
    g_MenuPictures[PIC_ICONS].tiles = g_IconTiles;
    memcpy(g_MenuPictures[PIC_ICONS].rgba[0], (const u8[4]){ 255, 255, 255, 0 }, 4);
}
RE_HOOK(0x004B7DA0, Records_InitPictures);
