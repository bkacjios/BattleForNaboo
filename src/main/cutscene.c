// In-game cutscenes: the level intro's black bar, the camera moves and events, and the actors that play.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "ai/ai.h"
#include "camera/camera.h"
#include "craft/secondary.h"
#include "main/controller.h"
#include "main/cutscene.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/gameloop.h"
#include "main/object.h"
#include "main/score.h"
#include "main/script.h"
#include "musyx/lib.h"
#include "world/l3d.h"
#include "world/spline.h"

#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_LoopRequests      RE_GLOBAL(0x00543B88, u32)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)        // cutscene + 1
#define g_StartDelay        RE_GLOBAL(0x00542D50, f32)
#define g_DelayedCutscene   RE_GLOBAL(0x00543104, u8)
#define g_CutsceneDelay     RE_GLOBAL(0x00543038, f32)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_NoSky             RE_GLOBAL(0x0054384B, u8)
#define g_Unk542A1F         RE_GLOBAL(0x00542A1F, u8)
#define g_Unk543074         RE_GLOBAL(0x00543074, u32)
#define g_Unk543858         RE_GLOBAL(0x00543858, u32)
#define g_Unk548F48         RE_GLOBAL(0x00548F48, u8)
#define g_Unk54381C         RE_GLOBAL(0x0054381C, u8)
#define g_PlayerLives       RE_GLOBAL(0x0054C710, s32)
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)
#define g_ObjLists          RE_ARRAY(0x005430A8, ObjId)
#define g_Level             RE_GLOBAL(0x0054C4B8, u8*)
#define g_NumStaticActors   RE_GLOBAL(0x0054C500, u32)
#define g_StaticStates      RE_GLOBAL(0x005499AC, u8*)       // 0x1c each, +0x16 state bits
#define g_GameConfig        RE_GLOBAL(0x0054C700, u8*)
#define g_Players           ((void*)0x0054C558)
#define g_Camera            ((u8*)0x00548928)                // player 0, slot 0
#define g_CraftModel        RE_ARRAY(0x0052B7C0, u32)        // [craft]
#define g_CraftModel2       RE_GLOBAL(0x0052B7D8, u32)
#define g_CraftModelAlt     RE_GLOBAL(0x0052B7F0, u32)
#define g_CraftModelAlt5    RE_GLOBAL(0x0052B7F4, u32)
#define g_LineCutscenes     RE_ARRAY(0x0051B6ED, s8)         // [level][7], -1 ends
#define g_LineSounds        RE_ARRAY(0x0051B775, u8)         // [level][7]
#define g_IntroDeath        RE_GLOBAL(0x0051B75D, s8)

#define c_Intro             RE_GLOBAL(0x0055B66C, f32)       // seconds left of the level intro
#define c_Current           RE_GLOBAL(0x0055B708, Cutscene*)
#define c_Time              RE_GLOBAL(0x0055B70C, f32)
#define c_Left              RE_GLOBAL(0x0055B710, f32)
#define c_SavedTime         RE_GLOBAL(0x0055B714, f32)
#define c_Delay             RE_GLOBAL(0x0055B71C, s32)       // frames before the setup
#define c_Ready             RE_GLOBAL(0x0055B719, u8)
#define c_Skipping          RE_GLOBAL(0x0055B718, u8)
#define c_Unk700            RE_GLOBAL(0x0055B700, u8)
#define c_FadeOut           RE_GLOBAL(0x0055B720, f32)
#define c_Ending            RE_GLOBAL(0x0055B725, u8)
#define c_EndComplete       RE_GLOBAL(0x0055B726, u8)
#define c_Skippable         RE_GLOBAL(0x0055B727, u8)
#define c_Held              RE_GLOBAL(0x0055B6F6, u8)        // the skip button was down
#define c_NextEventTime     RE_GLOBAL(0x0055B624, f32)
#define c_Event             RE_GLOBAL(0x0055B6C4, u32)
#define c_Key               RE_GLOBAL(0x0055B6C0, u32)
#define c_KeyEnd            RE_GLOBAL(0x0055B650, u32)
#define c_Unk670            RE_GLOBAL(0x0055B670, u8)
#define c_Unk6E8            RE_GLOBAL(0x0055B6E8, u8)
#define c_Unk660            RE_GLOBAL(0x0055B660, f32)
#define c_Unk654            RE_GLOBAL(0x0055B654, u8)
#define c_BarHeight         RE_GLOBAL(0x0055B6C8, s32)
#define c_PathAt            RE_GLOBAL(0x0055B658, f32)
#define c_PathId            RE_GLOBAL(0x0055B6E0, u16)
#define c_PathActor         RE_GLOBAL(0x0055B674, LevelActor*)
#define c_NextActor         RE_GLOBAL(0x0055B668, LevelActor*)
#define c_Spline            RE_GLOBAL(0x0055B6D0, SplineSet)
#define c_SplineLength      RE_GLOBAL(0x0055B6D8, f32)
#define c_Point             RE_GLOBAL(0x0055B678, SplinePoint)
#define c_TargetId          RE_GLOBAL(0x0055B6F4, u16)
#define c_TargetActor       RE_GLOBAL(0x0055B65C, LevelActor*)
#define c_TargetObj         RE_GLOBAL(0x0055B6F8, u32)
#define c_Zooming           RE_GLOBAL(0x0055B724, u8)
#define c_FovFrom           RE_GLOBAL(0x0055B664, f32)
#define c_FovTo             RE_GLOBAL(0x0055B6F0, f32)
#define c_FovTime           RE_GLOBAL(0x0055B620, f32)
#define c_FovAt             RE_GLOBAL(0x0055B6EC, f32)
#define c_TopBar            RE_GLOBAL(0x0055B6FC, f32)
#define c_TopBarTo          RE_GLOBAL(0x0055B704, f32)

