// Camera setup, blending and collision (0x44A050-0x44C3E0). The modes themselves start at 0x44F490.
#include "camera/camera_local.h"
#include "dx_glue/screen_size.h"

RE_VAR_DEF(0x00548608, 0x310, Camera[2], g_CamSaved);
RE_VAR_DEF(0x00548928, 0x620, Camera[4], g_Cameras);
RE_VAR_DEF(0x005432A0, 0x108, CamView[2], g_CamViews);

// The offsets by craft: 13 modes each.
#define CAM_TABLE(addr) RE_IMAGE(addr, CameraOffsets)

void __fastcall Camera_SetPos(u32 player, u32 slot, const HalVec3* pos)
{
    if (g_HasGround)
        Ground_SetStart(pos);
    g_Cameras[player * 2 + slot].body.frame.pos = *pos;
}
RE_HOOK(0x0044A050, Camera_SetPos);

void __fastcall Camera_SetForward(u32 player, u32 slot, const HalVec3* fwd)
{
    g_Cameras[player * 2 + slot].body.frame.fwd = *fwd;
}
RE_HOOK(0x0044A0C0, Camera_SetForward);

void __fastcall Camera_SetUp(u32 player, u32 slot, const HalVec3* up)
{
    g_Cameras[player * 2 + slot].body.frame.up = *up;
}
RE_HOOK(0x0044A100, Camera_SetUp);

void __fastcall Camera_SetFov(u32 player, u32 slot, f32 fov)
{
    g_Cameras[player * 2 + slot].fov = fov;
}
RE_HOOK(0x0044A140, Camera_SetFov);

void __fastcall Camera_SetTargetOffset(u32 player, u32 slot, const HalVec3* v)
{
    g_Cameras[player * 2 + slot].targetOffset = *v;
}
RE_HOOK(0x0044A170, Camera_SetTargetOffset);

// Offsets of the player's craft (config +0x118) for the camera's mode.
void __fastcall Camera_LoadOffsets(Camera* cam, u32 craft)
{
    u8 same = 0;
    const CameraOffsets* table;
    switch (craft) {
    case 1:
        table = CAM_TABLE(0x00523AD8);
        cam->bankRate = 0.05f;
        same = 1;
        cam->distanceScale = 0.0f;
        break;
    case 2:
        cam->bankRate = 0.05f;
        same = 1;
        if (g_LevelHasRooms) {
            table = CAM_TABLE(0x00524F28);
        } else {
            table = CAM_TABLE(0x00525338);
            cam->distanceScale = 0.5f;
        }
        break;
    case 3:
        same = 1;
        if (g_LevelHasRooms) {
            table = CAM_TABLE(0x00525B58);
            cam->bankRate = 0.05f;
        } else {
            table = CAM_TABLE(0x00525748);
            cam->distanceScale = 0.2f;
            cam->bankRate = 0.05f;
        }
        break;
    case 4:
    case 10:
    case 11:
        table = CAM_TABLE(0x00523EE8);
        cam->bankRate = 0.075f;
        break;
    case 5:
        cam->bankRate = 0.065f;
        table = CAM_TABLE(0x00525F68);
        same = 1;
        if (g_StartLevel == 7)
            cam->distanceScale = 0.0f;
        break;
    case 6:
        table = CAM_TABLE(0x00524708);
        cam->bankRate = 0.075f;
        cam->distanceScale = 0.5f;
        break;
    case 7:
        table = CAM_TABLE(0x00524B18);
        cam->bankRate = 0.075f;
        break;
    case 8:
        table = CAM_TABLE(0x00526788);
        cam->bankRate = 0.065f;
        cam->distanceScale = 0.0f;
        break;
    case 9:
        table = CAM_TABLE(0x00526378);
        cam->bankRate = 0.065f;
        same = 1;
        cam->distanceScale = 0.5f;
        break;
    default:
        table = CAM_TABLE(0x005236C8);
        break;
    }
    const CameraOffsets* o = &table[cam->mode];
    cam->targetOffset = o->targetOffset;
    cam->offset = o->offset;
    if (same) {
        cam->offsetRest = o->offset;
        cam->offsetMoving = o->offset;
        cam->offsetBoost = o->offset;
        cam->offsetFast = o->offset;
    } else {
        cam->offsetRest = o->offsetRest;
        cam->offsetMoving = o->offsetMoving;
        cam->offsetBoost = o->offsetBoost;
        cam->offsetFast = o->offsetFast;
    }
    long double scale = 1.0f;
    if (!g_HasGround && !g_LevelHasRooms)
        scale = 1.5f;
    cam->speed = 0.0f;
    cam->speedChange = 0.0f;
    cam->maxSpeed = hal_Rounded(scale * o->maxSpeed);
    if (g_StartLevel == 7 && craft == 5)
        cam->speed = 140.0f;
    cam->offsetTime = 0.0f;
}
RE_HOOK(0x0044A1B0, Camera_LoadOffsets);

