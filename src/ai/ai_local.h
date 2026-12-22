// Globals and outside functions of the AI code.
#pragma once
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/object.h"
#include "main/random.h"
#include "ai/ai.h"

#define g_Level                 RE_GLOBAL(0x0054C4B8, LevelFile*)
#define g_LevelHasRooms         RE_GLOBAL(0x00542D35, u8)
#define g_GameConfig            RE_GLOBAL(0x0054C700, u8*)
#define g_ObjLists              RE_ARRAY(0x005430A8, ObjId)
#define g_PlayerObjIds          RE_ARRAY(0x0054C708, u32)          // 2
#define g_PlayerShots           RE_ARRAY(0x00543810, u32)

#define g_AiSkill               RE_GLOBAL(0x0052360C, s32)         // index of the two tables below
#define g_AiPlayerPickChance    RE_ARRAY(0x00523610, s32)          // percent
#define g_AiPlayerFirstChance   RE_ARRAY(0x00523620, s32)          // percent
#define g_AiScripts             RE_ARRAY(0x005483D0, AiScriptCall) // 32
#define g_AiScriptCount         RE_GLOBAL(0x00548554, u8)
#define g_AiGroupDepth          RE_GLOBAL(0x00548558, s32)
#define g_AiStaticBody          RE_GLOBAL(0x005485B0, ObjBody)     // frame of a static actor as a target
#define g_AiWobbleRoll          RE_GLOBAL(0x005485E0, f32)         // shared by all objects
#define g_AiWobblePitch         RE_GLOBAL(0x005485E4, f32)

RE_FUNC(0x0043F420, u32, __fastcall, Script_Run_43F420, (const void* script, u8 flag, void* zone, void* obj));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

// Not ported yet.
RE_FUNC(0x0045A300, void*, __fastcall, StaticActor_GetRecord, (u32 id));   // 0x1c bytes, the position first
RE_FUNC(0x0045A340, LevelActor*, __fastcall, StaticActor_Get, (u32 id));
RE_FUNC(0x004451A0, void, __fastcall, AiMove_Hit_4451A0, (AiRec* ai, const AiHitMsg* msg));
RE_FUNC(0x00469CD0, x87_ret, __fastcall, Frame_Angle_469CD0, (const ObjBody* from, const ObjFrame* to));

static inline long double Ai_Fcos(long double a)
{
    long double r;
    __asm__("fcos" : "=t"(r) : "0"(a));
    return r;
}

// to - from, stored as floats.
static inline HalVec3 Ai_Delta(const HalVec3* to, const HalVec3* from)
{
    HalVec3 d;
    d.x = hal_Rounded((long double)to->x - from->x);
    d.y = hal_Rounded((long double)to->y - from->y);
    d.z = hal_Rounded((long double)to->z - from->z);
    return d;
}