RE_FUNC(0x00480570, u16, __cdecl, Screen_GetHeight, (void));
RE_FUNC(0x0040D7B0, void, __fastcall, hal_SetTopBar, (s32 height));
RE_FUNC(0x00489250, void, __fastcall, Mtx_GetAngles, (const HalMatrix* m, HalVec3* out));
RE_FUNC(0x00453930, void, __fastcall, Stream_Play, (u32 a, u32 obj, u32 b, u32 c));
RE_FUNC(0x00454C80, void, __fastcall, Sound_Unk_454C80, (u32 player));
RE_FUNC(0x00454D10, void, __fastcall, Sound_Unk_454D10, (u32 player));
RE_FUNC(0x00455610, void, __cdecl, Unk_455610, (void));
RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_Ground, (void* craft, void* out));
RE_FUNC(0x0048B4F0, void, __thiscall, Players_Unk_48B4F0, (void* players, u32 n));
RE_FUNC(0x0048B5B0, void, __thiscall, Players_Unk_48B5B0, (void* players, u32 n));
RE_FUNC(0x0048B710, void, __thiscall, Players_Unk_48B710, (void* players, u32 n));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u16 room, const void* pos, const HalVec3* move, void* hit, u32 mask));
RE_FUNC(0x004AA2C0, void, __cdecl, Speech_Unk_4AA2C0, (void));
RE_FUNC(0x004AA300, void, __cdecl, Speech_Unk_4AA300, (void));
RE_FUNC(0x004AEA80, void, __cdecl, Input_ClearQueue, (void));
RE_FUNC(0x004AEB00, void, __cdecl, Input_Poll, (void));
RE_FUNC(0x004AEB50, u32, __fastcall, Input_Buttons, (u32 device));
RE_FUNC(0x004C6C10, u8, __fastcall, Voice_IsBusy, (u32 line));
RE_FUNC(0x004C6CB0, void, __fastcall, Voice_Play, (u32 line));
RE_FUNC(0x004D1680, void, __fastcall, Unk_4D1680, (u32 a));

static u16 U16(const void* p, u32 at)
{
    return *(const u16*)((const u8*)p + at);
}

static u8* StaticState(const LevelActor* actor)
{
    u32 obj = *(const u32*)((const u8*)actor + 0x38);
    return g_StaticStates + (obj & 0x7FFFFFFF) * 0x1c + 0x16;
}

static u32 ActorObj(const LevelActor* actor)
{
    return *(const u32*)((const u8*)actor + 0x38);
}

static u32 ActorFlags(const LevelActor* actor)
{
    return *(const u32*)((const u8*)actor + 0x3c);
}

// Hides the two flags of a static actor's state that are kept in its high bits, or shows them.
static void ShowStatic(u8* state)
{
    u8 c = *state;
    if (c & 0x20)
        *state = c | 1;
    c = *state | 2;
    *state = c;
    if (c & 0x80)
        *state = c | 4;
}

// The level intro: looks from the player's craft for four seconds, under a bar.
void __fastcall Cutscene_StartIntro(u8* obj)
{
    if (g_Unk542A1F || g_InCutscene || (g_LoopFlags & 0x5000))
        return;
    u8* o = (u8*)Obj_Get(*(u32*)(obj + 0x38));
    g_Unk542A1F = 1;
    Stream_Play(0, *(u32*)(o + 0x38), 0, 0);
    c_Intro = 4.0f;
    s32 h = Screen_GetHeight();
    s32 v = h * 170 / 224;
    u32 off = (u32)(s64)(((long double)h - (f32)v) * 0.5f);
    union {
        f32 f;
        u32 u;
    } bar = { (f32)off };
    Unk_4E6630_Set(bar.u);
    g_LoopFlags |= 0x200;
    g_StartDelay = g_LevelHasRooms ? 0.5f : 0.3f;
    Input_ClearQueue();
    Input_Poll();
    if ((Input_Buttons(0) & 0x8000) || Ctrl_IsActionPressed(0, 0)) {
        c_Held = 1;
    } else {
        c_Held = 0;
    }
}
RE_HOOK(0x004E63E0, Cutscene_StartIntro);

void __stdcall Cutscene_UpdateIntro(f32 dt)
{
    long double left = (long double)c_Intro - dt;
    c_Intro = (f32)left;
    if (left < 3.0f) {
        Input_Poll();
        if ((Input_Buttons(0) & 0x8000) || Ctrl_IsActionPressed(0, 0)) {
            if (!c_Held)
                GameLoop_RequestEnd(0);
            else
                c_Held = 0;
        }
    }
    if (!(c_Intro > 1.5f))
        GameLoop_RequestEnd(0);
}
RE_HOOK(0x004E6560, Cutscene_UpdateIntro);

// Moves the bar toward its height.
void __stdcall Cutscene_UpdateBar(f32 rate)
{
    if (c_TopBar == c_TopBarTo)
        return;
    long double step = (long double)rate * 80.0f;
    f32 s = hal_Rounded(step);
    long double d = fabsl((long double)c_TopBar - c_TopBarTo);
    if (s > d)
        s = (f32)d;
    c_TopBar = c_TopBar < c_TopBarTo ? (f32)((long double)c_TopBar + s) : (f32)((long double)c_TopBar - s);
    hal_SetTopBar((s32)c_TopBar);
}
RE_HOOK(0x004E6650, Cutscene_UpdateBar);

