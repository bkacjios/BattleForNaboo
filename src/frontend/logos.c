// The legal notices shown at the start, the run of the level with the logos, and the logos drawn over it.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/players.h"
#include "frontend/backdrop.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "main/hal_helper.h"
#include "main/lngm.h"
#include "main/model.h"
#include "main/object.h"
#include "main/speech.h"
#include "main/texpool.h"
#include "dx_glue/screen_size.h"

#ifdef RE_ENHANCEMENTS
#define LAYOUT_WIDTH(view) screen_LayoutWidth()     // of a 4:3 picture in the middle
#else
#define LAYOUT_WIDTH(view) (view)->width
#endif

#include <math.h>
#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetEnvMapCentre, (const HalVec3* v, f32 s));
RE_FUNC(0x0042C490, void, __cdecl, GameLoop_Init, (void));
RE_FUNC(0x0042C960, void, __cdecl, GameLoop_Run, (void));
RE_FUNC(0x0042DE10, void, __cdecl, GameLoop_Shutdown, (void));
RE_FUNC(0x00454D90, void, __cdecl, Sound_Init, (void));
RE_FUNC(0x004550E0, void, __fastcall, Sound_LoadSongGroup, (u16 song));
RE_FUNC(0x00455250, u32, __fastcall, Audio_LoadSong, (u32 song));
RE_FUNC(0x0047FEF0, void, __fastcall, Level_Change, (u32 level));
RE_FUNC(0x004896F0, void, __fastcall, Players_Init, (void* players));
RE_FUNC(0x004A33D0, u32, __cdecl, Anim_Zero_4A33D0, (void));
RE_FUNC(0x004DCA90, void, __fastcall, Random_SetSeed, (u32 seed));

enum { LEGAL_LINES = 12, LEGAL_HEADS = 2, LOGO_LEVEL = 20, LOGO_SONG = 0x42 };
enum { SET_TEXT = 1, SET_HEADS = 2 };
enum { LEGAL_WAIT, LEGAL_FADE_IN, LEGAL_SHOW, LEGAL_FADE_OUT };

#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_TextTableLoaded   RE_GLOBAL(0x0054303C, u8)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_ObjLists          RE_ARRAY(0x005430A8, ObjId)     // [21]
#define g_LevelCounters     RE_ARRAY(0x00542D54, s32)       // [0x80]
#define g_LevelFlags        RE_ARRAY(0x00543110, u32)       // [4]
#define g_TimersActive      RE_GLOBAL(0x005423E8, u32)
#define g_TimersExpired     RE_GLOBAL(0x00542D30, u32)
#define g_Gravity           RE_GLOBAL(0x005423F0, f32)
#define g_TextColour1       RE_ARRAY(0x0052BD6C, u8)        // [3]
#define g_SliderFillColour  RE_ARRAY(0x0052BD68, u8)        // [3]
#define g_EmptyLine         RE_ARRAY(0x00555ED4, char)
#define g_BlankLine         RE_ARRAY(0x0052F214, char)      // one space
RE_VAR(0x00530BF0, char* [12], g_LegalLines);
RE_VAR_DATA(0x00530BF0, 0x30, char* [12], g_LegalLines,
{
    "Star Wars\256 : Episode I",
    "Battle for Naboo\231",
    "\251 2001 LucasArts Entertainment Company LLC.\n",
    "\251 2001 Lucasfilm Ltd. & \231 or \256 as indicated.\n",
    "All rights reserved. Used under authorization.\n",
    "LucasArts and the LucasArts logo are\n",
    "registered trademarks of Lucasfilm Ltd.\n",
    "The Factor 5 logo is a trademark of Factor 5, LLC.",
    "Musy\002X\001 is a trademark of Factor 5, LLC.",
    "Presented in Surround",
    "using Musy\002X\001\231 Audio System",
    "N64 Expansion Pak\231 enhanced",
});
RE_VAR(0x00530C20, char* [12], g_LegalLinesLoaded);  // used when the text table is loaded
RE_VAR_DATA(0x00530C20, 0x30, char* [12], g_LegalLinesLoaded,
{
    "Star Wars\231 : Episode I",
    "Battle for Naboo\231",
    "\251 2001 LucasArts Entertainment Company LLC.\n",
    "\251 2001 Lucasfilm Ltd. & \231.\n",
    "All rights reserved. Used under authorization.\n",
    "LucasArts and the LucasArts logo are\n",
    "registered trademarks of Lucasfilm Ltd.\n",
    "The Factor 5 logo is a trademark of Factor 5, LLC.",
    "Musy\002X\001 is a trademark of Factor 5, LLC.",
    "Presented in Surround",
    "using Musy\002X\001\231 Audio System",
    "N64 Expansion Pak\231 enhanced",
});