void __fastcall Camera_StopBlend(u32 player)
{
    g_CamBlend[player].time = 0.0f;
    g_CamBlend[player].duration = 0.0f;
    g_Cameras[player * 2 + 1].flags &= ~(u32)CAMF_ENABLED;
}
RE_HOOK(0x0044A560, Camera_StopBlend);

// The room the camera is in; the level's rooms have z up and a tenth of the units.
void __fastcall Camera_FindRoom(Camera* cam)
{
    if (!g_LevelHasRooms)
        return;
    HalVec3 p;
    const HalVec3* origin = &g_LevelData->header->origin;
    p.x = hal_Rounded((long double)cam->body.frame.pos.x * 0.1f + origin->x);
    p.y = hal_Rounded((long double)cam->body.frame.pos.z * 0.1f + origin->y);
    p.z = hal_Rounded(origin->z - (long double)cam->body.frame.pos.y * 0.1f);
    cam->room = (u16)World_FindRoom(&p, 0xffff);
}
RE_HOOK(0x0044A5A0, Camera_FindRoom);

// A new camera of a mode on an object. The modes' setup functions are reached by their thunks.
void __fastcall Camera_Init(Camera* cam, u8 mode, ObjId target)
{
    memset(cam, 0, sizeof(Camera));
    uintptr_t init;
    switch (mode) {
    case CAMMODE_CHASE: init = RE_CODE(0x004021D0); break;
    case CAMMODE_CHASE_NEAR: init = RE_CODE(0x004023D8); break;
    case CAMMODE_CHASE_FAR: init = RE_CODE(0x004018BB); break;
    case CAMMODE_OVERHEAD: init = RE_CODE(0x00401703); break;
    case CAMMODE_FIXED:
    case CAMMODE_FIXED_HIDDEN: init = RE_CODE(0x004019D3); break;
    case CAMMODE_COCKPIT: init = RE_CODE(0x004026D0); break;
    case CAMMODE_FLYBY: init = RE_CODE(0x00402DCE); break;
    case CAMMODE_BEHIND: init = RE_CODE(0x00402D83); break;
    case CAMMODE_TARGET: init = RE_CODE(0x004022F2); break;
    case CAMMODE_ORBIT: init = RE_CODE(0x00401B9F); break;
    case CAMMODE_WATCH: init = RE_CODE(0x004015B9); break;
    default: init = RE_CODE(0x00401D9D); break;
    }
    cam->init = (void*)init;
    cam->mode = mode;
    cam->distanceScale = 1.0f;
    ((CameraInitFn)cam->init)(cam);
    cam->target = target;
    if (target != 0xffff) {
        if (cam->mode != CAMMODE_ORBIT && cam->mode != CAMMODE_WATCH && cam->mode != CAMMODE_FLYBY) {
            if (target == g_PlayerObjIds[0] || target == g_PlayerObjIds[1]) {
                u32 player = target == g_PlayerObjIds[0] ? 0 : 1;
                Camera_LoadOffsets(cam, (u32)Cam_Config(player)->craftType);
            }
        }
        ((CameraUpdateFn)cam->update)(cam, 1, 1.0f);
    }
    cam->flags |= CAMF_ENABLED;
    Sound_SnapListener();
}
RE_HOOK(0x0044A630, Camera_Init);

void __fastcall Camera_Reset(u32 player, u8 mode, ObjId target)
{
    Camera* cam = &g_Cameras[player * 2];
    Camera_Init(cam, mode, target);
    cam->flags |= CAMF_ENABLED;
    g_CamSaved[player] = *cam;
}
RE_HOOK(0x0044A840, Camera_Reset);

