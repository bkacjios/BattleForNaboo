// The free camera and the chase camera behind the player's craft (0x44F560-0x451900).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "craft/craft_vars.h"
#include "main/controller.h"
#include "main/frame_step.h"

#define g_Analog            RE_ARRAY(0x0055D888, f32)              // [9] CtrlAnalogRow[3]
#define g_Unk_543074        RE_GLOBAL(0x00543074, u32)

// Flies the camera with the first joystick.
void __fastcall Camera_UpdateFree(Camera* cam, u8 first, f32 dt)
{
    (void)first;
    const CamPad* pad = (const CamPad*)cam->unk_17c;
    if (pad->present != 1)
        return;
    u32 buttons = pad->buttons;
    ObjFrame* f = &cam->body.frame;
    HalVec3 v = { 0.0f, 0.0f, 0.0f };
    if (buttons & 2)
        v = f->fwd;
    if (buttons & 1)
        v = Cam_Delta(&v, &f->fwd);
    if (buttons & 0x40)
        v = Cam_Delta(&v, &f->up);
    if (buttons & 0x100)
        v = Cam_Add(&v, &f->up);
    HalVec3 side;
    if (buttons & 0x200) {
        hal_VecCross(&side, &f->fwd, &f->up);
        v = Cam_Add(&side, &v);
    }
    if (pad->buttons & 0x80) {
        hal_VecCross(&side, &f->fwd, &f->up);
        v = Cam_Delta(&v, &side);
    }
    buttons = pad->buttons;
    long double speed = (buttons & 0x10) ? 100.0f : (buttons & 8) ? 10.0f : 40.0f;
    f32 step = hal_Rounded(speed * dt);
    s32 x = pad->x;
    f32 angle = 0.0f;
    if ((x < 0 ? -x : x) > 10)
        angle = hal_Rounded((long double)x * step * 4.9407114e-05f);
    HalQuat q;
    hal_QuatFromAxisIndex(&q, 1, angle);
    pad = (const CamPad*)cam->unk_17c;
    s32 y = pad->y;
    if ((y < 0 ? -y : y) > 10) {
        hal_VecCross(&side, &f->fwd, &f->up);
        angle = hal_Rounded((long double)((const CamPad*)cam->unk_17c)->y * step * -4.9407114e-05f);
        HalQuat tilt;
        hal_QuatFromAxisAngle(&tilt, &side, angle);
        HalQuat turn = q;
        hal_QuatMul(&tilt, &turn, &q);
    }
    buttons = ((const CamPad*)cam->unk_17c)->buttons;
    long double s = (long double)((buttons & 0x10) ? 100.0f : (buttons & 8) ? 1.0f : 4.0f) * dt;
    f->pos.x = hal_Rounded(s * v.x + f->pos.x);
    f->pos.y = hal_Rounded(s * v.y + f->pos.y);
    f->pos.z = hal_Rounded(s * v.z + f->pos.z);
    hal_QuatRotateVector(&q, &f->fwd, &f->fwd);
    hal_QuatRotateVector(&q, &f->up, &f->up);
    Frame_Orthonormalize(f);
}
RE_HOOK(0x0044F560, Camera_UpdateFree);

// The two chase camera inputs: action 12 or the axis forwards, action 9 or the axis back.
static u8 Chase_Boost(void)
{
    return Ctrl_IsActionPressed(0, 0xc) || g_Analog[2] > 0.1f;
}

static u8 Chase_Brake(void)
{
    return Ctrl_IsActionPressed(0, 9) || g_Analog[2] < -0.1f;
}

#ifdef RE_ENHANCEMENTS
#define CHASE_STEP (0.1f * g_FrameSteps)
#else
#define CHASE_STEP 0.1f             // of the distance, per frame
#endif

// How far the point looked at is moved towards the camera.
static f32 Chase_Lead(const Camera* cam)
{
    if (g_LevelHasRooms || !__builtin_isgreaterequal(cam->unk_130, 7.0f))
        return 0.0f;
    return hal_Rounded(((long double)cam->unk_130 - 7.0f) * 3.0f);
}

