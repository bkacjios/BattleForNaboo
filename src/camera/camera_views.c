// The other camera modes of a player's craft (0x451970-0x452960).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "craft/craft_vars.h"
#include "main/frame_step.h"

#define g_Analog            RE_ARRAY(0x0055D888, f32)              // [9] CtrlAnalogRow[3]

// The player whose craft the camera targets and its variables, or NULL.
static const CraftVars* Cam_Craft(const Camera* cam)
{
    u32 target = cam->target;
    if (target == 0xffff)
        return NULL;
    u32 player = 0;
    while (target != g_PlayerObjIds[player]) {
        if (++player >= 2)
            return NULL;
    }
    return (const CraftVars*)g_PlayerCraft[player];
}

// After a frame longer than the one before, moves the camera the time difference towards `want` first.
// Quirk: unk_140 keeps the shorter time then.
static void Cam_CatchUp(Camera* cam, const HalVec3* want, f32 dt)
{
    if (!(dt > cam->unk_140 && __builtin_islessgreater(cam->unk_140, 0.0f))) {
        cam->unk_140 = dt;
        return;
    }
    HalVec3* pos = &cam->body.frame.pos;
    long double x = (long double)want->x - pos->x;
    f32 y = hal_Rounded((long double)want->y - pos->y);
    long double z = (long double)want->z - pos->z;
    long double len2 = z * z + (long double)y * y + x * x;
    if (!(len2 > (long double)0.01f))
        return;
    long double inv = 1.0f / Cam_Fsqrt(len2);
    f32 xn = hal_Rounded(inv * x);
    f32 yn = hal_Rounded((long double)y * inv);
    long double zn = z * inv;
    long double s = (long double)dt - cam->unk_140;
    xn = hal_Rounded((long double)xn * s);
    yn = hal_Rounded((long double)yn * s);
    zn *= s;
    pos->x = hal_Rounded((long double)xn + pos->x);
    pos->y = hal_Rounded((long double)yn + pos->y);
    pos->z = hal_Rounded(zn + pos->z);
}

// Above the craft, looking straight down with the craft's heading up.
void __fastcall Camera_UpdateOverhead(Camera* cam, u8 first, f32 dt)
{
    (void)first;
    (void)dt;
    const GameObj* obj = Obj_Get(cam->target);
    if (obj == NULL)
        return;
    const ObjFrame* craft = obj->frame;
    ObjFrame* f = &cam->body.frame;
    f->pos.x = craft->pos.x;
    f->pos.y = hal_Rounded((long double)craft->pos.y - cam->unk_130);
    f->pos.z = craft->pos.z;
    f->fwd = (HalVec3){ 0.0f, 1.0f, 0.0f };
    f->up = craft->fwd;
    f->up.y = 0.0f;
    hal_VecNormalize(&f->up);
    f->up.x = hal_Rounded((long double)f->up.x * -1.0f);
    f->up.y = hal_Rounded((long double)f->up.y * -1.0f);
    f->up.z = hal_Rounded((long double)f->up.z * -1.0f);

    ObjFrame to;
    to.pos = craft->pos;
    to.up = craft->fwd;
    to.up.y = 0.0f;
    hal_VecNormalize(&to.up);
    to.fwd = (HalVec3){ 0.0f, 1.0f, 0.0f };
    to.up.x = hal_Rounded((long double)to.up.x * -1.0f);
    to.up.y = hal_Rounded((long double)to.up.y * -1.0f);
    to.up.z = hal_Rounded((long double)to.up.z * -1.0f);
    Camera_TurnTo(cam, &to, 0.8f, &cam->quat);
}
RE_HOOK(0x00451970, Camera_UpdateOverhead);

