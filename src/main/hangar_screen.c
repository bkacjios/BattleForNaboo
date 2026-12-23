// The hangar's screen: the carousel of craft, its texts and arrows, and the flight out with the chosen craft.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "camera/camera_update.h"
#include "gsys/input.h"
#include "hal/hal.h"
#include "craft/secondary.h"
#include "main/engine_fx.h"
#include "main/frame.h"
#include "main/gameloop.h"
#include "main/hal_helper.h"
#include "main/hangar.h"
#include "main/hangar_engines.h"
#include "main/rumble.h"
#include "main/object.h"
#include "main/score.h"
#include "musyx/lib.h"
#include "sound/sound.h"
#include "world/l3d.h"

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)
#define g_StartDelay        RE_GLOBAL(0x00542D50, f32)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_CheatBits         RE_GLOBAL(0x00543082, u8)
#define g_Unk54381B         RE_GLOBAL(0x0054381B, u8)
#define g_Unk54381F         RE_GLOBAL(0x0054381F, u8)
#define g_Unk532E34         RE_GLOBAL(0x00532E34, u8)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)
#define g_Players           ((void*)RE_ADDR(0x0054C558))
#define g_Camera            RE_GLOBAL(0x00548928, ObjFrame)      // player 0, slot 0
RE_VAR(0x00555F4C, HudSprite* P32* P32, g_Texts);
#define g_CraftClass        RE_ARRAY(0x0052B76C, u8)             // [craft]

#define h_Hangars           ((Hangar*)RE_ADDR(0x0055B9A8))
#define h_Count             RE_GLOBAL(0x0055CCFC, u32)
#define h_Current           RE_GLOBAL(0x0055B988, u32)
#define h_Choice            RE_GLOBAL(0x0055B7B8, u8)
#define h_State             RE_GLOBAL(0x00532D70, u32)          // 1 closed, 2 flying in, 3 choosing, 4 leaving
#define h_Text              ((char*)RE_ADDR(0x0055B768))
#define h_CraftNames        RE_ARRAY(0x00532F3C, u16)           // [craft] text ids
#define h_CraftHeights      RE_ARRAY(0x00532FF0, f32)           // [craft]
#define h_ViewFrame         RE_GLOBAL(0x00532E40, ObjFrame)     // where the craft of the preview models stand
#define h_ViewOffset        RE_GLOBAL(0x00532E18, HalVec3)
#define h_TurnTotal         RE_GLOBAL(0x00532E38, f32)          // of the turn in progress, degrees
#define h_SpinSpeed         RE_GLOBAL(0x00532E2C, f32)
#define h_Lines             ((HudLine*)RE_ADDR(0x00532E70))
#define h_BarHeight         RE_GLOBAL(0x0055CD00, f32)
#define h_HeldSelect        RE_GLOBAL(0x0055B760, u8)
#define h_HeldBack          RE_GLOBAL(0x0055CDD0, u8)
#define h_Closing           RE_GLOBAL(0x0055CDE1, u8)           // frames until the screen closes
#define h_CloseDelay        RE_GLOBAL(0x0055CDDC, f32)
#define h_SpeechDelay       RE_GLOBAL(0x0055CDD4, f32)
#define h_Fade              RE_GLOBAL(0x0055CDD8, f32)
#define h_BlinkTime         RE_GLOBAL(0x0055CDE4, f32)
#define h_Unk55CDE8         RE_GLOBAL(0x0055CDE8, u8)

// The two arrows: display objects at 0x55b858 (left and right) and 0x55cd60.
#define h_ArrowsY           RE_GLOBAL(0x0055B870, f32)
#define h_ArrowY            RE_GLOBAL(0x0055CD78, f32)
#define h_ArrowScaleX       RE_GLOBAL(0x0055B878, f32)
#define h_ArrowLeftX        RE_GLOBAL(0x0055B86C, f32)
#define h_ArrowRightX       RE_GLOBAL(0x0055CD74, f32)

// The flight out.
RE_VAR(0x0055CDEC, ModelInst* P32, h_Craft);
RE_VAR_DEF(0x0055CDEC, 4, ModelInst* P32, h_Craft);
#define h_CraftPos          RE_GLOBAL(0x0055B990, HalVec3)
#define h_CraftScale        RE_GLOBAL(0x0055B9A0, f32)
#define h_ForwardSpeed      RE_GLOBAL(0x0055B99C, f32)
#define h_DropSpeed         RE_GLOBAL(0x0055B9A4, f32)
RE_VAR(0x0055CDF4, struct EngineGlow* P32, h_Trail);
RE_VAR_DEF(0x0055CDF4, 4, struct EngineGlow* P32, h_Trail);
#define h_Time              RE_GLOBAL(0x0055CDF0, f32)
#define h_EndZ              RE_GLOBAL(0x00532F54, f32)          // of the flight, from the hangar
#define h_ScaleLimit        RE_GLOBAL(0x00532F58, f32)
#define h_Shrink            ((f32*)RE_ADDR(0x0055CD3C))                  // [3]
#define h_Eye               RE_GLOBAL(0x0055CDA0, ObjFrame)
#define h_EyeStart          RE_GLOBAL(0x0055B898, ObjFrame)
#define COPY_BODY(to, from) memcpy(&(to), &(from), sizeof(ObjBody))    // all of it, not only the frame
#define h_EyeOffset         RE_GLOBAL(0x0055CD08, HalVec3)