// Starts or checks the voice line of the cutscene; returns whether it has none or it is over.
u8 __fastcall Cutscene_PlayLine(u32 cutscene, u8 done)
{
    if (g_LoopFlags & 0x40000)
        return 0;
    u8 level = g_StartLevel;
    if (level == 0x15) {
        if (!done)
            return Voice_IsBusy(0x43) ? 1 : 0;
        Voice_Play(0x43);
        return 0;
    }
    if (g_LoopFlags & 0x10000)
        return 1;
    if (level == 0x14) {
        if (!done)
            return Voice_IsBusy(0) ? 1 : 0;
        Voice_Play(0);
        return 0;
    }
    u32 i;
    for (i = 0;; i++) {
        if (i >= 7)
            return 1;
        s8 c = g_LineCutscenes[level * 7 + i];
        if (c == -1)
            return 1;
        if (cutscene == (u32)(s32)c)
            break;
    }
    if (!done) {
        if (Voice_IsBusy(g_LineSounds[level * 7 + i]))
            return 1;
        level = g_StartLevel;
    }
    Voice_Play(g_LineSounds[level * 7 + i]);
    return 0;
}
RE_HOOK(0x004E6710, Cutscene_PlayLine);

x87_ret __cdecl Cutscene_TimeLeft(void)
{
    long double left = (long double)c_Current->length - c_Time;
    if (c_FadeOut > 0.0f)
        return 0.0f;
    if (left < 0.0f)
        return 0.0f;
    return left;
}
RE_HOOK(0x004E6830, Cutscene_TimeLeft);

// Whether a script ends the level (command 0x1e), over its blocks; sets the kind of end.
u8 __fastcall Script_FindEndCommand(const u8* s)
{
    for (;;) {
        u8 conditions = s[1];
        if (conditions == 0 && s[2] == 0)
            return 0;
        const u8* p = s + 4;
        for (s32 n = conditions; n > 0; n--)
            p += p[1] * 4;
        for (s32 n = s[2]; n > 0; n--) {
            if (p[0] == 0x1e) {
                c_EndComplete = p[3] == 0;
                return 1;
            }
            p += p[1] * 4;
        }
        s += s[3] * 4 + 4;
    }
}
RE_HOOK(0x004E6880, Script_FindEndCommand);

// At the end of the camera's path, picks the next one whose conditions hold (or stays). Always 1.
u32 __cdecl Cutscene_NextPath(void)
{
    const u32* e = (const u32*)((const u8*)c_PathActor + 0x5c);
    u8 pass = 0;
    for (s32 i = 0; i < 4; i++, e += 5) {
        if (e[4] == 0 || (e[4] & 0xFFFF) == 0xFFFF)
            continue;
        u32 flag = e[0];
        if (flag != 0 && (flag & 0xFFFF) != 0xFFFF) {
            s32 n = (flag & 0xFFFF0000) == 0x20000 ? (s32)(flag & 0x7F) : (s32)(flag & 0x7F) + 0x80;
            if (n != 0) {
                u8 set;
                if (n > 0 && n < 0x80)
                    set = (RE_ARRAY(0x00543110, u32)[(n >> 5) & 3] & (1u << (n & 31))) != 0;
                else
                    set = Ai_IsTwo(n - 0x80);
                if (!set)
                    continue;
                pass = 1;
            }
        }
        u32 counter = e[1];
        if (counter != 0 && (counter & 0xFFFF) != 0xFFFF && (counter & 0xFFFF0000) == 0x30000 && (counter & 0x7F)) {
            s32 v = RE_ARRAY(0x00542D54, s32)[counter & 0x7F];
            s32 want = (s32)e[3];
            switch (e[2]) {
            case 0: pass = v >= want; break;
            case 1: pass = v > want; break;
            case 2: pass = v == want; break;
            case 3: pass = v < want; break;
            case 4: pass = v <= want; break;
            }
        }
        if (!pass)
            continue;
        c_NextActor = L3d_GetById((u16)e[4]);
        if (c_NextActor != NULL)
            return 1;
        pass = 0;
    }
    c_NextActor = c_PathActor;
    return 1;
}
RE_HOOK(0x004E6910, Cutscene_NextPath);

static void SetPath(LevelActor* actor)
{
    c_PathActor = actor;
    c_Spline.numPoints = *(const s32*)((const u8*)actor + 0x1c);
    c_Spline.knots = *(const f32* const*)((const u8*)actor + 0x24);
    c_SplineLength = (*(const f32* const*)((const u8*)actor + 0x24))[*(const s32*)((const u8*)actor + 0x1c) - 2];
}

static void StartPath(u16 id)
{
    SetPath(L3d_GetById(id));
    c_PathAt = 0.0f;
    RE_GLOBAL(0x0055B6B8, u32) = 0;
    RE_GLOBAL(0x0055B6BC, u32) = 0xFFFFFFFF;
    RE_GLOBAL(0x0055B6B4, u32) = 0;
    Spline_EvalThrough(&c_Spline, &c_Point, c_PathAt);
}

// The knot the camera's path ends at.
static f32 PathEnd(void)
{
    return c_Spline.knots[c_Spline.numPoints - 3];
}

void __fastcall Cutscene_RunEvent(const CutsceneEvent* e, u8 force)
{
    if (!force && e->time < 0.0f)
        return;
    if (e->zoom) {
        c_FovFrom = e->fovFrom;
        c_FovTo = e->fovTo;
        c_FovTime = e->fovTime;
        c_Zooming = 1;
    }
    if (e->runScript) {
        e->script[0] = 1;
        Script_Run((ScriptBlock*)e->script, 0, 0, NULL);
    }
    if (e->moveCamera) {
        c_PathAt = (f32)((long double)PathEnd() * e->speed);
        u16 path = e->path;
        c_PathId = path;
        if (path > 0)
            StartPath(path);
        else
            c_PathActor = NULL;
        u16 target = e->target;
        c_TargetId = target;
        u32 obj = 0xFFFF;
        if (target > 0) {
            LevelActor* a = L3d_GetById(target);
            c_TargetActor = a;
            obj = ActorObj(a);
        } else {
            c_TargetActor = NULL;
        }
        c_TargetObj = obj;
        Camera_SetTarget(0, 0, obj);
        c_Unk6E8 = 1;
        g_StartDelay = 1.0f;
        *(u32*)&c_Unk660 = *(const u32*)&e->time;
        if (!g_LevelHasRooms)
            g_StartDelay = 0.3f;
        Unk_455610();
    }
    c_Unk670 = e->unk_1e == 0;
}
RE_HOOK(0x004E6AD0, Cutscene_RunEvent);

