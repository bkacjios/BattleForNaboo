// The game thread: title screen, then one level after another; and the loop that runs a level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "gsys/input.h"
#include "hal/hal.h"
#include "main/controller.h"
#include "main/fx_misc.h"
#include "main/fx_scroll.h"
#include "main/gameloop.h"
#include "main/hal_helper.h"
#include "main/lngm.h"
#include "main/model.h"
#include "main/object.h"
#include "main/particle.h"
#include "main/random.h"
#include "main/score.h"
#include "main/sfx.h"
#include "main/textset.h"
#include "craft/secondary.h"
#include "musyx/lib.h"
#include "weapons/weapons.h"
#include "world/l3d.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

enum {
    LOOP_PAUSED    = 0x1,
    LOOP_SLOW      = 0x2,       // a thousandth of the speed
    LOOP_UNK200    = 0x200,     // set while paused
    LOOP_CUTDELAY  = 0x4000,    // a cutscene starts when g_CutsceneDelay is over
    LOOP_UNK1000   = 0x1000,
    LOOP_UNK2000   = 0x2000,    // with LOOP_UNK1000: the scene is not drawn
    LOOP_CUTSCENES = 0x10000,   // the level's cutscenes only
    LOOP_UNK20000  = 0x20000
};
enum { END_REQUESTED = 1, END_FADING = 2 };
enum { LOOPMODE_PAUSED = 5 };

#define g_SavedStats      RE_GLOBAL(0x00543830, LevelStats)     // of the hangar, for level 13
#define g_Stats           RE_GLOBAL(0x00543808, LevelStats)
#define g_SavedTime       RE_GLOBAL(0x00543B90, f32)
#define g_HaveSavedStats  RE_GLOBAL(0x00543B8C, u8)
#define g_BlankFrames     RE_GLOBAL(0x00543820, s32)
#define g_EndFadeFrames   RE_GLOBAL(0x00543824, s16)
#define g_Unk_543828      RE_GLOBAL(0x00543828, u32)
#define g_DrawBorder1     RE_GLOBAL(0x0054382C, u8)
#define g_DrawBorder0     RE_GLOBAL(0x0054382E, u8)
#define g_BorderTo        RE_ARRAY(0x00543848, u8)              // [3] level 20: the border colour fades
#define g_NoSky           RE_GLOBAL(0x0054384B, u8)
#define g_BorderToTime    RE_GLOBAL(0x0054384C, f32)
#define g_LevelScript     RE_GLOBAL(0x00543850, u8*)
#define g_LoopFlags       RE_GLOBAL(0x00543854, u32)            // LOOP_*
#define g_LoopMode        RE_GLOBAL(0x00543858, u32)
#define g_FrameTimes      RE_ARRAY(0x0054385C, f32)             // [25]
#define g_Unk_5438C9      RE_GLOBAL(0x005438C9, u8)
#define g_Unk_5438CA      RE_GLOBAL(0x005438CA, u8)
#define g_DrawViews       RE_ARRAY(0x005438D8, DrawView)        // [2]
#define g_DrawDt          RE_GLOBAL(0x00543B68, f32)            // behind the views, ends them for the handlers
#define g_PauseSetUnk200  RE_GLOBAL(0x00543B6C, u8)
#define g_BorderFromTime  RE_GLOBAL(0x00543B74, f32)
#define g_WorldObj        RE_GLOBAL(0x00543B78, ObjId)
#define g_EndFlags        RE_GLOBAL(0x00543B7C, u32)            // END_*
#define g_EndFadeTime     RE_GLOBAL(0x00543B80, f32)
#define g_BorderFrom      RE_ARRAY(0x00543B84, u8)              // [3]
#define g_LoopRequests    RE_GLOBAL(0x00543B88, u32)            // 0x20 = go on after a pause
#define g_CutsceneIndex   RE_GLOBAL(0x00543B94, s32)
#define g_FrameCount      RE_GLOBAL(0x00542D28, u32)
#define g_TimersExpired   RE_GLOBAL(0x00542D30, u32)
#define g_TimersActive    RE_GLOBAL(0x005423E8, u32)
#define g_Timers          RE_ARRAY(0x00542FB8, f32)             // [32]
#define g_ScreenWidth     RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight    RE_GLOBAL(0x00542D2E, u16)
#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_HasGround       RE_GLOBAL(0x0054310C, u8)
#define g_StartDelay      RE_GLOBAL(0x00542D50, f32)
#define g_LevelCounters   RE_ARRAY(0x00542D54, s32)             // [0x80]
#define g_LevelFlags      RE_ARRAY(0x00543110, u32)             // [4]
#define g_LevelSky        RE_GLOBAL(0x00543140, HalNode)
#define g_Unk_542A1F      RE_GLOBAL(0x00542A1F, u8)
#define g_Unk_5423EC      RE_GLOBAL(0x005423EC, u8)
#define g_CutsceneDelay   RE_GLOBAL(0x00543038, f32)
#define g_Time            RE_GLOBAL(0x00543040, f32)
#define g_Unk_543074      RE_GLOBAL(0x00543074, u32)
#define g_Unk_54307E      RE_GLOBAL(0x0054307E, u8)
#define g_SelectedLevel   RE_GLOBAL(0x005430A5, u8)             // set by the menus; above 100: that much less
#define g_ObjLists        RE_ARRAY(0x005430A8, ObjId)           // [21]
#define g_InCutscene      RE_GLOBAL(0x005430FC, u8)
#define g_Unk_543100      RE_GLOBAL(0x00543100, f32)
#define g_DelayedCutscene RE_GLOBAL(0x00543104, u8)
#define g_LevelResGroup   RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId    RE_GLOBAL(0x00543298, u32)
#define g_LowMemory       RE_GLOBAL(0x00543418, u8)
#define g_Unk_543419      RE_GLOBAL(0x00543419, u8)
#define g_AppUnk_5423f4   RE_GLOBAL(0x005423F4, u8)
#define g_TextTableLoaded RE_GLOBAL(0x0054303C, u8)
#define g_InputDevices    RE_GLOBAL(0x005423F8, GsysInputDevices)
#define g_JoystickBuffer  RE_ADDR(0x005433A8)
#define g_KeyboardBuffer  RE_ADDR(0x00542A20)
#define g_MouseBuffer     RE_ADDR(0x00542F58)
#define g_Gravity         RE_GLOBAL(0x005423F0, f32)
#define g_StartActor      RE_GLOBAL(0x00543800, u8*)
#define g_ModelChromeMaterial RE_GLOBAL(0x00543D34, u16)       // 0xffff = none
#define g_ModelEnvMaterial RE_GLOBAL(0x00543D3C, u16)
#define g_PlayersPtr      RE_ADDR(0x0054C558)
#define g_PlayerObjIds    RE_ARRAY(0x0054C708, u32)             // [2]
#define g_PlayerLives     RE_GLOBAL(0x0054C710, s32)
#define g_GameConfig      RE_GLOBAL(0x0054C700, u8*)
#define g_LevelFile       RE_GLOBAL(0x0054C4B8, u8*)
#define g_NumStreaming    RE_GLOBAL(0x0054698C, u16)
#define g_LightSet        RE_GLOBAL(0x0055B618, u8*)
#define g_Unk_55B6FC      RE_GLOBAL(0x0055B6FC, f32)
#define g_Unk_55B704      RE_GLOBAL(0x0055B704, f32)
#define g_ScreenOverlay   RE_GLOBAL(0x00555F48, HalBitmap*)
#define g_BeforeFlipFn    RE_GLOBAL(0x005F5288, void*)
#define g_StartCraft      RE_ARRAY(0x005216BC, u8)              // [20] by level
#define g_LevelCutscenes  RE_ARRAY(0x005216D0, s8)              // [level][4] number + 1, -1 ends

