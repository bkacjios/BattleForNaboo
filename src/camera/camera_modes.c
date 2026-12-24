// The setup functions of the camera modes, called by Camera_Init through Camera.init. The update functions
// they install (camera_chase.c, camera_views.c, camera_watch.c) are stored as the thunk addresses the original
// stores.
#include "camera/camera_local.h"

#define g_DefaultBody       RE_GLOBAL(0x00523648, ObjBody)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_Joystick0         RE_GLOBAL(0x005433A8, GsysJoystickState)

// What all setups begin with.
static inline void Cam_Setup(Camera* cam)
{
    cam->body = g_DefaultBody;
    cam->quat.w = 1.0f;
    cam->quat.x = 0.0f;
    cam->quat.y = 0.0f;
    cam->quat.z = 0.0f;
    cam->joystick = &g_Joystick0;
    cam->unk_d4 = 0x3f400000;       // 0.75
}

static inline void Cam_SetVec(HalVec3* v, f32 x, f32 y, f32 z)
{
    v->x = x;
    v->y = y;
    v->z = z;
}

static inline void Cam_Scale(HalVec3* v, f32 k)
{
    v->x = hal_Rounded((long double)v->x * k);
    v->y = hal_Rounded((long double)v->y * k);
    v->z = hal_Rounded((long double)v->z * k);
}

// The end of most setups.
static inline void Cam_SetupTail(Camera* cam, uintptr_t update)
{
    cam->update = (void*)update;
    cam->target = 0xffff;
    cam->leanRate = 0.3f;
    cam->lean = 0;
    cam->radius = 1.5f;
    cam->craftFade = 1.0f;
}

void __fastcall Camera_InitDefault(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms && !(g_LoopFlags & 0x2000) ? 75.0f : 45.0f;
    cam->angle = 0.0f;
    cam->distance = 7.0f;
    cam->update = (void*)RE_CODE(0x004015FA);
    cam->craftFade = 1.0f;
}
RE_HOOK(0x0044F490, Camera_InitDefault);

// Modes 1, 5/6 and 7 start from these offsets.
static inline void Cam_ChaseOffsets(Camera* cam)
{
    cam->angle = 0.0f;
    cam->distance = 7.0f;
    Cam_SetVec(&cam->offset, 0.0f, -2.25f, -5.2f);
    Cam_Scale(&cam->offset, 0.6f);
    Cam_SetVec(&cam->targetOffset, 0.0f, -0.5f, 10.25f);
    Cam_Scale(&cam->offset, 1.40625f);
    Cam_Scale(&cam->targetOffset, 1.40625f);
}

void __fastcall Camera_InitChase(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    Cam_ChaseOffsets(cam);
    cam->speed = 0.0f;
    cam->maxSpeed = 0.0f;
    cam->speedChange = 0.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
    cam->blockedTimer = 0;
    cam->lookTimer = 0;
    cam->lookDuration = 0;
}
RE_HOOK(0x0044F8A0, Camera_InitChase);

// Modes 2 and 3 differ only in the distance.
static inline void Cam_InitBehind(Camera* cam, f32 back)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    cam->angle = 0.0f;
    cam->distance = 7.0f;
    Cam_SetVec(&cam->offset, 0.0f, -1.0f, back);
    Cam_SetVec(&cam->targetOffset, 0.0f, 0.0f, 0.0f);
    cam->speed = 180.0f;
    cam->maxSpeed = 180.0f;
    cam->speedChange = 180.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
    cam->blockedTimer = 0;
    cam->lookTimer = 0;
    cam->lookDuration = 0;
}

void __fastcall Camera_InitChaseNear(Camera* cam)
{
    Cam_InitBehind(cam, -3.0f);
}
RE_HOOK(0x0044FAC0, Camera_InitChaseNear);

void __fastcall Camera_InitChaseFar(Camera* cam)
{
    Cam_InitBehind(cam, -16.0f);
}
RE_HOOK(0x0044FC20, Camera_InitChaseFar);

void __fastcall Camera_InitOverhead(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->angle = 0.0f;
    cam->distance = 30.0f;
    Cam_SetupTail(cam, RE_CODE(0x00402BEE));
    cam->blockedTimer = 0;
}
RE_HOOK(0x004518A0, Camera_InitOverhead);

static inline void Cam_InitChase120(Camera* cam, uintptr_t update)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    Cam_ChaseOffsets(cam);
    cam->speed = 120.0f;
    cam->maxSpeed = 120.0f;
    cam->speedChange = 120.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, update);
}

void __fastcall Camera_InitFixed(Camera* cam)
{
    Cam_InitChase120(cam, RE_CODE(0x00402D7E));
}
RE_HOOK(0x00451AF0, Camera_InitFixed);

void __fastcall Camera_InitCockpit(Camera* cam)
{
    Cam_InitChase120(cam, RE_CODE(0x00402766));
}
RE_HOOK(0x004523E0, Camera_InitCockpit);

// Modes 11 and 12: looking down from above.
static inline void Cam_InitAbove(Camera* cam, f32 up, f32 back, uintptr_t update)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->angle = 0.0f;
    cam->distance = 0.0f;
    Cam_SetVec(&cam->offset, 0.0f, up, back);
    cam->speed = 90.0f;
    cam->maxSpeed = 90.0f;
    cam->speedChange = 90.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, update);
    cam->blockedTimer = 0;
}

void __fastcall Camera_InitOrbit(Camera* cam)
{
    Cam_InitAbove(cam, -30.0f, 30.0f, RE_CODE(0x00401D25));
}
RE_HOOK(0x00452A40, Camera_InitOrbit);

void __fastcall Camera_InitWatch(Camera* cam)
{
    Cam_InitAbove(cam, -10.0f, 20.0f, RE_CODE(0x004024D7));
}
RE_HOOK(0x00453520, Camera_InitWatch);

void __fastcall Camera_InitTarget(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->angle = 0.0f;
    cam->distance = 7.0f;
    cam->speed = 120.0f;
    cam->maxSpeed = 120.0f;
    cam->speedChange = 120.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
}
RE_HOOK(0x00453C50, Camera_InitTarget);

void __fastcall Camera_InitFlyby(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->angle = 0.0f;
    cam->distance = 0.0f;
    Cam_SetVec(&cam->offset, 0.0f, 0.0f, 0.0f);
    cam->speed = 0.0f;
    cam->maxSpeed = 120.0f;
    cam->speedChange = 120.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, g_LoopFlags & 0x2000 ? RE_CODE(0x0040251D) : RE_CODE(0x00402A09));
    cam->blockedTimer = 0;
}
RE_HOOK(0x00453E60, Camera_InitFlyby);

void __fastcall Camera_InitBehind(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->angle = 0.0f;
    cam->distance = 0.0f;
    Cam_SetVec(&cam->offset, 0.0f, 0.0f, 0.0f);
    cam->speed = 90.0f;
    cam->maxSpeed = 90.0f;
    cam->speedChange = 90.0f;
    cam->lastDt = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402117));
    cam->blockedTimer = 0;
}
RE_HOOK(0x00454A40, Camera_InitBehind);