// pos becomes offset turned by the craft's rotation, from the craft. A zero offset is the craft itself.
static void Chase_Place(const CamCraft* c, const HalVec3* offset, HalVec3* pos)
{
    if (Cam_IsZero(offset)) {
        *pos = c->body.frame.pos;
    } else {
        hal_QuatRotateVector(&c->quat, offset, pos);
        *pos = Cam_Add(pos, &c->body.frame.pos);
    }
}

// Where the camera wants to be, from the offsets the craft's speed selects.
static void Chase_Wanted(Camera* cam, const CraftVars* cfg, const CamCraft* c, f32 dt, HalVec3* pos)
{
    if (c->unk_7c > 0.5f && (!__builtin_isgreaterequal((long double)cfg->unk_70 + 1.0f, (long double)c->unk_78)
                             || cam->unk_124 > 0.0f)) {
        if (!__builtin_isgreaterequal((long double)cfg->unk_70 + 1.0f, (long double)c->unk_78))
            cam->unk_124 = 0.5f;
        else
            cam->unk_124 = hal_Rounded((long double)cam->unk_124 - dt);
        Chase_Place(c, &cam->unk_100, pos);
        cam->unk_128 = 0;
        return;
    }
    if (!(c->unk_78 > 1.0f && c->unk_7c > 0.5f)) {
        Chase_Place(c, &cam->unk_f4, pos);
        cam->unk_128 = 0;
        return;
    }
    if (!cam->unk_128 && Chase_Boost()) {
        long double over = __builtin_fabsl((long double)c->unk_78 - cfg->unk_74);
        if (over > 1.0L || cam->unk_124 > 0.0f) {
            if (over > (long double)1.100000023841858)
                cam->unk_124 = 0.5f;
            else
                cam->unk_124 = hal_Rounded((long double)cam->unk_124 - dt);
            Chase_Place(c, &cam->unk_10c, pos);
            return;
        }
    }
    if (!Chase_Boost()) {
        long double top = (long double)cfg->unk_78 + 1.0f;
        if (!__builtin_isgreaterequal(top, (long double)c->unk_78) || cam->unk_124 > 0.0f) {
            if (!__builtin_isgreaterequal(top, (long double)c->unk_78))
                cam->unk_124 = 0.5f;
            else
                cam->unk_124 = hal_Rounded((long double)cam->unk_124 - dt);
            Chase_Place(c, &cam->unk_118, pos);
            cam->unk_128 = 0;
            return;
        }
    }
    Chase_Place(c, &cam->unk_dc, pos);
    if (Chase_Boost() && !__builtin_isgreaterequal(__builtin_fabsl((long double)c->unk_78 - cfg->unk_74), 1.0L))
        cam->unk_128 = 1;
}

// Puts the camera at its near offset at once, or as far as the walls let it go.
static void Chase_Snap(Camera* cam, const CamCraft* c)
{
    HalVec3 offset = cam->unk_dc, move;
    hal_QuatRotateVector(&c->quat, &offset, &move);
    cam->body.frame.pos = c->body.frame.pos;
    memcpy(&cam->room, c->unk_30 + 0xe, 2);
    Camera_Move(cam, &move, 1);
}

// The first frame: the camera at its place, looking where the craft looks.
static void Chase_Start(Camera* cam, const CraftVars* cfg, const CamCraft* c)
{
    ObjFrame* f = &cam->body.frame;
    if (g_LevelHasRooms) {
        Chase_Snap(cam, c);
    } else {
        u32 flags = cfg->unk_120;
        u8 placed = 0;
        HalVec3 offset;
        if ((flags & 0x800000) != 0x800000 && c->unk_3a4 > 0.0f) {
            offset.x = 20.0f;
            offset.z = 40.0f;
            if ((flags & 8) == 8) {
                offset.y = -15.0f;
                offset.x = 15.0f;
                offset.z = 20.0f;
            } else {
                offset.y = 15.0f;
            }
        } else {
            offset = cam->unk_dc;
            if (Cam_IsZero(&offset)) {
                f->pos = c->body.frame.pos;
                placed = 1;
            }
        }
        if (!placed) {
            hal_QuatRotateVector(&c->quat, &offset, &f->pos);
            f->pos = Cam_Add(&c->body.frame.pos, &f->pos);
        }
        long double h = (long double)Ground_Height(&f->pos, 0xffff, NULL) - 4.0f;
        if (!__builtin_isgreaterequal(h, (long double)f->pos.y))
            f->pos.y = hal_Rounded(h);
    }
    *(HalVec3*)cam->unk_144 = f->pos;
    ObjBody target = c->body;
    if (!Cam_IsZero(&cam->unk_e8)) {
        hal_QuatRotateVector(&c->quat, &cam->unk_e8, &target.frame.pos);
        target.frame.pos = Cam_Add(&target.frame.pos, &c->body.frame.pos);
    }
    Camera_TurnTo(cam, &target.frame, 1.0f, &cam->quat);
    cam->unk_16c = 3.0f;
    cam->unk_170 = 0.0f;
}