// Menus, title pages, speech
RE_FUNC(0x004BF280, void, __cdecl, Title_CopyrightPage, (void));
RE_FUNC(0x004BFD60, void, __cdecl, Title_Logos, (void));
RE_FUNC(0x004B10E0, u8, __cdecl, Title_Run, (void));                       // nonzero: leave the game
RE_FUNC(0x004B2940, u8, __cdecl, Menu_AfterLevel, (void));                 // nonzero: leave the game
RE_FUNC(0x004B6650, void, __fastcall, Menu_Unk_4B6650, (u8 a));
RE_FUNC(0x004C03F0, void, __cdecl, Credits_Unk_4C03F0, (void));
RE_FUNC(0x004BFCF0, void, __cdecl, Title_Unk_4BFCF0, (void));
RE_FUNC(0x004BF930, void, __fastcall, Title_DrawBorder, (u8 which, HalView* view));
RE_FUNC(0x004C5AC0, void, __cdecl, Profile_Unk_4C5AC0, (void));
RE_FUNC(0x004C5BE0, void, __fastcall, Profile_Reset, (u8 slot, const char* name));
RE_FUNC(0x004C6960, void, __cdecl, Unk_4C6960, (void));
RE_FUNC(0x004C6980, void, __cdecl, Unk_4C6980, (void));
RE_FUNC(0x004A98B0, u8, __fastcall, Speech_Init, (u8 a, u8 b));
RE_FUNC(0x004A9990, void, __cdecl, Speech_Shutdown, (void));
RE_FUNC(0x004A9E00, void, __stdcall, Speech_Update, (f32 dt));
RE_FUNC(0x004AA5E0, void, __cdecl, Speech_Unk_4AA5E0, (void));
RE_FUNC(0x004AA3E0, void, __fastcall, Speech_LoadTexts, (const char* name, u8 a));
RE_FUNC(0x004AA590, void, __cdecl, Speech_Unk_4AA590, (void));
RE_FUNC(0x004AA2C0, void, __cdecl, Speech_Unk_4AA2C0, (void));
RE_FUNC(0x004AABA0, void, __fastcall, Speech_Draw, (HalView* view));
RE_FUNC(0x004AAC20, void, __stdcall, Speech_Unk_4AAC20, (f32 dt));
RE_FUNC(0x004A33D0, u32, __cdecl, Unk_4A33D0, (void));
// Level
RE_FUNC(0x0047FEF0, void, __fastcall, Level_Change, (u32 level));
RE_FUNC(0x00480140, void, __fastcall, Sky_Create, (HalNode* node));
RE_FUNC(0x00480590, void, __cdecl, Level_RemoveSomeActors, (void));
RE_FUNC(0x004A25C0, void, __cdecl, Explosion_LoadTextures, (void));
RE_FUNC(0x004896F0, void, __fastcall, Players_Init, (void* p));
RE_FUNC(0x0048A580, void*, __thiscall, Players_Create, (void* p, u32 n, u32 craft));
RE_FUNC(0x0048A4C0, void, __thiscall, Players_ApplyCheats, (void* p, s32 n));
RE_FUNC(0x0048ACD0, void, __thiscall, Players_Remove, (void* p, s32 n));
RE_FUNC(0x0048DFF0, void, __fastcall, Craft_GetHudFrame, (u8* config, f32* out));
RE_FUNC(0x004E2C70, void, __fastcall, Craft_DrawHud, (u8 unit, DrawView* views, f32* frame));
RE_FUNC(0x00439AA0, void, __cdecl, Room_InitGlobal, (void));
RE_FUNC(0x00439B60, void, __cdecl, Nop_439B60, (void));
RE_FUNC(0x00439B80, void, __cdecl, Nop_439B80, (void));
RE_FUNC(0x00439BA0, void, __cdecl, Nop_439BA0, (void));
RE_FUNC(0x00439BC0, void, __cdecl, Nop_439BC0, (void));
RE_FUNC(0x00438E30, void, __cdecl, Unk_438E30, (void));
RE_FUNC(0x00438E50, void, __cdecl, Unk_438E50, (void));
RE_FUNC(0x0043A9C0, void, __fastcall, Room_Load, (u32 level));
RE_FUNC(0x0043AE90, void, __fastcall, Room_SetStart, (const ObjFrame* frame));
RE_FUNC(0x0043AED0, void, __cdecl, Room_Free, (void));
RE_FUNC(0x0043D240, HalNode*, __fastcall, Room_Draw, (DrawView* views));
RE_FUNC(0x0043F420, u32, __fastcall, Script_Run, (u8* script, u8 a, u32 b, u32 c));
// AI, camera, songs
RE_FUNC(0x004417D0, void, __cdecl, Ai_Update, (void));
RE_FUNC(0x00441820, void, __cdecl, Ai_Unk_441820, (void));
RE_FUNC(0x00448E50, void, __cdecl, Unk_448E50, (void));
RE_FUNC(0x00448E80, void, __cdecl, Unk_448E80, (void));
RE_FUNC(0x00448EF0, void, __fastcall, Unk_448EF0, (UpdateMsg* msg));
RE_FUNC(0x0044ADB0, void, __fastcall, Camera_Start, (u32 player, u8 mode, ObjId target));
RE_FUNC(0x0044BFB0, void, __cdecl, Unk_44BFB0, (void));
RE_FUNC(0x0044C020, void, __cdecl, Nop_44C020, (void));
RE_FUNC(0x0044C450, void, __stdcall, Camera_Update, (f32 dt));
RE_FUNC(0x0044C840, ModelCamera*, __fastcall, Camera_Get, (s32 player));
RE_FUNC(0x0044C870, HalView*, __fastcall, Camera_SetupView, (s32 a, s32 b, u32 centerX, u32 centerY, u32 w, u32 h));
RE_FUNC(0x00454D90, void, __cdecl, Unk_454D90, (void));
RE_FUNC(0x00454ED0, void, __cdecl, Unk_454ED0, (void));
RE_FUNC(0x00454F10, void, __cdecl, Audio_UpdateListener, (void));
RE_FUNC(0x00455450, void, __stdcall, Unk_455450, (f32 dt));
RE_FUNC(0x00455720, void, __stdcall, Unk_455720, (f32 dt));
RE_FUNC(0x00455DB0, void, __cdecl, Unk_455DB0, (void));
RE_FUNC(0x00455E30, void, __cdecl, Unk_455E30, (void));
RE_FUNC(0x00455E60, void, __cdecl, Unk_455E60, (void));
RE_FUNC(0x00455EB0, void, __cdecl, Unk_455EB0, (void));
RE_FUNC(0x00455FE0, void, __cdecl, Unk_455FE0, (void));
RE_FUNC(0x00456000, void, __stdcall, Unk_456000, (f32 dt));
RE_FUNC(0x00456CA0, void, __fastcall, Unk_456CA0, (u16 a, u8 b, u8 c));
RE_FUNC(0x00457EE0, void, __cdecl, Unk_457EE0, (void));
RE_FUNC(0x00459730, void, __cdecl, Unk_459730, (void));
RE_FUNC(0x004598D0, void, __fastcall, Unk_4598D0, (DrawView* views, f32 dt));
RE_FUNC(0x0045AB80, void, __cdecl, Unk_45AB80, (void));
RE_FUNC(0x0045ABB0, void, __cdecl, Unk_45ABB0, (void));
RE_FUNC(0x0045F710, void, __fastcall, Unk_45F710, (void* p));
RE_FUNC(0x0046F370, void, __cdecl, Unk_46F370, (void));
RE_FUNC(0x0046F3A0, void, __stdcall, Unk_46F3A0, (f32 dt));
RE_FUNC(0x0046F750, void, __fastcall, Unk_46F750, (DrawView* views));
RE_FUNC(0x00472A30, void, __cdecl, Ground_Load, (void));
RE_FUNC(0x00472DF0, void, __cdecl, Ground_Free, (void));
RE_FUNC(0x00476DB0, void, __fastcall, Ground_Draw, (DrawView* views));
RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const ObjFrame* frame));
RE_FUNC(0x00478F70, void, __cdecl, Ground_DrawLate, (void));
RE_FUNC(0x0047A490, void, __stdcall, Sky_Update, (f32 dt));
RE_FUNC(0x004A1560, void, __cdecl, Debris_DrawPending, (void));
// Effects, cutscenes
RE_FUNC(0x004CF1A0, void, __cdecl, Unk_4CF1A0, (void));
RE_FUNC(0x004CF300, void, __cdecl, Unk_4CF300, (void));
RE_FUNC(0x004DD2B0, void, __fastcall, Unk_4DD2B0, (UpdateMsg* msg));
RE_FUNC(0x004E4030, u8*, __cdecl, LightSet_Create, (void));
RE_FUNC(0x004E4250, HalLight*, __fastcall, LightSet_Collect, (u8* set, DrawView* views));
RE_FUNC(0x004E5020, void, __stdcall, Unk_4E5020, (f32 dt));
RE_FUNC(0x004E6560, void, __stdcall, Unk_4E6560, (f32 dt));
RE_FUNC(0x004E6650, void, __stdcall, Unk_4E6650, (f32 dt));
// ghidra: off
RE_FUNC(0x004E6830, x87_ret, __cdecl, Cutscene_TimeLeft, (void));
// ghidra: on
RE_FUNC(0x004E7C30, void, __fastcall, Cutscene_Start, (u32 number));
RE_FUNC(0x004E8180, void, __cdecl, Cutscene_Stop, (void));
RE_FUNC(0x004E8490, void, __stdcall, Cutscene_Update, (f32 dt));
RE_FUNC(0x004E9AB0, void, __cdecl, Unk_4E9AB0, (void));
RE_FUNC(0x004E9B20, void, __cdecl, Unk_4E9B20, (void));
RE_FUNC(0x004E9F40, void, __cdecl, Unk_4E9F40, (void));
RE_FUNC(0x004EA210, void, __fastcall, Unk_4EA210, (s32 a, u8 b, u8 c));
RE_FUNC(0x004EA9D0, void, __fastcall, Unk_4EA9D0, (UpdateMsg* msg));
RE_FUNC(0x004EB8D0, void, __fastcall, Unk_4EB8D0, (DrawView* views));
// Platform layer
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* obj));
RE_FUNC(0x0040D5D0, void, __cdecl, hal_ShutdownCommon, (void));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetEnvCentre, (const HalVec3* centre, f32 scale));
RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
RE_FUNC(0x004273F0, u32, __cdecl, gsys_GetPhysicalMemory, (void));