// The models of the other craft standing in the hangar (26 with little memory, else 39) and their shared part settings.
#define h_Models            ((ModelInst* P32*)RE_ADDR(0x0055B7BC))
#define h_PartSettings      ((u8*)RE_ADDR(0x0055CD18))

#define k_InitialForward    RE_GLOBAL(0x0051C340, f32)
#define k_ForwardAccel      RE_GLOBAL(0x0051C33C, f32)
#define k_InitialDrop       RE_GLOBAL(0x0051C348, f32)
#define k_DropAccel         RE_GLOBAL(0x0051C34C, f32)
#define k_Duration          RE_GLOBAL(0x0051C344, f32)
#define k_EndDistance       RE_GLOBAL(0x0051C338, f32)
#define k_Ambient           RE_GLOBAL(0x0051C330, f32)
#define k_Light             RE_GLOBAL(0x0051C334, f32)
#define k_Quarter           RE_GLOBAL(0x0051C32C, f32)          // degrees of a turn about an axis

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));
RE_FUNC(0x004AA520, char*, __fastcall, Text_Get, (s32 id, u8 flag));
RE_FUNC(0x004C0F40, void, __fastcall, Text_CreateLines, (u32 count, HudLine* lines));
RE_FUNC(0x004C0FE0, void, __cdecl, Text_FreeLines, (void));
RE_FUNC(0x004C1020, void, __fastcall, Text_PrintLine, (s32 line, const char* text, f32 scale, s32 length));
RE_FUNC(0x004C1270, HudSprite*, __cdecl, Text_LinkLines, (void));
RE_FUNC(0x004AEA80, void, __cdecl, Input_ClearQueue, (void));
RE_FUNC(0x004AEB00, void, __cdecl, Input_Poll, (void));
RE_FUNC(0x004AEB50, u32, __fastcall, Input_Buttons, (u32 device));
RE_FUNC(0x004AA2C0, void, __cdecl, Speech_Unk_4AA2C0, (void));
RE_FUNC(0x004AA300, void, __cdecl, Speech_Unk_4AA300, (void));
RE_FUNC(0x004F57F0, void, __fastcall, sndFXAssignVolGroup2FX, (u16 fxId, u8 vGroup));
RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
#define g_Joystick          RE_GLOBAL(0x0055E0C8, u8)
RE_FUNC(0x004AEB70, u32, __fastcall, Input_ReadDevices, (u8 joystick));
RE_FUNC(0x004E8E30, void, __cdecl, Unk_4E8E30_SaveSettings, (void));
RE_FUNC(0x004E8EA0, void, __cdecl, Unk_4E8EA0_RestoreSettings, (void));
RE_FUNC(0x004E6630, void, __stdcall, Unk_4E6630_Set, (f32 value));
RE_FUNC(0x004E9920, void, __stdcall, Unk_4E9920_Announce, (f32 seconds));
RE_FUNC(0x004EF480, void, __cdecl, Unk_4EF480_SetFlag, (void));
RE_FUNC(0x0048CCF0, void, __stdcall, Players_ChangeCraft, (u32 n, u32 type));
RE_FUNC(0x00496BD0, void, __fastcall, Parts_SetShared, (void* node, void* value));
RE_FUNC(0x00480570, u16, __cdecl, Screen_GetHeight, (void));

// The four lines about a craft: name, weapons and the hint.
static void PrintCraftLines(u32 craft)
{
    crt_sprintf(h_Text, (const char*)RE_ADDR(0x0053314C), Text_Get(h_CraftNames[craft], 0));       // " %s "
    Text_PrintLine(1, h_Text, 1.0f, -1);
    const char* first = Text_Get((g_CheatBits & 1) ? 0x2E : 0x21, 0);
    const char* head = Text_Get(0x1C, 0);
    crt_sprintf(h_Text, (const char*)RE_ADDR(0x0052EC9C), head, first);                            // "%s %s"
    Text_PrintLine(2, h_Text, 1.0f, -1);
    s32 id;
    switch (g_CraftClass[craft]) {
    case 1: id = 0x22; break;
    case 2: id = (g_CheatBits & 4) ? 0x25 : (g_CheatBits & 2) ? 0x2F : 0x24; break;
    case 4: id = (g_CheatBits & 0x40) ? 0x31 : 0x26; break;
    case 5: id = (g_CheatBits & 0x20) ? 0x2A : (g_CheatBits & 0x10) ? 0x29 : (g_CheatBits & 8) ? 0x30 : 0x27; break;
    case 10: id = (g_CheatBits & 0x40) ? 0x32 : 0x2B; break;
    default: id = 0x2C; break;
    }
    const char* second = Text_Get(id, 0);
    head = Text_Get(0x1D, 0);
    crt_sprintf(h_Text, (const char*)RE_ADDR(0x0052EC9C), head, second);
    Text_PrintLine(3, h_Text, 1.0f, -1);
    if ((g_CheatBits & 0x80) && g_Unk54381B != 8)
        crt_sprintf(h_Text, (const char*)RE_ADDR(0x0051DB9C), Text_Get(0x2D, 0));                  // "%s"
    else
        crt_sprintf(h_Text, (const char*)RE_ADDR(0x0052F214));                                     // " "
    Text_PrintLine(4, h_Text, 1.0f, -1);
}

// To the nearest whole number, halves away from zero.
static f32 Nearest(long double v)
{
    if (!(v < 0.0f))
        return (f32)(s32)(v + 0.5);
    return (f32)(s32)(v - 0.5);
}