x87_ret __thiscall CutsceneKey_Ease(const CutsceneKey* key, f32 time)
{
    long double d = (long double)time - key->time;
    long double v = ((d * key->ease[0] + key->ease[1]) * d + key->ease[2]) * d + key->ease[3];
    if (v < 0.0f)
        return 0.0f;
    if (v > 1.0f)
        return 1.0f;
    return v;
}
RE_HOOK(0x004E6CD0, CutsceneKey_Ease);

// Sets the path's speed and the camera's offset between two keys.
void __fastcall Cutscene_BlendKeys(const CutsceneKey* a, const CutsceneKey* b, f32 blend, f32 time)
{
    long double s = CutsceneKey_Ease(a, time);
    c_PathAt = (f32)(PathEnd() * s);
    HalVec3 v = a->offset;
    if (b != NULL) {
        HalVec3 p = a->offset;
        HalVec3 q = b->offset;
        long double dx = (long double)q.x - p.x;
        f32 dy = hal_Rounded((long double)q.y - p.y);
        f32 dz = hal_Rounded((long double)q.z - p.z);
        dx *= blend;
        dy = hal_Rounded((long double)dy * blend);
        dz = hal_Rounded((long double)dz * blend);
        v.x = (f32)(p.x + dx);
        v.y = (f32)((long double)p.y + dy);
        v.z = (f32)((long double)p.z + dz);
    }
    Camera_SetOffsetE8(0, 0, &v);
}
RE_HOOK(0x004E6D40, Cutscene_BlendKeys);

// Puts an actor that moves along a path at a part of it.
void __thiscall Actor_SetPathPos(u16 id, f32 at)
{
    LevelActor* a = L3d_GetById(id);
    if (a == NULL || (ActorFlags(a) & 0x400) || (ActorFlags(a) & 8) || ActorObj(a) == 0xFFFF)
        return;
    u8* obj = (u8*)Obj_Get(ActorObj(a));
    u8* o = *(u8**)(obj + 0x10);
    if (o[0x1ae] != 1)
        return;
    const SplineSet* set = (const SplineSet*)(o + 0x24);
    f32 v = hal_Rounded((long double)set->knots[set->numPoints - 3] * at);
    *(f32*)(o + 0x84) = v;
    Spline_Eval(set, (SplinePoint*)(o + 0x30), v);
}
RE_HOOK(0x004E6ED0, Actor_SetPathPos);

void __fastcall Actor_SetShown(u16 id, u8 shown)
{
    u8* a = (u8*)L3d_GetById(id);
    if (a == NULL)
        return;
    u32 flags = *(u32*)(a + 0x3c);
    if (flags & 0x400)
        return;
    if (flags & 8) {
        u8* state = StaticState((LevelActor*)a);
        if (!shown)
            *state &= 0xF8;
        else
            ShowStatic(state);
        return;
    }
    u32 oid = *(u32*)(a + 0x38);
    if (oid == 0xFFFF) {
        if (!shown) {
            *(u32*)(a + 0x3c) = flags | 0x200;
            return;
        }
        *(u32*)(a + 0x3c) = flags & ~0x200u;
        if (Actor_CheckCondition((LevelActor*)a)) {
            Actor_Spawn((LevelActor*)a);
            if (*(u32*)(a + 0x38) != 0xFFFF) {
                u8* obj = (u8*)Obj_Get(*(u32*)(a + 0x38));
                if (a[3] >= 0x80) {
                    u8* o = *(u8**)(obj + 0x10);
                    if (o != NULL)
                        *(u32*)(o + 8) &= ~2u;
                }
            }
        }
        return;
    }
    u8* obj = (u8*)Obj_Get(oid);
    if (!shown) {
        obj[0x18] |= 0x20;
        *(u32*)(a + 0x3c) |= 0x200;
    } else {
        *(u16*)(obj + 0x18) &= 0xFFDF;
        *(u32*)(a + 0x3c) &= ~0x200u;
    }
}
RE_HOOK(0x004E6F50, Actor_SetShown);

u32 __cdecl Cutscene_Count(void)
{
    return *(u32*)(g_Level + 0x58);
}
RE_HOOK(0x004E7090, Cutscene_Count);

static void Scale10(f32* v)
{
    for (int i = 0; i < 3; i++)
        v[i] = v[i] * 10.0f;
}

// Turns the offsets of the level's cutscenes into pointers, scales their positions and marks their actors.
u8 __cdecl Cutscene_Relocate(void)
{
    u8* level = g_Level;
    if (*(u32*)(level + 0x58) == 0)
        return 0;
    c_Unk654 = 0;
    *(u32*)(level + 0x5c) += (u32)level;
    for (u32 i = 0; i < Cutscene_Count(); i++) {
        u8* base = *(u8**)(g_Level + 0x5c);
        Cutscene* c = (Cutscene*)(base + i * sizeof(Cutscene));
        u32 b = (u32)base;
        c->shownA = (u16*)((u8*)c->shownA + b);
        c->events = (CutsceneEvent*)((u8*)c->events + b);
        c->shownB = (u16*)((u8*)c->shownB + b);
        c->keys = (CutsceneKey*)((u8*)c->keys + b);
        c->wingmen = (u16*)((u8*)c->wingmen + b);
        if (!g_LevelHasRooms)
            Scale10(&c->pos.x);
        for (u32 j = 0; j < c->numEvents; j++) {
            if (c->events[j].runScript)
                c->events[j].script += b;
        }
        for (u32 j = 0; j < c->numKeys; j++) {
            if (!g_LevelHasRooms)
                Scale10(&c->keys[j].offset.x);
        }
        for (u32 j = 0; j < c->numA; j++) {
            u16 id = c->shownA[j];
            if (id > 0)
                (*(u8***)(g_Level + 0x54))[id - 1][3] = 0x80;
        }
        for (u32 k = 0; k < c->numKeys; k++) {
            CutsceneKey* key = &c->keys[k];
            key->mark = 0.0f;
            const CutsceneEvent* e = c->events;
            for (u32 j = 0; j < c->numEvents; j++, e++) {
                if (key->time == e->time && e->moveCamera) {
                    key->mark = -1.0f;
                    break;
                }
                if (key->time < e->time)
                    break;
            }
        }
    }
    return 1;
}
RE_HOOK(0x004E70B0, Cutscene_Relocate);