RE_FUNC(0x004AA320, void, __cdecl, Speech_BeginHold, (void));
RE_FUNC(0x004AA350, void, __cdecl, Speech_EndHold, (void));

// The screen size asked for: 0 = width, 1 = height.
s32 __fastcall App_GetVideoSize(s32 which)
{
    if (which == 0)
        return RE_GLOBAL(0x005215A2, s16);
    if (which == 1)
        return RE_GLOBAL(0x005215A4, s16);
    return 0;
}
RE_HOOK(0x0042C020, App_GetVideoSize);

void __cdecl Nop_42C430(void)
{
}
RE_HOOK(0x0042C430, Nop_42C430);

typedef void (__thiscall *CtorFn)(void* object);

// Made by the compiler for arrays of objects.
void __stdcall Array_Construct(u8* array, s32 size, s32 count, CtorFn ctor)
{
    while (--count >= 0) {
        ctor(array);
        array += size;
    }
}
RE_HOOK(0x0042C450, Array_Construct);

u8 re_GetStartLevel(void);                  // re/startlevel.c

// The game thread. Never returns.
void __stdcall Game_ThreadMain(GsysThread* thread)
{
    HalVec3 envCentre;
    char name[0x10];

    g_GameThreadId = *(u32*)thread;
    g_LevelResGroup = -1;
    g_LowMemory = gsys_GetPhysicalMemory() <= 0x400000;
    if (TextTable_Load("lngm.dat")) {
        g_AppUnk_5423f4 = 1;
        g_TextTableLoaded = 1;
    }
    gsys_GetInputDeviceInfo(&g_InputDevices);
    Ctrl_DetectPovs();
    gsys_SetInputBuffer(2, (void*)g_JoystickBuffer);
    gsys_SetInputBuffer(3, (void*)g_KeyboardBuffer);
    gsys_SetInputBuffer(4, (void*)g_MouseBuffer);
    Ctrl_Init();
    Random_SetSeed(1);
    Profile_Unk_4C5AC0();
    Profile_Reset(0, "DBG");
    Nop_42C430();
    g_LoopFlags = 0;
    if (re_GetStartLevel() != 0) {          // a test run
        g_SelectedLevel = re_GetStartLevel();
    } else {
        Title_CopyrightPage();
        Title_Logos();
        if (Title_Run())
            hal_ShutdownCommon();
    }

    for (;;) {
        if (g_SelectedLevel == 21)
            g_LoopFlags |= LOOP_CUTSCENES;
        Level_Change(g_SelectedLevel);
        g_LevelResGroup = gsys_RegisterResource("data");
        g_ModelChromeMaterial = Texture_LoadResource("genrc/chrome", NULL, 0x3000040);
        sprintf(name, "genrc/em%02d", g_StartLevel);
        u16 env = Texture_LoadResource(name, NULL, 0x3000040);
        envCentre.x = 0.0f;
        envCentre.y = 1.0f;
        envCentre.z = 0.0f;
        g_ModelEnvMaterial = env;
        hal_SetEnvCentre(&envCentre, 4.0f);
        Node_InitPool();
        Obj_InitPool();
        Room_InitGlobal();
        Model_InitSystem(g_ModelChromeMaterial, g_ModelEnvMaterial);
        TextSet_ResetAll();
        g_Stats.lives = 3;
        Players_Init((void*)g_PlayersPtr);
        Unk_454D90();
        Speech_Init(0, g_Unk_54307E);
        Speech_Unk_4AA5E0();
        Unk_4A33D0();
        for (int i = 0; i < 21; i++)
            g_ObjLists[i] = List_Create(NULL);
        for (int i = 0; i < 4; i++)
            g_LevelFlags[i] = 0;
        memset(g_LevelCounters, 0, 0x80 * sizeof(s32));
        g_TimersActive = 0;
        g_TimersExpired = 0;
        g_Gravity = 30.0f;
        Random_SetSeed(1);

        GameLoop_Init();
        GameLoop_Run();
        Nop_439B60();
        GameLoop_Shutdown();
        Speech_Shutdown();
        gsys_UnregisterResource(g_LevelResGroup);

        if (g_StartLevel == 21)
            g_LoopFlags &= ~(LOOP_CUTSCENES | LOOP_UNK20000);
        u32 cutscenes = g_LoopFlags & LOOP_CUTSCENES;
        if (!cutscenes && g_StartLevel == 12 && g_Stats.complete) {
            g_SelectedLevel++;                  // the hangar leads into the next part at once
            continue;
        }
        if (!cutscenes && g_StartLevel == 13 && !g_Stats.complete)
            g_SelectedLevel--;
        if (cutscenes) {
            if ((g_LoopFlags & LOOP_UNK20000) == 0) {
                Menu_Unk_4B6650(1);
                g_LoopFlags &= ~LOOP_CUTSCENES;
                if ((g_LoopFlags & LOOP_UNK20000) == 0) {
                    Credits_Unk_4C03F0();
                    Title_Logos();
                }
            }
            g_SelectedLevel = 1;
            g_LoopFlags &= ~(LOOP_CUTSCENES | LOOP_UNK20000);
            if (Title_Run())
                hal_ShutdownCommon();
        } else if (Menu_AfterLevel()) {
            hal_ShutdownCommon();
        }
        if (g_SelectedLevel > 100)
            g_SelectedLevel -= 100;
    }
}
RE_HOOK(0x0042C050, Game_ThreadMain);