// Makes src the player's camera, blending over time seconds from the one shown now.
void __fastcall Camera_BlendTo(u32 player, const Camera* src, f32 time)
{
    Camera* cur = &g_Cameras[player * 2];
    Camera* old = &g_Cameras[player * 2 + 1];
    if (time > 0.0f) {
        if (old->flags & CAMF_ENABLED) {
            // A blend is running: what is on screen becomes the camera blended from.
            const GameObj* obj = Obj_Get(cur->target);
            if (obj != NULL) {
                const HalVec3* at = &obj->frame->pos;
                const Camera* saved = &g_CamSaved[player];
                HalVec3 p = saved->body.frame.pos;
                HalVec3 d;
                d.x = hal_Rounded((long double)p.x - at->x);
                d.y = hal_Rounded((long double)p.y - at->y);
                d.z = hal_Rounded((long double)p.z - at->z);
                cur->offset = d;
                cur->body = saved->body;
                cur->quat = saved->quat;
                cur->update = NULL;
            }
            cur->craftFade = g_CamSaved[player].craftFade;
        }
        *old = *cur;
        g_CamBlend[player].time = 0.0f;
        g_CamBlend[player].duration = time;
        old->flags |= CAMF_ENABLED;
    } else {
        old->flags &= ~(u32)CAMF_ENABLED;
    }
    *cur = *src;
    cur->flags |= CAMF_ENABLED;
    ((CameraUpdateFn)cur->update)(cur, 1, 0.0f);
}
RE_HOOK(0x0044A8B0, Camera_BlendTo);

// The saved camera of the player from the two cameras and the blend's time.
void __fastcall Camera_UpdateBlend(u32 player, u32 unused, f32 dt)
{
    (void)unused;
    Camera* cur = &g_Cameras[player * 2];
    Camera* old = &g_Cameras[player * 2 + 1];
    Camera* saved = &g_CamSaved[player];
    Sound_SnapListener();
    if (__builtin_islessgreater(dt, 0.0f) == 0) {
        *saved = *old;          // Quirk: with no time passing, the camera blended from is shown
        return;
    }
    long double t = (long double)dt + g_CamBlend[player].time;
    g_CamBlend[player].time = hal_Rounded(t);
    if (t >= (long double)g_CamBlend[player].duration) {
        *saved = *cur;
        Camera_StopBlend(player);
        return;
    }
    f32 r = hal_Rounded(t / g_CamBlend[player].duration);
    HalVec3 a = old->body.frame.pos;
    HalVec3 b = cur->body.frame.pos;
    long double dx = (long double)b.x - a.x;
    f32 dy = hal_Rounded((long double)b.y - a.y);
    f32 dz = hal_Rounded((long double)b.z - a.z);
    long double px = dx * r;
    f32 py = hal_Rounded((long double)dy * r);
    f32 pz = hal_Rounded((long double)dz * r);
    saved->body.frame.pos.x = hal_Rounded(a.x + px);
    saved->body.frame.pos.y = hal_Rounded((long double)a.y + py);
    saved->body.frame.pos.z = hal_Rounded((long double)a.z + pz);

    HalQuat q0 = old->quat;
    HalQuat q1 = cur->quat;
    hal_QuatSlerp(&q0, &q1, r, &saved->quat);
    HalMatrix m;
    hal_QuatToMtx(&saved->quat, &m);
    saved->body.frame.fwd.x = m.m[2];
    saved->body.frame.fwd.y = m.m[5];
    saved->body.frame.fwd.z = m.m[8];
    hal_VecNormalize(&saved->body.frame.fwd);
    saved->body.frame.up.x = m.m[1];
    saved->body.frame.up.y = m.m[4];
    saved->body.frame.up.z = m.m[7];
    hal_VecNormalize(&saved->body.frame.up);
    saved->fov = hal_Rounded(((long double)cur->fov - old->fov) * r + old->fov);
    saved->craftFade = hal_Rounded(((long double)cur->craftFade - old->craftFade) * r + old->craftFade);
}
RE_HOOK(0x0044AAB0, Camera_UpdateBlend);

// Cuts to a new camera of the mode.
void __fastcall Camera_Start(u32 player, u8 mode, ObjId target)
{
    Camera cam;
    Camera_Init(&cam, mode, target);
    Camera_BlendTo(player, &cam, 0.0f);
    Camera* saved = &g_CamSaved[player];
    *saved = g_Cameras[player * 2];
    Cam_Config(player)->obj->view = mode;
    if (g_HasGround)
        Ground_SetStart(&saved->body.frame.pos);
}
RE_HOOK(0x0044ADB0, Camera_Start);