void __cdecl Cutscene_Nop73D0(void)
{
}
RE_HOOK(0x004E73D0, Cutscene_Nop73D0);

// Before a cutscene: hides the static actors and deletes the others and the shots.
void __cdecl Cutscene_ClearStage(void)
{
    if (!g_InCutscene || c_Current == NULL)
        return;
    u8* state = g_StaticStates + 0x16;
    for (u32 i = 0; i < g_NumStaticActors; i++, state += 0x1c) {
        u8 c = *state & 0x1F;
        *state = c;
        if (c & 1)
            *state = c | 0x20;
        c = *state;
        if (c & 2)
            *state = c | 0x40;
        c = *state;
        if (c & 4)
            *state = c | 0x80;
        *state &= 0xF8;
    }
    u8* level = g_Level;
    for (u32 i = 0; i < *(u32*)level; i++, level = g_Level) {
        u8* a = (*(u8***)(level + 4))[i];
        u32 oid = *(u32*)(a + 0x38);
        if (oid == 0xFFFF || oid == g_PlayerObjIds[0] || (a[0x3c] & 8))
            continue;
        if (Obj_Get(oid) != NULL)
            Obj_Delete(*(u32*)((*(u8***)(g_Level + 4))[i] + 0x38));
        *(u32*)((*(u8***)(g_Level + 4))[i] + 0x38) = 0xFFFF;
    }
    static const u32 lists[2] = { 0xb, 0xc };
    for (int k = 0; k < 2; k++) {
        u32 next;
        for (ObjId id = List_First(g_ObjLists[lists[k]], &next); id != 0xFFFF; id = List_Next(&next)) {
            u8* obj = (u8*)Obj_Get(id);
            Obj_Delete(*(u32*)(obj + 0x14));
        }
    }
}
RE_HOOK(0x004E73F0, Cutscene_ClearStage);

// Spawns an actor if it is not there and may be, and wakes it if it belongs to the cutscene.
static void Bring(u8* a)
{
    Actor_Spawn((LevelActor*)a);
    u32 oid = *(u32*)(a + 0x38);
    if (oid == 0xFFFF)
        return;
    u8* obj = (u8*)Obj_Get(oid);
    if (a[3] >= 0x80) {
        u8* o = *(u8**)(obj + 0x10);
        if (o != NULL)
            *(u32*)(o + 8) &= ~2u;
    }
}

static void Dress(u8* a)
{
    u32 craft = *(u32*)(g_GameConfig + 0x118);
    if (U16(a, 0) == 0x2c) {
        *(u32*)(a + 0x80) = craft - 1;
    } else if ((g_Unk543074 & 0x80000) && craft == 2) {
        *(u32*)(a + 0x4c) = g_StartLevel == 5 ? g_CraftModelAlt5 : g_CraftModelAlt;
    } else {
        *(u32*)(a + 0x4c) = g_CraftModel[craft];
    }
}

// The first frames of a cutscene are over: places the actors, the camera and the path.
void __cdecl Cutscene_Setup(void)
{
    if (!g_InCutscene || c_Current == NULL)
        return;
    Cutscene* c = c_Current;
    for (u32 i = 0; i < c->numA; i++, c = c_Current) {
        u16 id = c->shownA[i];
        if (id > 0) {
            u8* a = (u8*)L3d_GetById(id);
            a[3] |= 0x81;
            if (a[0x3c] & 8)
                ShowStatic(StaticState((LevelActor*)a));
        }
    }
    for (u32 i = 0; i < c->numB; i++, c = c_Current) {
        u16 id = c->shownB[i];
        if (id > 0) {
            u8* a = (u8*)L3d_GetById(id);
            if (a[0x3c] & 8)
                ShowStatic(StaticState((LevelActor*)a));
        }
    }
    if (c->playerActor > 0) {
        Dress((u8*)L3d_GetById(c->playerActor));
        c = c_Current;
    }
    for (u32 i = 0; i < c->numC; i++, c = c_Current) {
        u8* a = (u8*)L3d_GetById(c->wingmen[i]);
        if (g_StartLevel == 3 && *(u32*)(g_GameConfig + 0x118) == 9) {
            if (U16(a, 0) == 0x2c)
                *(u32*)(a + 0x80) = 5;
            else
                *(u32*)(a + 0x4c) = g_CraftModel2;
        } else {
            Dress(a);
        }
    }
    u8 found = 0;
    for (u32 j = 1; j < c->numEvents; j++) {
        if (c->events[j].time > 0.0f && c->events[j].moveCamera)
            found = 1;
    }
    if (!found) {
        for (u32 i = 0; i < c->numA; i++, c = c_Current) {
            u8* a = (u8*)L3d_GetById(c->shownA[i]);
            if (*(u32*)(a + 0x38) == 0xFFFF && !(a[0x3c] & 8) && Actor_CheckCondition((LevelActor*)a))
                Bring(a);
        }
        for (u32 i = 0; i < c->numB; i++, c = c_Current) {
            u8* a = (u8*)L3d_GetById(c->shownB[i]);
            u32 flags = *(u32*)(a + 0x3c);
            if (!(flags & 0x400) && *(u32*)(a + 0x38) == 0xFFFF && !(flags & 8) &&
                Actor_CheckCondition((LevelActor*)a))
                Bring(a);
        }
    }
    Sound_Unk_454C80(0);
    Camera_SetPos(0, 0, &c_Current->pos);
    Camera_SetForward(0, 0, &c_Current->fwd);
    Camera_SetUp(0, 0, &c_Current->up);
    Camera_SetFov(0, 0, c_Current->fov);
    HalVec3 zero = { 0.0f, 0.0f, 0.0f };
    Camera_SetOffsetE8(0, 0, &zero);
    u16 path = c_Current->path;
    c_PathId = path;
    if (path > 0)
        StartPath(path);
    else
        c_PathActor = NULL;
    u16 target = c_Current->target;
    if (target > 0) {
        u8* a = (u8*)L3d_GetById(target);
        if (*(u32*)(a + 0x38) == 0xFFFF && !(a[0x3c] & 8) && Actor_CheckCondition((LevelActor*)a))
            Bring(a);
    }
    target = c_Current->target;
    c_TargetId = target;
    u32 obj = 0xFFFF;
    if (target > 0) {
        LevelActor* a = L3d_GetById(target);
        c_TargetActor = a;
        obj = ActorObj(a);
    } else {
        c_TargetActor = NULL;
    }
    Camera_SetTarget(0, 0, obj);
    c_TargetObj = obj;
    Camera_FindRoom((Camera*)g_Camera);
    c_Skippable = Cutscene_PlayLine(g_InCutscene, 0);
    c_Ready = 1;
}
RE_HOOK(0x004E7580, Cutscene_Setup);