// Before the picture is shown.
void __cdecl GameLoop_BeforeFlip(void)
{
    Debris_DrawPending();
    if (g_HasGround)
        Ground_DrawLate();
}
RE_HOOK(0x0042DDE0, GameLoop_BeforeFlip);

// Ends the level.
void __fastcall GameLoop_RequestEnd(u8 complete)
{
    g_Stats.complete = complete;
    if ((g_EndFlags & (END_REQUESTED | END_FADING)) == 0)
        g_EndFlags |= END_REQUESTED;
}
RE_HOOK(0x0042DEF0, GameLoop_RequestEnd);

u32 __cdecl GameLoop_IsEnding(void)
{
    return (g_EndFlags & (END_REQUESTED | END_FADING)) != 0;
}
RE_HOOK(0x0042DF20, GameLoop_IsEnding);

void __cdecl GameLoop_Init(void)
{
    char name[0x20];
    u32 flags = 0;

    g_DrawBorder0 = 0;
    g_DrawBorder1 = 0;
    g_LoopMode = 0;
    if (g_LoopFlags & LOOP_CUTSCENES)
        flags = LOOP_CUTSCENES;
    else if (g_Unk_543074 & 0x40000)
        flags = 0x40000;
    g_LoopRequests = 0;
    g_BlankFrames = 0;
    g_LoopFlags = flags;
    g_Unk_5438C9 = 0;
    g_Unk_5438CA = 0;
    g_InCutscene = 0;
    g_DelayedCutscene = 0;
    g_CutsceneDelay = 0.0f;
    g_StartDelay = 0.0f;
    g_Unk_542A1F = 0;
    g_Unk_543100 = 0.0f;
    Unk_4E6600_Reset();
    Unk_438E30();
    Unk_4E6340_ClearSet();
    memset(&g_Stats, 0, sizeof(g_Stats));
    g_Stats.lives = 3;
    Weapons_ClearUnk54ccc0();
    Unk_45F710((void*)RE_ADDR(0x00549AF8));
    Unk_45AB80();
    Unk_46F370();

    if (g_StartLevel == 1 || g_StartLevel == 15 || g_StartLevel == 18 || g_StartLevel == 21) {
        g_LevelHasRooms = 1;
        g_HasGround = 0;
    } else {
        g_LevelHasRooms = 0;
        g_HasGround = 1;
    }
    if (g_StartLevel == 6 || g_StartLevel == 16 || g_StartLevel == 20) {
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        if (g_StartLevel != 20) {
            g_HasGround = 0;
        } else {
            g_BorderFromTime = 0.0f;
            g_BorderToTime = 0.0f;
            for (int i = 0; i < 3; i++) {
                g_BorderTo[i] = 0xff;
                g_BorderFrom[i] = 0xff;
            }
        }
    }

    Explosion_LoadTextures();
    Unk_4CF1A0();
    Particle_InitPool();
    Weapons_Init();
    Sfx_Init();
    Sfx_InitWater();
    g_LightSet = LightSet_Create();
    Unk_4E9AB0();
    Ground_Load();
    Sky_Create(&g_LevelSky);
    if (g_LevelHasRooms)
        Room_Load(g_StartLevel);
    g_WorldObj = Obj_Create((void*)RE_ADDR(0x00402031), NULL, 4, 100);
    Ai_Unk_441820();
    sprintf(name, "level/l%02d", g_StartLevel);
    L3d_Load(name);
    Unk_448E50();
    g_StartActor = (u8*)L3d_FindByName("player_StartPosition");
    Unk_457EE0();
    g_LevelScript = g_StartActor + *(u32*)(g_StartActor + 0x70);
    if (g_LevelHasRooms)
        Room_SetStart((const ObjFrame*)(g_StartActor + 0x10));
    if (g_HasGround)
        Ground_SetStart((const ObjFrame*)(g_StartActor + 0x10));
    Stream_StartThread();
    Unk_455EB0();
    Unk_44BFB0();
    Ctrl_Init();
    Players_Init((void*)g_PlayersPtr);
    Players_Create((void*)g_PlayersPtr, 0, g_StartLevel < 20 ? g_StartCraft[g_StartLevel] : 4);
    ObjId player = g_PlayerObjIds[0];
    *(ObjId*)((u8*)L3d_FindByName("player_StartPosition") + 0x38) = player;
    Camera_Start(0, 1, player);
    Audio_UpdateListener();
    Unk_455DB0();
    Speech_LoadTexts("txt_game", 0);
    g_LoopFlags &= ~0x100;
    Hud_Create();
    Unk_4E9B20();
    Secondary_InitFromConfig(0, 1);
    Speech_Unk_4AA5E0();
    Unk_4E9F40();
    g_EndFlags = 0;
    Level_RemoveSomeActors();
    Players_ApplyCheats((void*)g_PlayersPtr, 0);
    g_BeforeFlipFn = (void*)RE_ADDR(0x0042DDE0);
    Unk_4C6960();
    if (g_StartLevel == 20)
        Title_Unk_4BFCF0();

    if ((g_LoopFlags & LOOP_CUTSCENES) == 0)
        return;
    if (g_StartLevel == 21) {
        Unk_456CA0(0x44, 1, 0x7f);
        g_LoopFlags &= ~LOOP_CUTSCENES;
        Script_Run(g_LevelScript, 0, 0, 0);
        g_LoopFlags |= LOOP_CUTSCENES;
    } else if (g_StartLevel == 20) {
        Cutscene_Start(0);
    } else {
        g_CutsceneIndex = 0;
        Cutscene_Start(g_LevelCutscenes[g_StartLevel * 4] - 1);
        if (g_LevelCutscenes[g_CutsceneIndex + g_StartLevel * 4 + 1] == -1)
            GameLoop_RequestEnd(0);
        Unk_456CA0(0x43, 1, 0x7f);
    }
}
RE_HOOK(0x0042C490, GameLoop_Init);