// Puts the arrows next to the craft's name.
static void PlaceArrows(void)
{
    const HudSprite* name = g_Texts[1];
    h_ArrowLeftX = Nearest((long double)name->verts[1][0] * name->scaleX - (long double)h_ArrowScaleX * 16.0f);
    h_ArrowRightX = Nearest(-(long double)h_ArrowLeftX - (long double)h_ArrowScaleX * 8.0f);
}

void __fastcall Hangar_Open(u32 hangar, u8 choice, u8 inFlight)
{
    u32 flags = g_LoopFlags;
    if (flags & 0x1000)
        return;
    flags |= 0x1001;
    if (inFlight) {
        g_LoopFlags = flags | 0x2000;
        h_ViewFrame.pos = *(const HalVec3*)*(u8* P32*)(g_GameConfig + 0x6C);
        Hangar_Add(NULL);
        u8* craft = *(u8* P32*)(g_GameConfig + 0x6C);
        hangar = h_Count - 1;
        Camera_StartFlyby(0, *(ObjId*)(craft + 0x2F8), (const ObjBody*)&h_ViewFrame);
        Sound_LoadSongGroup(0x31);
        Audio_LoadSong(0x31);
    } else {
        g_LoopFlags = flags & ~0x2000u;
    }
    h_Choice = choice;
    h_Current = hangar;
    Hangar* h = &h_Hangars[hangar];
    for (int i = 0; i < HANGAR_CRAFTS; i++) {
        h->crafts[i].inst = NULL;
        h->crafts[i].unk_20 = 0;
    }
    h->spin = 0.0f;
    h->current = 0;
    h->next = 0;
    h->turn = 180.0f;
    h->pulse = 0.0f;
    h->ready = 0;
    h_BarHeight = 0.0f;
    f32 bar = (f32)(Screen_GetHeight() * 170 / 224);
    h_BarHeight = (f32)(((long double)Screen_GetHeight() - bar) * 0.5f);
    Unk_4E6630_Set(h_BarHeight);
    Input_ClearQueue();
    Input_Poll();
    h_HeldSelect = (Input_Buttons(0) >> 15) & 1;
    h_HeldBack = (Input_Buttons(0) >> 14) & 1;
    Unk_4E8E30_SaveSettings();
    Secondary_StopAll();
    Text_CreateLines(5, h_Lines);
    Text_PrintLine(0, Text_Get(0x41, 0), 1.0f, -1);
    PrintCraftLines(*(u32*)(g_GameConfig + 0x118));
    h_TurnTotal = 1.0f;
    sndVolume2(0, 500, 0xFE);
    Speech_Unk_4AA2C0();
    Speech_Unk_4AA300();
    sndFXAssignVolGroup2FX(0x59, 10);
    sndFXAssignVolGroup2FX(0x5A, 10);
    sndVolume(0x7F, 0, 10);
    Song_Play(0x31, 1, 0x5F);
    Players_StopRumble((Players*)g_Players, 0);
    gsys_FFStopAll(0);
    g_Unk532E34 = 1;
    h_SpeechDelay = 1.0f;
    h_BlinkTime = 0.0f;
    h_Unk55CDE8 = 0;
    h_Closing = 0;
    h_CloseDelay = 0.0f;
    h_State = (g_LevelHasRooms || g_HasGround) ? 2 : 3;
}
RE_HOOK(0x004EA210, Hangar_Open);

// Leaves the screen with the craft the carousel turns to.
void __cdecl Hangar_Close(void)
{
    u32 n = h_Current;
    Hangar* h = &h_Hangars[n];
    for (u32 i = 0; i < h->numCrafts; i++) {
        HangarCraft* c = &h->crafts[i];
        if (c->unk_20 != 0)
            c->unk_20 = 0;
        if (c->inst != NULL) {
            Model_FreeInst(c->inst);
            c->inst = NULL;
        }
    }
    if (!(g_LoopFlags & 0x2000) || !(u8)GameLoop_IsEnding())
        Players_ChangeCraft(0, h->crafts[h->next].craft);
    if (g_LoopFlags & 0x2000) {
        if (h->inst != NULL)
            Model_FreeInst(h->inst);
        Hangar_FreePreview();
        g_Time = 0.0f;
        g_StartDelay = 0.5f;
        h_Count--;
    }
    g_LoopFlags &= 0xFFFFCFFE;
    h_Current = 0;
    h_BarHeight = 0.0f;
    Unk_4E6630_Set(0.0f);
    Unk_4E8EA0_RestoreSettings();
    Text_FreeLines();
    Song_EndJingle();
    if (!(u8)GameLoop_IsEnding()) {
        sndFXAssignVolGroup2FX(0x59, 0xFE);
        sndFXAssignVolGroup2FX(0x5A, 0xFE);
        sndVolume2(0x7F, 500, 0xFE);
        Speech_Unk_4AA2C0();
        Speech_Unk_4AA300();
        gsys_FFStub_424d00();
    } else {
        sndVolume(0, 500, 0xFF);
        Speech_Unk_4AA2C0();
    }
    h_State = 1;
}
RE_HOOK(0x004EA800, Hangar_Close);