void __cdecl Cutscene_Nop7BE0(void)
{
}
RE_HOOK(0x004E7BE0, Cutscene_Nop7BE0);

void __fastcall Cutscene_StartLater(u8 cutscene, f32 delay)
{
    g_DelayedCutscene = cutscene;
    g_LoopFlags |= 0xC000;
    g_CutsceneDelay = delay;
}
RE_HOOK(0x004E7C00, Cutscene_StartLater);

// Puts the player's craft back after the cutscene that shows its death in the first mission.
static void Respawn(void)
{
    if (!(g_Unk543074 & 0x4000))
        g_PlayerLives--;
    u8 n = g_Unk54381C - 1;
    g_Unk54381C = n;
    if (g_PlayerLives == 0)
        GameLoop_RequestEnd(0);
    u8* cfg = g_GameConfig;
    u8* craft = *(u8**)(cfg + 0x6C);
    HalVec3 pos = *(HalVec3*)craft;
    HalQuat* quat = (HalQuat*)(craft + 0x68);
    HalQuat saved = *quat;
    Players_Unk_48B710(g_Players, 0);
    *(u32*)(craft + 0x334) = *(u32*)(cfg + 0x9C);
    *(u32*)(craft + 0x338) = *(u32*)(cfg + 0x98);
    *(HalVec3*)craft = pos;
    *quat = saved;
    // only a quaternion longer than one is normalized
    f32* q = (f32*)(craft + 0x68);
    long double len = sqrtl((long double)q[0] * q[0] + (long double)q[1] * q[1] + (long double)q[2] * q[2] +
                            (long double)q[3] * q[3]);
    long double inv = 1.0f / len;
    if (inv < 1.0f) {
        for (int i = 0; i < 4; i++)
            q[i] = (f32)(inv * q[i]);
    }
    struct {
        HalMatrix m;
        u8 more[0x20];
    } t;
    hal_QuatToMtx(quat, &t.m);
    const f32* m = (const f32*)&t.m;
    HalVec3* fwd = (HalVec3*)(craft + 0xC);
    HalVec3* up = (HalVec3*)(craft + 0x18);
    HalVec3* side = (HalVec3*)(craft + 0x44);
    fwd->x = m[2];
    fwd->y = m[5];
    fwd->z = m[8];
    hal_VecNormalize(fwd);
    up->x = m[1];
    up->y = m[4];
    up->z = m[7];
    hal_VecNormalize(up);
    hal_VecCross(side, up, fwd);
    hal_VecNormalize(side);
    Mtx_GetAngles(&t.m, (HalVec3*)(craft + 0x50));
    u8* model = *(u8**)(craft + 0x30);
    if (model != NULL)
        Frame_ToMatrix((HalMatrix*)(*(u8**)(model + 0x1C) + 4), (const ObjFrame*)craft, *(f32*)(craft + 0x30C));
    Hud_Reset();
    *(f32*)(craft + 0x12C) = (f32)Craft_Ground(craft, &t);
    memcpy(craft + 0x120, (const u8*)&t + 0x10, 12);
    Secondary_StopAll();
    Secondary_InitFromConfig(0, 0);
    Unk_455610();
    Unk_4D1680(0);
}