void __cdecl GameLoop_Shutdown(void)
{
    Unk_4C6980();
    for (s32 i = 0; i < 2; i++)
        Players_Remove((void*)g_PlayersPtr, i);
    g_BeforeFlipFn = NULL;
    Speech_Unk_4AA590();
    Unk_455FE0();
    Unk_459730();
    Weapons_Shutdown();
    Unk_4CF300();
    Unk_438E50();
    Unk_455E60();
    Unk_45ABB0();
    if (g_LevelHasRooms)
        Room_Free();
    g_LevelHasRooms = 0;
    if (g_HasGround)
        Ground_Free();
    g_HasGround = 0;
    Unk_4E4200_Free();
    Nop_44C020();
    Obj_ShutdownPool();
    Unk_448E80();
    Node_ShutdownPool();
    Model_FreeAll();
    sndSilence();
    while (!sndIsIdle())
        ;
}
RE_HOOK(0x0042DE10, GameLoop_Shutdown);

void __cdecl GameLoop_OnPause(void)
{
    if ((g_LoopFlags & LOOP_SLOW) || g_InCutscene || g_Unk_542A1F || (g_LoopFlags & LOOP_UNK1000)
        || (g_EndFlags & (END_REQUESTED | END_FADING)) || g_StartDelay > 0.0f || (g_LoopFlags & LOOP_CUTSCENES))
        return;
    g_PauseSetUnk200 = (g_LoopFlags & LOOP_UNK200) == 0;
    g_LoopFlags |= LOOP_PAUSED | LOOP_UNK200;
    g_LoopMode = LOOPMODE_PAUSED;
    sndVolume2(0x32, 500, 0xfd);
    sndVolume2(0, 500, 0xfe);
    Speech_BeginHold();
    gsys_FFStopAll(0);
    Secondary_StopAll();
}
RE_HOOK(0x0042DF40, GameLoop_OnPause);

void __cdecl GameLoop_OnUnpause(void)
{
    if (g_LoopMode != LOOPMODE_PAUSED)
        return;
    g_LoopFlags &= ~LOOP_PAUSED;
    g_LoopMode = 0;
    if (g_PauseSetUnk200)
        g_LoopFlags &= ~LOOP_UNK200;
    sndVolume2(0x7f, 500, 0xfd);
    sndVolume2(0x7f, 500, 0xfe);
    Speech_EndHold();
    gsys_FFStub_424d00();
    g_LoopRequests &= ~0x20;
}
RE_HOOK(0x0042E020, GameLoop_OnUnpause);

