// The cameras: two per player (the current one and the one blended from) and a saved result per player.
// ghidra: 123
#pragma once
#include "gsys/input.h"
#include "main/object.h"
#include "re/hook.h"

typedef struct CamPlane {
    HalVec3 n;
    f32 d;
} CamPlane;
RE_LAYOUT(CamPlane, 0x10);

enum { CAMF_ENABLED = 1 };      /* Camera.flags; of a player's second camera: a blend is running */

/* Camera.mode: each has a setup function (Camera_Init...) and an update function */
enum {
    CAMMODE_FREE = 0,           /* flown with the first joystick */
    CAMMODE_CHASE = 1,          /* behind the craft, the player's normal view */
    CAMMODE_CHASE_NEAR = 2,
    CAMMODE_CHASE_FAR = 3,
    CAMMODE_OVERHEAD = 4,       /* straight down on the craft */
    CAMMODE_FIXED = 5,          /* fixed to the craft */
    CAMMODE_FIXED_HIDDEN = 6,   /* the same, and the craft is not drawn */
    CAMMODE_COCKPIT = 7,        /* at a locator of the craft's model */
    CAMMODE_FLYBY = 8,          /* from outside: takeoff, landing, leaving the level */
    CAMMODE_BEHIND = 9,         /* at a fixed distance from any object */
    CAMMODE_TARGET = 10,        /* the secondary weapons' view */
    CAMMODE_ORBIT = 11,         /* around an object */
    CAMMODE_WATCH = 12,         /* from the place where the view began */
    NUM_CAMMODES
};

// +0x00 is an ObjBody: position, forward, up and velocity.
typedef struct Camera {
    ObjBody body;               /* +0x00 */
    CamPlane side[4];           /* +0x30 the four sides of the view volume */
    CamPlane near;              /* +0x70 */
    HalVec3 eye;                /* +0x80 the position the planes are for */
    HalVec3 corner[4];          /* +0x8c */
    HalQuat quat;               /* +0xbc */
    u32 flags;                  /* +0xcc CAMF_ */
    u8 mode;                    /* +0xd0 CAMMODE_ */
    u8 unk_d1[3];
    u32 unk_d4;
    f32 fov;                    /* +0xd8 degrees */
    HalVec3 offset;             /* +0xdc the camera's place, seen from its object; watching: in the world's axes */
    HalVec3 targetOffset;             /* +0xe8 the point looked at, seen from the object */
    HalVec3 offsetRest;             /* +0xf4 chase: the place at rest; flyby: the point looked at, in the world */
    HalVec3 offsetMoving;            /* +0x100 chase: faster than the craft's lowest speed */
    HalVec3 offsetBoost;            /* +0x10c chase: with the throttle open, until it has the highest speed */
    HalVec3 offsetFast;            /* +0x118 chase: faster than without throttle */
    f32 offsetTime;                /* +0x124 chase: seconds for which the last of these is kept */
    u8 boostSettled;                 /* +0x128 chase: 1 the boost view is over */
    u8 unk_129[3];
    f32 angle;                /* +0x12c degrees: chase: swing to the side; orbit: around the object */
    f32 distance;                /* +0x130 chase: distance, 5.5 to 9 */
    f32 speed;                /* +0x134 speed of the following moves; orbit: degrees per second */
    f32 maxSpeed;                /* +0x138 its limit */
    f32 speedChange;                /* +0x13c its last change */
    f32 lastDt;                /* +0x140 the last step's time */
    HalVec3 lastPoint;            /* +0x144 the point followed in the last step */
    ObjId target;               /* +0x150 */
    f32 lean;                /* +0x154 Camera_LevelTo: the lean it found, degrees; never read */
    f32 leanRate;                /* +0x158 and the part of it that is taken */
    f32 bankRate;                /* +0x15c Camera_EaseTo: the part of the bank that is taken in a step */
    f32 radius;                 /* +0x160 */
    f32 blockedTimer;                /* +0x164 chase: seconds without a free way */
    f32 distanceScale;                /* +0x168 chase: scale of the distance, by craft */
    f32 lookDuration;                /* +0x16c chase: seconds until the look point has its full distance */
    f32 lookTimer;                /* +0x170 chase: seconds behind the craft, up to lookDuration */
    u16 room;                   /* +0x174 */
    u16 unk_176;
    f32 craftFade;                /* +0x178 how solid the player's craft is drawn, 0-1 */
    const GsysJoystickState* joystick; /* +0x17c the first joystick */
    void * update;               /* +0x180 CameraUpdateFn */
    void * init;                 /* +0x184 CameraInitFn, one per mode */
} Camera;                       /* 0x188 */
RE_LAYOUT32(Camera, 0x188);