void __fastcall Cutscene_Start(u32 n)
{
    if (n >= Cutscene_Count())
        return;
    g_LoopRequests |= 0x40;
    g_InCutscene = (u8)n + 1;
    g_NoSky = 0;
    g_Unk543858 = 7;
    Cutscene* c = (Cutscene*)(*(u8**)(g_Level + 0x5c)) + n;
    c_Time = 0.0f;
    c_Current = c;
    c_SavedTime = g_Time;
    c_Left = c->length;
    c_Skipping = 0;
    c_Unk700 = 0;
    c_Zooming = 0;
    c_Event = 0;
    c_FadeOut = 0.0f;
    c_Unk670 = 1;
    c_Ready = 0;
    if (c->numEvents > 0) {
        c_NextEventTime = c->events[0].time;
        if (c->events[0].time < 0.0f) {
            c_Event = 1;
            c_NextEventTime = c->events[1].time;
        }
    } else {
        c_NextEventTime = 1000000.0f;
    }
    c_Key = 0;
    c_Ending = 0;
    c_EndComplete = 0;
    c_KeyEnd = 1 < c->numKeys ? 1 : 0;
    for (u32 j = 0; j < c->numEvents; j++, c = c_Current) {
        const CutsceneEvent* e = &c->events[j];
        if (e->time == -1.0f && e->runScript)
            c_Ending = Script_FindEndCommand(e->script);
    }
    Cutscene_ClearStage();
    s32 v = Screen_GetHeight() * 170 / 224;
    c_BarHeight = v;
    u32 off = (u32)(Screen_GetHeight() - c_BarHeight) >> 1;
    if (!c_Unk654) {
        union {
            f32 f;
            u32 u;
        } bar = { (f32)off };
        Unk_4E6630_Set(bar.u);
    }
    c_Unk6E8 = 0;
    Input_ClearQueue();
    Input_Poll();
    if ((Input_Buttons(0) & 0x8000) || Ctrl_IsActionPressed(0, 0))
        c_Held = 1;
    else
        c_Held = 0;
    Players_Unk_48B4F0(g_Players, 0);
    if (GameLoop_IsEnding() || c_Ending) {
        Speech_Unk_4AA2C0();
        Speech_Unk_4AA300();
    }
    c_Delay = 2;
    g_StartDelay = 0.2f;
    if (g_StartLevel == 0x10 && g_InCutscene == (s32)g_IntroDeath)
        Respawn();
}
RE_HOOK(0x004E7C30, Cutscene_Start);

static void Remove(u8* a)
{
    u32 oid = *(u32*)(a + 0x38);
    if (oid == 0xFFFF)
        return;
    if (Obj_Get(oid) != NULL)
        Obj_Delete(*(u32*)(a + 0x38));
    *(u32*)(a + 0x38) = 0xFFFF;
}

void __cdecl Cutscene_End(void)
{
    Cutscene* c = c_Current;
    if (c == NULL)
        return;
    g_NoSky = 0;
    if (!c_Skippable && (g_StartLevel == 0x14 || g_StartLevel == 0x15)) {
        Cutscene_PlayLine(g_InCutscene, 1);
        c = c_Current;
    }
    for (u32 i = 0; i < c->numA; i++, c = c_Current) {
        u16 id = c->shownA[i];
        if (id > 0) {
            u8* a = (u8*)L3d_GetById(id);
            u8 kept = a[2];
            a[3] = 0x80;
            if (kept == 0 && !(a[0x3c] & 8))
                Remove(a);
        }
    }
    for (u32 i = 0; i < c->numB; i++, c = c_Current) {
        u16 id = c->shownB[i];
        if (id > 0) {
            u8* a = (u8*)L3d_GetById(id);
            u32 flags = *(u32*)(a + 0x3c);
            if (a[2] == 0 && !(flags & 8)) {
                *(u32*)(a + 0x3c) = flags & ~0x200u;
                Remove(a);
            }
        }
    }
    u8* state = g_StaticStates + 0x16;
    for (u32 i = 0; i < g_NumStaticActors; i++, state += 0x1c) {
        u8 b = *state & 0xF8;
        *state = b;
        if (b & 0x20)
            *state = b | 1;
        b = *state;
        if (b & 0x40)
            *state = b | 2;
        b = *state;
        if (b & 0x80)
            *state = b | 4;
        *state &= 0x1F;
    }
    c = c_Current;
    for (u32 j = 0; j < c->numEvents; j++) {
        const CutsceneEvent* e = &c->events[j];
        if (e->time == -1.0f) {
            c_Skipping = 1;
            Cutscene_RunEvent(e, 1);
            c = c_Current;
            c_Skipping = 0;
        }
    }
    g_LoopRequests |= 0x80;
    c_Current = NULL;
    c_Zooming = 0;
    c_PathId = 0;
    c_PathActor = NULL;
    c_TargetId = 0;
    c_TargetActor = NULL;
    g_InCutscene = 0;
    g_Unk543858 = 0;
    Unk_4E6630_Set(0);
    g_StartDelay = g_LevelHasRooms ? 1.0f : 0.3f;
    Speech_Unk_4AA2C0();
    Unk_455610();
    Ctrl_LatchInputs();
    if (!GameLoop_IsEnding() && !(g_LoopFlags & 0x10000)) {
        Players_Unk_48B5B0(g_Players, 0);
        Speech_Unk_4AA300();
        Sound_Unk_454D10(0);
    } else {
        g_StartDelay = 10.0f;
    }
    g_Time = c_SavedTime;
}
RE_HOOK(0x004E8180, Cutscene_End);

static u8 SkipPressed(void)
{
    return (Input_Buttons(0) & 0x8000) || Ctrl_IsActionPressed(0, 0);
}