// The first frame with the craft models loaded: removes the player's craft and sets up the carousel.
static void Enter(Hangar* h)
{
    u8* craft = *(u8* P32*)(g_GameConfig + 0x6C);
    if (*(void* P32*)(craft + 0x84) != NULL) {
        EngineGlow_Free(*(struct EngineGlow* P32*)(craft + 0x84));
        *(void* P32*)(*(u8* P32*)(g_GameConfig + 0x6C) + 0x84) = NULL;
    }
    ModelInst* model = *(ModelInst* P32*)(*(u8* P32*)(g_GameConfig + 0x6C) + 0x30);
    if (model != NULL) {
        Model_FreeInst(model);
        *(ModelInst* P32*)(*(u8* P32*)(g_GameConfig + 0x6C) + 0x30) = NULL;
        *(u32*)((u8*)Obj_Get(g_PlayerObjIds[0]) + 0xC) = 0;
    }
    craft = *(u8* P32*)(g_GameConfig + 0x6C);
    if (craft[0x118]) {
        sndRemoveEmitter((SND_EMITTER*)(craft + 0x88));
        *(*(u8* P32*)(g_GameConfig + 0x6C) + 0x118) = 0;
    }
    Hangar_SetUpCarousel(h);
    h_SpeechDelay = 1.0f;
    PrintCraftLines(h->crafts[0].craft);
    if (h->numCrafts > 1) {
        f32 scale = RE_GLOBAL(0x00532F38, f32);
        long double y = (long double)40.0f / scale * ((long double)g_ScreenHeight * 0.002232143f) * scale * 0.7f;
        y = (long double)RE_GLOBAL(0x00532EA0, f32) - y;
        h_ArrowsY = (f32)y;
        h_ArrowY = (f32)y;
        PlaceArrows();
    }
    if ((g_LoopFlags & 0x2000) && (g_HasGround || g_LevelHasRooms))
        Hangar_StartDeparture();
}

// Turns the carousel toward the craft it was told to show.
static void Turn(Hangar* h, f32 dt)
{
    f32 step = (f32)(90.0f * (long double)dt);
    if (!((long double)h_TurnTotal * 0.5f < h->turnLeft)) {
        PrintCraftLines(h->crafts[h->next].craft);
        if (h->numCrafts > 1)
            PlaceArrows();
    }
    if (h->turnLeft < step) {
        HangarCraft* c = &h->crafts[h->current];
        if (c->inst != NULL) {
            if (c->unk_20 != 0)
                c->unk_20 = 0;
            Model_FreeInst(h->crafts[h->current].inst);
            h->crafts[h->current].inst = NULL;
        }
        h->current = h->next;
        step = h->turnLeft;
        h_SpeechDelay = 1.0f;
    } else {
        h->turnLeft = h->turnLeft - step;
        h_SpeechDelay = 10.0f;
    }
    if (h->turnBack)
        h->spin = h->spin - step;
    else
        h->spin = step + h->spin;
    // kept within -180 .. 180
    long double r = fmodl((long double)h->spin + 180.0f, 360.0);
    if (r < 0.0f)
        h->spin = (f32)(r + 180.0f);
    else
        h->spin = (f32)(r - 180.0f);
}

// Reads the stick and starts a turn of the carousel.
static void Choose(Hangar* h)
{
    u32 buttons = Input_ReadDevices(g_Joystick);
    f32 x = 0.0f;
    if (buttons & 0x800000)
        x = -1.0f;
    else if (buttons & 0x400000)
        x = 1.0f;
    if (!(x > 0.2f || x < -0.2f))
        x = 0.0f;
    if (h->numCrafts < 2 || x == 0.0f)
        return;
    u32 i = h->current;
    if (x < 0.0f) {
        h->next = i == 0 ? h->numCrafts - 1 : i - 1;
        const f32 a = h->crafts[h->next].angle, b = h->crafts[i].angle;
        if (a < b)
            h->turnLeft = b - a;
        else
            h->turnLeft = (f32)(360.0f - (long double)a + b);
        h->turnBack = 0;
    } else {
        h->next = i == h->numCrafts - 1 ? 0 : i + 1;
        const f32 a = h->crafts[h->next].angle, b = h->crafts[i].angle;
        if (a > b)
            h->turnLeft = a - b;
        else
            h->turnLeft = (f32)(360.0f - (long double)b + a);
        h->turnBack = 1;
    }
    h_TurnTotal = h->turnLeft;
    if (h->current != h->next) {
        sndFXStart(0x5A, 0x72, 0x40, 0);
        Speech_Unk_4AA2C0();
        Speech_Unk_4AA300();
        h_SpeechDelay = 10.0f;
    }
    if (h->crafts[h->next].inst == NULL)
        Hangar_LoadCraft(h, &h->crafts[h->next]);
}