RE_VAR(0x00555EDC, Backdrop*, g_LogoPicture);   // "sw_logo"
RE_VAR_DEF(0x00555EDC, 4, Backdrop*, g_LogoPicture);
#define g_BorderTime0       RE_GLOBAL(0x00555ED8, f32)          // the logo moves between these times
#define g_BorderTime1       RE_GLOBAL(0x00555EE0, f32)
#define g_LogoFromX         RE_GLOBAL(0x00555EE8, f32)
#define g_LogoFromY         RE_GLOBAL(0x00555EEC, f32)
#define g_LogoFromZ         RE_GLOBAL(0x00555EF0, f32)
#define g_LogoFirst         RE_GLOBAL(0x00555EF4, u8)
RE_VAR(0x00555EF8, Backdrop*, g_FactorPicture);
RE_VAR_DEF(0x00555EF8, 4, Backdrop*, g_FactorPicture);
RE_VAR(0x00555EFC, Backdrop*, g_F5Picture);
RE_VAR_DEF(0x00555EFC, 4, Backdrop*, g_F5Picture);
#define g_F5Green           RE_GLOBAL(0x00555F00, f32)          // how strong the pulsing still is
#define g_F5Time            RE_GLOBAL(0x00555F04, f32)
#define g_LogoToX           RE_GLOBAL(0x00555F08, f32)
#define g_LogoToY           RE_GLOBAL(0x00555F0C, f32)
#define g_LogoToZ           RE_GLOBAL(0x00555F10, f32)

void __cdecl Title_CopyrightPage(void);
void __fastcall Title_DrawBorder(u8 which, HalView* view);
void __cdecl Title_LoadLogoPictures(void);
void __cdecl Title_Logos(void);

static void SetColour(u32 set, u32 index)
{
    for (u32 c = 0; c < 3; c++)
        g_TextSets[set]->texts[index].rgba[0][c] = g_TextColour1[c];
}

