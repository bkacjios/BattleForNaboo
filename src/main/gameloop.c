// The game thread: title screen, then one level after another; and the loop that runs a level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "gsys/input.h"
#include "hal/hal.h"
#include "main/controller.h"
#include "main/fx_misc.h"
#include "main/fx_scroll.h"
#include "main/collide.h"
#include "main/gameloop.h"
#include "main/room.h"
#include "main/texpool.h"
#include "main/hal_helper.h"
#include "main/lngm.h"
#include "main/model.h"
#include "main/object.h"
#include "main/particle.h"
#include "main/random.h"
#include "main/score.h"
#include "main/sfx.h"
#include "main/textset.h"
#include "ai/loop_slots.h"
#include "craft/players.h"
#include "craft/secondary.h"
#include "musyx/lib.h"
#include "weapons/weapons.h"
#include "world/ground.h"
#include "world/l3d.h"
#include "main/script.h"
#include "main/speech.h"
#include "sound/sound.h"
#include "dx_glue/windowed.h"
#include "dx_glue/screen_size.h"
#include "main/frame_step.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

enum { END_REQUESTED = 1, END_FADING = 2 };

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
RE_VAR(0x00543850, u8*, g_LevelScript);
RE_VAR_DEF(0x00543850, 4, u8*, g_LevelScript);
#define g_LoopFlags       RE_GLOBAL(0x00543854, u32)            // LOOP_
#define g_LoopMode        RE_GLOBAL(0x00543858, u32)            // LOOPMODE_
#define g_FrameTimes      RE_ARRAY(0x0054385C, f32)             // [25]
#define g_ObjectiveNew      RE_GLOBAL(0x005438C9, u8)
#define g_ObjectiveHidden      RE_GLOBAL(0x005438CA, u8)
RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
RE_VAR(0x005438D8, DrawMsg, g_DrawMsg);
RE_VAR_DEF(0x005438D8, 0x294, DrawMsg, g_DrawMsg);
#define g_DrawViews       g_DrawMsg.views                       // [2]
#define g_PauseSet        RE_GLOBAL(0x00543B6C, u8)
#define g_BorderFromTime  RE_GLOBAL(0x00543B74, f32)
#define g_WorldObj        RE_GLOBAL(0x00543B78, ObjId)
#define g_EndFlags        RE_GLOBAL(0x00543B7C, u32)            // END_*
#define g_EndFadeTime     RE_GLOBAL(0x00543B80, f32)
#define g_BorderFrom      RE_ARRAY(0x00543B84, u8)              // [3]
#define g_LoopRequests    RE_GLOBAL(0x00543B88, u32)            // LOOPEV_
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
#define g_InIntro      RE_GLOBAL(0x00542A1F, u8)
#define g_SecondPass      RE_GLOBAL(0x005423EC, u8)
#define g_CutsceneDelay   RE_GLOBAL(0x00543038, f32)
#define g_Time            RE_GLOBAL(0x00543040, f32)
#define g_OptionFlags      RE_GLOBAL(0x00543074, u32)
#define g_SpeechVolume      RE_GLOBAL(0x0054307E, u8)
#define g_SelectedLevel   RE_GLOBAL(0x005430A5, u8)             // set by the menus; above 100: that much less
#define g_ObjLists        RE_ARRAY(0x005430A8, ObjId)           // [21]
#define g_InCutscene      RE_GLOBAL(0x005430FC, u8)
#define g_CraftTime      RE_GLOBAL(0x00543100, f32)
#define g_DelayedCutscene RE_GLOBAL(0x00543104, u8)
#define g_LevelResGroup   RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId    RE_GLOBAL(0x00543298, u32)
#define g_LowMemory       RE_GLOBAL(0x00543418, u8)
#define g_SingleLevelTextures      RE_GLOBAL(0x00543419, u8)
#define g_SubtitlesOn     RE_GLOBAL(0x005423F4, u8)
#define g_TextTableLoaded RE_GLOBAL(0x0054303C, u8)
#define g_InputDevices    RE_GLOBAL(0x005423F8, GsysInputDevices)
#define g_JoystickBuffer  RE_ADDR(0x005433A8)
#define g_KeyboardBuffer  RE_ADDR(0x00542A20)
#define g_MouseBuffer     RE_ADDR(0x00542F58)
#define g_Gravity         RE_GLOBAL(0x005423F0, f32)
// The level record of the player's start.
typedef struct StartActor {
    u8 actor[0x70];         // LevelActor
    u32 script;             // offset of the level's script from here
} StartActor;
RE_LAYOUT(StartActor, 0x74);
RE_VAR(0x00543800, StartActor*, g_StartActor);
RE_VAR_DEF(0x00543800, 4, StartActor*, g_StartActor);
#define g_ModelChromeMaterial RE_GLOBAL(0x00543D34, u16)       // 0xffff = none
#define g_ModelEnvMaterial RE_GLOBAL(0x00543D3C, u16)
RE_VAR(0x0054C4B8, LevelFile*, g_Level);
#define g_LevelFile g_Level
#define g_NumStreaming    RE_GLOBAL(0x0054698C, u16)
RE_VAR(0x0055B618, struct LightSet*, g_LightSet);
#define c_TopBar          RE_GLOBAL(0x0055B6FC, f32)
#define c_TopBarTo        RE_GLOBAL(0x0055B704, f32)
RE_VAR(0x00555F48, HalBitmap*, g_ScreenOverlay);
RE_VAR(0x005F5288, void*, g_BeforeFlipFn);
RE_VAR_DEF(0x005F5288, 4, void*, g_BeforeFlipFn);
#define g_StartCraft      RE_ARRAY(0x005216BC, u8)              // [20] by level
#define g_LevelCutscenes  RE_ARRAY(0x005216D0, s8)              // [level][4] number + 1, -1 ends