// Blends the first player to the mode that follows its present one (g_CamModeSwitch).
void __fastcall Camera_SwitchByMode(u32 player)
{
    u8 inRange = g_Cameras[player * 2].mode >= CAMMODE_CHASE && g_Cameras[player * 2].mode <= CAMMODE_FIXED_HIDDEN;
    u8 oldInRange = 1;
    const Camera* old = &g_Cameras[player * 2 + 1];
    if (old->flags & CAMF_ENABLED)
        oldInRange = old->mode >= CAMMODE_CHASE && old->mode <= CAMMODE_FIXED_HIDDEN;
    if (g_FreeCamera || !inRange || !oldInRange)
        return;
    u32 mode = g_CamModeSwitch[g_Cameras[0].mode];      // the first player's, whoever asks
    if (mode == CAM_NO_SWITCH)
        return;
    if (mode >= NUM_CAMMODES)
        mode = CAMMODE_CHASE;
    Cam_Config(player)->obj->startDelay = 0.0f;
    Camera cam;
    Camera_Init(&cam, (u8)mode, g_PlayerObjIds[player]);
    Camera_BlendTo(0, &cam, 1.0f);
    Cam_Config(player)->obj->view = mode;
}
RE_HOOK(0x0044AE80, Camera_SwitchByMode);

// Blends the first player's camera over 2 s to the mode, on the object of the player named.
void __fastcall Camera_SwitchFirst(u32 player, u32 mode)
{
    if (g_FreeCamera || (g_Cameras[1].flags & CAMF_ENABLED))
        return;
    Cam_Config(player)->obj->startDelay = 0.0f;
    Camera cam;
    Camera_Init(&cam, (u8)mode, g_PlayerObjIds[player]);
    Camera_BlendTo(0, &cam, 2.0f);
    Cam_Config(player)->obj->view = mode;
}
RE_HOOK(0x0044AFC0, Camera_SwitchFirst);

void __fastcall Camera_SetTarget(u32 player, u32 slot, ObjId target)
{
    Camera* cam = &g_Cameras[player * 2 + slot];
    cam->target = target;
    if (target != 0xffff && !g_InCutscene) {
        if (target != g_PlayerObjIds[0] && target != g_PlayerObjIds[1]) {
            Sound_SnapListener();
            return;
        }
        u32 who = target == g_PlayerObjIds[0] ? 0 : 1;
        Camera_LoadOffsets(cam, (u32)Cam_Config(who)->craftType);
        Camera_FindRoom(cam);
    }
    Sound_SnapListener();
}
RE_HOOK(0x0044B080, Camera_SetTarget);

void __fastcall Camera_Call(u32 player, u32 slot, f32 dt, u8 first)
{
    Camera* cam = &g_Cameras[player * 2 + slot];
    ((CameraUpdateFn)cam->update)(cam, first, dt);
}
RE_HOOK(0x0044B150, Camera_Call);

// The four corners of the view at the far distance times scale, in the world.
static void Cam_Corners(u32 player, const Camera* cam, long double reach, HalVec3 corner[4])
{
    const HalView* view = &g_CamViews[player].view;
    long double s = 240.0f / (long double)view->height;
    HalVec3 v;
    v.x = hal_Rounded((long double)-view->width * s * 0.5f);
    v.y = hal_Rounded((long double)-view->height * s * 0.5f);
    long double a = ((long double)view->fovDeg + 2.0f) * 0.008726646f;
    v.z = hal_Rounded(120.0f / (Cam_Fsin(a) / Cam_Fcos(a)));
    f32 far = hal_Rounded((long double)g_Gravity * view->zNear * reach);
    hal_VecNormalize(&v);
    v.x = hal_Rounded((long double)far * v.x);
    v.y = hal_Rounded((long double)far * v.y);
    v.z = hal_Rounded((long double)far * v.z);
    HalMatrix m;
    Frame_ToMatrix(&m, &cam->body.frame, 1.0f);
    hal_MtxTransformPoint(&m, &v, &corner[0]);
    v.x = -v.x;
    hal_MtxTransformPoint(&m, &v, &corner[1]);
    v.y = -v.y;
    hal_MtxTransformPoint(&m, &v, &corner[2]);
    v.x = -v.x;
    hal_MtxTransformPoint(&m, &v, &corner[3]);
}