// Draws the lists of a view: sky and ground, the scene, the water of a level that has it, and what
// comes over the scene.
void __fastcall GameLoop_DrawView(DrawView* dv)
{
    HalView* view = dv->view;

    if (g_StartDelay > 0.0f) {
        g_BlankFrames = 6;
        g_StartDelay = 0.0f;
    }
    if (g_BlankFrames > 0) {
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        view->root = NULL;
        view->bitmaps = NULL;
        view->overlays = NULL;
        hal_RenderView(view);
        if (g_BlankFrames < 5) {
            Nop_439BC0();
            Stream_Flush();
            Nop_439BA0();
        }
        g_BlankFrames--;
        return;
    }

    switch (g_StartLevel) {
    case 6:
    case 8:
    case 16:
    case 18:
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        break;
    case 20:
        if (!g_LowMemory) {
            if (g_Time < 18.3f)
                g_Unk_543419 = 0;
            else
                g_Unk_543419 = !(g_Time > 26.8f);
        }
        if (g_Time > 22.5f)
            g_NoSky = 1;
        long double span = (long double)g_BorderToTime - g_BorderFromTime;
        if (g_Time < g_BorderToTime && span != 0.0f) {
            // Quirk: the limit is 100, not 1.
            long double k = ((long double)g_Time - g_BorderFromTime) / span;
            if (k > 100.0f)
                k = 100.0f;
            else if (k < 0.0f)
                k = 0.0f;
            u8 rgb[3];
            for (int i = 0; i < 3; i++)
                rgb[i] = (u8)((s32)((g_BorderTo[i] - g_BorderFrom[i]) * k) + g_BorderFrom[i]);
            hal_SetBorderColor(rgb[0], rgb[1], rgb[2]);
        } else {
            hal_SetBorderColor(g_BorderTo[0], g_BorderTo[1], g_BorderTo[2]);
        }
        hal_SetBorderFlagA(1);
        break;
    default:
        hal_SetBorderFlagA(0);
        break;
    }
    if (g_LoopFlags & LOOP_UNK2000) {
        hal_SetBorderFlagA(1);
        hal_SetBorderFlagB(1);
        hal_SetBorderFlagC(1);
    }

    HalBitmap* bitmaps = view->bitmaps;
    HalBitmap* overlays = view->overlays;
    hal_SetBorderFlagA(1);
    hal_SetBorderFlagC(1);
    hal_SetBorderFlagB(1);
    view->root = dv->lists[0];
    view->bitmaps = NULL;
    view->overlays = NULL;
    hal_RenderView(view);
    hal_FinishView();

    view->bitmaps = NULL;
    view->root = dv->lists[1];
    view->overlays = NULL;
    hal_SetBorderFlagA(0);
    hal_RenderView(view);
    hal_FinishView();

    if (g_Unk_5423EC && (g_LoopFlags & LOOP_UNK2000) == 0) {
        view->root = dv->lists[2];
        HalObject* object = view->root->data->objects;
        object->solidDL = object->transDL;
        view->root->next = NULL;
    }
    view->root = dv->lists[3];
    hal_RenderView(view);
    if (g_DrawBorder0)
        Title_DrawBorder(0, view);
    if (g_DrawBorder1)
        Title_DrawBorder(1, view);
    hal_FinishView();

    if (g_ScreenOverlay != NULL) {
        g_ScreenOverlay->next = overlays;
        view->overlays = g_ScreenOverlay;
    } else {
        view->overlays = overlays;
    }
    view->bitmaps = bitmaps;
    view->root = dv->lists[5];
    HalMatrix saved = view->view;
    hal_MtxIdentity(&view->view);
    hal_RenderView(view);
    view->view = saved;
}
RE_HOOK(0x0042D980, GameLoop_DrawView);

// A node at the camera with an empty object, which the frame's effects fill.
static void SetupViewNode(HalNode* node, HalNodeData* data, HalObject* object, const HalVec3* pos, f32 scale)
{
    node->children = NULL;
    node->prev = NULL;
    node->next = NULL;
    node->data = data;
    data->objects = object;
    hal_MtxSetScale(&data->local, scale, scale, scale);
    hal_MtxAddTranslation(&data->local, pos->x, pos->y, pos->z);
    object->source = NULL;
    object->next = NULL;
    object->flags = 0x41000000;
    object->renderFlags = 0;
    object->lights = NULL;
    object->prims = NULL;
    hal_ClearObjectViewFlags(object);
}

static void SendToLists(s32 msg, void* data)
{
    static const u8 lists[] = {1, 4, 7, 10, 11, 12};
    for (int i = 0; i < 6; i++)
        msg_SendToList(g_ObjLists[lists[i]], msg, data);
}

static void UpdateTimers(f32 dt)
{
    u32 active = g_TimersActive;
    if (active == 0)
        return;
    u32 expired = g_TimersExpired;
    for (int i = 0; (g_TimersActive >> i) != 0; i++) {
        if ((g_TimersActive & (1u << i)) == 0)
            continue;
        long double left = (long double)g_Timers[i] - dt;
        g_Timers[i] = hal_Rounded(left);
        if (left < 0.0f) {
            expired |= 1u << i;
            active &= ~(1u << i);
        }
        if (i == 31)
            break;
    }
    g_TimersActive = active;
    g_TimersExpired = expired;
}

// Shown while the level is still running or its last cutscene has at most 1.5 s to go.
static int CanFadeOut(void)
{
    return !g_InCutscene || !(Cutscene_TimeLeft() > 1.5f);
}

typedef enum { FRAME_GO_ON, FRAME_SKIP, FRAME_END } FrameResult;