// Moves the camera to `want`: straight if it can, else past walls, above the craft, and in the end it jumps.
static void Chase_Move(Camera* cam, const CraftVars* cfg, const CamCraft* c, ObjFrame* want, f32 dt)
{
    ObjFrame* f = &cam->body.frame;
    const HalVec3 wanted = want->pos;
    HalVec3 move = Cam_Delta(&want->pos, &f->pos);
    u8 notBehind = !g_LevelHasRooms && c->unk_3a4 > 0.0f;
    if (Camera_CanMove(cam, &move))
        goto follow;
    // towards the craft's height, stopping short of what is in between
    {
        HalVec3 from = c->body.frame.pos;
        from.y = hal_Rounded((long double)from.y - ((long double)cfg->mountWeight[0] - 0.1f));
        move = Cam_Delta(&want->pos, &from);
        const double tiny = 9.999999747378752e-05;
        long double t = 1.0f;
        CamHit hit;
        if (__builtin_isgreaterequal(__builtin_fabsl((long double)move.x), tiny)
            || __builtin_isgreaterequal(__builtin_fabsl((long double)move.y), tiny)
            || __builtin_isgreaterequal(__builtin_fabsl((long double)move.z), tiny)) {
            u16 room;
            memcpy(&room, c->unk_30 + 0xe, 2);
            if (World_SweepRooms(room, &from, &move, hal_Rounded((long double)cam->radius + 0.1f), &hit, 0x3f))
                t = hit.t;
        }
        f32 k = hal_Rounded(t * 0.9f);
        long double x = (long double)move.x * k;
        f32 y = hal_Rounded((long double)move.y * k);
        f32 z = hal_Rounded((long double)move.z * k);
        want->pos.x = hal_Rounded(from.x + x);
        want->pos.y = hal_Rounded((long double)y + from.y);
        want->pos.z = hal_Rounded((long double)z + from.z);
    }
    move = Cam_Delta(&want->pos, &f->pos);
    if (Camera_CanMove(cam, &move))
        goto follow;
    {
        HalVec3 above = { 0.0f, -2.0f, -2.0f };
        hal_QuatRotateVector(&c->quat, &above, &move);
        want->pos = Cam_Add(&move, &c->body.frame.pos);
    }
    move = Cam_Delta(&want->pos, &f->pos);
    if (Camera_CanMove(cam, &move))
        goto follow;
    want->pos = c->body.frame.pos;
    want->pos.y = hal_Rounded((long double)want->pos.y - 2.0f);
    move = Cam_Delta(&want->pos, &f->pos);
    if (Camera_CanMove(cam, &move))
        goto follow;
    cam->unk_164 = hal_Rounded((long double)dt + cam->unk_164);
    want->pos = wanted;
    if ((long double)cam->unk_164 > 0.5L) {
        Chase_Snap(cam, c);
        Unk_455610();
    } else {
        Camera_FollowSmooth(cam, want, Chase_Lead(cam), dt, notBehind);
    }
    return;
follow:
    Camera_FollowSmooth(cam, want, Chase_Lead(cam), dt, notBehind);
    cam->unk_164 = 0.0f;
}