// Bounces off the ground a corner went through: the last step (time k) is redone with the velocity reflected
// about the hit's normal turned round. (The original also scales the normal by the depth and drops it.)
static void Cam_Bounce(Camera* cam, const HalVec3* normal, f32 k)
{
    HalVec3 vel = cam->body.vel;
    HalVec3 n;
    n.x = -normal->x;
    n.y = -normal->y;
    n.z = -normal->z;
    long double dot = (long double)n.z * cam->body.vel.z + (long double)n.y * cam->body.vel.y
                    + (long double)n.x * cam->body.vel.x;
    if (!__builtin_isgreaterequal(dot, (long double)0.001f)) {
        Vec_Deflect(&g_Players, &vel, &n, 1.01f);
        HalVec3* pos = &cam->body.frame.pos;
        const HalVec3* old = &cam->body.vel;
        pos->x = hal_Rounded(pos->x - (long double)k * old->x);
        pos->y = hal_Rounded(pos->y - (long double)k * old->y);
        long double back = (long double)k * old->z;
        cam->body.vel = vel;
        pos->z = hal_Rounded(pos->z - back);
        pos->x = hal_Rounded((long double)vel.x * k + pos->x);
        pos->y = hal_Rounded((long double)vel.y * k + pos->y);
        pos->z = hal_Rounded((long double)vel.z * k + pos->z);
    }
}

// On levels with ground: keeps the view's far corners above it by bouncing the camera. k: the step's time.
void __fastcall Camera_CollideCorners(u32 player, Camera* cam, f32 k)
{
    if (!(cam->flags & CAMF_ENABLED) || g_LevelHasRooms || !g_HasGround)
        return;
    if (__builtin_islessgreater(g_CamViews[player].view.fovDeg, 0.0f) == 0)
        return;
    HalVec3 corner[4];
    Cam_Corners(player, cam, 3.0f, corner);
    CollideHit hit;
    for (s32 i = 0; i < 4; i++) {
        HalVec3 d = Cam_Delta(&corner[i], &cam->body.frame.pos);
        if (g_LevelHasRooms) {
            if (!World_HitRoom(cam->room, &cam->body.frame.pos, &d, &hit, 0xff))
                continue;
            long double inv = 1.0f / Cam_Fsqrt((long double)d.z * d.z + (long double)d.y * d.y
                                               + (long double)d.x * d.x);
            d.x = hal_Rounded(inv * d.x);
            d.y = hal_Rounded(inv * d.y);
            long double z = inv * d.z;
            long double back = -(long double)hit.t;
            d.x = hal_Rounded(back * d.x);
            d.y = hal_Rounded(back * d.y);
            z = back * z;
            cam->body.frame.pos.x = hal_Rounded((long double)d.x + cam->body.frame.pos.x);
            cam->body.frame.pos.y = hal_Rounded((long double)d.y + cam->body.frame.pos.y);
            cam->body.frame.pos.z = hal_Rounded(z + cam->body.frame.pos.z);
            continue;
        }
        HalVec3 down = { 0.0f, 10.0f, 0.0f };
        f32 h;
        if (Ground_HitSegment(&corner[i], &down, &hit, 0xff)) {
            h = hit.pos.y;
            if (hit.type == 2) {
                h = hal_Rounded((long double)hit.pos.y - 2.0f);
                hit.normal.x = hal_Rounded((long double)hit.normal.x * -1.0f);
                hit.normal.y = hal_Rounded((long double)hit.normal.y * -1.0f);
                hit.normal.z = hal_Rounded((long double)hit.normal.z * -1.0f);
            }
        } else {
            h = hal_Rounded(Ground_Height(&corner[i], 0xffff, &hit));
        }
        long double limit = (long double)h - 2.0f;
        if (!__builtin_isgreaterequal(limit, (long double)corner[i].y)) {
            Cam_Bounce(cam, &hit.normal, k);
            cam->body.frame.pos.y = hal_Rounded(cam->body.frame.pos.y - ((long double)corner[i].y - h) * k);
        } else if (Ground_HitSegment(&cam->body.frame.pos, &d, &hit, 0xff) && hit.type == 1) {
            Cam_Bounce(cam, &hit.normal, k);
        }
    }
}
RE_HOOK(0x0044B190, Camera_CollideCorners);

