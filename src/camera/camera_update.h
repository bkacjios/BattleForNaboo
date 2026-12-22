// The following moves and the camera modes' update functions.
// ghidra: 124
#pragma once
#include "camera/camera.h"

typedef struct CamView CamView;

void __stdcall Camera_Update(f32 dt);
Camera* __fastcall Camera_Get(u32 player);
CamView* __fastcall Camera_SetupView(u32 player, u32 b, u32 centerX, u32 centerY, u32 w, u32 h);
u8 __fastcall Camera_Follow(Camera* cam, const ObjFrame* frame, f32 wanted, f32 dt, u32 notBehind);
u8 __fastcall Camera_FollowRate(Camera* cam, const ObjFrame* frame, f32 lead, f32 dt, u32 notBehind);
u8 __fastcall Camera_FollowSmooth(Camera* cam, const ObjFrame* frame, f32 lead, f32 dt, u32 notBehind);
void __fastcall Camera_AimAt(Camera* cam, const HalVec3* at, f32 roll);
void __fastcall Camera_AlignTo(Camera* cam, const ObjFrame* to, HalQuat* quat);
void __fastcall Camera_TurnTo(Camera* cam, const ObjFrame* to, f32 t, HalQuat* quat);
void __fastcall Camera_LevelTo(Camera* cam, ObjFrame* f, const ObjFrame* to, f32 t, f32 roll, HalQuat* quat);
void __fastcall Camera_EaseTo(Camera* cam, const ObjFrame* to, u32 limit);
void __fastcall Mtx_ToEuler(const HalMatrix* m, HalVec3* pos, HalVec3* angles);
void __thiscall Mtx_FromEuler(HalMatrix* m, f32 a, f32 b, f32 c);

// Starting and ending the special views (0x453930-0x454CF0).
void __fastcall Camera_StartWatch(u32 player, ObjId target, u32 kind, const void* hit);
void __fastcall Camera_EndWatch(u32 player);
void __fastcall Camera_StartCockpit(u32 player, ObjId target);
void __fastcall Camera_EndCockpit(u32 player);
void __fastcall Camera_StartTargetView(u32 player, ObjId target);
void __fastcall Camera_EndTargetView(u32 player);
void __fastcall Camera_StartFlyby(u32 player, ObjId target, const ObjBody* at);
void __fastcall Camera_EndFlyby(u32 player);
u8 __fastcall Camera_IsFlybyDone(u32 player);
void __fastcall Camera_StartBehind(u32 player);
void __fastcall Camera_EndBehind(u32 player);

// The modes' update functions (Camera.update).
void __fastcall Camera_UpdateFree(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateChase(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateOverhead(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateFixed(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateCockpit(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateOrbit(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateWatch(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateStill(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateFlyby(Camera* cam, u8 first, f32 dt);
void __fastcall Camera_UpdateBehind(Camera* cam, u8 first, f32 dt);
