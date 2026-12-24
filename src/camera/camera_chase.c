// The free camera and the chase camera behind the player's craft (0x44F560-0x451900).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "craft/craft_vars.h"
#include "main/controller.h"
#include "main/frame_step.h"

#define g_Analog            RE_ARRAY(0x0055D888, f32)              // [9] CtrlAnalogRow[3]
#define g_OptionFlags       RE_GLOBAL(0x00543074, u32)

// Flies the camera with the first joystick.
void __fastcall Camera_UpdateFree(Camera* cam, u8 first, f32 dt)
{
    (void)first;
    const GsysJoystickState* pad = cam->joystick;
    if (pad->valid != 1)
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
    pad = cam->joystick;
    s32 y = pad->y;
    if ((y < 0 ? -y : y) > 10) {
        hal_VecCross(&side, &f->fwd, &f->up);
        angle = hal_Rounded((long double)cam->joystick->y * step * -4.9407114e-05f);
        HalQuat tilt;
        hal_QuatFromAxisAngle(&tilt, &side, angle);
        HalQuat turn = q;
        hal_QuatMul(&tilt, &turn, &q);
    }
    buttons = cam->joystick->buttons;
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
    if (g_LevelHasRooms || !__builtin_isgreaterequal(cam->distance, 7.0f))
        return 0.0f;
    return hal_Rounded(((long double)cam->distance - 7.0f) * 3.0f);
}

// pos becomes offset turned by the craft's rotation, from the craft. A zero offset is the craft itself.
static void Chase_Place(const CraftObj* c, const HalVec3* offset, HalVec3* pos)
{
    if (Cam_IsZero(offset)) {
        *pos = c->body.frame.pos;
    } else {
        hal_QuatRotateVector(&c->quat, offset, pos);
        *pos = Cam_Add(pos, &c->body.frame.pos);
    }
}

// Where the camera wants to be, from the offsets the craft's speed selects.
static void Chase_Wanted(Camera* cam, const CraftVars* cfg, const CraftObj* c, f32 dt, HalVec3* pos)
{
    if (c->rawSpeed > 0.5f && (!__builtin_isgreaterequal((long double)cfg->minSpeed + 1.0f, (long double)c->speed)
                             || cam->offsetTime > 0.0f)) {
        if (!__builtin_isgreaterequal((long double)cfg->minSpeed + 1.0f, (long double)c->speed))
            cam->offsetTime = 0.5f;
        else
            cam->offsetTime = hal_Rounded((long double)cam->offsetTime - dt);
        Chase_Place(c, &cam->offsetMoving, pos);
        cam->boostSettled = 0;
        return;
    }
    if (!(c->speed > 1.0f && c->rawSpeed > 0.5f)) {
        Chase_Place(c, &cam->offsetRest, pos);
        cam->boostSettled = 0;
        return;
    }
    if (!cam->boostSettled && Chase_Boost()) {
        long double over = __builtin_fabsl((long double)c->speed - cfg->maxSpeed);
        if (over > 1.0L || cam->offsetTime > 0.0f) {
            if (over > (long double)1.100000023841858)
                cam->offsetTime = 0.5f;
            else
                cam->offsetTime = hal_Rounded((long double)cam->offsetTime - dt);
            Chase_Place(c, &cam->offsetBoost, pos);
            return;
        }
    }
    if (!Chase_Boost()) {
        long double top = (long double)cfg->cruiseSpeed + 1.0f;
        if (!__builtin_isgreaterequal(top, (long double)c->speed) || cam->offsetTime > 0.0f) {
            if (!__builtin_isgreaterequal(top, (long double)c->speed))
                cam->offsetTime = 0.5f;
            else
                cam->offsetTime = hal_Rounded((long double)cam->offsetTime - dt);
            Chase_Place(c, &cam->offsetFast, pos);
            cam->boostSettled = 0;
            return;
        }
    }
    Chase_Place(c, &cam->offset, pos);
    if (Chase_Boost() && !__builtin_isgreaterequal(__builtin_fabsl((long double)c->speed - cfg->maxSpeed), 1.0L))
        cam->boostSettled = 1;
}