// On levels with ground: keeps the camera 2 above it and lifts it until the far corners clear it.
void __fastcall Camera_LiftCorners(u32 player, Camera* cam)
{
    if (!(cam->flags & CAMF_ENABLED) || !g_HasGround)
        return;
    long double ground = Terrain_Height(NULL, cam->body.frame.pos.x, cam->body.frame.pos.z);
    if (!__builtin_isgreaterequal(ground, (long double)cam->body.frame.pos.y + 2.0f))
        cam->body.frame.pos.y = hal_Rounded(ground - 2.0f);
    if (__builtin_islessgreater(g_CamViews[player].view.fovDeg, 0.0f) == 0)
        return;
    HalVec3 corner[4];
    Cam_Corners(player, cam, 2.0f, corner);
    f32 total = 0.0f;
    for (s32 i = 0; i < 4; i++) {
        corner[i].y = hal_Rounded((long double)total + corner[i].y);
        HalVec3 d = Cam_Delta(&corner[i], &cam->body.frame.pos);
        CollideHit hit;
        if (!Ground_HitSegment(&corner[i], &d, &hit, 0xff))
            continue;
        if (hit.t > 1.0f)
            hit.t = 1.0f;
        else if (!(hit.t >= 0.0f))
            hit.t = 0.0f;
        long double up = (long double)hit.t * d.y - d.y;
        cam->body.frame.pos.y = hal_Rounded(up + cam->body.frame.pos.y);
        total = hal_Rounded(up + total);
    }
}
RE_HOOK(0x0044B8F0, Camera_LiftCorners);

static inline long double Cam_Length2(const HalVec3* v)
{
    return (long double)v->x * v->x + (long double)v->y * v->y + (long double)v->z * v->z;
}

// True if the camera can move by move without meeting a room's wall.
u8 __fastcall Camera_CanMove(const Camera* cam, const HalVec3* move)
{
    if (!__builtin_isgreaterequal(Cam_Length2(move), (long double)1e-05f))
        return 1;
    if (!g_LevelHasRooms)
        return 1;
    CollideHit hit;
    u8 r = World_SweepRooms(cam->room, &cam->body.frame.pos, move, cam->radius, &hit, 0xff);
    if (r && hit.t > 0.99f)
        r = 0;
    return !r;
}
RE_HOOK(0x0044BC10, Camera_CanMove);

// Moves the camera with collision in rooms; without apply only its room number can change.
u8 __fastcall Camera_Move(Camera* cam, const HalVec3* move, u8 apply)
{
    if (!__builtin_isgreaterequal(Cam_Length2(move), (long double)1e-05f))
        return 1;
    if (!g_LevelHasRooms) {
        if (apply) {
            HalVec3* pos = &cam->body.frame.pos;
            pos->x = hal_Rounded((long double)pos->x + move->x);
            pos->y = hal_Rounded((long double)pos->y + move->y);
            pos->z = hal_Rounded((long double)pos->z + move->z);
        }
        return 1;
    }
    ObjBody body = cam->body;
    body.vel = *move;
    u16 room = cam->room;
    Point_MoveColliding(&body, &cam->room, 1.0f, cam->radius, 1.1f);
    if (apply)
        cam->body.frame.pos = body.frame.pos;
    else
        cam->room = room;
    return 1;
}
RE_HOOK(0x0044BCD0, Camera_Move);

// True unless a room's wall is between the camera and its object.
u8 __fastcall Camera_SeesTarget(Camera* cam)
{
    if (!g_LevelHasRooms)
        return 1;
    HalVec3 at = Obj_Get(cam->target)->frame->pos;
    HalVec3 d = Cam_Delta(&at, &cam->body.frame.pos);
    return !World_HitRoom(cam->room, &cam->body.frame.pos, &d, NULL, 0xff);
}
RE_HOOK(0x0044BE10, Camera_SeesTarget);

x87_ret __fastcall Camera_GetCraftFade(u32 player)
{
    return g_CamSaved[player].craftFade;
}
RE_HOOK(0x0044BEB0, Camera_GetCraftFade);

u8 __fastcall Camera_ShowsCraft(u32 player)
{
    if (g_InCutscene)
        return 0;
    if (player < 2 && g_PlayerCraft[player] != NULL) {
        const CraftVars* config = g_PlayerCraft[player];
        if (config->statusFlags & 0x100000)
            return 0;
        if (config->statusFlags & 0x80000)
            return 0;
        if (Cam_Config(player)->obj->inst == NULL)
            return 0;
        if (g_PlayerCraft[0]->statusFlags & 0x800000)
            return 0;
    }
    const Camera* cur = &g_Cameras[player * 2];
    const Camera* old = &g_Cameras[player * 2 + 1];
    if (cur->mode == CAMMODE_FIXED && (!(old->flags & CAMF_ENABLED) || old->mode == CAMMODE_FIXED_HIDDEN))
        return 0;
    if (cur->mode == CAMMODE_FIXED_HIDDEN && (!(old->flags & CAMF_ENABLED) || old->mode == CAMMODE_FIXED))
        return 0;
    return 1;
}
RE_HOOK(0x0044BED0, Camera_ShowsCraft);