// Menus, title pages, speech
RE_FUNC(0x004BF280, void, __cdecl, Title_CopyrightPage, (void));
RE_FUNC(0x004BFD60, void, __cdecl, Title_Logos, (void));
RE_FUNC(0x004B10E0, u8, __cdecl, Title_Run, (void));                       // nonzero: leave the game
RE_FUNC(0x004B2940, u8, __cdecl, Results_Run, (void));                 // nonzero: leave the game
RE_FUNC(0x004B6650, void, __fastcall, Records_Run, (u8 a));
RE_FUNC(0x004C03F0, void, __cdecl, Menu_Close, (void));
RE_FUNC(0x004BFCF0, void, __cdecl, Title_LoadLogoPictures, (void));
RE_FUNC(0x004BF930, void, __fastcall, Title_DrawBorder, (u8 which, HalView* view));
RE_FUNC(0x004C5AC0, void, __cdecl, Save_Init, (void));
RE_FUNC(0x004C5BE0, void, __fastcall, Profile_Reset, (u8 slot, const char* name));
RE_FUNC(0x004C6960, void, __cdecl, Menu_NopOpen, (void));
RE_FUNC(0x004C6980, void, __cdecl, Menu_NopClose, (void));
RE_FUNC(0x004A33D0, u32, __cdecl, Anim_Zero_4A33D0, (void));
// Level
RE_FUNC(0x0047FEF0, void, __fastcall, Level_Change, (u32 level));
RE_FUNC(0x00480140, void, __fastcall, Sky_Create, (GroundNode* node));
RE_FUNC(0x00480590, void, __cdecl, Level_RemoveSomeActors, (void));
RE_FUNC(0x004896F0, void, __fastcall, Players_Init, (Players* p));
RE_FUNC(0x0048A580, CraftVars*, __thiscall, Players_Create, (Players* p, u32 n, u32 craft));
RE_FUNC(0x0048A4C0, void, __thiscall, Players_ApplyCheats, (Players* p, s32 n));
RE_FUNC(0x0048ACD0, void, __thiscall, Players_Remove, (Players* p, s32 n));
RE_FUNC(0x0048DFF0, void, __fastcall, Craft_GetSecondaryFrame, (CraftVars* config, f32* out));
RE_FUNC(0x004E2C70, void, __fastcall, Craft_DrawHud, (u8 unit, DrawView* views, f32* frame));
// AI, camera, songs
RE_FUNC(0x004417D0, void, __cdecl, Ai_RunScripts, (void));
RE_FUNC(0x00441820, void, __cdecl, Ai_ClearScripts, (void));
RE_FUNC(0x00448E50, void, __cdecl, AiSys_Init, (void));
RE_FUNC(0x00448E80, void, __cdecl, AiSys_Shutdown, (void));
RE_FUNC(0x00448EF0, void, __fastcall, Ai_UpdateThreat, (UpdateMsg* msg));
RE_FUNC(0x0044ADB0, void, __fastcall, Camera_Start, (u32 player, u8 mode, ObjId target));
RE_FUNC(0x0044BFB0, void, __cdecl, Camera_ClearAll, (void));
RE_FUNC(0x0044C020, void, __cdecl, Camera_Nop, (void));
RE_FUNC(0x0044C450, void, __stdcall, Camera_Update, (f32 dt));
RE_FUNC(0x0044C840, ModelCamera*, __fastcall, Camera_Get, (s32 player));
RE_FUNC(0x0044C870, HalView*, __fastcall, Camera_SetupView, (s32 a, s32 b, u32 centerX, u32 centerY, u32 w, u32 h));
RE_FUNC(0x00457EE0, void, __cdecl, StaticActors_Init, (void));
RE_FUNC(0x00459730, void, __cdecl, StaticActors_Nop, (void));
RE_FUNC(0x004598D0, void, __fastcall, StaticActors_Draw, (DrawView* views, f32 dt));
RE_FUNC(0x0045AB80, void, __cdecl, ScenerySound_InitAll, (void));
RE_FUNC(0x0045ABB0, void, __cdecl, ScenerySound_FreeAll, (void));
RE_FUNC(0x0046F370, void, __cdecl, AiCallouts_Reset, (void));
RE_FUNC(0x0046F3A0, void, __stdcall, AiCallouts_Tick, (f32 dt));
RE_FUNC(0x0046F750, void, __fastcall, Ground_DrawView, (DrawView* views));
RE_FUNC(0x00472A30, void, __cdecl, Ground_Load, (void));
RE_FUNC(0x00472DF0, void, __cdecl, Ground_Free, (void));
RE_FUNC(0x00476DB0, void, __fastcall, Terrain_MoveWindow, (DrawView* views));
RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const HalVec3* pos));
RE_FUNC(0x00478F70, void, __cdecl, Terrain_SwapLitCells, (void));
RE_FUNC(0x0047A490, void, __stdcall, Water_Scroll, (f32 dt));
RE_FUNC(0x004A1560, void, __cdecl, Debris_DrawPending, (void));
// Effects, cutscenes
RE_FUNC(0x004CF1A0, void, __cdecl, GroundShadows_Init, (void));
RE_FUNC(0x004CF300, void, __cdecl, GroundShadows_FreePool, (void));
RE_FUNC(0x004DD2B0, void, __fastcall, Fireworks_UpdateShow, (UpdateMsg* msg));
RE_FUNC(0x004E4030, struct LightSet*, __cdecl, LightSet_Create, (void));
RE_FUNC(0x004E4250, HalLight*, __fastcall, LightSet_Update, (struct LightSet* set, DrawView* views));
RE_FUNC(0x004E5020, void, __stdcall, LightSet_Animate, (f32 dt));
RE_FUNC(0x004E6560, void, __stdcall, Cutscene_UpdateIntro, (f32 dt));
RE_FUNC(0x004E6650, void, __stdcall, Cutscene_UpdateBar, (f32 dt));
// ghidra: off
RE_FUNC(0x004E6830, x87_ret, __cdecl, Cutscene_TimeLeft, (void));
// ghidra: on
RE_FUNC(0x004E7C30, void, __fastcall, Cutscene_Start, (u32 number));
RE_FUNC(0x004E8180, void, __cdecl, Cutscene_End, (void));
RE_FUNC(0x004E8490, void, __stdcall, Cutscene_Update, (f32 dt));
RE_FUNC(0x004E9AB0, void, __cdecl, Hangar_Clear, (void));
RE_FUNC(0x004E9B20, void, __cdecl, Hangar_LoadArrows, (void));
RE_FUNC(0x004E9F40, void, __cdecl, Hangar_InitAll, (void));
RE_FUNC(0x004EA210, void, __fastcall, Hangar_Open, (s32 a, u8 b, u8 c));
RE_FUNC(0x004EA9D0, void, __fastcall, Hangar_Update, (UpdateMsg* msg));
RE_FUNC(0x004EB8D0, void, __fastcall, Hangar_Draw, (DrawView* views));
// Platform layer
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* obj));
RE_FUNC(0x0040D5D0, void, __cdecl, hal_ShutdownCommon, (void));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetEnvMapCentre, (const HalVec3* centre, f32 scale));
RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
RE_FUNC(0x004273F0, u32, __cdecl, gsys_GetPhysicalMemory, (void));


