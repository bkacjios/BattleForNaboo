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
    cam->unk_17c = &g_Joystick0;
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
    cam->unk_158 = 0.3f;
    cam->unk_154 = 0;
    cam->radius = 1.5f;
    cam->unk_178 = 1.0f;
}

void __fastcall Camera_InitDefault(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms && !(g_LoopFlags & 0x2000) ? 75.0f : 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 7.0f;
    cam->update = (void*)RE_CODE(0x004015FA);
    cam->unk_178 = 1.0f;
}
RE_HOOK(0x0044F490, Camera_InitDefault);

// Modes 1, 5/6 and 7 start from these offsets.
static inline void Cam_ChaseOffsets(Camera* cam)
{
    cam->unk_12c = 0.0f;
    cam->unk_130 = 7.0f;
    Cam_SetVec(&cam->unk_dc, 0.0f, -2.25f, -5.2f);
    Cam_Scale(&cam->unk_dc, 0.6f);
    Cam_SetVec(&cam->unk_e8, 0.0f, -0.5f, 10.25f);
    Cam_Scale(&cam->unk_dc, 1.40625f);
    Cam_Scale(&cam->unk_e8, 1.40625f);
}

void __fastcall Camera_InitMode1(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    Cam_ChaseOffsets(cam);
    cam->unk_134 = 0.0f;
    cam->unk_138 = 0.0f;
    cam->unk_13c = 0.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
    cam->unk_164 = 0;
    cam->unk_170 = 0;
    cam->unk_16c = 0;
}
RE_HOOK(0x0044F8A0, Camera_InitMode1);

// Modes 2 and 3 differ only in the distance.
static inline void Cam_InitBehind(Camera* cam, f32 back)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 7.0f;
    Cam_SetVec(&cam->unk_dc, 0.0f, -1.0f, back);
    Cam_SetVec(&cam->unk_e8, 0.0f, 0.0f, 0.0f);
    cam->unk_134 = 180.0f;
    cam->unk_138 = 180.0f;
    cam->unk_13c = 180.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
    cam->unk_164 = 0;
    cam->unk_170 = 0;
    cam->unk_16c = 0;
}

void __fastcall Camera_InitMode2(Camera* cam)
{
    Cam_InitBehind(cam, -3.0f);
}
RE_HOOK(0x0044FAC0, Camera_InitMode2);

void __fastcall Camera_InitMode3(Camera* cam)
{
    Cam_InitBehind(cam, -16.0f);
}
RE_HOOK(0x0044FC20, Camera_InitMode3);

void __fastcall Camera_InitMode4(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 30.0f;
    Cam_SetupTail(cam, RE_CODE(0x00402BEE));
    cam->unk_164 = 0;
}
RE_HOOK(0x004518A0, Camera_InitMode4);

static inline void Cam_InitChase120(Camera* cam, uintptr_t update)
{
    Cam_Setup(cam);
    cam->fov = g_LevelHasRooms ? 75.0f : 45.0f;
    Cam_ChaseOffsets(cam);
    cam->unk_134 = 120.0f;
    cam->unk_138 = 120.0f;
    cam->unk_13c = 120.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, update);
}

void __fastcall Camera_InitMode5(Camera* cam)
{
    Cam_InitChase120(cam, RE_CODE(0x00402D7E));
}
RE_HOOK(0x00451AF0, Camera_InitMode5);

void __fastcall Camera_InitMode7(Camera* cam)
{
    Cam_InitChase120(cam, RE_CODE(0x00402766));
}
RE_HOOK(0x004523E0, Camera_InitMode7);

// Modes 11 and 12: looking down from above.
static inline void Cam_InitAbove(Camera* cam, f32 up, f32 back, uintptr_t update)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 0.0f;
    Cam_SetVec(&cam->unk_dc, 0.0f, up, back);
    cam->unk_134 = 90.0f;
    cam->unk_138 = 90.0f;
    cam->unk_13c = 90.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, update);
    cam->unk_164 = 0;
}

void __fastcall Camera_InitMode11(Camera* cam)
{
    Cam_InitAbove(cam, -30.0f, 30.0f, RE_CODE(0x00401D25));
}
RE_HOOK(0x00452A40, Camera_InitMode11);

void __fastcall Camera_InitMode12(Camera* cam)
{
    Cam_InitAbove(cam, -10.0f, 20.0f, RE_CODE(0x004024D7));
}
RE_HOOK(0x00453520, Camera_InitMode12);

void __fastcall Camera_InitMode10(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 7.0f;
    cam->unk_134 = 120.0f;
    cam->unk_138 = 120.0f;
    cam->unk_13c = 120.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402162));
}
RE_HOOK(0x00453C50, Camera_InitMode10);

void __fastcall Camera_InitMode8(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 0.0f;
    Cam_SetVec(&cam->unk_dc, 0.0f, 0.0f, 0.0f);
    cam->unk_134 = 0.0f;
    cam->unk_138 = 120.0f;
    cam->unk_13c = 120.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, g_LoopFlags & 0x2000 ? RE_CODE(0x0040251D) : RE_CODE(0x00402A09));
    cam->unk_164 = 0;
}
RE_HOOK(0x00453E60, Camera_InitMode8);

void __fastcall Camera_InitMode9(Camera* cam)
{
    Cam_Setup(cam);
    cam->fov = 45.0f;
    cam->unk_12c = 0.0f;
    cam->unk_130 = 0.0f;
    Cam_SetVec(&cam->unk_dc, 0.0f, 0.0f, 0.0f);
    cam->unk_134 = 90.0f;
    cam->unk_138 = 90.0f;
    cam->unk_13c = 90.0f;
    cam->unk_140 = 0;
    Cam_SetupTail(cam, RE_CODE(0x00402117));
    cam->unk_164 = 0;
}
RE_HOOK(0x00454A40, Camera_InitMode9);
