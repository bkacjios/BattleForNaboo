// Globals and outside functions of the camera code.
#pragma once
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "main/object.h"
#include "main/model.h"
#include "camera/camera.h"
#include "camera/camera_update.h"

#define g_CamSaved          RE_ARRAY(0x00548608, Camera)           // [2] one per player
#define g_Cameras           RE_ARRAY(0x00548928, Camera)           // [player * 2 + slot]
#define g_CamBlend          RE_ARRAY(0x00548918, CameraBlend)      // [2]
#define g_Unk_548F48        RE_GLOBAL(0x00548F48, u8)
#define g_CamModeSwitch     RE_ARRAY(0x00523678, u32)              // by mode: 0x45 no switch
#define g_GameConfig        RE_ARRAY(0x0054C700, u8* P32)              // [2]
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)              // [2]
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_Gravity           RE_GLOBAL(0x005423F0, f32)
#define g_SkyUnk            RE_GLOBAL(0x005431E8, f32)             // field +0xa8 of the sky node
#define g_LevelData         RE_GLOBAL(0x00544914, u8* P32* P32)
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

typedef struct CamHit {
    s16 type;
    u8 unk_02[6];
    f32 height;                 // +08
    u8 unk_0c[4];
    HalVec3 normal;             // +10
    f32 t;                      // +1c
    u8 unk_20[0x20];
} CamHit;

RE_FUNC(0x0045A380, void, __fastcall, StaticActor_GetPos, (ObjId id, ObjFrame* out));
RE_FUNC(0x004779E0, void, __fastcall, Ground_SetStart, (const HalVec3* pos));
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

// The configuration block of a player; the original reads through a null pointer for any other number.
static inline u8* Cam_Config(u32 player)
{
    return player < 2 ? g_GameConfig[player] : NULL;
}

static inline u8* Cam_ConfigData(u32 player)
{
    u8* P32 p;
    memcpy(&p, Cam_Config(player) + 0x6c, 4);
    return p;
}

static inline void Cam_SetConfig32(u32 player, u32 off, u32 v)
{
    memcpy(Cam_ConfigData(player) + off, &v, 4);
}

static inline u32 Cam_Read32(const u8* p, u32 off)
{
    u32 v;
    memcpy(&v, p + off, 4);
    return v;
}

// The variables of a craft object (CraftVars.unk_6c); only what the cameras read.
typedef struct CamCraft {
    ObjBody body;               // +00
    u8* P32 unk_30;                 // +30 u16 at +0e: the room
    u8 unk_34[0x1c];
    f32 unk_50;
    u8 unk_54[0x14];
    HalQuat quat;               // +68
    f32 unk_78;                 // +78 speed
    f32 unk_7c;                 // +7c
    u8 unk_80[0xa0];
    HalVec3 unk_120;            // +120 an up vector
    u8 unk_12c[0x1a8];
    u8 unk_2d4;                 // +2d4 locator groups of the cockpit, by craft type
    u8 unk_2d5;
    u8 unk_2d6;
    u8 unk_2d7;
    u8 unk_2d8[0x20];
    u32 unk_2f8;                // +2f8 the craft's object id
    u8 unk_2fc[0x38];
    f32 unk_334;
    u8 unk_338[8];
    u8 unk_340;                 // +340 the camera mode the player chose
    u8 unk_341[7];
    ObjFrame unk_348;           // +348 the place of the landing view
    u8 unk_36c[0x38];
    f32 unk_3a4;                // +3a4
} CamCraft;

// The joystick state Camera.unk_17c points to.
typedef struct CamPad {
    u32 buttons;
    s16 x, y;
    u8 unk_08[0x12];
    u8 present;                 // +1a
} CamPad;

_Static_assert(sizeof(CamCraft) == 0x3a8, "CamCraft");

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
