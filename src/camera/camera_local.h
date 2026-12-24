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
#include "world/ground.h"
#include "craft/players.h"

#define g_CamBlend          RE_ARRAY(0x00548918, CameraBlend)      // [2]
#define g_Unk_548F48        RE_GLOBAL(0x00548F48, u8)
#define g_CamModeSwitch     RE_ARRAY(0x00523678, u32)              // by mode: CAM_NO_SWITCH or the next
enum { CAM_NO_SWITCH = 0x45 };
RE_VAR(0x0054C558, Players, g_Players);
#define g_PlayerCraft       g_Players.craft
#define g_PlayerObjIds      g_Players.objId
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_Gravity           RE_GLOBAL(0x005423F0, f32)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)

// The renderer's view of a player.
struct CamView {
    HalView view;               // +00
    u8 unk_54[0x30];
};
typedef struct CamView CamView;
RE_LAYOUT32(CamView, 0x84);
RE_VAR(0x005432A0, CamView[2], g_CamViews);

RE_FUNC(0x0045A380, void, __fastcall, StaticActor_GetPos, (ObjId id, ObjFrame* out));
RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const HalVec3* pos));
RE_FUNC(0x0043C930, s16, __fastcall, World_FindRoom, (const HalVec3* pos, u16 room));
RE_FUNC(0x00455610, void, __cdecl, Sound_SnapListener, (void));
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
    return player < 2 ? g_PlayerCraft[player] : NULL;
}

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