void __fastcall Hangar_Update(const f32* dt)
{
    Input_Poll();
    if (h_Closing) {
        if ((g_LoopFlags & 0x2000) && (u8)GameLoop_IsEnding()) {
            long double t = (long double)h_CloseDelay - *dt;
            h_CloseDelay = (f32)t;
            if (t > 0.0f)
                return;
        }
        if (--h_Closing == 0)
            Hangar_Close();
        return;
    }
    if (!(g_LoopFlags & 0x1000) || (g_LoopFlags & 2))
        return;
    Hangar* h = &h_Hangars[h_Current];
    if (!Camera_IsFlybyDone(0) && !(g_LoopFlags & 0x2000)) {
        Camera_Update(*dt);
        return;
    }
    if (!h->ready) {
        Enter(h);
        return;
    }
    if ((g_LoopFlags & 0x2000) && h_State == 2) {
        h_State = 2;
        Hangar_UpdateDeparture(*dt);
        Camera_Update(*dt);
        return;
    }
    if (Input_Buttons(0) & 0x8000) {
        if (!h_HeldSelect) {
            sndFXStart(0x59, 0x72, 0x40, 0);
            if (g_LoopFlags & 0x2000) {
                h_Closing = 2;
                hal_SetBorderFlagC(1);
                g_StartDelay = 0.5f;
                h_State = 4;
                return;
            }
            Hangar_Close();
            h_State = 4;
            return;
        }
    } else {
        h_HeldSelect = 0;
    }
    if (g_LoopFlags & 0x2000) {
        if (Input_Buttons(0) & 0x4000) {
            if (!h_HeldBack) {
                sndFXStart(0x59, 0x72, 0x40, 0);
                h_Closing = 2;
                hal_SetBorderFlagC(1);
                g_StartDelay = 1.0f;
                h_CloseDelay = 1.5f;
                h_State = 4;
                GameLoop_RequestEnd(0);
                g_Unk54381F = 1;
                sndVolume(0, 500, 0xFF);
                Speech_Unk_4AA2C0();
                return;
            }
        } else {
            h_HeldBack = 0;
        }
    }
    h_State = 3;
    h->turn = (f32)((long double)h_SpinSpeed * *dt + h->turn);
    if (h->current != h->next)
        Turn(h, *dt);
    else
        Choose(h);
    Unk_4E9920_Announce(*dt);
    long double pulse = (long double)*dt * 0.5f + h->pulse;
    h->pulse = (f32)pulse;
    if (!(pulse < 1.0f))
        h->pulse = 0.0f;
}
RE_HOOK(0x004EA9D0, Hangar_Update);

// Places the craft on the carousel and links them into the views.
static void DrawCarousel(ModelView* views, Hangar* h)
{
    const ObjFrame* camera = (const ObjFrame*)views[0].camera;
    for (u32 i = 0; i < h->numCrafts; i++) {
        HangarCraft* c = &h->crafts[i];
        if (c->inst == NULL || c->inst->def == NULL || (i != h->current && i != h->next))
            continue;
        HalMatrix view, turn, out, own;
        Frame_ToMatrix(&view, camera, 1.0f);
        hal_MtxIdentity(&turn);
        const HalVec3 centre = c->inst->def->sphereCentre;
        HalVec3 v;
        v.x = (f32)((long double)c->scale * centre.x);
        v.y = (f32)((long double)c->scale * centre.y);
        v.z = (f32)((long double)c->scale * centre.z);
        hal_MtxSetTranslation(&turn, v.x, v.y, v.z);
        hal_MtxRotateY(&turn, h->spin);
        hal_MtxAddTranslation(&turn, -v.x, -v.y, -v.z);
        hal_MtxMul(&view, &turn, &out);
        view = out;
        Frame_ToMatrix(&own, camera, c->scale);
        own.t = (HalVec3){ 0.0f, 0.0f, 0.0f };
        HalVec3 axis, pos;
        HalQuat q;
        hal_VecCross(&axis, &camera->up, &camera->fwd);
        hal_QuatFromAxisAngle(&q, &axis, k_Quarter);
        hal_MtxMulQuat(&own, &q);
        hal_QuatFromAxisAngle(&q, &camera->up, h->turn);
        hal_MtxMulQuat(&own, &q);
        HalMatrix* m = (HalMatrix*)(*(u8* P32*)((u8*)c->inst + 0x1C) + 4);
        *m = own;
        hal_MtxTransformPoint(&view, &c->pos, &pos);
        m = (HalMatrix*)(*(u8* P32*)((u8*)c->inst + 0x1C) + 4);
        m->t = pos;
        Model_Link(views, c->inst, 1, 3);
    }
}

static f32 Ease3(long double t)
{
    return (f32)((3.0f - (t + t)) * t * t);
}