// One step of a level that is not paused.
static FrameResult UpdateLevel(UpdateMsg* msg, f32 realDt, int firstFrame)
{
    f32 dt = msg->dt;

    if (g_Unk_542A1F)
        Unk_4E6560(dt);
    if (!g_InCutscene && !firstFrame) {
        UpdateTimers(dt);
        if (g_LevelScript != NULL)
            Script_Run(g_LevelScript, 0, 0, 0);
        Ai_Update();
    }
    if (g_LoopFlags & LOOP_CUTDELAY) {
        long double left = (long double)g_CutsceneDelay - dt;
        g_CutsceneDelay = hal_Rounded(left);
        if (!(left > 0.0f)) {
            g_LoopFlags &= ~0xc000;
            Cutscene_Start(g_DelayedCutscene);
        }
    }
    if (g_Unk_5423EC)
        Sky_Update(realDt);

    if (g_InCutscene) {
        Cutscene_Update(dt);
        if (!g_InCutscene) {
            g_Unk_543100 = 0.0f;
            if (g_EndFlags & (END_REQUESTED | END_FADING)) {
                sndVolume(0, 1000, 0xff);
                return FRAME_END;
            }
            if (g_LoopFlags & LOOP_CUTSCENES) {
                if (g_StartLevel == 20 || g_StartLevel == 21)
                    return FRAME_END;
                g_CutsceneIndex++;
                s8 number = g_LevelCutscenes[g_CutsceneIndex + g_StartLevel * 4];
                if (number == -1)
                    return FRAME_END;
                Cutscene_Start(number - 1);
                if (!g_InCutscene)
                    return FRAME_END;
                if (g_LevelCutscenes[g_CutsceneIndex + g_StartLevel * 4 + 1] == -1)
                    GameLoop_RequestEnd(0);
                return FRAME_SKIP;
            }
        }
    }

    if ((g_EndFlags & END_REQUESTED) && CanFadeOut()) {
        u8 black[4] = {0, 0, 0, 0xff};
        u32 colour;
        memcpy(&colour, black, 4);
        sndVolume(0, 1000, 0xff);
        Speech_Unk_4AA2C0();
        Hud_SetValue(&colour, 0x3f800000);      // 1.0f
        g_EndFadeTime = 1.1f;
        g_EndFadeFrames = 3;
        g_EndFlags = (g_EndFlags & ~END_REQUESTED) | END_FADING;
    }
    if ((g_EndFlags & END_FADING) && CanFadeOut()) {
        long double left = (long double)g_EndFadeTime - dt;
        g_EndFadeTime = hal_Rounded(left);
        if (left < 0.0f && --g_EndFadeFrames == 0) {
            if (g_InCutscene)
                Cutscene_Stop();
            return FRAME_END;
        }
    }

    Unk_46F3A0(dt);
    msg_SendToList(g_ObjLists[13], MSG_UPDATE, msg);
    if (!g_InCutscene && (g_LoopFlags & LOOP_CUTSCENES) == 0)
        msg_SendToList(g_ObjLists[0], MSG_UPDATE, msg);
    SendToLists(MSG_UPDATE, msg);
    Unk_448EF0(msg);
    FxScroll_Update(msg->dt);
    if (g_StartLevel == 21)
        Unk_4DD2B0(msg);
    Unk_455720(msg->dt);
    Unk_455E30();
    Zone_UpdateList(g_StartActor, *(const HalVec3**)(g_GameConfig + 0x6c));
    if (!g_InCutscene)
        Spawn_Update();
    Camera_Update(dt);
    Obj_UpdateNew(&msg->dt);
    Unk_455450(dt);
    Unk_456000(dt);
    Speech_Update(dt);
    return FRAME_GO_ON;
}

// Collects what is to be seen and draws the frame.
static void DrawFrame(f32 dt, HalVec3* envCentre)
{
    DrawView* dv = g_DrawViews;

    Unk_4E4230_Clear(g_LightSet);
    hal_Nop_406990();
    hal_BeginFrame();
    dv[0].camera = Camera_Get(0);
    dv[1].camera = Camera_Get(1);
    if (g_LoopMode != LOOPMODE_PAUSED) {
        envCentre->x = hal_Rounded(sinl(g_Time) * 0.0625f);
        envCentre->y = hal_Rounded(cosl(g_Time) * 0.0625f);
        envCentre->z = hal_Rounded(sinl((long double)g_Time * 1.100000023841858) * 0.0625f);
        hal_SetEnvCentre(envCentre, (g_LoopFlags & LOOP_UNK1000) ? 2.0f : 4.0f);
    }
    dv[0].view = Camera_SetupView(0, 0, g_ScreenWidth >> 1, g_ScreenHeight >> 1, g_ScreenWidth, g_ScreenHeight);
    dv[1].view = NULL;
    for (int i = 0; i < 2; i++) {
        if (dv[i].view == NULL)
            continue;
        memset(dv[i].lists, 0, sizeof(dv[i].lists));
        SetupViewNode(&dv[i].farNode, &dv[i].farData, &dv[i].farObject, &dv[i].camera->pos, 16.0f);
        SetupViewNode(&dv[i].nearNode, &dv[i].nearData, &dv[i].nearObject, &dv[i].camera->pos, 4.0f);
    }
    if (g_Unk_5423EC && (g_LoopFlags & LOOP_UNK2000) == 0)
        dv->lists[3] = &g_LevelSky;
    g_DrawDt = dt;

    HalNode* roomNode = NULL;
    if ((g_LoopFlags & LOOP_UNK2000) == 0) {
        if (g_LevelHasRooms) {
            roomNode = Room_Draw(dv);
        } else {
            Unk_4E5020(dt);
            if (g_HasGround)
                Ground_Draw(dv);
            HalLight* lights = LightSet_Collect(g_LightSet, dv);
            dv->view->lights = lights;
        }
    }
    Speech_Draw(dv->view);
    if (!g_InCutscene && (g_LoopFlags & LOOP_UNK1000) == 0 && (*(u32*)(g_GameConfig + 0x120) & 0x100000) == 0) {
        f32 frame[12];
        Craft_GetHudFrame(g_GameConfig, frame);
        Craft_DrawHud(0, dv, frame);
    }
    if ((g_LoopFlags & LOOP_UNK2000) == 0) {
        if (!g_InCutscene && (g_LoopFlags & (LOOP_CUTSCENES | LOOP_UNK1000)) == 0)
            msg_SendToList(g_ObjLists[0], MSG_4, dv);
        SendToLists(MSG_4, dv);
        Unk_4598D0(dv, dt);
    }
    if (g_LoopFlags & LOOP_UNK1000)
        Unk_4EB8D0(dv);
    if ((g_LoopFlags & LOOP_UNK1000) == 0)
        msg_SendToList(g_ObjLists[13], MSG_4, dv);

    dv->nearNode.next = &dv->farNode;
    dv->farNode.next = dv->lists[3];
    dv->lists[3] = &dv->nearNode;
    if ((g_LoopFlags & LOOP_UNK2000) == 0) {
        if (g_HasGround) {
            if (!g_NoSky)
                Unk_46F750(dv);
        } else if (g_LevelHasRooms && roomNode != NULL) {
            roomNode->next = dv->lists[1];
            dv->lists[1] = roomNode;
        }
    }
    if (((g_LoopFlags & LOOP_UNK2000) == 0 || (!g_LevelHasRooms && !g_HasGround)) && g_StartLevel != 20
        && g_WorldObj != 0xffff)
        msg_SendToList(g_WorldObj, MSG_4, dv);

    Nop_439BA0();
    GameLoop_BeforeFlip();
    GameLoop_DrawView(dv);
    hal_TerminateFrameDL();
    Nop_439BC0();
    Node_FreePending();
    hal_EndFrame();
}