// The legal notices: a pause, then they fade in, stay and fade out.
void __cdecl Title_CopyrightPage(void)
{
    static const s32 heights[LEGAL_LINES] = { -30, -2, 35, 52, 69, 99, 116, 133, 150, 186, 203, 343 };
    char** lines = g_TextTableLoaded ? g_LegalLinesLoaded : g_LegalLines;
    char* ownLines[LEGAL_LINES];
    char* text = NULL;

    Menu_Open(0, -1, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    if (g_TextTableLoaded) {
        text = TextTable_Find("LEGAL");
        if (text) {
            ownLines[0] = gsys_malloc(strlen(text) + 1, 0);
            strcpy(ownLines[0], text);
            u32 n;
            for (n = 1; n < LEGAL_LINES; n++) {
                ownLines[n] = strchr(ownLines[(s32)(n - 1)], '\n');
                if (!ownLines[n])
                    break;
                *ownLines[n]++ = 0;
            }
            for (; n < LEGAL_LINES; n++)
                ownLines[n] = g_BlankLine;
            for (n = 0; n < LEGAL_LINES; n++)
                for (char* p = ownLines[n]; *p; p++) {
                    if (*p == '|')
                        *p = 2;
                    if (*p == '@')
                        *p = 1;
                }
            lines = ownLines;
        }
    }

    BitmapList* list = BitmapList_Create(12);
    TextSet_Create(list, SET_TEXT, 10, 150);
    TextSet_Create(list, SET_HEADS, LEGAL_HEADS, 150);
    TextSet_AddToList(SET_TEXT, 20);
    TextSet_AddToList(SET_HEADS, 20);
    TextSet_SetLayout(2, 640, 0);
    for (u32 i = 0; i < LEGAL_HEADS; i++) {
        TextSet_SetText(SET_HEADS, lines[i], i, -320.0f, (f32)(heights[i] - 84));
        SetColour(SET_HEADS, i);
    }
    for (u32 i = 0; i < 10; i++) {
        TextSet_SetText(SET_TEXT, lines[LEGAL_HEADS + i], i, -320.0f, (f32)(heights[LEGAL_HEADS + i] - 84));
        SetColour(SET_TEXT, i);
        TextSet_SetCornerColour(SET_TEXT, i, 1, g_SliderFillColour);
    }
    // Quirk: the last line is blanked again at once
    TextSet_SetText(SET_TEXT, g_EmptyLine, 9, 0.0f, 0.0f);
    // Quirk: a model that nothing draws
    Model_LoadPackage("vrml/mempak/mempak", NULL, 0, 0x960008, 0, 0, 0);
    Model_CreateInst("mempak", NULL);

    u32 state = LEGAL_WAIT;
    f32 alpha = 0.0f, timer = 0.0f;
    for (;;) {
        const f32 delta = (f32)Frontend_GetFrameDelta();
        gsys_PollInput();
        Input_Poll();
        g_MenuView.root = NULL;
        g_Time = hal_Rounded((long double)delta + g_Time);
        if (state == LEGAL_WAIT) {
            const long double t = (long double)delta + timer;
            timer = hal_Rounded(t);
            if (t > 1.5f) {
                timer = 0.0f;
                g_Time = 0.0f;
                state = LEGAL_FADE_IN;
            }
        } else if (state == LEGAL_FADE_IN) {
            const long double t = (long double)delta * 2.0f + alpha;
            alpha = hal_Rounded(t);
            if (t > 1.0f) {
                alpha = 1.0f;
                state = LEGAL_SHOW;
            } else if (alpha == 1.0f) {
                state = LEGAL_SHOW;
            }
        } else if (state == LEGAL_SHOW) {
            const long double t = (long double)delta + timer;
            timer = hal_Rounded(t);
            if (t > 4.5f) {
                timer = 4.5f;
                state = LEGAL_FADE_OUT;
            }
        } else {
            const long double t = (long double)alpha - (long double)delta * 2.0f;
            alpha = hal_Rounded(t);
            if (t <= 0.0f)
                break;
        }
        hal_Nop_406990();
        hal_BeginFrame();
        g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
        g_MenuView.bitmaps = BitmapList_Link(list, (s32)((long double)alpha * 255.0f));
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }
    Menu_Close();
    if (text)
        gsys_free(ownLines[0]);
}
RE_HOOK(0x004BF280, Title_CopyrightPage);

// The two logos over the scene of the level: 0 the game's, which slides up, 1 the ones of Factor 5.
void __fastcall Title_DrawBorder(u8 which, HalView* view)
{
    if (which > 1 || !view)
        return;
    if (g_LogoFirst) {
        const long double x = (long double)LAYOUT_WIDTH(view) * 0.0015625f * -128.0f;
        const long double scale = (long double)g_ScreenHeight * 0.0020833334f;
        g_LogoFromX = (f32)x;
        g_LogoToZ = 0.0f;
        g_LogoFromZ = 0.0f;
        g_LogoFirst = 0;
        g_LogoFromY = hal_Rounded((long double)-(view->height >> 1) - scale * 256.0f);
        g_LogoToX = hal_Rounded(x);
        g_LogoToY = hal_Rounded(scale * -128.0f);
    }

    if (which == 0) {
        HalBitmap* bm = g_LogoPicture->bitmap;
        bm->flags |= 3;
        memset(bm->rgba[0], 255, 4);
        bm->scaleX = hal_Rounded((long double)LAYOUT_WIDTH(view) * 0.0015625f);
        bm->scaleY = hal_Rounded((long double)view->height * 0.0020833334f);
        const long double span = (long double)g_BorderTime1 - g_BorderTime0;
        const f32 spanStored = hal_Rounded(span);
        if (span != 0.0f && g_Time < g_BorderTime1) {
            const long double u = ((long double)g_Time - g_BorderTime0) / spanStored;
            const long double eased = u * u;
            bm->x = hal_Rounded(((long double)g_LogoToX - g_LogoFromX) * eased + g_LogoFromX);
            bm->y = hal_Rounded(((long double)g_LogoToY - g_LogoFromY) * eased + g_LogoFromY);
        } else {
            bm->x = g_LogoToX;
            bm->y = g_LogoToY;
        }
        bm->next = view->bitmaps;
        view->bitmaps = bm;
    } else {
        HalBitmap* factor = g_FactorPicture->bitmap;
        HalBitmap* f5 = g_F5Picture->bitmap;
        factor->flags |= 0x1003;
        f5->flags |= 0x1003;
        memset(factor->rgba[0], 255, 4);
        const long double time = (long double)g_F5Time + 0.033333335f;
        g_F5Time = hal_Rounded(time);
        const long double wave = cosl(time * 3.1415927410125732);
        const long double strength = (long double)g_F5Green - 0.006666667f;
        g_F5Green = hal_Rounded(strength);
        if (strength < 0.0f)
            g_F5Green = 0.0f;
        f5->rgba[0][0] = (u8)(s32)(g_F5Green * wave * 28.0f + 226.0f);
        f5->rgba[0][1] = 255;
        f5->rgba[0][2] = 255;
        f5->rgba[0][3] = g_F5Time < 0.1f ? 0 : 255;

        const long double sx = (long double)LAYOUT_WIDTH(view) * 0.0015625f * 1.595f;
        const f32 sy = hal_Rounded((long double)view->height * 0.0020833334f * 1.025f);
        factor->x = hal_Rounded(sx * -140.0f);
        factor->y = hal_Rounded((long double)sy * -42.0f);
        const long double width = sx * 0.55f;
        factor->scaleX = hal_Rounded(width);
        factor->scaleY = hal_Rounded((long double)sy * 0.88f);
        f5->scaleY = factor->scaleY;
        f5->x = hal_Rounded(sx * -56.0f);
        f5->y = hal_Rounded((long double)sy * -110.0f);
        f5->scaleX = hal_Rounded(width);
        factor->next = view->bitmaps;
        f5->next = factor;
        view->bitmaps = f5;
    }
    hal_FinishView();
    hal_SetBorderFlagA(0);
    hal_RenderView(view);
}
RE_HOOK(0x004BF930, Title_DrawBorder);

void __cdecl Title_LoadLogoPictures(void)
{
    g_FactorPicture = Backdrop_LoadRaw("factor", 0x80, 0x20, 1);
    g_F5Picture = Backdrop_LoadRaw("f5", 0x40, 0x20, 0);
    g_LogoPicture = Backdrop_LoadRaw("sw_logo", 0x40, 0x20, 0);
}
RE_HOOK(0x004BFCF0, Title_LoadLogoPictures);

// Plays level 20, the scene behind the logos.
void __cdecl Title_Logos(void)
{
    g_BorderTime1 = 0.0f;
    g_BorderTime0 = 0.0f;
    g_LogoFirst = 1;
    g_F5Time = 0.0f;
    g_F5Green = 1.0f;
    Level_Change(LOGO_LEVEL);
    g_LevelResGroup = gsys_RegisterResource("data");
    const HalVec3 centre = { 0.0f, 1.0f, 0.0f };
    hal_SetEnvMapCentre(&centre, 4.0f);
    Node_InitPool();
    Obj_InitPool();
    TexPool_Init();
    Model_InitSystem(0xffff, 0xffff);
    TextSet_ResetAll();
    Backdrop_ClearHeights();
    Players_Init(&g_Players);
    Sound_Init();
    Speech_Init(0, 0x7f);
    Anim_Zero_4A33D0();
    for (u32 i = 0; i < 21; i++)
        g_ObjLists[i] = List_Create(NULL);
    memset(g_LevelCounters, 0, 0x80 * sizeof(s32));
    for (u32 i = 0; i < 4; i++)
        g_LevelFlags[i] = 0;
    g_Gravity = 30.0f;
    g_TimersActive = 0;
    g_TimersExpired = 0;
    Model_LoadPackage("dbg/dbg", NULL, 0, 0, 0, 0, 0);
    Random_SetSeed(1);
    GameLoop_Init();
    Sound_LoadSongGroup(LOGO_SONG);
    Audio_LoadSong(LOGO_SONG);
    GameLoop_Run();
    Nop_439B60();
    GameLoop_Shutdown();
    Speech_Shutdown();
    gsys_UnregisterResource(g_LevelResGroup);
}
RE_HOOK(0x004BFD60, Title_Logos);