void __fastcall Hangar_Draw(ModelView* views)
{
    if (!(g_LoopFlags & 0x1000) || h_Closing)
        return;
    if (g_StartDelay > 0.0f)
        return;
    Hangar* h = &h_Hangars[h_Current];
    if (!h->ready)
        return;
    if ((g_LoopFlags & 0x2000) && h_State == 2) {
        Hangar_DrawScene(views);
        return;
    }
    if (!Camera_IsFlybyDone(0))
        return;

    // the light comes from the side and above
    const ObjFrame* frame = (const ObjFrame*)Camera_Get(0);
    ObjFrame cam;
    memcpy(&cam, frame, sizeof cam);
    HalVec3 side;
    hal_VecCross(&side, &cam.up, &cam.fwd);
    side.x = side.x * -1.0f;
    side.y = 0.0f;
    cam.fwd.y = 0.0f;
    side.z = side.z * -1.0f;
    HalVec3* dir = &h->light.dir;
    *dir = side;
    dir->x = cam.fwd.x + dir->x;
    dir->y = cam.fwd.y + dir->y;
    dir->z = cam.fwd.z + dir->z;
    hal_VecNormalize(dir);
    dir->y = 1.0f;
    hal_VecNormalize(dir);

    DrawCarousel(views, h);
    if (g_LoopFlags & 0x2000)
        Hangar_DrawScene(views);

    f32 dt = *(const f32*)((const u8*)views + 0x290);
    long double alpha;
    if (h->current != h->next) {
        long double t = (long double)h->turnLeft / ((long double)h_TurnTotal * 0.5f);
        t = t < 1.0f ? 1.0f - t : t - 1.0f;
        if (t < 0.0f)
            t = 0.0f;
        alpha = (3.0f - (t + t)) * t * t;
    } else if (h_Fade < 1.0f) {
        long double t = (long double)h_Fade / h_TurnTotal;
        if (!(t < 1.0f))
            t = 1.0f;
        alpha = (3.0f - (t + t)) * t * t;
        h_Fade = h_Fade + dt;
    } else {
        alpha = 1.0f;
    }
    for (int i = 1; i <= 4; i++) {
        HudSprite* s = g_Texts[i];
        if (i == 1) {
            *(u32*)s->color = RE_GLOBAL(0x0052BD7C, u32);
        } else {
            s->color[0] = 0xBB;
            s->color[1] = 0xBB;
            s->color[2] = 0xBB;
        }
        if (!(alpha < 1.0f))
            s->alpha = 0xFF;
        else
            s->alpha = (u8)(s32)(alpha * 255.0f);
    }
    HudSprite* P32* list = *(HudSprite* P32* P32*)&views[0].unk_00;
    if (h->numCrafts > 1) {
        u8 a = (u8)(s32)(alpha * 255.0f);
        RE_GLOBAL(0x0055B883, u8) = a;
        RE_GLOBAL(0x0055CD8B, u8) = a;
        if (h->current != h->next) {
            if (h->turnBack) {
                RE_GLOBAL(0x0055CD68, u32) = RE_ADDR(0x0055B766);
                RE_GLOBAL(0x0055B860, u32) = RE_ADDR(0x0055CCF8);
            } else {
                RE_GLOBAL(0x0055B860, u32) = RE_ADDR(0x0055B764);
                RE_GLOBAL(0x0055CD68, u32) = RE_ADDR(0x0055B762);
            }
            h_BlinkTime = 0.0f;
            h_Unk55CDE8 = 0;
        } else {
            h_BlinkTime = hal_Rounded((long double)h_BlinkTime + dt);
            long double blink = cosl((long double)3.1415927f * h_BlinkTime);
            if (blink < 0.0f)
                blink = -blink;
            blink = blink * 255.0f;
            if (!(blink < 255.0f))
                blink = 255.0f;
            u8 b = (u8)(s32)blink;
            RE_GLOBAL(0x0055B883, u8) = b;
            RE_GLOBAL(0x0055CD8B, u8) = b;
            RE_GLOBAL(0x0055B860, u32) = RE_ADDR(0x0055CCF8);
            RE_GLOBAL(0x0055CD68, u32) = RE_ADDR(0x0055B762);
        }
        RE_GLOBAL(0x0055CD60, HudSprite* P32) = list[2];
        list[2] = (HudSprite*)RE_ADDR(0x0055B858);
    }
    HudSprite* head = Text_LinkLines();
    g_Texts[0]->next = list[2];
    list[2] = head;
}
RE_HOOK(0x004EB8D0, Hangar_Draw);

// The values the flight out starts with, set as C++ initializers.
void __cdecl Hangar_SetRise(void)
{
    h_ForwardSpeed = k_InitialForward;
}
RE_HOOK(0x004EC020, Hangar_SetRise);

void __cdecl Hangar_InitRise(void)
{
    Hangar_SetRise();
}
RE_HOOK(0x004EC000, Hangar_InitRise);

void __cdecl Hangar_SetDrop(void)
{
    h_DropSpeed = k_InitialDrop;
}
RE_HOOK(0x004EC060, Hangar_SetDrop);

void __cdecl Hangar_InitDrop(void)
{
    Hangar_SetDrop();
}
RE_HOOK(0x004EC040, Hangar_InitDrop);

static ModelInst* LoadModel(const char* name)
{
    Actor_LoadCraftModel(name);
    ModelInst* inst = Model_CreateInst(name, NULL);
    Frame_ToMatrix((HalMatrix*)(*(u8* P32*)((u8*)inst + 0x1C) + 4), &h_ViewFrame,
                   (f32)((long double)*(const f32*)&inst->def->unk_3c * 0.01));
    return inst;
}

static void Place(ModelInst* P32* slot, const char* name)
{
    *slot = LoadModel(name);
    Parts_SetShared((u8*)*slot + 0x10, h_PartSettings);
}

static u32 PlaceRow(u32 at, const char* format, u32 count)
{
    char name[0x50];
    for (u32 i = 1; i <= count; i++) {
        crt_sprintf(name, format, i);
        Place(&h_Models[at++], name);
    }
    return at;
}

void __cdecl Hangar_LoadPreviewSmall(void)
{
    u32 at = PlaceRow(0, (const char*)RE_ADDR(0x0053316C), 12);      // "fl0%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533168), 4);          // "r%d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533160), 4);          // "wk%d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533158), 5);          // "wl0%d"
    PlaceRow(at, (const char*)RE_ADDR(0x00533154), 1);               // "k%d"
}
RE_HOOK(0x004EC110, Hangar_LoadPreviewSmall);

void __cdecl Hangar_LoadPreviewFull(void)
{
    char name[0x50];
    u32 at = PlaceRow(0, (const char*)RE_ADDR(0x005331BC), 1);       // "k_%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x005331B4), 11);         // "f_%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x005331A8), 4);          // "wk_%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x005331A0), 4);          // "c_%.2d"
    crt_sprintf(name, (const char*)RE_ADDR(0x0052A818));             // "bw"
    Place(&h_Models[at++], name);
    crt_sprintf(name, (const char*)RE_ADDR(0x0052A804));             // "bw_fxt"
    Place(&h_Models[at++], name);
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533198), 5);          // "l_%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533190), 3);          // "r_%.2d"
    at = PlaceRow(at, (const char*)RE_ADDR(0x00533184), 5);          // "pl_%.2d"
    PlaceRow(at, (const char*)RE_ADDR(0x00533178), 4);               // "pr_%.2d"
}
RE_HOOK(0x004EC3D0, Hangar_LoadPreviewFull);

