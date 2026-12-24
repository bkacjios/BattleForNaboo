// After a level: the bonus found, the results, the medal turning in the light, and what to do next.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/credits.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "main/gameloop.h"
#include "main/hal_helper.h"
#include "main/speech.h"

#include <math.h>
#include <string.h>

typedef struct MedalRequirements {
    u32 time;                       /* +0x00 seconds */
    u16 kills;                      /* +0x04 */
    u8  accuracy;                   /* +0x06 percent */
    u8  saves;                      /* +0x07 */
    u8  bonus;                      /* +0x08 */
    u8  lives;                      /* +0x09 */
} MedalRequirements;

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetEnvMapCentre, (const HalVec3* v, f32 s));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x004B6650, void, __fastcall, Records_Run, (u8 a));
RE_FUNC(0x004BDCE0, u8, __fastcall, SelectLevel_Run, (u8 level));       // 0: back
RE_FUNC(0x004C5D50, void, __fastcall, Save_Store, (u8 slot));
RE_FUNC(0x004C6330, void, __fastcall, Ranking_Enter, (u8 level));
RE_FUNC(0x004C7350, void, __cdecl, Medal_LoadRequirements, (void));
RE_FUNC(0x004C7380, const MedalRequirements*, __fastcall, Medal_GetRequirements, (u8 level, u8 medal));
RE_FUNC(0x004C7410, u8, __fastcall, Medal_CheckRequirements, (const MedalRequirements* needed, const LevelStats* stats));
RE_FUNC(0x004C74A0, u8, __fastcall, Medal_GetPercentDestroyed, (const LevelStats* stats));  // the accuracy
RE_FUNC(0x004C74E0, u8, __fastcall, Medal_GetEarned, (u8 level, const LevelStats* stats));
RE_FUNC(0x004C7530, u8, __fastcall, Medal_GetRank, (const u8* medals));
RE_FUNC(0x004C7650, u8, __fastcall, Medals_AtLeast, (u8 medal, u8 upTo, const u8* medals));

typedef enum ResultsState { RESULTS_BONUS, RESULTS_FADE, RESULTS_CHOOSE } ResultsState;

enum {                              // the lines
    LINE_TITLE, LINE_MEDAL, LINE_RANK_LABEL, LINE_RANK, LINE_LABELS, LINE_VALUES, LINE_NEEDED_LABEL, LINE_NEEDED, LINE_BONUS,
    LINE_CONTINUE, LINE_NEXT, LINE_BACK, NUM_LINES
};
enum { ANIM_PAGE, ANIM_CHOICE, ANIM_GLOW };
enum {
    TEXT_BONUS = 0x8a, TEXT_FAILURES = 0x95, TEXT_RANKS = 0x10b, TEXT_CONTINUE = 0x118, TEXT_REPLAY, TEXT_BACK, TEXT_NEXT,
    TEXT_YES = 0x13c, TEXT_NO, TEXT_NEEDED = 0x151, TEXT_LABELS = 0x154, TEXT_NO_MEDAL = 0x157, TEXT_MEDALS, TEXT_YOUR_RANK = 0x15d,
    TEXT_FAILED, TEXT_COMPLETE, TEXT_GAME_OVER
};
enum { MEDAL_NONE, MEDAL_BRONZE, MEDAL_SILVER, MEDAL_GOLD, MEDAL_PLATINUM };