typedef void (__fastcall *CameraUpdateFn)(Camera *cam, u8 first, f32 dt);
typedef void (__fastcall *CameraInitFn)(Camera *cam);

// Time of a blend from cams[player][1] to cams[player][0].
typedef struct CameraBlend {
    f32 duration;
    f32 time;
} CameraBlend;

// The mode's offsets, 0x50 bytes each.
typedef struct CameraOffsets {
    u32 unk_00;
    HalVec3 offset;             /* +0x04 Camera +0xdc */
    HalVec3 targetOffset;             /* +0x10 Camera +0xe8 */
    HalVec3 offsetRest;             /* +0x1c Camera +0xf4 */
    HalVec3 offsetMoving;             /* +0x28 Camera +0x100 */
    HalVec3 offsetBoost;             /* +0x34 Camera +0x10c */
    HalVec3 offsetFast;             /* +0x40 Camera +0x118 */
    f32 maxSpeed;                 /* +0x4c the limit of the camera's speed */
} CameraOffsets;
RE_LAYOUT(CameraOffsets, 0x50);

RE_VAR(0x00548608, Camera[2], g_CamSaved);      // one per player: what is shown
RE_VAR(0x00548928, Camera[4], g_Cameras);       // [player * 2 + slot]: the current one, the one blended from

// The modes' setup functions (Camera.init).
void __fastcall Camera_InitDefault(Camera *cam);
void __fastcall Camera_InitChase(Camera *cam);
void __fastcall Camera_InitChaseNear(Camera *cam);
void __fastcall Camera_InitChaseFar(Camera *cam);
void __fastcall Camera_InitOverhead(Camera *cam);
void __fastcall Camera_InitFixed(Camera *cam);
void __fastcall Camera_InitCockpit(Camera *cam);
void __fastcall Camera_InitFlyby(Camera *cam);
void __fastcall Camera_InitBehind(Camera *cam);
void __fastcall Camera_InitTarget(Camera *cam);
void __fastcall Camera_InitOrbit(Camera *cam);
void __fastcall Camera_InitWatch(Camera *cam);

void __fastcall Camera_SetPos(u32 player, u32 slot, const HalVec3 *pos);
void __fastcall Camera_SetForward(u32 player, u32 slot, const HalVec3 *fwd);
void __fastcall Camera_SetUp(u32 player, u32 slot, const HalVec3 *up);
void __fastcall Camera_SetFov(u32 player, u32 slot, f32 fov);
void __fastcall Camera_SetTargetOffset(u32 player, u32 slot, const HalVec3 *v);
void __fastcall Camera_LoadOffsets(Camera *cam, u32 craft);
void __fastcall Camera_StopBlend(u32 player);
void __fastcall Camera_FindRoom(Camera *cam);
void __fastcall Camera_Init(Camera *cam, u8 mode, ObjId target);
void __fastcall Camera_Reset(u32 player, u8 mode, ObjId target);
void __fastcall Camera_BlendTo(u32 player, const Camera *src, f32 time);
void __fastcall Camera_UpdateBlend(u32 player, u32 unused, f32 dt);
void __fastcall Camera_Start(u32 player, u8 mode, ObjId target);
Camera* __fastcall Camera_Get(u32 player);
void __fastcall Camera_SwitchByMode(u32 player);
void __fastcall Camera_SwitchFirst(u32 player, u32 mode);
void __fastcall Camera_SetTarget(u32 player, u32 slot, ObjId target);
void __fastcall Camera_Call(u32 player, u32 slot, f32 dt, u8 first);
void __fastcall Camera_CollideCorners(u32 player, Camera *cam, f32 k);
void __fastcall Camera_LiftCorners(u32 player, Camera *cam);
u8 __fastcall Camera_CanMove(const Camera *cam, const HalVec3 *move);
u8 __fastcall Camera_Move(Camera *cam, const HalVec3 *move, u8 apply);
u8 __fastcall Camera_SeesTarget(Camera *cam);
x87_ret __fastcall Camera_GetCraftFade(u32 player);
u8 __fastcall Camera_ShowsCraft(u32 player);
void __cdecl Camera_ClearAll(void);
void __cdecl Camera_Nop(void);
void __fastcall Camera_UpdatePlanes(Camera *cam, u32 unused, u32 unused2);