// Loads the hangar's inside, for leaving it from a level with rooms or ground.
void __cdecl Hangar_LoadPreview(void)
{
    memset(h_Models, 0, 39 * sizeof(ModelInst* P32));
    h_PartSettings[8] = 0;
    h_Shrink[0] = 1.0f;
    h_Shrink[1] = 1.0f;
    h_Shrink[2] = 1.0f;
    *(u32*)h_PartSettings = 0;
    h_Trail = NULL;
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    if (g_LowMemory)
        Hangar_LoadPreviewSmall();
    else
        Hangar_LoadPreviewFull();
}
RE_HOOK(0x004EC080, Hangar_LoadPreview);

void __cdecl Hangar_FreePreview(void)
{
    if (g_HasGround || g_LevelHasRooms) {
        u32 n = g_LowMemory ? 26 : 39;
        for (u32 i = 0; i < n; i++) {
            if (h_Models[i] != NULL) {
                Model_FreeInst(h_Models[i]);
                h_Models[i] = NULL;
            }
        }
    }
    hal_SetBorderFlagC(1);
}
RE_HOOK(0x004EC900, Hangar_FreePreview);

// Sets up the camera and the craft that flies out of the hangar.
void __cdecl Hangar_StartDeparture(void)
{
    h_Time = 0.0f;
    h_ForwardSpeed = k_InitialForward;
    f32 duration = k_Duration;
    Hangar* h = &h_Hangars[h_Current];
    h_EndZ = (f32)((long double)k_EndDistance -
                   ((long double)k_ForwardAccel * k_Duration * 0.5f + k_InitialForward) * k_Duration);
    ModelInst* inst = h->crafts[0].inst;
    h_Craft = inst;
    f32 scale = hal_Rounded((long double)*(const f32*)&inst->def->unk_3c * 0.008f);
    if (h->crafts[0].craft == 0xB)
        scale = hal_Rounded((long double)scale * 0.4f);
    h_CraftScale = scale;
    union { ObjFrame frame; u8 body[0x30]; } copy;      // copied as a body, as HangarEngines_Create reads it
    memcpy(copy.body, &h->frame, sizeof copy.body);
    copy.frame.pos.x = hal_Rounded((long double)copy.frame.fwd.x * k_EndDistance + copy.frame.pos.x);
    copy.frame.pos.y = hal_Rounded((long double)k_EndDistance * copy.frame.fwd.y + copy.frame.pos.y);
    copy.frame.pos.z = hal_Rounded((long double)copy.frame.fwd.z * k_EndDistance + copy.frame.pos.z);
    h_CraftPos.x = copy.frame.pos.x;
    h_CraftPos.z = copy.frame.pos.z;
    copy.frame.pos.y = hal_Rounded((long double)copy.frame.pos.y - h_CraftHeights[h->crafts[0].craft]);
    h_CraftPos.y = copy.frame.pos.y;
    f32 k = (f32)((long double)scale / h->crafts[0].scale);

    // the eye: the offset from the craft, turned like the craft on the carousel
    HalMatrix m, offset, out, at;
    HalQuat q;
    hal_MtxSetScale(&m, k, k, k);
    hal_QuatFromAxisIndex(&q, 0, k_Quarter);
    hal_MtxMulQuat(&m, &q);
    hal_QuatFromAxisIndex(&q, 4, h->turn);
    hal_MtxMulQuat(&m, &q);
    HalVec3 v = h_ViewOffset;
    hal_MtxSetTranslation(&offset, -v.x, -v.y, -v.z);
    hal_MtxMul(&m, &offset, &out);
    m = out;
    Frame_ToMatrix(&at, &copy.frame, 1.0f);
    hal_MtxMul(&at, &m, &out);
    m = out;
    Frame_FromMatrix(&h_Eye, &m);
    const HalVec3 centre = h_Craft->def->sphereCentre;
    HalVec3 c, moved;
    c.x = (f32)((long double)centre.x * scale);
    c.y = (f32)((long double)centre.y * scale);
    c.z = (f32)((long double)centre.z * scale);
    Frame_ToMatrix(&m, &h_Eye, 1.0f);
    m.t = (HalVec3){ 0.0f, 0.0f, 0.0f };
    hal_MtxTransformPoint(&m, &c, &moved);
    h_Eye.pos.x = hal_Rounded((long double)h_Eye.pos.x + moved.x);
    h_Eye.pos.y = hal_Rounded((long double)h_Eye.pos.y + moved.y);
    h_Eye.pos.z = hal_Rounded((long double)h_Eye.pos.z + moved.z);
    COPY_BODY(g_Camera, h_Eye);
    COPY_BODY(h_EyeStart, h_Eye);
    h_EyeOffset.x = h_Eye.pos.x - copy.frame.pos.x;
    h_EyeOffset.y = h_Eye.pos.y - copy.frame.pos.y;
    h_EyeOffset.z = h_Eye.pos.z - copy.frame.pos.z;
    h_DropSpeed = k_InitialDrop;
    long double drop = ((long double)k_DropAccel * duration * 0.5f + k_InitialDrop) * duration;
    h_Eye.pos.z = (f32)((long double)h_Eye.pos.z - drop);
    copy.frame.pos.z = (f32)((long double)h_EndZ + h->frame.pos.z);
    h_CraftPos = copy.frame.pos;
    h_Trail = EngineGlow_Create(h_Craft, 0);
    HangarEngines_Create(h_Craft, &copy.frame, h->crafts[0].craft);
}
RE_HOOK(0x004EC990, Hangar_StartDeparture);