typedef struct MedalLight { HalVec3 key, fill; } MedalLight;
typedef struct LevelFailures {
    u8 numTexts;
    u8 gameOver;                    // the one that ends the game
} LevelFailures;

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_TechItems         RE_GLOBAL(0x00543082, u16)
#define g_Medals            RE_ARRAY(0x00543088, u8)            // by level
#define g_LastLevel         RE_GLOBAL(0x0054309C, u8)           // the last one that is open
#define g_SelectedLevel     RE_GLOBAL(0x005430A5, u8)
#define g_SaveSlot          RE_GLOBAL(0x005430A6, u8)
#define g_Stats             RE_GLOBAL(0x00543808, LevelStats)
#define g_LevelQuit         RE_GLOBAL(0x0054381F, u8)           // no results
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_HudFont g_Fonts[1]
RE_VAR_DATA(0x0052DEE0, 0x30, Picture [2], g_ResultsPictures,
{
    { 112, 0, "backdrop/bgM", 32, 64, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_ResultsRects      RE_ARRAY(0x0052DF10, MenuRect)      // [1]
#define g_ResultsAnims      RE_ARRAY(0x0052DF20, MenuAnim)      // [3]
#define g_ResultsLines      RE_ARRAY(0x0052DF78, MenuLine)      // [NUM_LINES]
#define g_FailedPos         RE_ARRAY(0x0052E158, f32)           // x, y of the 4 texts after a failure
#define g_MedalLights       RE_ARRAY(0x0052E160, MedalLight)    // [5] Quirk: for no medal the end of g_FailedPos and 2 more floats
#define g_LevelFailures     RE_ARRAY(0x0052E1D8, LevelFailures) // from level 1 on
#define g_MedalWobble       RE_GLOBAL(0x0052E200, const HalVec3)
#define g_MedalEnvSize      RE_GLOBAL(0x0052E210, const HalVec3)
#define g_Again             RE_GLOBAL(0x00555C60, u8)           // the first item was taken: play g_SelectedLevel
RE_VAR(0x00555C64, ModelInst*, g_Platinum3);
RE_VAR_DEF(0x00555C64, 4, ModelInst*, g_Platinum3);
RE_VAR(0x00555C68, ModelInst*, g_Platinum2);
RE_VAR_DEF(0x00555C68, 4, ModelInst*, g_Platinum2);
RE_VAR(0x00555C6C, ModelInst*, g_Platinum1);
RE_VAR_DEF(0x00555C6C, 4, ModelInst*, g_Platinum1);
RE_VAR(0x00555C70, ModelInst*, g_MedalShadow);
RE_VAR_DEF(0x00555C70, 4, ModelInst*, g_MedalShadow);
#define g_GameOver          RE_GLOBAL(0x00555C74, u8)
#define g_ShowBonus         RE_GLOBAL(0x00555C75, u8)
#define g_ShownMedal        RE_GLOBAL(0x00555C78, u32)
#define g_WobbleTime        RE_GLOBAL(0x00555C7C, f32)
RE_VAR(0x00555C80, ModelInst*, g_MedalPlate2);
RE_VAR_DEF(0x00555C80, 4, ModelInst*, g_MedalPlate2);
#define g_LevelComplete     RE_GLOBAL(0x00555C84, u8)
RE_VAR(0x00555C88, HalLight*, g_ResultsLights);   // [6]: 3 for the medal, 3 for what is around it
RE_VAR_DEF(0x00555C88, 4, HalLight*, g_ResultsLights);
RE_VAR(0x00555C8C, ModelInst*, g_MedalPlate);
RE_VAR_DEF(0x00555C8C, 4, ModelInst*, g_MedalPlate);
RE_VAR(0x00555C90, ModelInst*, g_Platinum2p);   // never drawn
RE_VAR_DEF(0x00555C90, 4, ModelInst*, g_Platinum2p);
#define g_LightLevel        RE_GLOBAL(0x00555C94, f32)
RE_VAR(0x00555C98, ModelInst*, g_MedalEdge);
RE_VAR_DEF(0x00555C98, 4, ModelInst*, g_MedalEdge);
RE_VAR(0x00555C9C, ModelInst*, g_MedalSparkle);
RE_VAR_DEF(0x00555C9C, 4, ModelInst*, g_MedalSparkle);
#define g_HasBack           RE_GLOBAL(0x00555CA0, u8)           // there is a second item
#define g_ResultsItem       RE_GLOBAL(0x00555CA4, u32)

void __fastcall Results_UpdateBonus(ResultsState* state);
void __fastcall Results_Fade(ResultsState* state, u8* done);
void __fastcall Results_UpdateChoice(ResultsState* state);
void __fastcall Results_DrawChoice(ResultsState* state);
char* __cdecl Results_GetNextText(void);
void __cdecl Results_InitTexts(void);
void __cdecl Results_InitPicture(void);
void __cdecl Results_LoadMedals(void);
void __fastcall Results_SetLights(ModelInst* inst, u32 first);
void __cdecl Results_UpdateLights(void);
void __cdecl Results_SetCamera(void);
void __fastcall Results_MoveMedals(u8 place);

static void LinkInFront(ModelInst* inst)
{
    inst->nodes[0].node.next = g_MenuView.root;
    g_MenuView.root = &inst->nodes[0].node;
}

static void OpenLevels(void)
{
    if (g_LevelComplete) {
        if (g_Stats.bonus != 0 && g_StartLevel != LEVEL_BONUS1)
            g_TechItems |= 1 << (g_Stats.bonus - 1);
        if (g_StartLevel < LEVEL_LAST) {
            if (g_StartLevel == g_LastLevel)
                g_LastLevel++;
            else if (g_StartLevel == LEVEL_CAMP_4_PART2 && g_LastLevel == LEVEL_CAMP_4)
                g_LastLevel = LEVEL_QUEENS_GAMBIT;
        }
    }
    if (Medals_AtLeast(MEDAL_BRONZE, 16, g_Medals)) {
        g_LastLevel = LEVEL_BONUS1;
        if (Medals_AtLeast(MEDAL_SILVER, 17, g_Medals)) {
            g_LastLevel = LEVEL_BONUS2;
            if (Medals_AtLeast(MEDAL_GOLD, 18, g_Medals))
                g_LastLevel = LEVEL_BONUS3;
        }
    }
}

static void Results_Draw(void)
{
    hal_Nop_406990();
    g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
    g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
    g_MenuView.root = NULL;
    Results_SetCamera();
    Results_MoveMedals(1);
    Results_UpdateLights();
    if (g_LevelComplete && g_ShownMedal == MEDAL_PLATINUM) {
        LinkInFront(g_Platinum1);
        LinkInFront(g_Platinum2);
        LinkInFront(g_Platinum3);
    } else if (g_LevelComplete && g_ShownMedal != MEDAL_NONE) {
        LinkInFront(g_MedalEdge);
        LinkInFront(g_MedalPlate);
        LinkInFront(g_MedalPlate2);
        LinkInFront(g_MedalSparkle);
        LinkInFront(g_MedalShadow);
    } else {
        LinkInFront(g_MedalSparkle);
    }
    hal_BeginFrame();
    hal_RenderView(&g_MenuView);
    hal_TerminateFrameDL();
    hal_EndFrame();
}

// Returns 1 to leave the game, 0 to start a level. Quirk: the copy of the lines is not freed.
u8 __cdecl Results_Run(void)
{
    if (g_StartLevel == LEVEL_ENDING) {
        Credits_Run();
        return Title_Run();
    }
    if (!g_LevelQuit) {
        const u8 played = g_StartLevel;
        if (played == LEVEL_CAMP_4)           // its second part
            g_StartLevel = LEVEL_CAMP_4_PART2;
        else if (played == LEVEL_BONUS1)
            g_Stats.bonus = 10;

        g_LevelComplete = g_Stats.complete;
        g_GameOver = !g_LevelComplete && g_Stats.failure == g_LevelFailures[g_StartLevel - 1].gameOver;
        g_ShowBonus = g_LevelComplete && g_Stats.bonus != 0;
        g_HasBack = g_LevelComplete ? g_StartLevel < LEVEL_LAST : !g_GameOver;
        const u32 song = g_LevelComplete ? 0x3e : g_GameOver ? 0x40 : 0x3f;
        g_ResultsPictures[0].name = g_LevelComplete ? "backdrop/bgM" : "backdrop/bgN";
        Menu_Open(2, song, 1, NUM_LINES, 1, 3, g_ResultsPictures, g_ResultsLines, g_ResultsRects, g_ResultsAnims);
        MenuLine* saved = gsys_malloc(NUM_LINES * sizeof *saved, 0);
        memcpy(saved, g_ResultsLines, NUM_LINES * sizeof *saved);
        Results_InitTexts();
        g_ShownMedal = g_Medals[g_StartLevel];
        Results_InitPicture();
        Results_LoadMedals();
        g_MenuView.zNear = 0.390625f;
        OpenLevels();
        Save_Store(g_SaveSlot);
        Menu_AnimateIn();

        ResultsState state = g_ShowBonus ? RESULTS_BONUS : RESULTS_FADE;
        u8 done = 0;
        s16 frames = 3;
        g_ResultsItem = 0;
        g_Time = 0.0f;
        g_WobbleTime = 0.0f;
        g_LightLevel = 0.0f;
        for (;;) {
            const long double delta = Frontend_GetFrameDelta();
            g_MenuDelta = hal_Rounded(delta);
            g_Time = hal_Rounded(delta + g_Time);
            gsys_PollInput();
            Input_Poll();
            if (done) {
                if (--frames == 0)
                    break;
            } else if (state == RESULTS_BONUS) {
                Results_UpdateBonus(&state);
            } else if (state == RESULTS_FADE) {
                Results_Fade(&state, &done);
                if (state != RESULTS_FADE)
                    Menu_AnimateOut();
            } else if (state == RESULTS_CHOOSE) {
                Results_UpdateChoice(&state);
            }
            Results_Draw();
        }

        memcpy(g_ResultsLines, saved, NUM_LINES * sizeof *saved);
        Menu_Close();
        if (played == LEVEL_CAMP_4)
            g_StartLevel = LEVEL_CAMP_4;
        if (g_Again)
            return 0;
        if (g_GameOver) {
            g_LoopFlags |= LOOP_CUTSCENES;
            Records_Run(0);
            g_LoopFlags &= ~LOOP_CUTSCENES;
            return Title_Run();
        }
        if (g_LevelComplete && g_StartLevel == LEVEL_LAST) {
            g_SelectedLevel = LEVEL_ENDING;
            return 0;
        }
    }
    if (g_StartLevel == LEVEL_CAMP_4_PART2)
        g_StartLevel = LEVEL_CAMP_4;
    if (SelectLevel_Run(g_StartLevel))
        return 0;
    return Title_Run();
}
RE_HOOK(0x004B2940, Results_Run);

static void SetPictureColour(f32 value)
{
    for (u32 i = 0; i < 3; i++)
        g_MenuPictures[0].rgba[0][i] = (u8)(s32)value;
}

static void FadeLine(u32 line, f32 alpha)
{
    g_Texts[line]->alpha = (u8)(s32)((long double)g_ResultsLines[line].rgba[3] * alpha * 0.003921569f);
}

static void SetLightLevel(f32 alpha)
{
    g_LightLevel = hal_Rounded((long double)alpha * 0.003921569f);
}

// A larger text hangs lower.
static void AlignScaled(u32 line)
{
    const s32 height = g_HudFont->table->unk_800[8] - 6;
    HudSprite* text = g_Texts[line];
    text->y = hal_Rounded((long double)height * g_ResultsLines[line].scaleY * 0.100000024f * g_MenuScaleY + text->y);
}

static u8 IsResultText(u32 line)
{
    return (line >= LINE_LABELS && line <= LINE_NEEDED) || line >= LINE_NEXT;
}

// "You have discovered..." until a button is pressed.
void __fastcall Results_UpdateBonus(ResultsState* state)
{
    f32 alpha;
    if (Menu_Animate(ANIM_PAGE, &alpha, 1.0f)) {
        f32 glow;
        Menu_Animate(ANIM_GLOW, &glow, 1.0f);
        Text_PrintLine(LINE_CONTINUE, Text_Get(TEXT_CONTINUE, 0), 1.2f, -1);
        TEXT_GLOW(LINE_CONTINUE) = (u8)(s32)glow;
        AlignScaled(LINE_CONTINUE);
        if (Input_Buttons(0) & (MENU_CONFIRM | MENU_CANCEL)) {
            Menu_SoundConfirm();
            TEXT_GLOW(LINE_CONTINUE) = 255;
            g_ResultsAnims[ANIM_GLOW].time = 0.0f;
            Menu_AnimateIn();
            *state = RESULTS_FADE;
        }
    }
    SetPictureColour(alpha);
    for (u32 i = 0; i < NUM_LINES; i++) {
        if (IsResultText(i))
            g_Texts[i]->alpha = 0;
        else
            FadeLine(i, alpha);
    }
    SetLightLevel(alpha);
}
RE_HOOK(0x004B2F10, Results_UpdateBonus);

// The results fade in, in place of the bonus if there was one; or everything fades out.
void __fastcall Results_Fade(ResultsState* state, u8* done)
{
    f32 alpha;
    if (Menu_Animate(ANIM_PAGE, &alpha, 1.0f)) {
        if (g_MenuForward)
            *state = RESULTS_CHOOSE;
        else
            *done = 1;
    }
    if (!g_ShowBonus || !g_MenuForward) {
        SetPictureColour(alpha);
        for (u32 i = 0; i < NUM_LINES; i++)
            if (i != LINE_BONUS && i != LINE_CONTINUE)
                FadeLine(i, alpha);
        SetLightLevel(alpha);
    }
    for (u32 i = LINE_LABELS; i < NUM_LINES; i++)
        if (i != LINE_BONUS && i != LINE_CONTINUE)
            FadeLine(i, alpha);
    if (g_ShowBonus && g_MenuForward) {
        f32 bonusAlpha;
        Menu_Animate(ANIM_CHOICE, &bonusAlpha, 1.0f);
        FadeLine(LINE_BONUS, bonusAlpha);
        FadeLine(LINE_CONTINUE, bonusAlpha);
    }
}
RE_HOOK(0x004B3120, Results_Fade);

void __fastcall Results_UpdateChoice(ResultsState* state)
{
#ifdef RE_ENHANCEMENTS
    u32 pointed = g_ResultsItem;
    if (pointer_Choose(pointer_Text(LINE_NEXT, g_HasBack ? 2 : 1), &pointed)) {
        Menu_SoundMove();
        g_ResultsItem = pointed;
    }
#endif
    Results_DrawChoice(state);
    if (*state != RESULTS_CHOOSE)
        return;
    if ((Input_Buttons(0) & (MENU_UP | 0x800) && g_HasBack) || (Input_Buttons(0) & (MENU_DOWN | 0x400) && g_HasBack)) {
        Menu_SoundMove();
        g_ResultsItem = (g_ResultsItem - 1) & 1;
    }
}
RE_HOOK(0x004B3340, Results_UpdateChoice);

void __fastcall Results_DrawChoice(ResultsState* state)
{
    f32 glow;
    Menu_Animate(ANIM_GLOW, &glow, 1.0f);
    const u8 next = g_ResultsItem == 0;
#ifdef RE_ENHANCEMENTS
    if (Input_Buttons(0) & (MENU_CONFIRM | 0x1000)) {       // Start too, as on the other pages
#else
    if (Input_Buttons(0) & MENU_CONFIRM) {
#endif
        Menu_SoundConfirm();
        if (next) {
            const u8 playable = g_LevelComplete ? g_StartLevel < LEVEL_LAST : g_StartLevel != LEVEL_LAST;
            g_Again = playable && !g_GameOver;
        } else {
            g_Again = 0;
        }
        glow = 255.0f;
        *state = RESULTS_FADE;
        if (next && g_LevelComplete && g_SelectedLevel < LEVEL_BONUS3)
            g_SelectedLevel++;
    }
    Text_PrintLine(LINE_NEXT, Results_GetNextText(), next ? 1.2f : 1.0f, -1);
    TEXT_GLOW(LINE_NEXT) = next ? (u8)(s32)glow : 0;
    if (g_HasBack) {
        Text_PrintLine(LINE_BACK, Text_Get(TEXT_BACK, 0), next ? 1.0f : 1.2f, -1);
        TEXT_GLOW(LINE_BACK) = next ? 0 : (u8)(s32)glow;
    }
    AlignScaled(LINE_NEXT + g_ResultsItem);
}
RE_HOOK(0x004B33D0, Results_DrawChoice);

char* __cdecl Results_GetNextText(void)
{
    if (!g_LevelComplete)
        return Text_Get(g_GameOver ? TEXT_CONTINUE : TEXT_REPLAY, 0);
    if (g_StartLevel == LEVEL_LAST)
        return Text_Get(TEXT_CONTINUE, 0);
    return Text_Get(g_StartLevel < LEVEL_LAST ? TEXT_NEXT : TEXT_BACK, 0);
}
RE_HOOK(0x004B3600, Results_GetNextText);

static void Print(u32 line, s32 text)
{
    Text_PrintLine(line, Text_Get(text, 0), 1.0f, -1);
}

static const char s_ValuesFormat[] = "%ld:%02ld\n%d\n%d%%\n%d\n%s\n%d";

void __cdecl Results_InitTexts(void)
{
    u8 failure = 0;
    if (g_LevelComplete) {
        Print(LINE_TITLE, TEXT_COMPLETE);
        Print(LINE_LABELS, TEXT_LABELS);
    } else {
        failure = g_Stats.failure;
        for (s32 i = 0; i < g_StartLevel - 1; i++)
            failure += g_LevelFailures[i].numTexts;
        static const u8 moved[4] = { LINE_TITLE, LINE_LABELS, LINE_NEXT, LINE_BACK };
        for (u32 i = 0; i < 4; i++) {
            g_ResultsLines[moved[i]].x = g_FailedPos[i * 2];
            g_ResultsLines[moved[i]].y = g_FailedPos[i * 2 + 1];
        }
        g_ResultsLines[LINE_LABELS].flags = TEXT_CENTRE | TEXT_ORIGIN;
        Print(LINE_TITLE, g_GameOver ? TEXT_GAME_OVER : TEXT_FAILED);
        Print(LINE_LABELS, TEXT_FAILURES + failure);
    }

    if (g_HasBack)
        Print(LINE_BACK, TEXT_BACK);
    else                            // the only item goes between the places of the two
        g_ResultsLines[LINE_NEXT].y = hal_Rounded(((long double)g_ResultsLines[LINE_BACK].y - g_ResultsLines[LINE_NEXT].y) * 0.5f +
                                                  g_ResultsLines[LINE_NEXT].y);
    Text_PrintLine(LINE_NEXT, Results_GetNextText(), 1.0f, -1);
    if (!g_LevelComplete)
        return;

    if (g_ShowBonus) {
        Print(LINE_BONUS, TEXT_BONUS + g_Stats.bonus);
        Print(LINE_CONTINUE, TEXT_CONTINUE);
    }
    Medal_LoadRequirements();
    const u8 level = g_StartLevel;
    u8 medal = Medal_GetEarned(level - 1, &g_Stats);
    const u8 accuracy = Medal_GetPercentDestroyed(&g_Stats);
    if (medal > g_Medals[level]) {
        g_Medals[level] = medal;
        Ranking_Enter(level);
    } else {
        medal = 0;
    }
    Print(LINE_MEDAL, g_Medals[g_StartLevel] == MEDAL_NONE ? TEXT_NO_MEDAL : TEXT_MEDALS + medal);
    Print(LINE_RANK_LABEL, TEXT_YOUR_RANK);
    Print(LINE_RANK, TEXT_RANKS + Medal_GetRank(g_Medals));

    char values[0x80];
    const char* bonus = Text_Get(g_Stats.bonus != 0 && g_StartLevel != LEVEL_BONUS1 ? TEXT_YES : TEXT_NO, 0);
    crt_sprintf(values, s_ValuesFormat, (u32)g_Stats.time / 60, (u32)g_Stats.time % 60, g_Stats.kills, accuracy, g_Stats.bonusActors,
                bonus, g_Stats.lives);
    Text_PrintLine(LINE_VALUES, values, 1.0f, -1);
    if (g_Medals[g_StartLevel] >= MEDAL_GOLD) {
        // Nothing left to reach: both columns move to the right.
        const long double shift = ((long double)g_ResultsLines[LINE_NEEDED].x - g_ResultsLines[LINE_VALUES].x) * 0.5f;
        g_Texts[LINE_LABELS]->x = hal_Rounded(shift + g_Texts[LINE_LABELS]->x);
        g_Texts[LINE_VALUES]->x = hal_Rounded(shift + g_Texts[LINE_VALUES]->x);
        memcpy(g_Texts[LINE_VALUES]->color, g_ResultsLines[LINE_LABELS].rgba, 4);
        return;
    }

    // The values that are good enough for the next medal get their second colour. Line feeds have no character.
    memcpy(g_Texts[LINE_VALUES]->cornerRgba, g_ResultsLines[LINE_NEEDED].rgba, 4);
    const MedalRequirements* needed = Medal_GetRequirements(g_StartLevel - 1, g_Medals[g_StartLevel] + 1);
    const u8 met = Medal_CheckRequirements(needed, &g_Stats);
    u8 row = 0;
    for (u8 i = 0; values[i] != '\0'; i++) {
        if (values[i] == '\n')
            row++;
        else
            g_Texts[LINE_VALUES]->indices[i - row] |= (u8)(1 << row) & met ? 0x4000 : 0;
    }
    Print(LINE_NEEDED_LABEL, TEXT_NEEDED + g_Medals[g_StartLevel]);
    bonus = Text_Get(needed->bonus ? TEXT_YES : TEXT_NO, 0);
    crt_sprintf(values, s_ValuesFormat, needed->time / 60, needed->time % 60, needed->kills, needed->accuracy, needed->saves, bonus,
                needed->lives);
    Text_PrintLine(LINE_NEEDED, values, 1.0f, -1);
}
RE_HOOK(0x004B3650, Results_InitTexts);

void __cdecl Results_InitPicture(void)
{
    Menu_PlacePicture(0, 0, 0, 0, 16, 7, 0x2400000 | HALBM_COLOUR, NULL);
    SetPictureColour(0.0f);
}
RE_HOOK(0x004B3C90, Results_InitPicture);

void __cdecl Results_LoadMedals(void)
{
    static const char* const packages[] = {
        "vrml/medal_edge/medal_edge", "vrml/medal_plate/medal_plate", "vrml/medal_sparkle/medal_sparkle", "vrml/medal2p/medal2p",
        "vrml/mplatinum1/mplatinum1", "vrml/mplatinum2/mplatinum2", "vrml/mplatinum3/mplatinum3", "vrml/mplatinum2p/mplatinum2p"
    };
    Results_MoveMedals(0);
    for (u32 i = 0; i < 8; i++)
        Model_LoadPackage(packages[i], NULL, 0, 0x860008, 0x100000, 0, 0);
    g_MedalEdge = Model_CreateInst("medal_edge", NULL);
    g_MedalPlate = Model_CreateInst("medal_plate", NULL);
    g_MedalPlate2 = Model_CreateInst("medal_plate", NULL);
    g_MedalSparkle = Model_CreateInst("medal_sparkle", NULL);
    g_MedalShadow = Model_CreateInst("medal2p", NULL);
    g_Platinum1 = Model_CreateInst("mplatinum1", NULL);
    g_Platinum2 = Model_CreateInst("mplatinum2", NULL);
    g_Platinum3 = Model_CreateInst("mplatinum3", NULL);
    g_Platinum2p = Model_CreateInst("mplatinum2p", NULL);

    HalLight* lights = gsys_malloc(6 * sizeof *lights, 0);
    g_ResultsLights = lights;
    memset(lights, 0, 6 * sizeof *lights);
    for (u32 i = 0; i < 6; i++) {
        lights[i].type = i % 3 != 0;    // an ambient light, then two directional ones
        if (i % 3 != 2)
            lights[i].next = &lights[i + 1];
    }
    Results_SetLights(g_MedalEdge, 0);
    Results_SetLights(g_MedalPlate, 0);
    Results_SetLights(g_MedalPlate2, 0);
    Results_SetLights(g_MedalSparkle, 3);
    Results_SetLights(g_MedalShadow, 3);
    Results_SetLights(g_Platinum1, 0);
    Results_SetLights(g_Platinum2, 0);
    Results_SetLights(g_Platinum3, 0);
    Results_SetLights(g_Platinum2p, 3);
}
RE_HOOK(0x004B3CE0, Results_LoadMedals);

void __fastcall Results_SetLights(ModelInst* inst, u32 first)
{
    for (u32 i = 1; i < inst->def->skeleton->numNodes; i++) {
        HalObject* object = inst->nodes[i].draw.objects;
        if (object != NULL)
            object->lights = &g_ResultsLights[first];
    }
}
RE_HOOK(0x004B4030, Results_SetLights);

static void SetDirection(HalLight* light, f32 x, f32 y, long double z)
{
    light->dir = (HalVec3){ x, y, hal_Rounded(z) };
    HalVec3* d = &light->dir;
    const long double inverse = 1.0f / sqrtl((long double)d->x * d->x + (long double)d->y * d->y + (long double)d->z * d->z);
    d->x = hal_Rounded(inverse * d->x);
    d->y = hal_Rounded(inverse * d->y);
    d->z = hal_Rounded(inverse * d->z);
}

static void SetColour(HalLight* light, const HalVec3* colour)
{
    light->color.x = hal_Rounded((long double)g_LightLevel * colour->x * 0.7f);
    light->color.y = hal_Rounded((long double)g_LightLevel * colour->y * 0.7f);
    light->color.z = hal_Rounded((long double)g_LightLevel * colour->z * 0.7f);
}

static void SetGrey(HalLight* light)
{
    light->color.x = light->color.y = light->color.z = hal_Rounded((long double)g_LightLevel * 0.4f);
}

// The lights go round the medal and nod a little.
void __cdecl Results_UpdateLights(void)
{
    HalLight* lights = g_ResultsLights;
    lights[0].color = (HalVec3){ 0.0f, 0.0f, 0.0f };
    lights[3].color = (HalVec3){ 0.0f, 0.0f, 0.0f };
    const HalVec3 axis = { 1.0f, 0.0f, 0.0f };
    HalVec3 nod, round;
    HalMatrix m;
    hal_MtxSetRotX(&m, hal_Rounded((long double)g_Time * 10.56f));
    hal_MtxRotateY(&m, hal_Rounded((long double)g_Time * 20.7f));
    hal_MtxRotateZ(&m, hal_Rounded((long double)g_Time * -30.2f));
    hal_MtxTransformPoint(&m, &axis, &nod);
    hal_MtxSetRotZ(&m, hal_Rounded((long double)g_Time * 10.0f));
    hal_MtxTransformPoint(&m, &axis, &round);

    const MedalLight* colours = &g_MedalLights[g_ShownMedal];
    const long double keyZ = (long double)nod.z * nod.z * 0.4f + 1.0f;
    SetDirection(&lights[1], round.x, round.y, keyZ);
    SetDirection(&lights[4], round.x, round.y, keyZ);
    SetColour(&lights[1], &colours->key);
    SetGrey(&lights[4]);
    const long double fillZ = (long double)nod.y * nod.y * 0.4f + 1.0f;
    SetDirection(&lights[2], -round.x, -round.y, fillZ);
    SetDirection(&lights[5], -round.x, -round.y, fillZ);
    SetColour(&lights[2], &colours->fill);
    SetGrey(&lights[5]);
}
RE_HOOK(0x004B40A0, Results_UpdateLights);

void __cdecl Results_SetCamera(void)
{
    f32* m = (f32*)&g_MenuView.view;
    m[9] = g_LevelComplete ? 6.4355f : 7.3417f;
    m[10] = g_LevelComplete ? 1.863f : 0.4919f;
    m[11] = 42.49f;
}
RE_HOOK(0x004B4620, Results_SetCamera);

static HalMatrix* LocalMatrix(ModelInst* inst)
{
    return &inst->nodes[0].node.data->local;
}

// The reflections on the medals sway; with "place" the medals get their places too.
void __fastcall Results_MoveMedals(u8 place)
{
    const long double toRadians = 0x1.0c1524p-1;    // 30 degrees
    g_WobbleTime = hal_Rounded((long double)g_MenuDelta + g_WobbleTime);
    const f32 t = g_WobbleTime;
    const long double x = cosl((long double)g_MedalWobble.x * t * toRadians);
    const f32 y = hal_Rounded(sinl((long double)g_MedalWobble.y * t * toRadians));
    const f32 z = hal_Rounded(sinl((long double)g_MedalWobble.z * t * toRadians));
    const HalVec3 env = { hal_Rounded(x * g_MedalEnvSize.x), hal_Rounded((long double)g_MedalEnvSize.y * y),
                          hal_Rounded((long double)g_MedalEnvSize.z * z) };
    hal_SetEnvMapCentre(&env, 0.04f);
    if (!place)
        return;

    HalMatrix m, turn;
    hal_MtxIdentity(&m);
    *LocalMatrix(g_MedalEdge) = m;
    *LocalMatrix(g_MedalPlate) = m;
    *LocalMatrix(g_MedalPlate2) = m;
    hal_MtxPreScale(LocalMatrix(g_MedalPlate2), 0.95f, 0.95f, 0.95f);
    *LocalMatrix(g_MedalSparkle) = m;
    *LocalMatrix(g_Platinum1) = m;
    *LocalMatrix(g_Platinum2) = m;
    hal_MtxSetScale(LocalMatrix(g_Platinum3), 0.2f, 0.2f, 0.2f);
    hal_MtxSetRotZ(&turn, hal_Rounded((long double)g_Time * 10.0f + 135.0f));
    hal_MtxMul(&m, &turn, &m);
    *LocalMatrix(g_MedalShadow) = m;
}
RE_HOOK(0x004B4690, Results_MoveMedals);