// Puts the camera at its near offset at once, or as far as the walls let it go.
static void Chase_Snap(Camera* cam, const CraftObj* c)
{
    HalVec3 offset = cam->offset, move;
    hal_QuatRotateVector(&c->quat, &offset, &move);
    cam->body.frame.pos = c->body.frame.pos;
    cam->room = c->inst->room;
    Camera_Move(cam, &move, 1);
}

// The first frame: the camera at its place, looking where the craft looks.
static void Chase_Start(Camera* cam, const CraftVars* cfg, const CraftObj* c)
{
    ObjFrame* f = &cam->body.frame;
    if (g_LevelHasRooms) {
        Chase_Snap(cam, c);
    } else {
        u32 flags = cfg->statusFlags;
        u8 placed = 0;
        HalVec3 offset;
        if ((flags & 0x800000) != 0x800000 && c->startDelay > 0.0f) {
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
            offset = cam->offset;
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
    cam->lastPoint = f->pos;
    ObjBody target = c->body;
    if (!Cam_IsZero(&cam->targetOffset)) {
        hal_QuatRotateVector(&c->quat, &cam->targetOffset, &target.frame.pos);
        target.frame.pos = Cam_Add(&target.frame.pos, &c->body.frame.pos);
    }
    Camera_TurnTo(cam, &target.frame, 1.0f, &cam->quat);
    cam->lookDuration = 3.0f;
    cam->lookTimer = 0.0f;
}

// Moves the camera to `want`: straight if it can, else past walls, above the craft, and in the end it jumps.
static void Chase_Move(Camera* cam, const CraftVars* cfg, const CraftObj* c, ObjFrame* want, f32 dt)
{
    ObjFrame* f = &cam->body.frame;
    const HalVec3 wanted = want->pos;
    HalVec3 move = Cam_Delta(&want->pos, &f->pos);
    u8 notBehind = !g_LevelHasRooms && c->startDelay > 0.0f;
    if (Camera_CanMove(cam, &move))
        goto follow;
    // towards the craft's height, stopping short of what is in between
    {
        HalVec3 from = c->body.frame.pos;
        from.y = hal_Rounded((long double)from.y - ((long double)cfg->mountWeight[0] - 0.1f));
        move = Cam_Delta(&want->pos, &from);
        const double tiny = 9.999999747378752e-05;
        long double t = 1.0f;
        CollideHit hit;
        if (__builtin_isgreaterequal(__builtin_fabsl((long double)move.x), tiny)
            || __builtin_isgreaterequal(__builtin_fabsl((long double)move.y), tiny)
            || __builtin_isgreaterequal(__builtin_fabsl((long double)move.z), tiny)) {
            u16 room;
            room = c->inst->room;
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
    cam->blockedTimer = hal_Rounded((long double)dt + cam->blockedTimer);
    want->pos = wanted;
    if ((long double)cam->blockedTimer > 0.5L) {
        Chase_Snap(cam, c);
        Sound_SnapListener();
    } else {
        Camera_FollowSmooth(cam, want, Chase_Lead(cam), dt, notBehind);
    }
    return;
follow:
    Camera_FollowSmooth(cam, want, Chase_Lead(cam), dt, notBehind);
    cam->blockedTimer = 0.0f;
}

// Turns the camera to the craft, with the swing to the side and the look point pulled in outdoors.
static void Chase_Turn(Camera* cam, const CraftVars* cfg, const CraftObj* c, const HalVec3* side, f32 dt)
{
    ObjFrame* f = &cam->body.frame;
    HalVec3 offset = cam->targetOffset;
    ObjBody want = c->body;
    if (!g_LevelHasRooms && c->startDelay > 0.0f) {
        HalVec3 d = Cam_Delta(&c->body.frame.pos, &f->pos);
        hal_VecNormalize(&d);
        long double dot = (long double)d.z * c->body.frame.fwd.z + (long double)d.y * c->body.frame.fwd.y
                          + (long double)d.x * c->body.frame.fwd.x;
        if (__builtin_isgreaterequal(dot, 0.0L)) {
            long double t = (long double)dt + cam->lookTimer;
            f32 stored = hal_Rounded(t);
            cam->lookTimer = stored;
            if (!__builtin_isgreaterequal(t, (long double)cam->lookDuration)) {
                t /= cam->lookDuration;
                if (__builtin_isgreaterequal(t, 1.0L))
                    t = 1.0f;
                offset.z = hal_Rounded(t * offset.z);
            } else {
                cam->lookTimer = cam->lookDuration;
            }
        } else {
            offset.z = 0.0f;
            cam->lookTimer = 0.0f;
        }
    }
    hal_QuatRotateVector(&c->quat, &offset, &want.frame.pos);
    want.frame.pos = Cam_Add(&want.frame.pos, &c->body.frame.pos);

    u32 flags = cfg->statusFlags;
    if ((flags & 4) != 4
        && (((flags & 8) == 8 && !__builtin_isgreaterequal(c->floorNormal.y, 0.99f)) || cam->angle > 0.0f)) {
        // Quirk: the craft's flat heading takes fwd.y for its z.
        HalVec3 heading = { c->body.frame.fwd.x, 0.0f, c->body.frame.fwd.y };
        HalVec3 up = { c->floorNormal.x, 0.0f, c->floorNormal.z };
        hal_VecNormalize(&heading);
        hal_VecNormalize(&up);
        if (!__builtin_isgreaterequal(c->floorNormal.y, 0.99f)
            && __builtin_fabsl((long double)hal_VecDot(&heading, &up)) > 0.10000000149011612) {
            cam->angle = hal_Rounded((long double)dt * 15.0f + cam->angle);
            if ((long double)cam->angle > 15.0L)
                cam->angle = 15.0f;
        } else {
            cam->angle = hal_Rounded((long double)cam->angle - (long double)dt * 15.0f);
            if (!__builtin_isgreaterequal(cam->angle, 0.0f))
                cam->angle = 0.0f;
        }
        HalVec3 rel;
        rel.x = hal_Rounded(((long double)f->pos.x - want.frame.pos.x) * -1.0f);
        rel.y = hal_Rounded((long double)hal_Rounded((long double)f->pos.y - want.frame.pos.y) * -1.0f);
        rel.z = hal_Rounded((long double)hal_Rounded((long double)f->pos.z - want.frame.pos.z) * -1.0f);
        HalVec3 copy = rel;
        HalQuat swing;
        hal_QuatFromAxisAngle(&swing, side, cam->angle);
        hal_QuatRotateVector(&swing, &copy, &rel);
        want.frame.pos = Cam_Add(&rel, &want.frame.pos);
    }
    if (!g_LevelHasRooms && (cfg->statusFlags & 4) != 4) {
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
        if ((cfg->statusFlags & 8) == 8)
            Camera_LevelTo(cam, f, &want.frame, 0.99f, 0.0f, &cam->quat);
        else
            Camera_EaseTo(cam, &want.frame, !Ctrl_IsActionPressed(0, 0x10));
    } else {
        u32 limit = 0;
        if (g_OptionFlags & 8)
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
    const CraftVars* cfg = g_PlayerCraft[player];
    if (cfg == NULL)
        return;
    const CraftObj* c = cfg->obj;
    if (first) {
        Chase_Start(cam, cfg, c);
        return;
    }
    u8 changed = 0;
    if (Chase_Brake()) {
        long double v = (long double)cam->distance - CHASE_STEP;
        cam->distance = hal_Rounded(v);
        if (!__builtin_isgreaterequal(v, 5.5L))
            cam->distance = 5.5f;
        changed = 1;
    }
    if (Chase_Boost()) {
        long double v = (long double)cam->distance + CHASE_STEP;
        cam->distance = hal_Rounded(v);
        if (v > 9.0L)
            cam->distance = 9.0f;
    } else if (!changed) {
        // back to the middle
        if (!__builtin_isgreaterequal(cam->distance, 7.0f)) {
            long double v = (long double)cam->distance + CHASE_STEP;
            cam->distance = hal_Rounded(v);
            if (v > 7.0L)
                cam->distance = 7.0f;
        } else if (cam->distance > 7.0f) {
            long double v = (long double)cam->distance - CHASE_STEP;
            cam->distance = hal_Rounded(v);
            if (!__builtin_isgreaterequal(v, 7.0L))
                cam->distance = 7.0f;
        }
    }
    if (g_LevelHasRooms)
        cam->distance = 0.0f;
#ifdef RE_ENHANCEMENTS
    cam->distance *= Frame_Factor(cam->distanceScale, g_FrameSteps);
#else
    cam->distance = hal_Rounded((long double)cam->distanceScale * cam->distance);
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

    if (!(g_OptionFlags & 8)) {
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
