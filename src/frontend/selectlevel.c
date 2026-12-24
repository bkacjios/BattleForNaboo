// The page that chooses a level: its picture and name, the medal won there, a head in front that moves while the
// level is described.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "main/speech.h"
#include "musyx/lib.h"

#include <math.h>
#include <string.h>

RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetUnk59E858, (const HalVec3* v, f32 s));
RE_FUNC(0x004C15D0, void, __cdecl, Scroller_Run, (void));
RE_FUNC(0x004DCB40, u32, __cdecl, Random_Next, (void));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));

enum {
    LEVEL_SLIDE_IN, LEVEL_CHOOSE, LEVEL_NEXT, LEVEL_PREVIOUS
};
enum { NUM_SHOWN = 18, PIC_HOLDERS = 3, LINE_NAME = 0, LINE_DESCRIPTION = 1 };
enum { CHEAT_OPEN_15 = 0x100, CHEAT_OPEN_16 = 0x200, CHEAT_OPEN_17 = 0x400, CHEAT_OPEN_18 = 0x800 };
enum { BOARD_COLS = 6, BOARD_ROWS = 7, BOARD_POLYS = BOARD_COLS * BOARD_ROWS, BOARD_VERTS = 7 * 8 };
enum { MENU_START = 0x1000, KEY_LEFT = 0x200, KEY_RIGHT = 0x100 };

typedef struct BoardPoly {
    u32 flags;                      /* +0x00 */
    u32 mode;
    u32 material;                   /* +0x08 << 16 */
    u16 verts[4];                   /* +0x0c */
    u16 uv[4][2];                   /* +0x14 */
    u8  rgba[4];                    /* +0x24 */
} BoardPoly;                        /* 0x28 */

// A grid with the level's picture on it.
typedef struct LevelBoard {
    HalNode     node;               /* +0x000 */
    HalNodeData data;               /* +0x010 */
    HalObject   object;             /* +0x044 */
    HalMesh     mesh;               /* +0x094 */
    s16         verts[BOARD_VERTS][4];  /* +0x0a4 */
    BoardPoly   polys[BOARD_POLYS];     /* +0x264 */
} LevelBoard;
RE_CHECK_LAYOUT32(sizeof(LevelBoard) == 0x8f4 && __builtin_offsetof(LevelBoard, polys) == 0x264, "LevelBoard");

