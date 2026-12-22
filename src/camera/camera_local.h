// Globals and outside functions of the camera code.
#pragma once
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "main/object.h"
#include "camera/camera.h"

#define g_CamSaved          RE_ARRAY(0x00548608, Camera)           // [2] one per player
#define g_Cameras           RE_ARRAY(0x00548928, Camera)           // [player * 2 + slot]
#define g_CamBlend          RE_ARRAY(0x00548918, CameraBlend)      // [2]
#define g_Unk_548F48        RE_GLOBAL(0x00548F48, u8)
#define g_CamModeSwitch     RE_ARRAY(0x00523678, u32)              // by mode: 0x45 no switch
#define g_GameConfig        RE_ARRAY(0x0054C700, u8*)              // [2]
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)              // [2]
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_Gravity           RE_GLOBAL(0x005423F0, f32)
#define g_SkyUnk            RE_GLOBAL(0x005431E8, f32)             // field +0xa8 of the sky node
#define g_LevelData         RE_GLOBAL(0x00544914, u8**)
#define g_Players           RE_GLOBAL(0x0054C558, u8)

// Per player, 0x84 bytes; only what the camera reads.
typedef struct CamView {
    u8 unk_00[0x10];
    s16 width, height;          // +10
    u8 unk_14[4];
    f32 fov;                    // +18
    f32 far;                    // +1c
    u8 unk_20[0x64];
} CamView;
#define g_CamViews          RE_ARRAY(0x005432A0, CamView)

typedef struct CamHit {
    s16 type;
    u8 unk_02[6];
    f32 height;                 // +08
    u8 unk_0c[4];
    HalVec3 normal;             // +10
    f32 t;                      // +1c
    u8 unk_20[0x20];
} CamHit;

RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const ObjFrame* frame));
RE_FUNC(0x0043C930, s16, __fastcall, World_FindRoom, (const HalVec3* pos, u16 room));
RE_FUNC(0x00455610, void, __cdecl, Unk_455610, (void));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (CamHit* hit, f32 x, f32 z));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, CamHit* hit, u32 flags));
RE_FUNC(0x00488D00, x87_ret, __fastcall, Ground_Height, (const HalVec3* pos, u32 room, CamHit* hit));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u16 room, const HalVec3* pos, const HalVec3* move, CamHit* hit, u32 mask));
RE_FUNC(0x004A8C40, u8, __fastcall, World_SweepRooms,
        (u32 room, const HalVec3* from, const HalVec3* step, f32 radius, CamHit* hit, u32 mask));
RE_FUNC(0x0049AD80, u8, __fastcall, Point_MoveColliding, (ObjBody* body, u16* room, f32 dt, f32 radius, f32 bounce));
RE_FUNC(0x00497660, u32, __thiscall, Vec_Deflect, (void* unused, HalVec3* v, const HalVec3* n, f32 k));

static inline long double Cam_Fsin(long double a)
{
    long double r;
    __asm__("fsin" : "=t"(r) : "0"(a));
    return r;
}

static inline long double Cam_Fcos(long double a)
{
    long double r;
    __asm__("fcos" : "=t"(r) : "0"(a));
    return r;
}

static inline long double Cam_Fsqrt(long double a)
{
    long double r;
    __asm__("fsqrt" : "=t"(r) : "0"(a));
    return r;
}