// Fixed to the craft at the near offset, swinging out to the side in some turns (modes 5 and 6).
void __fastcall Camera_UpdateFixed(Camera* cam, u8 first, f32 dt)
{
    const CraftVars* cfg = Cam_Craft(cam);
    if (cfg == NULL)
        return;
    if (first && cam->mode == 6)
        cam->unk_178 = 0.0f;
    const CamCraft* c = (const CamCraft*)(uintptr_t)(u32)cfg->unk_6c;
    HalVec3 want;
    if (Cam_IsZero(&cam->unk_dc)) {
        want = c->body.frame.pos;
    } else {
        hal_QuatRotateVector(&c->quat, &cam->unk_dc, &want);
        want = Cam_Add(&want, &c->body.frame.pos);
    }
    Cam_CatchUp(cam, &want, dt);
    HalVec3 d = Cam_Delta(&want, &cam->body.frame.pos);
    if (c->unk_78 > 0.01f) {
        // lead by the craft's velocity
        long double k = -1.0f / (long double)cfg->unk_74;
        HalVec3 v = c->body.vel;
        v.x = hal_Rounded((long double)v.x * k);
        v.y = hal_Rounded((long double)v.y * k);
        long double z = k * v.z;
        d.x = hal_Rounded((long double)v.x + d.x);
        d.y = hal_Rounded((long double)v.y + d.y);
        d.z = hal_Rounded(z + d.z);
    }
    cam->body.frame.pos = Cam_Add(&d, &cam->body.frame.pos);
    cam->body.vel = d;
    if (first) {
        Camera_FindRoom(cam);
        cam->body.frame.pos = want;
    }
    ObjBody at = c->body;
    if (!Cam_IsZero(&cam->unk_e8)) {
        hal_QuatRotateVector(&c->quat, &cam->unk_e8, &at.frame.pos);
        at.frame.pos = Cam_Add(&at.frame.pos, &c->body.frame.pos);
    }
    u8 swinging = 0;
    u8 ease = 0;
    if (!((long double)c->unk_334 - 1.0f > (long double)c->unk_50) && g_Analog[0] > 0.0f) {
#ifdef RE_ENHANCEMENTS
        long double v = (long double)cam->unk_12c + g_FrameSteps;
#else
        long double v = (long double)cam->unk_12c + 1.0f;
#endif
        cam->unk_12c = hal_Rounded(v);
        if (v > 15.0L)
            cam->unk_12c = 15.0f;
        swinging = 1;
        ease = 1;
    } else if (cam->unk_12c > 0.0f) {
        ease = 1;
    }
    if (ease) {
        // The original also builds the craft's flat heading and up vectors here, unused.
        if (!swinging) {
#ifdef RE_ENHANCEMENTS
            long double v = (long double)cam->unk_12c - g_FrameSteps;
#else
            long double v = (long double)cam->unk_12c - 1.0f;
#endif
            cam->unk_12c = hal_Rounded(v);
            if (!__builtin_isgreaterequal(v, 0.0L))
                cam->unk_12c = 0.0f;
        }
        HalVec3 rel;
        rel.x = hal_Rounded(((long double)cam->body.frame.pos.x - at.frame.pos.x) * -1.0f);
        rel.y = hal_Rounded((long double)hal_Rounded((long double)cam->body.frame.pos.y - at.frame.pos.y) * -1.0f);
        rel.z = hal_Rounded((long double)hal_Rounded((long double)cam->body.frame.pos.z - at.frame.pos.z) * -1.0f);
        HalVec3 copy = rel, side;
        hal_VecCross(&side, &c->body.frame.up, &c->body.frame.fwd);
        hal_VecNormalize(&side);
        HalQuat swing;
        hal_QuatFromAxisAngle(&swing, &side, cam->unk_12c);
        hal_QuatRotateVector(&swing, &copy, &rel);
        at.frame.pos = Cam_Add(&at.frame.pos, &rel);
    }
    Camera_TurnTo(cam, &at.frame, 0.99f, &cam->quat);
}
RE_HOOK(0x00451D00, Camera_UpdateFixed);

// At a locator of the craft's model, the cockpit (mode 7).
void __fastcall Camera_UpdateCockpit(Camera* cam, u8 first, f32 dt)
{
    const CraftVars* cfg = Cam_Craft(cam);
    if (cfg == NULL)
        return;
    const CamCraft* c = (const CamCraft*)(uintptr_t)(u32)cfg->unk_6c;
    s32 group;
    if (cfg->type == 8)
        group = c->unk_2d4;
    else if (cfg->type == 5)
        group = c->unk_2d7;
    else
        group = c->unk_2d6;
    ObjFrame locator;
    Model_GetLocatorFrameEx((ModelInst*)c->unk_30, NULL, 0, &group, &locator, NULL, 0);
    HalMatrix m;
    HalVec3 want;
    if (Cam_IsZero(&cam->unk_dc)) {
        want = locator.pos;
    } else {
        Frame_ToMatrix(&m, &locator, 1.0f);
        hal_MtxTransformPoint(&m, &cam->unk_dc, &want);
    }
    Cam_CatchUp(cam, &want, dt);
    HalVec3 d = Cam_Delta(&want, &cam->body.frame.pos);
    cam->body.vel = d;
    cam->body.frame.pos = Cam_Add(&d, &cam->body.frame.pos);
    if (first) {
        Camera_FindRoom(cam);
        cam->body.frame.pos = want;
    }
    ObjFrame at = locator;
    if (!Cam_IsZero(&cam->unk_e8)) {
        Frame_ToMatrix(&m, &locator, 1.0f);
        hal_MtxTransformPoint(&m, &cam->unk_e8, &at.pos);
    }
    Camera_TurnTo(cam, &at, 0.99f, &cam->quat);
}
RE_HOOK(0x004525F0, Camera_UpdateCockpit);