// Runs the level until it ends.
void __cdecl GameLoop_Run(void)
{
    LARGE_INTEGER freq, now, last;
    HalFrameTiming timing;
    HalVec3 envCentre;
    UpdateMsg msg;

    if (QueryPerformanceFrequency(&freq))
        QueryPerformanceCounter(&last);
    for (int i = 0; i < 25; i++)
        g_FrameTimes[i] = 1.0f / 60.0f;
    g_Unk_543828 = 0;
    sndVolume(0x6e, 0, 0xfd);
    sndVolume(0x6e, 1000, 0xfe);
    if (g_StartLevel != 20 && g_StartLevel != 21 && (g_LoopFlags & LOOP_CUTSCENES) == 0)
        sndVolume2(0, 0, 0xfe);
    g_FrameCount = 0;
    g_Time = 0.0f;
    if (g_StartLevel == 13 && g_HaveSavedStats) {
        g_Stats = g_SavedStats;
        g_Time = 0.0f;
        g_Stats.complete = 0;
    }
    g_HaveSavedStats = 0;
    g_PlayerLives = g_Stats.lives;
    Hud_Reset();
    int firstFrame = 1;
    int started = (g_LoopFlags & LOOP_CUTSCENES) != 0;
    g_StartDelay = 0.5f;
    Unk_454ED0();

    for (;;) {
        hal_GetFrameTiming(&timing);
        f32 dt = timing.totalTime;
        if (QueryPerformanceCounter(&now)) {
            s64 ticks = now.QuadPart < last.QuadPart ? last.QuadPart - now.QuadPart : now.QuadPart - last.QuadPart;
            last = now;
            dt = hal_Rounded((long double)ticks / (long double)freq.QuadPart);
        }
        if (!(dt > 0.0f))
            dt = 1.0f / 60.0f;
        else if (dt > 0.5f)
            dt = 0.5f;
        if (g_BlankFrames != 0) {
            dt = 0.0001f;
        } else if (g_LevelHasRooms && g_NumStreaming != 0) {
            Stream_Flush();
            dt = hal_Rounded((long double)timing.unk_1c + dt);
        }
        f32 realDt = dt;
        if (g_LoopMode != LOOPMODE_PAUSED) {
            g_Time += dt;
            g_Unk_543100 += dt;
        }
        gsys_PollInput();
        if (g_LoopMode != LOOPMODE_PAUSED && (g_LoopFlags & LOOP_UNK1000) == 0)
            Ctrl_Update(dt);
        if (g_LoopFlags & LOOP_SLOW) {
            long double before = (long double)g_Time - dt;
            dt = hal_Rounded((long double)dt * 0.001f);
            g_Time = hal_Rounded(before + dt);
        }
        msg.dt = dt;
        msg.cameras[0] = Camera_Get(0);
        msg.cameras[1] = Camera_Get(1);

        if (!started && (g_LoopFlags & LOOP_CUTSCENES) == 0) {
            if (g_StartLevel != 20 && g_StartLevel != 21 && g_StartLevel != 13)
                Unk_4EA210(0, 0, 1);
            g_StartDelay = 0.2f;
            started = 1;
            firstFrame = 0;
        }
        if (g_LoopMode != LOOPMODE_PAUSED && Ctrl_IsActionPressed(0, 0))
            GameLoop_OnPause();
        if (g_LoopRequests & 0x20)
            GameLoop_OnUnpause();
        Stream_Update(dt);
        Nop_439B80();

        if ((g_LoopFlags & LOOP_PAUSED) == 0) {
            FrameResult result = UpdateLevel(&msg, realDt, firstFrame);
            if (result == FRAME_END)
                break;
            if (result == FRAME_SKIP)
                continue;
        } else if (g_LoopMode == LOOPMODE_PAUSED) {
            msg_SendToList(g_ObjLists[13], MSG_UPDATE, &msg);
        }
        if (g_LoopFlags & LOOP_UNK1000) {
            int notDrawn = (g_LoopFlags & LOOP_UNK2000) != 0;
            Unk_4EA9D0(&msg);
            Unk_456000(dt);
            if ((g_LoopFlags & LOOP_UNK1000) == 0) {
                if (notDrawn && GameLoop_IsEnding())
                    break;
                continue;
            }
        }
        Speech_Unk_4AAC20(dt);
        if (g_Unk_55B6FC != g_Unk_55B704)
            Unk_4E6650(dt);
        DrawFrame(dt, &envCentre);
        firstFrame = 0;
        g_FrameCount++;
    }

    if (g_StartLevel != 13)
        g_Stats.bonusActors = 0;
    g_Stats.time = (s32)((long double)g_Time + 3.45f);
    s32 count = *(s32*)(g_LevelFile + 0x50);
    u8** actors = *(u8***)(g_LevelFile + 0x54);
    for (s32 i = 0; i < count; i++) {
        const u8* a = actors[i];
        if (a[2] == 0 && (*(u32*)(a + 0x3c) & 0x1000) && *(s32*)(a + 0x40) >= 1)
            g_Stats.bonusActors++;
    }
    if (g_StartLevel == 12) {
        g_SavedStats = g_Stats;
        g_SavedTime = g_Time;
        g_HaveSavedStats = 1;
    } else {
        g_HaveSavedStats = 0;
    }

    for (int i = 0; i < 4; i++) {
        hal_Nop_406990();
        hal_BeginFrame();
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        hal_SetBorderFlagC(1);
        hal_SetBorderFlagB(1);
        HalView* view = g_DrawViews[0].view;
        view->bitmaps = NULL;
        view->overlays = NULL;
        view->root = NULL;
        view->lights = NULL;
        hal_RenderView(view);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }
}
RE_HOOK(0x0042C960, GameLoop_Run);
