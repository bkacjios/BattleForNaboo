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
#include "world/l3d.h"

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

// What the ground test fills in.
typedef struct AiTerrainHit {
    u8 unk_00[0x10];
    HalVec3 normal;             // +10
    u8 unk_1c[0xc];
} AiTerrainHit;

// Not ported yet. The height of the ground at x, z (y points down); hit may be NULL.
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (AiTerrainHit* hit, f32 x, f32 z));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Probe, (AiTerrainHit* hit, f32 x, f32 z));
RE_FUNC(0x00480600, void, __fastcall, Spline_Eval, (const void* spline, void* out, f32 t));
RE_FUNC(0x0049A2A0, u8, __fastcall, Body_Move_49A2A0, (void* self, ModelInst* inst, ObjBody* body, f32 dt, f32 bounce));
RE_FUNC(0x004A2B40, void, __fastcall, Fx_Explosion_4A2B40,
        (const HalVec3* pos, u32 type, f32 size, f32 a, f32 b, f32 c, s32 d));
RE_FUNC(0x004D6E30, u32, __fastcall, Fx_Emitter_4D6E30, (const HalVec3* pos, ObjId obj, f32 a, f32 b, f32 c, f32 d));
RE_FUNC(0x004A8F90, void, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, u32 p5, u32 p6, u32 p7));
RE_FUNC(0x0045A300, void*, __fastcall, StaticActor_GetRecord, (u32 id));   // 0x1c bytes, the position first
RE_FUNC(0x0045A340, LevelActor*, __fastcall, StaticActor_Get, (u32 id));
RE_FUNC(0x00469CD0, x87_ret, __fastcall, Frame_Angle_469CD0, (const ObjBody* from, const ObjFrame* to));

#define g_LevelFlags            RE_ARRAY(0x00543110, u32)          // [4]
#define g_LevelCounters         RE_ARRAY(0x00542D54, s32)          // [0x80]
#define g_HasGround             RE_GLOBAL(0x0054310C, u8)

static inline long double Ai_Fsin(long double a)
{
    long double r;
    __asm__("fsin" : "=t"(r) : "0"(a));
    return r;
}

// fmod as the CRT does it (0x50565a).
static inline long double Ai_Fmod(long double x, long double y)
{
    __asm__("1: fprem\n fnstsw %%ax\n testw $0x400, %%ax\n jnz 1b" : "+t"(x) : "u"(y) : "ax", "cc");
    return x;
}

// A level record's flag reference as a number: 1..0x7f a level flag, from 0x80 on a fixed one; 0 none.
static inline s32 Ai_FlagRef(u32 ref)
{
    if (ref == 0 || (ref & 0xffff) == 0xffff)
        return 0;
    return (ref & 0xffff0000) == 0x20000 ? (s32)(ref & 0x7f) : (s32)((ref & 0x7f) + 0x80);
}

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