#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_Cheats            RE_GLOBAL(0x00543074, u32)
#define g_SpeechVolume      RE_GLOBAL(0x0054307E, u8)
#define g_Medals            RE_ARRAY(0x00543088, u8)
#define g_LastLevel         RE_GLOBAL(0x0054309C, u8)           // the last one that is open
#define g_SelectedLevel     RE_GLOBAL(0x005430A5, u8)
RE_VAR_DATA(0x005308A8, 0xf0, Picture [10], g_LevelPictures,
{
    { 72, 0, "backdrop/bgB", 32, 64, 0x0, NULL, 0, 0 },
    { 42, 0, NULL, 32, 32, 0x0, NULL, 0, 0 },
    { 42, 0, NULL, 32, 32, 0x0, NULL, 0, 0 },
    { 42, 0, NULL, 32, 32, 0x0, NULL, 0, 0 },
    { 16, 0, "backdrop/msB12", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "ov/ov_wp", 0, 0, 0x0, NULL, 0, 0 },
    { 8, 0, "backdrop/msMedals_a", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonA", 0, 0, 0x0, NULL, 0, 0 },
    { 1, 0, "backdrop/buttonB", 0, 0, 0x0, NULL, 0, 0 },
    { 0 }
});
#define g_LevelRects        RE_ARRAY(0x00530998, MenuRect)      // [6]
#define g_LevelAnims        RE_ARRAY(0x005309F8, MenuAnim)      // [1]
#define g_LevelLines        RE_ARRAY(0x00530A18, MenuLine)      // [4]
#define g_LevelSpeech       RE_ARRAY(0x00530AC0, u16)           // [19] by level, 1 more than the sample
#define g_LevelLightSpeed   RE_ARRAY(0x00530AE8, f32)           // [3]
#define g_LevelLightRadius  RE_ARRAY(0x00530AF8, f32)           // [3]
#define g_LevelShown        RE_GLOBAL(0x00555E98, u32)          // 1-18
#define g_SpeechDelay       RE_GLOBAL(0x00555E9C, f32)          // until the level is described
RE_VAR(0x00555EA0, ModelInstNode*, g_HeadNode);
RE_VAR_DEF(0x00555EA0, 4, ModelInstNode*, g_HeadNode);
#define g_LevelLightTime    RE_GLOBAL(0x00555EA4, f32)
RE_VAR(0x00555EA8, ModelInst*, g_HeadInst);
RE_VAR_DEF(0x00555EA8, 4, ModelInst*, g_HeadInst);
#define g_LevelVoice        RE_GLOBAL(0x00555EAC, s32)
RE_VAR(0x00555EB0, LevelBoard*, g_Board);
RE_VAR_DEF(0x00555EB0, 4, LevelBoard*, g_Board);
RE_VAR(0x00555EB4, HalLight*, g_HeadLights);   // four of them
RE_VAR_DEF(0x00555EB4, 4, HalLight*, g_HeadLights);
#define g_SlideTime         RE_GLOBAL(0x00555EBC, f32)
#define g_StopVoice         RE_GLOBAL(0x00555EC0, u8)
#define g_LevelCancelled    RE_GLOBAL(0x00555EC4, u32)
#define g_VoiceVolume       RE_GLOBAL(0x00555EC8, u8)

s32 __fastcall SpeechPlayer_Play(u32 index, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 auxA, u8 auxB);
u8 __fastcall SpeechPlayer_Stop(s32 id);
u8 __fastcall SpeechPlayer_SetMix(s32 id, u8 vol, u8 pan, u8 span, u8 auxA);

u8 __fastcall SelectLevel_Run(u8 level);
void __fastcall SelectLevel_UpdateChoose(u32* state);
void __fastcall SelectLevel_UpdateSlide(u32* state);
void __fastcall SelectLevel_UpdateSpeech(u32 state);
void __cdecl SelectLevel_ShowMedal(void);
void __cdecl SelectLevel_NopInit(void);
void __cdecl SelectLevel_InitPictures(void);
void __cdecl SelectLevel_InitHead(void);
void __cdecl SelectLevel_UpdateLights(void);
void __cdecl SelectLevel_CreateBoard(void);
void __cdecl SelectLevel_SetCamera(void);
void __cdecl SelectLevel_UpdateBoard(void);
void __cdecl SelectLevel_NopOpen(void);
void __cdecl SelectLevel_NopClose(void);
void __cdecl SelectLevel_UpdateEnvLight(void);

u8 __fastcall SelectLevel_Run(u8 level)
{
    char names[PIC_HOLDERS][0x20];
    g_LevelShown = level > 13 ? level - 1u : level;
    crt_sprintf(names[(g_LevelShown - 1) % 3], "backdrop/ls%02ld", g_LevelShown);
    u32 next = g_LevelShown + 1;
    if (next >= NUM_SHOWN)
        next = NUM_SHOWN;
    crt_sprintf(names[g_LevelShown % 3], "backdrop/ls%02d", next);
    u32 previous = g_LevelShown - 1;
    if (previous <= 1)
        previous = 1;
    crt_sprintf(names[(g_LevelShown + 1) % 3], "backdrop/ls%02d", previous);
    for (u32 i = 0; i < PIC_HOLDERS; i++)
        g_LevelPictures[1 + i].name = names[i];

    Menu_Open(3, 0x2b, 6, 4, 6, 1, g_LevelPictures, g_LevelLines, g_LevelRects, g_LevelAnims);
    SelectLevel_NopInit();
    SelectLevel_InitPictures();
    SelectLevel_InitHead();
    SelectLevel_CreateBoard();
    SelectLevel_NopOpen();
    Menu_AnimateIn();

    u32 state = LEVEL_SLIDE_IN;
    u8 done = 0;
    g_Time = 0.0f;
    g_SlideTime = 0.0f;
    g_LevelVoice = -1;
    g_SpeechDelay = 2.0f;
    for (;;) {
        const long double delta = Frontend_GetFrameDelta();
        g_MenuDelta = (f32)delta;
        g_Time = hal_Rounded(delta + g_Time);
        gsys_PollInput();
        Input_Poll();

        switch (state) {
        case LEVEL_SLIDE_IN:
            if (Menu_Animate(0, &g_MenuPictures[3].x, g_MenuScaleX)) {
                if (g_MenuForward) {
                    Menu_AnimateOut();
                    state = LEVEL_CHOOSE;
                } else {
                    done = 1;
                }
            }
            break;
        case LEVEL_NEXT:
        case LEVEL_PREVIOUS:
            g_SlideTime = hal_Rounded((long double)g_MenuDelta + g_SlideTime);
            SelectLevel_UpdateSlide(&state);
            break;
        case LEVEL_CHOOSE:
            g_SlideTime = hal_Rounded((long double)g_MenuDelta + g_SlideTime);
            SelectLevel_UpdateChoose(&state);
            break;
        }
        SelectLevel_UpdateSpeech(state);
        if (done)
            break;

        hal_Nop_406990();
        g_MenuView.bitmaps = BitmapList_Link(g_MenuBitmaps, -1);
        g_MenuView.overlays = (HalBitmap*)Text_LinkLines();
        g_MenuView.root = NULL;
        SelectLevel_SetCamera();
        SelectLevel_UpdateEnvLight();
        SelectLevel_UpdateLights();
        SelectLevel_UpdateBoard();
        // Quirk: only the head goes into the view, the board with the picture is never linked
        g_HeadInst->nodes[0].node.next = g_MenuView.root;
        g_MenuView.root = &g_HeadInst->nodes[0].node;
        hal_BeginFrame();
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }

    SelectLevel_NopClose();
    Menu_Close();
    if (g_LevelCancelled)
        return 0;
    u8 chosen = (u8)g_LevelShown;
    if (g_LevelShown >= 13)
        chosen++;
    g_SelectedLevel = chosen;
    if (chosen == 1)
        Scroller_Run();
    return 1;
}
RE_HOOK(0x004BDCE0, SelectLevel_Run);

static void Silence(void)
{
    sndVolume(0, 1500, 0xfd);
    sndVolume(0, 1500, 0xfe);
}

// Loads the picture of a level into the holder that the three take turns at.
static void LoadLevelPicture(u32 slot, u32 level)
{
    Picture* picture = &g_LevelPictures[1 + slot];
    crt_sprintf((char*)picture->name, "backdrop/ls%02ld", level);
    Picture_Load(picture);
}

// Left and right through the levels, choosing one or going back.
void __fastcall SelectLevel_UpdateChoose(u32* state)
{
    const u32 cheats = g_Cheats;
    u16 last;
    if ((cheats & CHEAT_OPEN_15) && g_LastLevel < 0x10) {
        last = 15;
    } else {
        last = g_LastLevel;
        if (last > 13)
            last--;
    }
    if ((cheats & CHEAT_OPEN_16) && last < 0x10)
        last = 0x10;
    if ((cheats & CHEAT_OPEN_17) && last < 0x11)
        last = 0x11;
    if ((cheats & CHEAT_OPEN_18) && last < 0x12)
        last = 0x12;

#ifdef RE_ENHANCEMENTS
    // a click on the picture chooses the level, one beside it turns to the previous or the next
    u32 pointed = 0;
    pointer_Choose(0, &pointed);
    if (pointer_Clicked()) {
        if (pointer_In(-2000.0f, -240.0f, -140.0f, 240.0f))
            pointer_Press(MENU_LEFT);
        else if (pointer_In(102.0f, -240.0f, 2000.0f, 240.0f))
            pointer_Press(MENU_RIGHT);
    }
#endif
    if (Input_Buttons(0) & (MENU_CONFIRM | MENU_START)) {
        Menu_SoundConfirm();
        Silence();
        g_StopVoice = 1;
        g_LevelCancelled = 0;
        *state = LEVEL_SLIDE_IN;
    } else if (Input_Buttons(0) & MENU_CANCEL) {
        Menu_SoundCancel();
        Silence();
        g_StopVoice = 1;
        g_LevelCancelled = 1;
        *state = LEVEL_SLIDE_IN;
    } else if (Input_Buttons(0) & (0x800000 | KEY_LEFT)) {
        if (g_LevelShown == 1) {
            Menu_SoundCancel();
        } else {
            Menu_SoundAccept();
            g_StopVoice = 1;
            g_SpeechDelay = 2.0f;
            if (g_LevelShown - 2 >= 1)
                LoadLevelPicture((g_LevelShown - 3) % 3, g_LevelShown - 2);
            g_LevelShown--;
            *state = LEVEL_PREVIOUS;
            g_SlideTime = 0.0f;
        }
    } else if (Input_Buttons(0) & (0x400000 | KEY_RIGHT)) {
        if (g_LevelShown == last) {
            Menu_SoundCancel();
        } else {
            Menu_SoundAccept();
            g_StopVoice = 1;
            g_SpeechDelay = 2.0f;
            if (g_LevelShown + 2 <= NUM_SHOWN)
                LoadLevelPicture((g_LevelShown + 1) % 3, g_LevelShown + 2);
            g_LevelShown++;
            *state = LEVEL_NEXT;
            g_SlideTime = 0.0f;
        }
    }
    Text_PrintLine(LINE_NAME, Text_Get(g_LevelShown - 1, 0), 1.0f, -1);
    SelectLevel_ShowMedal();
    Text_PrintLine(LINE_DESCRIPTION, Text_Get(g_LevelShown + 0x77, 0), 1.0f, -1);
}
RE_HOOK(0x004BE050, SelectLevel_UpdateChoose);

// The head swings to one side while the picture changes.
void __fastcall SelectLevel_UpdateSlide(u32* state)
{
    g_MenuPictures[1].tiles = &g_PictureTiles[g_LevelPictures[1 + (g_LevelShown - 1) % 3].firstTile];
    const f32 swing = *state == LEVEL_NEXT ? 240.0f : -240.0f;
    const long double time = (long double)g_SlideTime * 1.25f;
    const long double eased = Math_EaseInOut(time < 1.0f ? hal_Rounded(time) : 1.0f);
    hal_MtxSetRotZ(&g_HeadNode->node.data->local, hal_Rounded(eased * swing + 30.0f));
    hal_MtxPreScale(&g_HeadNode->node.data->local, 0.3f, 0.3f, 0.3f);
    if (g_SlideTime > 0.8f)
        *state = LEVEL_CHOOSE;
}
RE_HOOK(0x004BE370, SelectLevel_UpdateSlide);

// Describes the level after a while, and fades the voice out when the level changes.
void __fastcall SelectLevel_UpdateSpeech(u32 state)
{
    const long double delay = (long double)g_SpeechDelay - g_MenuDelta;
    const u16 sample = (u16)(g_LevelSpeech[g_LevelShown] - 1);
    g_SpeechDelay = (f32)delay;
    if (delay < 0.0f && state != LEVEL_SLIDE_IN) {
        if (sample != 0) {
            g_VoiceVolume = g_SpeechVolume;
            g_LevelVoice = SpeechPlayer_Play(sample, 0, 0xff, g_VoiceVolume, 0x40, 0, 0, 0);
        }
        g_SpeechDelay = 30.0f;
    }
    if (g_StopVoice) {
        SpeechPlayer_SetMix(g_LevelVoice, g_VoiceVolume, 0x40, 0, 0);
        if (g_VoiceVolume < 10) {
            SpeechPlayer_Stop(g_LevelVoice);
            g_LevelVoice = -1;
            g_StopVoice = 0;
            return;
        }
        g_VoiceVolume -= 10;
    }
}
RE_HOOK(0x004BE490, SelectLevel_UpdateSpeech);

// The medal of the level, left of its name.
void __cdecl SelectLevel_ShowMedal(void)
{
    u32 level = g_LevelShown;
    // level 12 goes on in level 13, which has the medal
    if (level >= 12)
        level++;
    const u32 medal = g_Medals[level & 0xffff];
    if (!medal) {
        g_MenuPictures[4].cols = 0;
        return;
    }
    g_MenuPictures[4].tiles = &g_PictureTiles[g_LevelPictures[6].firstTile + medal * 2] - 2;
    const HudSprite* name = g_Texts[LINE_NAME];
    g_MenuPictures[4].x = hal_Rounded((long double)name->verts[0][0] * name->scaleX
                                      + (long double)g_MenuScaleX * g_LevelLines[0].x
                                      - (long double)g_MenuScaleX * 30.0f);
    g_MenuPictures[4].cols = 1;
}
RE_HOOK(0x004BE580, SelectLevel_ShowMedal);

void __cdecl SelectLevel_NopInit(void)
{
}
RE_HOOK(0x004BE660, SelectLevel_NopInit);

void __cdecl SelectLevel_InitPictures(void)
{
    Menu_PlacePicture(0, 0, 0, 0, 12, 6, 0x2400000, NULL);
    hal_SetBorderColor(0x31, 0x31, 0x31);
    Menu_PlacePicture(1, (g_LevelShown - 1) % 3 + 1, 1, 10, 6, 7, 0x2400000, NULL);
    Menu_PlacePicture(2, 4, 2, 10, 1, 16, 0x2400000, NULL);
    Menu_PlacePicture(3, 5, 3, 20, 1, 1, 0x2400003, NULL);
    memcpy(g_MenuPictures[3].rgba[0], (const u8[4]){ 0, 0, 0, 255 }, 4);
    Menu_PlacePicture(4, 6, 4, 40, 0, 2, 0x2400003, NULL);
    memset(g_MenuPictures[4].rgba[0], 255, 4);
}
RE_HOOK(0x004BE680, SelectLevel_InitPictures);

// The head in front and its four lights: two directed, one ambient, one more directed.
void __cdecl SelectLevel_InitHead(void)
{
    SelectLevel_UpdateEnvLight();
    Model_LoadPackage("vrml/3dui/3dui", NULL, 0, 0x860008, 0x100000, 0, 0);
    g_HeadInst = Model_CreateInst("3dui", NULL);
    g_HeadNode = Model_GetNode(g_HeadInst, "heads", NULL);
    hal_MtxSetRotZ(&g_HeadNode->node.data->local, 30.0f);
    hal_MtxPreScale(&g_HeadNode->node.data->local, 0.3f, 0.3f, 0.3f);

    HalLight* lights = gsys_malloc(4 * sizeof *lights, 0);
    g_HeadLights = lights;
    memset(lights, 0, 4 * sizeof *lights);
    lights[0].type = 1;
    lights[1].type = 0;
    lights[2].type = 1;
    lights[3].type = 1;
    for (u32 i = 0; i < 3; i++)
        lights[i].next = &lights[i + 1];

    for (u32 i = 1; i <= g_HeadInst->def->skeleton->numNodes; i++)
        if (g_HeadInst->nodes[i].draw.objects)
            g_HeadInst->nodes[i].draw.objects->lights = &g_HeadLights[1];
    g_HeadNode->node.data->objects->lights = g_HeadLights;
}
RE_HOOK(0x004BE7E0, SelectLevel_InitHead);

static void Normalize(HalVec3* v)
{
    const long double inv =
        1.0f / sqrtl((long double)v->x * v->x + (long double)v->y * v->y + (long double)v->z * v->z);
    v->x = hal_Rounded(inv * v->x);
    v->y = hal_Rounded(inv * v->y);
    v->z = hal_Rounded(inv * v->z);
}

static f32 Wave(long double phase, f32 size, f32 middle)
{
    return hal_Rounded(sinl(phase) * size + middle);
}

// The lights turn about and change colour.
void __cdecl SelectLevel_UpdateLights(void)
{
    HalLight* lights = g_HeadLights;
    HalMatrix m;
    HalVec3 in = { 1.0f, 0.0f, 0.0f }, out;

    lights[1].color.x = 0.3f;
    lights[1].color.y = 0.3f;
    lights[1].color.z = Wave(g_Time, 0.05f, 0.3f);

    hal_MtxSetRotX(&m, hal_Rounded((long double)g_Time * 10.56f));
    hal_MtxRotateY(&m, hal_Rounded((long double)g_Time * 20.7f));
    hal_MtxRotateZ(&m, hal_Rounded((long double)g_Time * -30.2f));
    hal_MtxTransformPoint(&m, &in, &out);
    lights[2].dir.x = out.x;
    lights[2].dir.y = out.y;
    lights[2].dir.z = hal_Rounded((long double)out.z * 0.2f);
    Normalize(&lights[2].dir);
    lights[2].color.x = Wave((long double)g_Time * 2.700000047683716, 0.03f, 0.4f);
    lights[2].color.y = Wave((long double)g_Time * -3.0, 0.03f, 0.4f);
    lights[2].color.z = Wave((long double)g_Time * 1.25, 0.05f, 0.4f);

    hal_MtxRotateY(&m, hal_Rounded((long double)g_Time * -10.2f));
    hal_MtxTransformPoint(&m, &in, &out);
    lights[3].dir.x = hal_Rounded((long double)out.x * 0.2f);
    lights[3].dir.y = hal_Rounded((long double)out.y * 0.2f);
    lights[3].dir.z = hal_Rounded((long double)out.z * out.z + 0.2f);
    Normalize(&lights[3].dir);
    lights[3].color.x = Wave(g_Time, 0.03f, 0.4f);
    lights[3].color.y = Wave((long double)g_Time * 2.299999952316284, 0.03f, 0.4f);
    lights[3].color.z = Wave((long double)g_Time * 3.0, 0.05f, 0.4f);

    hal_MtxSetRotZ(&m, hal_Rounded((long double)g_Time * -80.2f));
    in = (HalVec3){ 1.0f, 0.0f, 2.0f };
    hal_MtxTransformPoint(&m, &in, &lights[0].dir);
    Normalize(&lights[0].dir);
    lights[0].color.x = Wave(g_Time, 0.1f, 0.8f);
    lights[0].color.y = Wave(g_Time, 0.1f, 0.8f);
    lights[0].color.z = Wave(g_Time, 0.1f, 0.8f);
}
RE_HOOK(0x004BE970, SelectLevel_UpdateLights);

// Quirk: built and moved every frame, but never drawn.
void __cdecl SelectLevel_CreateBoard(void)
{
    LevelBoard* board = gsys_malloc(sizeof *board, 0);
    g_Board = board;
    memset(board, 0, sizeof *board);
    for (u32 row = 0; row < 8; row++)
        for (u32 col = 0; col < 7; col++) {
            s16* v = g_Board->verts[row * 7 + col];
            v[0] = (s16)(col << 8);
            v[1] = (s16)(row << 8);
            v[2] = 0;
        }
    board->mesh.polys = &board->polys[0].flags;
    board->mesh.numPolys = BOARD_POLYS;
    hal_ClearObjectViewFlags(&board->object);
    board->object.flags = 0x2560000;
    board->object.prims = &board->mesh;
    board->object.verts = board->verts;
    hal_MtxIdentity(&board->data.local);
    board->data.objects = &board->object;
    board->node.data = &board->data;

    const u16* tiles = &g_PictureTiles[g_LevelPictures[1].firstTile];
    for (u32 row = 0; row < BOARD_ROWS; row++)
        for (u32 col = 0; col < BOARD_COLS; col++) {
            BoardPoly* poly = &g_Board->polys[row * BOARD_COLS + col];
            poly->flags = 0xc;
            poly->mode = 0x0a0c9005;
            poly->material = (u32)*tiles++ << 16;
            poly->verts[0] = (u16)(row * 7 + col);
            poly->verts[1] = (u16)((row + 1) * 7 + col);
            poly->verts[2] = (u16)((row + 1) * 7 + col + 1);
            poly->verts[3] = (u16)(row * 7 + col + 1);
            poly->uv[0][0] = 0;
            poly->uv[0][1] = 0;
            poly->uv[1][0] = 0;
            poly->uv[1][1] = 0x1000;
            poly->uv[2][0] = 0x1000;
            poly->uv[2][1] = 0x1000;
            poly->uv[3][0] = 0x1000;
            poly->uv[3][1] = 0;
            memset(poly->rgba, 255, 4);
        }
}
RE_HOOK(0x004BEE10, SelectLevel_CreateBoard);

void __cdecl SelectLevel_SetCamera(void)
{
    g_MenuView.view.t.x = -2.527f;
    g_MenuView.view.t.y = -0.0743f;
    g_MenuView.view.t.z = 22.154f;
}
RE_HOOK(0x004BF060, SelectLevel_SetCamera);

void __cdecl SelectLevel_UpdateBoard(void)
{
    hal_MtxSetScale(&g_Board->data.local, 1.1666666f, 1.0f, 1.0f);
    hal_MtxAddTranslation(&g_Board->data.local, -3.002f, -3.422f, -4.61f);
    for (u32 row = 0; row < 8; row++)
        for (u32 col = 0; col < 7; col++) {
            // Quirk: two random numbers per vertex that nothing uses
            Random_Next();
            Random_Next();
            s16* v = g_Board->verts[row * 7 + col];
            v[0] = (s16)(col << 8);
            v[1] = (s16)(row << 8);
            v[2] = 0;
        }
}
RE_HOOK(0x004BF090, SelectLevel_UpdateBoard);

void __cdecl SelectLevel_NopOpen(void)
{
}
RE_HOOK(0x004BF170, SelectLevel_NopOpen);

void __cdecl SelectLevel_NopClose(void)
{
}
RE_HOOK(0x004BF190, SelectLevel_NopClose);

// The point that the environment mapping looks from circles.
void __cdecl SelectLevel_UpdateEnvLight(void)
{
    g_LevelLightTime = hal_Rounded((long double)g_MenuDelta + g_LevelLightTime);
    const double sixth = 0.5235987901687622;            // pi / 6 as a float
    HalVec3 centre;
    const long double x = cosl((long double)g_LevelLightSpeed[0] * g_LevelLightTime * sixth);
    centre.y = hal_Rounded(sinl((long double)g_LevelLightSpeed[1] * g_LevelLightTime * sixth));
    centre.z = hal_Rounded(sinl((long double)g_LevelLightSpeed[2] * g_LevelLightTime * sixth));
    centre.x = hal_Rounded((long double)g_LevelLightRadius[0] * x);
    centre.y = hal_Rounded((long double)g_LevelLightRadius[1] * centre.y);
    centre.z = hal_Rounded((long double)g_LevelLightRadius[2] * centre.z);
    hal_SetUnk59E858(&centre, 0.1f);
}
RE_HOOK(0x004BF1B0, SelectLevel_UpdateEnvLight);