// Turns the camera to the craft, with the swing to the side and the look point pulled in outdoors.
static void Chase_Turn(Camera* cam, const CraftVars* cfg, const CamCraft* c, const HalVec3* side, f32 dt)
{
    ObjFrame* f = &cam->body.frame;
    HalVec3 offset = cam->unk_e8;
    ObjBody want = c->body;
    if (!g_LevelHasRooms && c->unk_3a4 > 0.0f) {
        HalVec3 d = Cam_Delta(&c->body.frame.pos, &f->pos);
        hal_VecNormalize(&d);
        long double dot = (long double)d.z * c->body.frame.fwd.z + (long double)d.y * c->body.frame.fwd.y
                          + (long double)d.x * c->body.frame.fwd.x;
        if (__builtin_isgreaterequal(dot, 0.0L)) {
            long double t = (long double)dt + cam->unk_170;
            f32 stored = hal_Rounded(t);
            cam->unk_170 = stored;
            if (!__builtin_isgreaterequal(t, (long double)cam->unk_16c)) {
                t /= cam->unk_16c;
                if (__builtin_isgreaterequal(t, 1.0L))
                    t = 1.0f;
                offset.z = hal_Rounded(t * offset.z);
            } else {
                cam->unk_170 = cam->unk_16c;
            }
        } else {
            offset.z = 0.0f;
            cam->unk_170 = 0.0f;
        }
    }
    hal_QuatRotateVector(&c->quat, &offset, &want.frame.pos);
    want.frame.pos = Cam_Add(&want.frame.pos, &c->body.frame.pos);

    u32 flags = cfg->unk_120;
    if ((flags & 4) != 4
        && (((flags & 8) == 8 && !__builtin_isgreaterequal(c->unk_120.y, 0.99f)) || cam->unk_12c > 0.0f)) {
        // Quirk: the craft's flat heading takes fwd.y for its z.
        HalVec3 heading = { c->body.frame.fwd.x, 0.0f, c->body.frame.fwd.y };
        HalVec3 up = { c->unk_120.x, 0.0f, c->unk_120.z };
        hal_VecNormalize(&heading);
        hal_VecNormalize(&up);
        if (!__builtin_isgreaterequal(c->unk_120.y, 0.99f)
            && __builtin_fabsl((long double)hal_VecDot(&heading, &up)) > 0.10000000149011612) {
            cam->unk_12c = hal_Rounded((long double)dt * 15.0f + cam->unk_12c);
            if ((long double)cam->unk_12c > 15.0L)
                cam->unk_12c = 15.0f;
        } else {
            cam->unk_12c = hal_Rounded((long double)cam->unk_12c - (long double)dt * 15.0f);
            if (!__builtin_isgreaterequal(cam->unk_12c, 0.0f))
                cam->unk_12c = 0.0f;
        }
        HalVec3 rel;
        rel.x = hal_Rounded(((long double)f->pos.x - want.frame.pos.x) * -1.0f);
        rel.y = hal_Rounded((long double)hal_Rounded((long double)f->pos.y - want.frame.pos.y) * -1.0f);
        rel.z = hal_Rounded((long double)hal_Rounded((long double)f->pos.z - want.frame.pos.z) * -1.0f);
        HalVec3 copy = rel;
        HalQuat swing;
        hal_QuatFromAxisAngle(&swing, side, cam->unk_12c);
        hal_QuatRotateVector(&swing, &copy, &rel);
        want.frame.pos = Cam_Add(&rel, &want.frame.pos);
    }
    if (!g_LevelHasRooms && (cfg->unk_120 & 4) != 4) {
        // the look point no higher or lower than 8 degrees from the craft
        HalVec3 rel = Cam_Delta(&want.frame.pos, &f->pos);
        HalVec3 craft = Cam_Delta(&c->body.frame.pos, &f->pos);
        hal_VecNormalize(&craft);
        long double len = Cam_Fsqrt((long double)rel.y * rel.y + (long double)rel.z * rel.z
                                    + (long double)rel.x * rel.x);
        HalVec3 level = { rel.x, hal_Rounded(len * craft.y), rel.z };
        hal_VecNormalize(&rel);
        hal_VecNormalize(&level);
        long double angle = __builtin_fabsl((long double)Math_Acos(hal_Rounded(hal_VecDot(&rel, &level)))
                                            * 57.29578f);
        if (angle > 8.0L) {
            long double k = (angle - 8.0) * 0.0625;
            if (!__builtin_islessequal(k, 1.0L))
                k = 1.0f;
            offset.z = hal_Rounded((1.0f - k) * offset.z);
        }
        // Quirk: this also undoes the swing above.
        hal_QuatRotateVector(&c->quat, &offset, &want.frame.pos);
        want.frame.pos = Cam_Add(&want.frame.pos, &c->body.frame.pos);
    }
    if (g_LevelHasRooms) {
        if ((cfg->unk_120 & 8) == 8)
            Camera_LevelTo(cam, f, &want.frame, 0.99f, 0.0f, &cam->quat);
        else
            Camera_EaseTo(cam, &want.frame, !Ctrl_IsActionPressed(0, 0x10));
    } else {
        u32 limit = 0;
        if (g_Unk_543074 & 8)
            limit = !Ctrl_IsActionPressed(0, 0x10);
        Camera_EaseTo(cam, &want.frame, limit);
    }
}