void __cdecl Camera_ClearAll(void)
{
    memset(g_CamBlend, 0, 2 * sizeof(CameraBlend));
    memset(g_CamSaved, 0, 2 * sizeof(Camera));
    memset(g_Cameras, 0, 4 * sizeof(Camera));
}
RE_HOOK(0x0044BFB0, Camera_ClearAll);

void __cdecl Camera_Nop(void)
{
}
RE_HOOK(0x0044C020, Camera_Nop);

// The view volume's planes from the frame and the field of view.
void __fastcall Camera_UpdatePlanes(Camera* cam, u32 unused, u32 unused2)
{
    (void)unused;
    (void)unused2;
    HalMatrix m;
    Frame_ToMatrix(&m, &cam->body.frame, 1.0f);
    const HalVec3* pos = &cam->body.frame.pos;
    cam->near.n.x = -cam->body.frame.fwd.x;
    cam->near.n.y = -cam->body.frame.fwd.y;
    cam->near.n.z = -cam->body.frame.fwd.z;
    {
        long double s = (long double)g_Gravity * g_LevelSky.sink;
        long double nz = cam->near.n.z;
        long double sum = (pos->z - nz * s) * nz + (pos->y - s * cam->near.n.y) * cam->near.n.y;
        sum += (pos->x - s * cam->near.n.x) * cam->near.n.x;
        cam->near.d = hal_Rounded(-sum);
    }
    cam->eye = *pos;

    long double half = (long double)cam->fov * 0.5f * 0.017453292f;
#ifdef RE_ENHANCEMENTS
    HalVec3 q = { -1.0f, -0.7f, 0.0f };
    if (screen_SideWidth() > 0)
        q.x = -0.75f * screen_Aspect(RE_GLOBAL(0x00542D2C, u16), RE_GLOBAL(0x00542D2E, u16));  // the same margin at the sides
#else
    HalVec3 q = { -1.0f, -0.7f, 0.0f };
#endif
    q.z = hal_Rounded(0.7f / (Cam_Fsin(half) / Cam_Fcos(half)));
    HalVec3 n, r;
    hal_VecNormalizeTo(&n, &q);
    hal_MtxRotateVector(&m, &n, &r);
    long double e = (long double)pos->z * cam->near.n.z + (long double)pos->y * cam->near.n.y
                  + (long double)pos->x * cam->near.n.x + cam->near.d;
    long double dot = (long double)r.y * cam->near.n.y + (long double)r.z * cam->near.n.z
                    + (long double)r.x * cam->near.n.x;
    long double t = e / dot;
    cam->corner[0].x = hal_Rounded(pos->x - r.x * t);
    cam->corner[0].y = hal_Rounded(pos->y - r.y * t);
    cam->corner[0].z = hal_Rounded(pos->z - r.z * t);
    n.x = hal_Rounded(n.x * t);
    n.y = hal_Rounded(-(n.y * t));
    n.z = hal_Rounded(-(n.z * t));
    hal_MtxTransformPoint(&m, &n, &cam->corner[1]);
    n.y = -n.y;
    hal_MtxTransformPoint(&m, &n, &cam->corner[2]);
    n.x = -n.x;
    hal_MtxTransformPoint(&m, &n, &cam->corner[3]);

    HalVec3 to[4];
    for (s32 i = 0; i < 4; i++)
        to[i] = Cam_Delta(pos, &cam->corner[i]);
    for (s32 i = 0; i < 4; i++) {
        CamPlane* p = &cam->side[i];
        hal_VecCross(&p->n, &to[i], &to[(i + 1) & 3]);
        hal_VecNormalize(&p->n);
        p->d = hal_Rounded(-((long double)p->n.z * pos->z + (long double)p->n.y * pos->y
                             + (long double)p->n.x * pos->x));
    }
}
RE_HOOK(0x0044C040, Camera_UpdatePlanes);
