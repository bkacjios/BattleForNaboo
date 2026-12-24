// Switching to the special views and back (0x453930-0x454CF0). Each builds a camera and blends to it.
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "craft/craft_vars.h"
#include "main/random.h"

static const CraftObj* Cam_CraftOf(u32 player)
{
    return Cam_Config(player)->obj;
}

static u8 Cam_InMode(u32 player, u8 mode)
{
    const Camera* c = &g_Cameras[player * 2];
    return (c->flags & CAMF_ENABLED) && c->mode == mode;
}

static u8 Cam_Blending(u32 player)
{
    return (g_Cameras[player * 2 + 1].flags & CAMF_ENABLED) != 0;
}

// Looks at an object: kind 1 from where the camera is (mode 12), kind 2 away from the surface hit, else circling it
// (mode 11).
void __fastcall Camera_StartWatch(u32 player, ObjId target, u32 kind, const void* hit)
{
    Camera cam;
    if (kind == 1) {
        Camera_Init(&cam, CAMMODE_WATCH, target);
    } else if (kind == 2) {
        Camera_Init(&cam, CAMMODE_ORBIT, target);
        if (hit != NULL) {
            const CollideHit* h = (const CollideHit*)hit;
            cam.speed = 0.0f;
            cam.offset.x = hal_Rounded((long double)h->normal.x * 100.0f);
            cam.offset.y = hal_Rounded((long double)h->normal.y * 100.0f);
            cam.offset.z = hal_Rounded((long double)h->normal.z * 100.0f);
            ((CameraUpdateFn)cam.update)(&cam, 1, 0.0f);
        }
    } else {
        Camera_Init(&cam, CAMMODE_ORBIT, target);
        // a player's craft is circled every other time
        if (target != 0xffff && (target == g_PlayerObjIds[0] || target == g_PlayerObjIds[1])) {
            if (Random_Next() & 1)
                cam.speed = 0.0f;
        } else {
            cam.speed = 0.0f;
        }
    }
    Camera_BlendTo(player, &cam, 0.1f);
}
RE_HOOK(0x00453930, Camera_StartWatch);

void __fastcall Camera_EndWatch(u32 player)
{
    u8 mode = g_Cameras[player * 2].mode;
    if (mode == CAMMODE_ORBIT || mode == CAMMODE_WATCH)
        Camera_Start(player, (u8)Cam_CraftOf(player)->view, Cam_CraftOf(player)->id);
}
RE_HOOK(0x00453AB0, Camera_EndWatch);

// Quirk: these take the timer +0x3a4 and craftFade from the first player, whichever player it is.
static void Cam_StartView(u32 player, u8 mode, ObjId target)
{
    Camera cam;
    g_PlayerCraft[0]->obj->startDelay = 0.0f;
    Camera_Init(&cam, mode, target);
    cam.craftFade = g_Cameras[0].craftFade;
    Camera_BlendTo(player, &cam, 2.0f);
}

static void Cam_EndView(u32 player)
{
    Camera cam;
    Camera_Init(&cam, (u8)Cam_CraftOf(player)->view, g_Cameras[player * 2].target);
    Camera_BlendTo(player, &cam, 2.0f);
}

void __fastcall Camera_StartCockpit(u32 player, ObjId target)
{
    // unlike the others, without looking whether the camera is in use
    if (g_Cameras[player * 2].mode != CAMMODE_COCKPIT)
        Cam_StartView(player, CAMMODE_COCKPIT, target);
}
RE_HOOK(0x00453B30, Camera_StartCockpit);

void __fastcall Camera_EndCockpit(u32 player)
{
    if (g_Cameras[player * 2].mode == CAMMODE_COCKPIT && !Cam_Blending(player))
        Cam_EndView(player);
}
RE_HOOK(0x00453BC0, Camera_EndCockpit);

// Mode 10, the secondary weapons' view.
void __fastcall Camera_StartTargetView(u32 player, ObjId target)
{
    if (!Cam_InMode(player, CAMMODE_TARGET))
        Cam_StartView(player, CAMMODE_TARGET, target);
}
RE_HOOK(0x00453D40, Camera_StartTargetView);

void __fastcall Camera_EndTargetView(u32 player)
{
    if (Cam_InMode(player, CAMMODE_TARGET) && !Cam_Blending(player))
        Cam_EndView(player);
}
RE_HOOK(0x00453DD0, Camera_EndTargetView);

// The outside view of the craft (mode 8), placed at `at`.
void __fastcall Camera_StartFlyby(u32 player, ObjId target, const ObjBody* at)
{
    if (Cam_InMode(player, CAMMODE_FLYBY))
        return;
    Camera cam;
    Camera_Init(&cam, CAMMODE_FLYBY, target);
    u32 still = g_LoopFlags & 0x2000;
    cam.offset.x = 0.0f;
    if (still) {
        cam.offset.y = -2.0f;
        cam.offset.z = 30.0f;
    } else if (g_StartLevel == 0xd) {
        cam.offset.y = -80.0f;
        cam.offset.z = 50.0f;
    } else {
        cam.offset.y = -100.0f;
        cam.offset.z = 100.0f;
    }
    cam.body = *at;
    cam.offsetRest = at->frame.pos;
    Camera_BlendTo(player, &cam, still ? 0.0f : 2.0f);
}
RE_HOOK(0x004547A0, Camera_StartFlyby);

void __fastcall Camera_EndFlyby(u32 player)
{
    if (!Cam_InMode(player, CAMMODE_FLYBY) || Cam_Blending(player))
        return;
    Camera cam;
    Camera_Init(&cam, (u8)Cam_CraftOf(player)->view, Cam_CraftOf(player)->id);
    Camera_BlendTo(player, &cam, g_LoopFlags & 0x2000 ? 0.0f : 1.0f);
}
RE_HOOK(0x00454900, Camera_EndFlyby);

u8 __fastcall Camera_IsFlybyDone(u32 player)
{
    if (!Cam_InMode(player, CAMMODE_FLYBY))
        return 0;
    if (g_LoopFlags & 0x2000)
        return !(g_Cameras[player * 2].speed > 0.0f);
    return !Cam_Blending(0);                    // Quirk: the first player's blend
}
RE_HOOK(0x004549D0, Camera_IsFlybyDone);

// Mode 9, at once.
void __fastcall Camera_StartBehind(u32 player)
{
    if (Cam_InMode(player, CAMMODE_BEHIND))
        return;
    Camera cam;
    Camera_Init(&cam, CAMMODE_BEHIND, 0xffff);
    Camera_BlendTo(player, &cam, 0.0f);
    g_CamSaved[player] = g_Cameras[player * 2];
}
RE_HOOK(0x00454C80, Camera_StartBehind);

// Leaves mode 9 at once, for the player's own mode.
void __fastcall Camera_EndBehind(u32 player)
{
    if (Cam_InMode(player, CAMMODE_BEHIND))
        Camera_Start(player, (u8)Cam_CraftOf(player)->view, Cam_CraftOf(player)->id);
}
RE_HOOK(0x00454D10, Camera_EndBehind);