// The camera behind the craft of the player it targets.
void __fastcall Camera_UpdateChase(Camera* cam, u8 first, f32 dt)
{
    u32 target = cam->target;
    if (target == 0xffff)
        return;
    u32 player = 0;
    while (target != g_PlayerObjIds[player]) {
        if (++player >= 2)
            return;
    }
    const CraftVars* cfg = (const CraftVars*)g_PlayerCraft[player];
    if (cfg == NULL)
        return;
    const CamCraft* c = (const CamCraft*)(uintptr_t)(u32)cfg->unk_6c;
    if (first) {
        Chase_Start(cam, cfg, c);
        return;
    }
    u8 changed = 0;
    if (Chase_Brake()) {
        long double v = (long double)cam->unk_130 - CHASE_STEP;
        cam->unk_130 = hal_Rounded(v);
        if (!__builtin_isgreaterequal(v, 5.5L))
            cam->unk_130 = 5.5f;
        changed = 1;
    }
    if (Chase_Boost()) {
        long double v = (long double)cam->unk_130 + CHASE_STEP;
        cam->unk_130 = hal_Rounded(v);
        if (v > 9.0L)
            cam->unk_130 = 9.0f;
    } else if (!changed) {
        // back to the middle
        if (!__builtin_isgreaterequal(cam->unk_130, 7.0f)) {
            long double v = (long double)cam->unk_130 + CHASE_STEP;
            cam->unk_130 = hal_Rounded(v);
            if (v > 7.0L)
                cam->unk_130 = 7.0f;
        } else if (cam->unk_130 > 7.0f) {
            long double v = (long double)cam->unk_130 - CHASE_STEP;
            cam->unk_130 = hal_Rounded(v);
            if (!__builtin_isgreaterequal(v, 7.0L))
                cam->unk_130 = 7.0f;
        }
    }
    if (g_LevelHasRooms)
        cam->unk_130 = 0.0f;
#ifdef RE_ENHANCEMENTS
    cam->unk_130 *= Frame_Factor(cam->unk_168, g_FrameSteps);
#else
    cam->unk_130 = hal_Rounded((long double)cam->unk_168 * cam->unk_130);
#endif

    HalVec3 side;
    hal_VecCross(&side, &c->body.frame.up, &c->body.frame.fwd);
    hal_VecNormalize(&side);
    ObjBody want = c->body;
    Chase_Wanted(cam, cfg, c, dt, &want.frame.pos);
    HalVec3 pos = want.frame.pos;
    if (!g_LevelHasRooms)
        Ground_Height(&pos, 0, NULL);
    Chase_Move(cam, cfg, c, &want.frame, dt);
    Chase_Turn(cam, cfg, c, &side, dt);

    if (!(g_Unk_543074 & 8)) {
        // no roll
        HalMatrix m;
        HalVec3 at, angles;
        Frame_ToMatrix(&m, &cam->body.frame, 1.0f);
        Mtx_ToEuler(&m, &at, &angles);
        angles.z = 0.0f;
        Mtx_FromEuler(&m, angles.x, angles.y, 0.0f);
        Frame_FromMatrix(&cam->body.frame, &m);
        Frame_Orthonormalize(&cam->body.frame);
        hal_QuatFromMtx(&m, &cam->quat);
    }
    Camera_LiftCorners(player, cam);
}
RE_HOOK(0x0044FD80, Camera_UpdateChase);