void __stdcall Cutscene_Update(f32 dt)
{
    if (!c_Ready) {
        if (--c_Delay == 0)
            Cutscene_Setup();
        return;
    }
    if (g_Unk548F48 || !g_InCutscene)
        return;
    HalVec3* eye = (HalVec3*)g_Camera;
    HalVec3 start = *eye;
    Input_Poll();
    if (!(c_Left > 0.0f)) {
        Cutscene_End();
        return;
    }
    if (c_Ending && !GameLoop_IsEnding()) {
        if (c_Left < 1.3f || (c_FadeOut > 0.0f && !(c_FadeOut > 1.3f)))
            GameLoop_RequestEnd(c_EndComplete);
    }
    if (c_FadeOut > 0.0f) {
        long double f = (long double)c_FadeOut - dt;
        c_FadeOut = (f32)f;
        if (!(f > 0.0f)) {
            Cutscene_End();
            return;
        }
    }
    c_Left = c_Left - dt;
    if (c_Skippable && c_Time > 2.0f) {
        if (!SkipPressed()) {
            c_Held = 0;
        } else if (!c_Held && c_FadeOut == 0.0f) {
            if (g_LoopFlags & 0x10000)
                g_LoopFlags |= 0x20000;
            if (!c_Ending && !GameLoop_IsEnding() && !(g_LoopFlags & 0x10000)) {
                Cutscene_End();
                return;
            }
            c_Ending = 1;
            sndVolume(0, 1000, 0xFF);
            Speech_Unk_4AA2C0();
            c_FadeOut = 1.5f;
        }
    } else if (SkipPressed()) {
        c_Held = 1;
    }
    if (!(c_Left > 1.0f) && !c_Unk700)
        c_Unk700 = 1;

    Cutscene* c = c_Current;
    if ((long double)c_Time + dt > c->length)
        dt = (f32)((long double)c->length - c_Time);
    c_Unk6E8 = 0;
    while ((long double)c_Time + dt >= c_NextEventTime) {
        Cutscene_RunEvent(&c->events[c_Event], 0);
        c = c_Current;
        u32 i = c_Event + 1;
        c_Event = i;
        if (i < c->numEvents) {
            f32 t = c->events[i].time;
            c_NextEventTime = t;
            if (t < 0.0f) {
                c_NextEventTime = 1000000.0f;
                c_Event = i + 1;
            }
        } else {
            c_NextEventTime = 1000000.0f;
        }
    }

    s32 k = (s32)c_Key;
    if ((u32)k < c_KeyEnd) {
        long double sum = (long double)c_Time + dt;
        const CutsceneKey* keys = c->keys;
        if (sum >= keys[k].time) {
            f32 now = hal_Rounded(sum);
            s32 last = c->numKeys - 1;
            while (k < last && (keys[k].time > now || !(keys[k + 1].time > now)))
                k++;
            if (k >= last) {
                c_Key = c->numKeys - 2;
                c_KeyEnd = c->numKeys - 1;
                const CutsceneKey* a = &keys[c->numKeys - 2];
                if (!(a->time > now))
                    Cutscene_BlendKeys(a, &keys[c->numKeys - 1], 1.0f, keys[c->numKeys - 1].time);
                c_KeyEnd = k;
                c_Key = k;
            } else {
                c_Key = k;
                c_KeyEnd = k + 1;
                keys = c->keys;
                const CutsceneKey* a = &keys[k];
                const CutsceneKey* b = &keys[k + 1];
                f32 blend = 1.0f;
                if (b->time != a->time) {
                    long double f = ((long double)now - a->time) / ((long double)b->time - a->time);
                    blend = (f32)f;
                    if (f > 1.0f)
                        blend = 1.0f;
                }
                if (b->mark == -1.0f) {
                    blend = 0.0f;
                    now = a->time;
                }
                Cutscene_BlendKeys(a, b, blend, now);
            }
        }
    }

    if (c_PathActor != NULL) {
        if (PathEnd() < c_PathAt) {
            if (Cutscene_NextPath()) {
                f32 over = hal_Rounded((long double)c_PathAt - PathEnd());
                LevelActor* a = c_NextActor;
                c_NextActor = NULL;
                c_PathAt = over;
                SetPath(a);
                RE_GLOBAL(0x0055B6B8, u32) = 0;
                RE_GLOBAL(0x0055B6BC, u32) = 0xFFFFFFFF;
            } else {
                c_PathAt = PathEnd();
            }
        }
        HalVec3 prev = *eye;
        Spline_EvalThrough(&c_Spline, &c_Point, c_PathAt);
        const u8* a = (const u8*)c_PathActor;
        const HalVec3* point = &c_Point.pos;
        const HalVec3* fwd = &c_Point.fwd;
        const HalVec3* up = &c_Point.up;
        eye->x = point->x + *(const f32*)(a + 0x10);
        eye->y = point->y + *(const f32*)(a + 0x14);
        eye->z = point->z + *(const f32*)(a + 0x18);
        HalVec3* camFwd = (HalVec3*)(g_Camera + 0xC);
        HalVec3* camRight = (HalVec3*)(g_Camera + 0x18);
        HalVec3* camVel = (HalVec3*)(g_Camera + 0x24);
        *camFwd = *fwd;
        camRight->x = (f32)((long double)up->z * fwd->y - (long double)up->y * fwd->z);
        camRight->y = (f32)((long double)fwd->z * up->x - (long double)up->z * fwd->x);
        camRight->z = (f32)((long double)up->y * fwd->x - (long double)fwd->y * up->x);
        if (dt > 0.0f) {
            camVel->x = (f32)(((long double)eye->x - prev.x) / dt);
            camVel->y = (f32)(((long double)eye->y - prev.y) / dt);
            camVel->z = (f32)(((long double)eye->z - prev.z) / dt);
        } else {
            camVel->x = camVel->y = camVel->z = 0.0f;
        }
    }

    if (c_Zooming) {
        if (!(c_FovAt < c_FovTime)) {
            Camera_SetFov(0, 0, c_FovTo);
            c_Zooming = 0;
        } else {
            Camera_SetFov(0, 0, (f32)(((long double)c_FovTo - c_FovFrom) * ((long double)c_FovAt / c_FovTime) +
                                      c_FovFrom));
            c_FovAt = c_FovAt + dt;
        }
    }

    if (g_LevelHasRooms) {
        HalVec3 move;
        long double dx = (long double)eye->x - start.x;
        move.x = (f32)dx;
        move.y = eye->y - start.y;
        move.z = eye->z - start.z;
        if (!(dx == 0.0f && move.y == 0.0f && move.z == 0.0f)) {
            struct {
                u8 unk_00[0x2c];
                u16 room;
                u8 unk_2e[0x26];
            } hit;
            if (World_HitRoom(*(u16*)(g_Camera + 0x174), &start, &move, &hit, 0x3f))
                Camera_FindRoom((Camera*)g_Camera);
            else
                *(u16*)(g_Camera + 0x174) = hit.room;
        }
    }
    c_Time = c_Time + dt;
}
RE_HOOK(0x004E8490, Cutscene_Update);