// The screen size asked for: 0 = width, 1 = height.
s32 __fastcall App_GetVideoSize(s32 which)
{
    if (which == 0)
#ifdef RE_ENHANCEMENTS
        return screen_LayoutWidth();            // the callers place pictures by it
#else
        return (s16)g_AppDescriptor.video.width;
#endif
    if (which == 1)
        return (s16)g_AppDescriptor.video.height;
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
        g_SubtitlesOn   = 1;
        g_TextTableLoaded = 1;
    }
    gsys_GetInputDeviceInfo(&g_InputDevices);
    Ctrl_DetectPovs();
    gsys_SetInputBuffer(2, (void*)g_JoystickBuffer);
    gsys_SetInputBuffer(3, (void*)g_KeyboardBuffer);
    gsys_SetInputBuffer(4, (void*)g_MouseBuffer);
    Ctrl_Init();
    Random_SetSeed(1);
    Save_Init();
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
        if (g_SelectedLevel == LEVEL_ENDING)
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
        hal_SetEnvMapCentre(&envCentre, 4.0f);
        Node_InitPool();
        Obj_InitPool();
        TexPool_Init();
        Model_InitSystem(g_ModelChromeMaterial, g_ModelEnvMaterial);
        TextSet_ResetAll();
        g_Stats.lives = 3;
        Players_Init(&g_Players);
        Sound_Init();
        Speech_Init(0, g_SpeechVolume);
        Subtitles_Init();
        Anim_Zero_4A33D0();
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

        if (g_StartLevel == LEVEL_ENDING)
            g_LoopFlags &= ~(LOOP_CUTSCENES | LOOP_CUTSCENE_ABORT);
        u32 cutscenes = g_LoopFlags & LOOP_CUTSCENES;
        if (!cutscenes && g_StartLevel == LEVEL_CAMP_4 && g_Stats.complete) {
            g_SelectedLevel++;                  // the hangar leads into the next part at once
            continue;
        }
        if (!cutscenes && g_StartLevel == LEVEL_CAMP_4_PART2 && !g_Stats.complete)
            g_SelectedLevel--;
        if (cutscenes) {
            if ((g_LoopFlags & LOOP_CUTSCENE_ABORT) == 0) {
                Records_Run(1);
                g_LoopFlags &= ~LOOP_CUTSCENES;
                if ((g_LoopFlags & LOOP_CUTSCENE_ABORT) == 0) {
                    Menu_Close();
                    Title_Logos();
                }
            }
            g_SelectedLevel = LEVEL_ESCAPE_FROM_THEED;
            g_LoopFlags &= ~(LOOP_CUTSCENES | LOOP_CUTSCENE_ABORT);
            if (Title_Run())
                hal_ShutdownCommon();
        } else if (Results_Run()) {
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
        Terrain_SwapLitCells();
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
    g_LoopMode = LOOPMODE_PLAY;
    if (g_LoopFlags & LOOP_CUTSCENES)
        flags = LOOP_CUTSCENES;
    else if (g_OptionFlags & OPT_NO_SKIP)
        flags = LOOP_NO_SKIP;
    g_LoopRequests = 0;
    g_BlankFrames = 0;
    g_LoopFlags = flags;
    g_ObjectiveNew = 0;
    g_ObjectiveHidden = 0;
    g_InCutscene = 0;
    g_DelayedCutscene = 0;
    g_CutsceneDelay = 0.0f;
    g_StartDelay = 0.0f;
    g_InIntro = 0;
    g_CraftTime = 0.0f;
    Cutscene_ResetBars();
    CollideMesh_Reset();
    ActorSet_Clear();
    memset(&g_Stats, 0, sizeof(g_Stats));
    g_Stats.lives = 3;
    LoopSounds_Clear();
    AiLoopSlots_Reset(&g_VehicleLoops);
    ScenerySound_InitAll();
    AiCallouts_Reset();

    if (g_StartLevel == LEVEL_ESCAPE_FROM_THEED || g_StartLevel == LEVEL_PANAKAS_DIVERSION
        || g_StartLevel == LEVEL_BONUS2 || g_StartLevel == LEVEL_ENDING) {
        g_LevelHasRooms = 1;
        g_HasGround = 0;
    } else {
        g_LevelHasRooms = 0;
        g_HasGround = 1;
    }
    if (g_StartLevel == LEVEL_COMM_4 || g_StartLevel == LEVEL_BATTLE_FOR_NABOO || g_StartLevel == LEVEL_INTRO) {
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        if (g_StartLevel != LEVEL_INTRO) {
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
    GroundShadows_Init();
    Particle_InitPool();
    Weapons_Init();
    Sfx_Init();
    Sfx_InitWater();
    g_LightSet = LightSet_Create();
    Hangar_Clear();
    Ground_Load();
    Sky_Create(&g_LevelSky);
    if (g_LevelHasRooms)
        Room_Load(g_StartLevel);
    g_WorldObj = Obj_Create((void*)RE_CODE(0x00402031), NULL, 4, 100);
    Ai_ClearScripts();
    sprintf(name, "level/l%02d", g_StartLevel);
    L3d_Load(name);
    AiSys_Init();
    g_StartActor = (StartActor*)L3d_FindByName("player_StartPosition");
    StaticActors_Init();
    g_LevelScript = (u8*)g_StartActor + g_StartActor->script;
    if (g_LevelHasRooms)
        Room_SetStart((const ObjFrame*)&((LevelActor*)g_StartActor)->pos);
    if (g_HasGround)
        Ground_SetStart(&((LevelActor*)g_StartActor)->pos);
    Stream_StartThread();
    Music_StartLevel();
    Camera_ClearAll();
    Ctrl_Init();
    Players_Init(&g_Players);
    Players_Create(&g_Players, 0, g_StartLevel < LEVEL_INTRO ? g_StartCraft[g_StartLevel] : 4);
    ObjId player = g_PlayerObjIds[0];
    L3d_FindByName("player_StartPosition")->objId = player;
    Camera_Start(0, 1, player);
    Audio_UpdateListener();
    Sound_AllowAmbient();
    TextFile_Load("txt_game", 0);
    g_LoopFlags &= ~LOOP_DISPLAYS_OFF;
    Hud_Create();
    Hangar_LoadArrows();
    Secondary_InitFromConfig(0, 1);
    Subtitles_Init();
    Hangar_InitAll();
    g_EndFlags = 0;
    Level_RemoveSomeActors();
    Players_ApplyCheats(&g_Players, 0);
    g_BeforeFlipFn = (void*)RE_CODE(0x0042DDE0);
    Menu_NopOpen();
    if (g_StartLevel == LEVEL_INTRO)
        Title_LoadLogoPictures();

    if ((g_LoopFlags & LOOP_CUTSCENES) == 0)
        return;
    if (g_StartLevel == LEVEL_ENDING) {
        Song_Play(0x44, 1, 0x7f);
        g_LoopFlags &= ~LOOP_CUTSCENES;
        Script_Run((ScriptBlock*)g_LevelScript, 0, NULL, NULL);
        g_LoopFlags |= LOOP_CUTSCENES;
    } else if (g_StartLevel == LEVEL_INTRO) {
        Cutscene_Start(0);
    } else {
        g_CutsceneIndex = 0;
        Cutscene_Start(g_LevelCutscenes[g_StartLevel * 4] - 1);
        if (g_LevelCutscenes[g_CutsceneIndex + g_StartLevel * 4 + 1] == -1)
            GameLoop_RequestEnd(0);
        Song_Play(0x43, 1, 0x7f);
    }
}
RE_HOOK(0x0042C490, GameLoop_Init);

void __cdecl GameLoop_Shutdown(void)
{
    Menu_NopClose();
    for (s32 i = 0; i < 2; i++)
        Players_Remove(&g_Players, i);
    g_BeforeFlipFn = NULL;
    TextFile_FreeAll();
    Music_Nop();
    StaticActors_Nop();
    Weapons_Shutdown();
    GroundShadows_FreePool();
    CollideMesh_FreeAll();
    Sound_StopAmbient();
    ScenerySound_FreeAll();
    if (g_LevelHasRooms)
        Room_Free();
    g_LevelHasRooms = 0;
    if (g_HasGround)
        Ground_Free();
    g_HasGround = 0;
    LightSet_Free();
    Camera_Nop();
    Obj_ShutdownPool();
    AiSys_Shutdown();
    Node_ShutdownPool();
    Model_FreeAll();
    sndSilence();
    while (!sndIsIdle())
        ;
}
RE_HOOK(0x0042DE10, GameLoop_Shutdown);

void __cdecl GameLoop_OnPause(void)
{
    if ((g_LoopFlags & LOOP_SLOW) || g_InCutscene || g_InIntro || (g_LoopFlags & LOOP_HANGAR)
        || (g_EndFlags & (END_REQUESTED | END_FADING)) || g_StartDelay > 0.0f || (g_LoopFlags & LOOP_CUTSCENES))
        return;
    g_PauseSet = (g_LoopFlags & LOOP_NO_HUD) == 0;
    g_LoopFlags |= LOOP_PAUSED | LOOP_NO_HUD;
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
    g_LoopMode = LOOPMODE_PLAY;
    if (g_PauseSet)
        g_LoopFlags &= ~LOOP_NO_HUD;
    sndVolume2(0x7f, 500, 0xfd);
    sndVolume2(0x7f, 500, 0xfe);
    Speech_EndHold();
    gsys_FFStub_424d00();
    g_LoopRequests &= ~LOOPEV_UNPAUSE;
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
    case LEVEL_COMM_4:
    case LEVEL_ANDREVEA_RIVER:
    case LEVEL_BATTLE_FOR_NABOO:
    case LEVEL_BONUS2:
        hal_SetBorderColor(0, 0, 0);
        hal_SetBorderFlagA(1);
        break;
    case LEVEL_INTRO:
        if (!g_LowMemory) {
            if (g_Time < 18.3f)
                g_SingleLevelTextures = 0;
            else
                g_SingleLevelTextures = !(g_Time > 26.8f);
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
    if (g_LoopFlags & LOOP_HANGAR_START) {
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

    if (g_SecondPass && (g_LoopFlags & LOOP_HANGAR_START) == 0) {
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

    if (g_InIntro)
        Cutscene_UpdateIntro(dt);
    if (!g_InCutscene && !firstFrame) {
        UpdateTimers(dt);
        if (g_LevelScript != NULL)
            Script_Run((ScriptBlock*)g_LevelScript, 0, NULL, NULL);
        Ai_RunScripts();
    }
    if (g_LoopFlags & LOOP_CUTDELAY) {
        long double left = (long double)g_CutsceneDelay - dt;
        g_CutsceneDelay = hal_Rounded(left);
        if (!(left > 0.0f)) {
            g_LoopFlags &= ~(LOOP_CUTDELAY | LOOP_SCRIPTS_WAIT);
            Cutscene_Start(g_DelayedCutscene);
        }
    }
    if (g_SecondPass)
        Water_Scroll(realDt);

    if (g_InCutscene) {
        Cutscene_Update(dt);
        if (!g_InCutscene) {
            g_CraftTime = 0.0f;
            if (g_EndFlags & (END_REQUESTED | END_FADING)) {
                sndVolume(0, 1000, 0xff);
                return FRAME_END;
            }
            if (g_LoopFlags & LOOP_CUTSCENES) {
                if (g_StartLevel == LEVEL_INTRO || g_StartLevel == LEVEL_ENDING)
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
        Speech_FadeOut();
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
                Cutscene_End();
            return FRAME_END;
        }
    }

    AiCallouts_Tick(dt);
    msg_SendToList(g_ObjLists[13], MSG_UPDATE, msg);
    if (!g_InCutscene && (g_LoopFlags & LOOP_CUTSCENES) == 0)
        msg_SendToList(g_ObjLists[0], MSG_UPDATE, msg);
    SendToLists(MSG_UPDATE, msg);
    Ai_UpdateThreat(msg);
    FxScroll_Update(msg->dt);
    if (g_StartLevel == LEVEL_ENDING)
        Fireworks_UpdateShow(msg);
    Sound_UpdateReverb(msg->dt);
    Sound_KeepAmbient();
    Zone_UpdateList(g_StartActor, &g_GameConfig->obj->body.frame.pos);
    if (!g_InCutscene)
        Spawn_Update();
    Camera_Update(dt);
    Obj_UpdateNew(&msg->dt);
    Sound_UpdateListener(dt);
    Music_Update(dt);
    Speech_Update(dt);
    return FRAME_GO_ON;
}

// Collects what is to be seen and draws the frame.
static void DrawFrame(f32 dt, HalVec3* envCentre)
{
    DrawView* dv = g_DrawViews;

    LightSet_Clear(g_LightSet);
    hal_Nop_406990();
    hal_BeginFrame();
    dv[0].camera = Camera_Get(0);
    dv[1].camera = Camera_Get(1);
    if (g_LoopMode != LOOPMODE_PAUSED) {
        envCentre->x = hal_Rounded(sinl(g_Time) * 0.0625f);
        envCentre->y = hal_Rounded(cosl(g_Time) * 0.0625f);
        envCentre->z = hal_Rounded(sinl((long double)g_Time * 1.100000023841858) * 0.0625f);
        hal_SetEnvMapCentre(envCentre, (g_LoopFlags & LOOP_HANGAR) ? 2.0f : 4.0f);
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
    if (g_SecondPass && (g_LoopFlags & LOOP_HANGAR_START) == 0)
        dv->lists[3] = &g_LevelSky.node;
    g_DrawMsg.dt = dt;

    HalNode* roomNode = NULL;
    if ((g_LoopFlags & LOOP_HANGAR_START) == 0) {
        if (g_LevelHasRooms) {
            roomNode = Room_Draw(dv);
        } else {
            LightSet_Animate(dt);
            if (g_HasGround)
                Terrain_MoveWindow(dv);
            HalLight* lights = LightSet_Update(g_LightSet, dv);
            dv->view->lights = lights;
        }
    }
    Subtitles_Draw(dv->view);
    if (!g_InCutscene && (g_LoopFlags & LOOP_HANGAR) == 0 && (g_GameConfig->statusFlags & 0x100000) == 0) {
        f32 frame[12];
        Craft_GetSecondaryFrame(g_GameConfig, frame);
        Craft_DrawHud(0, dv, frame);
    }
    if ((g_LoopFlags & LOOP_HANGAR_START) == 0) {
        if (!g_InCutscene && (g_LoopFlags & (LOOP_CUTSCENES | LOOP_HANGAR)) == 0)
            msg_SendToList(g_ObjLists[0], MSG_DRAW, dv);
        SendToLists(MSG_DRAW, dv);
        StaticActors_Draw(dv, dt);
    }
    if (g_LoopFlags & LOOP_HANGAR)
        Hangar_Draw(dv);
    if ((g_LoopFlags & LOOP_HANGAR) == 0)
        msg_SendToList(g_ObjLists[13], MSG_DRAW, dv);

    dv->nearNode.next = &dv->farNode;
    dv->farNode.next = dv->lists[3];
    dv->lists[3] = &dv->nearNode;
    if ((g_LoopFlags & LOOP_HANGAR_START) == 0) {
        if (g_HasGround) {
            if (!g_NoSky)
                Ground_DrawView(dv);
        } else if (g_LevelHasRooms && roomNode != NULL) {
            roomNode->next = dv->lists[1];
            dv->lists[1] = roomNode;
        }
    }
    if (((g_LoopFlags & LOOP_HANGAR_START) == 0 || (!g_LevelHasRooms && !g_HasGround)) && g_StartLevel != LEVEL_INTRO
        && g_WorldObj != 0xffff)
        msg_SendToList(g_WorldObj, MSG_DRAW, dv);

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
    if (g_StartLevel != LEVEL_INTRO && g_StartLevel != LEVEL_ENDING && (g_LoopFlags & LOOP_CUTSCENES) == 0)
        sndVolume2(0, 0, 0xfe);
    g_FrameCount = 0;
    g_Time = 0.0f;
    if (g_StartLevel == LEVEL_CAMP_4_PART2 && g_HaveSavedStats) {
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
    Sound_Checksum();
#ifdef RE_ENHANCEMENTS
    Frame_Begin();
#endif

    for (;;) {
        hal_GetFrameTiming(&timing);
        f32 dt = timing.totalTime;
        if (QueryPerformanceCounter(&now)) {
            s64 ticks = now.QuadPart < last.QuadPart ? last.QuadPart - now.QuadPart : now.QuadPart - last.QuadPart;
            last = now;
            dt = hal_Rounded((long double)ticks / (long double)freq.QuadPart);
        }
#ifdef RE_ENHANCEMENTS
        dt = Frame_FixedTime(dt);
#endif
        if (!(dt > 0.0f))
            dt = 1.0f / 60.0f;
        else if (dt > 0.5f)
            dt = 0.5f;
        if (g_BlankFrames != 0) {
            dt = 0.0001f;
        } else if (g_LevelHasRooms && g_NumStreaming != 0) {
            Stream_Flush();
            dt = hal_Rounded((long double)timing.refreshPeriod + dt);
        }
        f32 realDt = dt;
        if (g_LoopMode != LOOPMODE_PAUSED) {
            g_Time += dt;
            g_CraftTime += dt;
        }
#ifdef RE_ENHANCEMENTS
        windowed_CaptureMouse(g_LoopMode != LOOPMODE_PAUSED && g_StartLevel != LEVEL_INTRO && g_StartLevel != LEVEL_ENDING);
#endif
        gsys_PollInput();
        if (g_LoopMode != LOOPMODE_PAUSED && (g_LoopFlags & LOOP_HANGAR) == 0)
            Ctrl_Update(dt);
        if (g_LoopFlags & LOOP_SLOW) {
            long double before = (long double)g_Time - dt;
            dt = hal_Rounded((long double)dt * 0.001f);
            g_Time = hal_Rounded(before + dt);
        }
#ifdef RE_ENHANCEMENTS
        Frame_Advance(dt);
#endif
        msg.dt = dt;
        msg.cameras[0] = Camera_Get(0);
        msg.cameras[1] = Camera_Get(1);

        if (!started && (g_LoopFlags & LOOP_CUTSCENES) == 0) {
            if (g_StartLevel != LEVEL_INTRO && g_StartLevel != LEVEL_ENDING && g_StartLevel != LEVEL_CAMP_4_PART2)
                Hangar_Open(0, 0, 1);
            g_StartDelay = 0.2f;
            started = 1;
            firstFrame = 0;
        }
        if (g_LoopMode != LOOPMODE_PAUSED && Ctrl_IsActionPressed(0, ACT_PAUSE))
            GameLoop_OnPause();
        if (g_LoopRequests & LOOPEV_UNPAUSE)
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
        if (g_LoopFlags & LOOP_HANGAR) {
            int notDrawn = (g_LoopFlags & LOOP_HANGAR_START) != 0;
            Hangar_Update(&msg);
            Music_Update(dt);
            if ((g_LoopFlags & LOOP_HANGAR) == 0) {
                if (notDrawn && GameLoop_IsEnding())
                    break;
                continue;
            }
        }
        Subtitles_Update(dt);
        if (c_TopBar != c_TopBarTo)
            Cutscene_UpdateBar(dt);
        DrawFrame(dt, &envCentre);
        firstFrame = 0;
        g_FrameCount++;
    }

#ifdef RE_ENHANCEMENTS
    Frame_End();
    windowed_CaptureMouse(0);
#endif
    if (g_StartLevel != LEVEL_CAMP_4_PART2)
        g_Stats.bonusActors = 0;
    g_Stats.time = (s32)((long double)g_Time + 3.45f);
    s32 count = (s32)g_LevelFile->numById;
    LevelActor** actors = g_LevelFile->byId;
    for (s32 i = 0; i < count; i++) {
        const LevelActor* a = actors[i];
        if (a->state == 0 && (a->flags & 0x1000) && a->value >= 1)
            g_Stats.bonusActors++;
    }
    if (g_StartLevel == LEVEL_CAMP_4) {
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
