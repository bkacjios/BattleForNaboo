// Globals and outside functions of the camera code.
#pragma once
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "main/object.h"
#include "main/model.h"
#include "main/collide.h"
#include "main/room.h"
#include "camera/camera.h"
#include "camera/camera_update.h"
#include "world/move.h"
#include "craft/craft_vars.h"

#define g_CamSaved          RE_ARRAY(0x00548608, Camera)           // [2] one per player
#define g_Cameras           RE_ARRAY(0x00548928, Camera)           // [player * 2 + slot]
#define g_CamBlend          RE_ARRAY(0x00548918, CameraBlend)      // [2]
#define g_Unk_548F48        RE_GLOBAL(0x00548F48, u8)
#define g_CamModeSwitch     RE_ARRAY(0x00523678, u32)              // by mode: 0x45 no switch
#define g_GameConfig        RE_ARRAY(0x0054C700, CraftVars* P32)       // [2]
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)              // [2]
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_Gravity           RE_GLOBAL(0x005423F0, f32)
#define g_SkyUnk            RE_GLOBAL(0x005431E8, f32)             // field +0xa8 of the sky node
#define g_LevelData         RE_GLOBAL(0x00544914, RoomLevel* P32)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_Players           RE_GLOBAL(0x0054C558, u8)

// Per player, 0x84 bytes; only what the camera reads.
struct CamView {
    u8 unk_00[0x10];
    s16 width, height;          // +10
    s16 centerX, centerY;       // +14
    f32 fov;                    // +18
    f32 nearZ;                  // +1c
    f32 farZ;                   // +20
    HalMatrix matrix;           // +24
    u8 unk_54[0x30];
};
typedef struct CamView CamView;
#define g_CamViews          RE_ARRAY(0x005432A0, CamView)

RE_FUNC(0x0045A380, void, __fastcall, StaticActor_GetPos, (ObjId id, ObjFrame* out));
RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const HalVec3* pos));
RE_FUNC(0x0043C930, s16, __fastcall, World_FindRoom, (const HalVec3* pos, u16 room));
RE_FUNC(0x00455610, void, __cdecl, Unk_455610, (void));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (CollideHit* hit, f32 x, f32 z));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, CollideHit* hit, u32 flags));
RE_FUNC(0x00488D00, x87_ret, __fastcall, Ground_Height, (const HalVec3* pos, u32 room, CollideHit* hit));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u16 room, const HalVec3* pos, const HalVec3* move, CollideHit* hit, u32 mask));
RE_FUNC(0x004A8C40, u8, __fastcall, World_SweepRooms,
        (u32 room, const HalVec3* from, const HalVec3* step, f32 radius, CollideHit* hit, u32 mask));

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

// The variables of a player's craft; the original reads through a null pointer for any other number.
static inline CraftVars* Cam_Config(u32 player)
{
    return player < 2 ? g_GameConfig[player] : NULL;
}

// The joystick state Camera.unk_17c points to.
typedef struct CamPad {
    u32 buttons;
    s16 x, y;
    u8 unk_08[0x12];
    u8 present;                 // +1a
} CamPad;

// Zero, as the original tests it (a NaN counts as zero).
static inline u8 Cam_IsZero(const HalVec3* v)
{
    return !__builtin_islessgreater(v->x, 0.0f) && !__builtin_islessgreater(v->y, 0.0f)
           && !__builtin_islessgreater(v->z, 0.0f);
}

static inline HalVec3 Cam_Add(const HalVec3* a, const HalVec3* b)
{
    HalVec3 r;
    r.x = hal_Rounded((long double)a->x + b->x);
    r.y = hal_Rounded((long double)a->y + b->y);
    r.z = hal_Rounded((long double)a->z + b->z);
    return r;
}

// to - from, stored as floats.
static inline HalVec3 Cam_Delta(const HalVec3* to, const HalVec3* from)
{
    HalVec3 d;
    d.x = hal_Rounded((long double)to->x - from->x);
    d.y = hal_Rounded((long double)to->y - from->y);
    d.z = hal_Rounded((long double)to->z - from->z);
    return d;
}