static void SetLights(Hangar* h, long double t)
{
    for (int i = 0; i < 3; i++)
        h->ambient[i] = (f32)(k_Ambient * t);
    h->light.color.x = (f32)(k_Light * t);
    h->light.color.y = (f32)(k_Light * t);
    h->light.color.z = (f32)(k_Light * t);
}

void __stdcall Hangar_UpdateDeparture(f32 dt)
{
    if (h_State != 2)
        return;
    h_Time = h_Time + dt;
    Hangar* h = &h_Hangars[h_Current];
    if ((long double)k_EndDistance + h->frame.pos.z > h_CraftPos.z) {
        long double speed = (long double)k_ForwardAccel * dt + h_ForwardSpeed;
        h_ForwardSpeed = (f32)speed;
        h_CraftPos.z = (f32)(speed * dt + h_CraftPos.z);
        long double end = (long double)k_EndDistance + h->frame.pos.z;
        if ((long double)h_CraftPos.z > end)
            h_CraftPos.z = (f32)end;
        long double drop = (long double)k_DropAccel * dt + h_DropSpeed;
        h_DropSpeed = (f32)drop;
        long double z = drop * dt + h_Eye.pos.z;
        h_Eye.pos.z = (f32)z;
        if (z > h_EyeStart.pos.z)
            COPY_BODY(h_Eye, h_EyeStart);
        COPY_BODY(g_Camera, h_Eye);
        HangarEngines_Nop(&h_CraftPos, 0, dt);
    } else {
        COPY_BODY(g_Camera, h_EyeStart);
        if (h_Trail != NULL) {
            EngineGlow_Free(h_Trail);
            h_Trail = NULL;
            Unk_4EF480_SetFlag();
        }
        if (Hangar_ShrinkPreview(dt)) {
            h_State = 3;
            for (int i = 0; i < 3; i++)
                h->ambient[i] = k_Ambient;
            h->light.color.x = k_Light;
            h->light.color.y = k_Light;
            h->light.color.z = k_Light;
            return;
        }
    }
    long double t = (long double)h_Time / k_Duration;
    if (t < 1.0f)
        SetLights(h, t * t);
    ObjFrame frame;
    memcpy(&frame, &h->frame, sizeof frame);
    frame.pos = h_CraftPos;
    Frame_ToMatrix((HalMatrix*)(*(u8* P32*)((u8*)h_Craft + 0x1C) + 4), &frame, h_CraftScale);
}
RE_HOOK(0x004ECE80, Hangar_UpdateDeparture);

// Shrinks the hangar's inside away; true once it is small enough.
u8 __stdcall Hangar_ShrinkPreview(f32 dt)
{
    if (!(h_Shrink[0] > h_ScaleLimit))
        return 1;
    long double step = (long double)dt * -2.0f;
    long double v = step + h_Shrink[0];
    h_Shrink[0] = (f32)v;
    if (v < h_ScaleLimit) {
        const u32 limit = RE_GLOBAL(0x00532F58, u32);
        *(u32*)&h_Shrink[0] = limit;
        *(u32*)&h_Shrink[1] = limit;
        *(u32*)&h_Shrink[2] = limit;
        return 1;
    }
    h_Shrink[1] = (f32)(step + h_Shrink[1]);
    h_Shrink[2] = (f32)(step + h_Shrink[2]);
    return 0;
}
RE_HOOK(0x004ED190, Hangar_ShrinkPreview);

static void DrawPreviewModel(ModelView* views, const ObjFrame* frame, ModelInst* inst)
{
    Frame_ToMatrix((HalMatrix*)(*(u8* P32*)((u8*)inst + 0x1C) + 4), frame,
                   (f32)((long double)*(const f32*)&inst->def->unk_3c * 0.01));
    Model_Link(views, inst, 1, 3);
}

// The hangar's inside and the craft flying out.
void __fastcall Hangar_DrawScene(ModelView* views)
{
    Hangar* h = &h_Hangars[h_Current];
    if (h_State == 2 && h->crafts[0].inst != NULL) {
        ObjFrame frame;
        memcpy(&frame, &h->frame, sizeof frame);
        frame.pos = h_CraftPos;
        Frame_ToMatrix((HalMatrix*)(*(u8* P32*)((u8*)h_Craft + 0x1C) + 4), &frame, h_CraftScale);
        Model_Link(views, h_Craft, 1, 3);
        HalVec3 velocity = { 0.0f, 0.0f, (f32)((long double)h_ForwardSpeed * 10.0f) };
        if (h_Trail != NULL)
            EngineGlow_Update(h_Trail, &velocity, *(const f32*)((const u8*)views + 0x290));
    }
    HangarEngines_Draw(views);
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    if (g_LowMemory) {
        for (u32 i = 0; i < 26; i++) {
            if (h_Models[i] != NULL)
                DrawPreviewModel(views, &h->frame, h_Models[i]);
        }
    } else {
        // Quirk: the first model is left out.
        for (u32 i = 38; i > 0; i--)
            DrawPreviewModel(views, &h->frame, h_Models[i]);
    }
}
RE_HOOK(0x004ED230, Hangar_DrawScene);
