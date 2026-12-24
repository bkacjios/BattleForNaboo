// The per-frame camera update, the view the renderer gets and the following moves the modes use (0x44C450-0x44DCF0).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "main/frame_step.h"

RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
#define g_GroundShift        RE_GLOBAL(0x00549E50, HalVec3)
#define g_GroundShifts        RE_GLOBAL(0x00549E7C, u8)
#define g_GroundShiftTo         RE_GLOBAL(0x00549E88, HalVec3)


// Once a frame: the first player's camera, the one blended from, and the saved result with its planes.
void __stdcall Camera_Update(f32 dt)
{
    Camera* cur = &g_Cameras[0];
    Camera* old = &g_Cameras[1];
    Camera* saved = &g_CamSaved[0];
    u8 started = 0;
    if (g_FreeCamera) {
        if (cur->mode != CAMMODE_FREE) {
            Camera_Init(cur, CAMMODE_FREE, (ObjId)g_PlayerObjIds[0]);
            memcpy(cur, saved, offsetof(Camera, flags));
            old->flags &= ~(u32)CAMF_ENABLED;
            ((CameraUpdateFn)cur->update)(cur, 1, 0.0f);
        }
    } else if (cur->mode == CAMMODE_FREE) {
        if (g_LoopFlags & 0x2000)
            Camera_StartFlyby(0, Cam_Config(0)->obj->id, (const ObjBody*)RE_ADDR(0x00532E40));
        else
            Camera_Init(cur, CAMMODE_CHASE, (ObjId)g_PlayerObjIds[0]);
        memcpy(cur, saved, offsetof(Camera, flags));
        old->flags &= ~(u32)CAMF_ENABLED;
        ((CameraUpdateFn)cur->update)(cur, 1, 0.0f);
        started = 1;
    }
    ((CameraUpdateFn)cur->update)(cur, 0, dt);
    HalVec3 prev = saved->body.frame.pos;
    if (old->flags & CAMF_ENABLED) {
        if (old->update != NULL) {
            ((CameraUpdateFn)old->update)(old, 0, dt);
        } else {
            const GameObj* obj = Obj_Get(old->target);
            if (obj != NULL) {
                old->body.frame.pos = obj->frame->pos;
                old->body.frame.pos.x = hal_Rounded((long double)old->offset.x + old->body.frame.pos.x);
                old->body.frame.pos.y = hal_Rounded((long double)old->offset.y + old->body.frame.pos.y);
                old->body.frame.pos.z = hal_Rounded((long double)old->offset.z + old->body.frame.pos.z);
            }
        }
        Camera_UpdateBlend(0, 0, dt);
    } else {
        *saved = *cur;
    }
    if (g_HasGround) {
        HalVec3 v = saved->body.frame.pos;
        f32 limit = 20.0f;
        long double dz = (long double)prev.z;
        if (g_StartLevel == 0x14) {
            limit = 40.0f;
            if (g_GroundShifts) {
                HalVec3 q = g_GroundShift;
                if (__builtin_fabsl((long double)q.x) < 0.10000000149011612 && __builtin_fabsl((long double)q.y) < 0.10000000149011612
                    && __builtin_fabsl((long double)q.z) < 0.10000000149011612)
                    q = g_GroundShiftTo;
                v.x = hal_Rounded((long double)v.x - q.x);
                v.y = hal_Rounded((long double)v.y - q.y);
                v.z = hal_Rounded((long double)v.z - q.z);
                prev.x = hal_Rounded((long double)prev.x - q.x);
                dz = (long double)prev.z - q.z;
            }
        }
        dz -= v.z;
        long double dx = (long double)prev.x - v.x;
        if (Cam_Fsqrt(dx * dx + dz * dz) > (long double)limit)
            Ground_SetStart(&v);
    }
    Camera_UpdatePlanes(saved, 0, 0);
    if (started && g_HasGround)
        Ground_SetStart(&saved->eye);
}
RE_HOOK(0x0044C450, Camera_Update);

// The player's camera as shown, or NULL.
Camera* __fastcall Camera_Get(u32 player)
{
    Camera* c = &g_CamSaved[player];
    return (c->flags & CAMF_ENABLED) ? c : NULL;
}
RE_HOOK(0x0044C840, Camera_Get);

static void Cam_SetNear(u32 bits)
{
    memcpy(&g_CamViews[0].view.zNear, &bits, 4);
}

// The near plane of the outdoor views: farther with the camera close to its object or the ground.
static void Cam_SetGroundNear(f32 dist, f32 height)
{
    g_CamViews[0].view.zFar = 93.75f;
    g_CamViews[0].view.zNear = hal_Rounded((long double)g_Gravity * 0.00390625f);
    if (!__builtin_isgreaterequal(dist, 19.0f) || !__builtin_isgreaterequal(height, 10.0f))
        Cam_SetNear(0x3D700000);
    if (!__builtin_isgreaterequal(dist, 12.0f))
        Cam_SetNear(0x3D109091);
}

// Height of the ground below the camera's position, seen from it.
static f32 Cam_GroundBelow(const HalVec3* pos)
{
    if (!g_HasGround)
        return 100.0f;
    HalVec3 down = { 0.0f, 10.0f, 0.0f };
    CollideHit hit;
    if (Ground_HitSegment(pos, &down, &hit, 0xff))
        return hal_Rounded((long double)hit.pos.y - pos->y);
    return hal_Rounded(Terrain_Height(NULL, pos->x, pos->z) - pos->y);
}

static long double Cam_Distance(const HalVec3* a, const HalVec3* b)
{
    long double z = (long double)a->z - b->z;
    long double y = (long double)a->y - b->y;
    long double x = (long double)a->x - b->x;
    return Cam_Fsqrt(x * x + y * y + z * z);
}

// The renderer's view from the player's camera. Returns 0 when b is set.
// Quirk: the first view is written and returned for either player.
HalView* __fastcall Camera_SetupView(u32 player, u32 b, u32 centerX, u32 centerY, u32 w, u32 h)
{
    if (b != 0)
        return NULL;
    Camera* cam = &g_CamSaved[player];
    HalView* view = &g_CamViews[0].view;
    HalMatrix m;
    u8 ground = (g_LoopFlags & 0x1000) != 0;
    if (!ground && !g_InCutscene) {
        if (!g_LevelHasRooms) {
            f32 dist = 20.0f;
            if (cam->target != 0xffff) {
                const ObjFrame* frame = Obj_GetFrame(cam->target);
                if (frame != NULL) {
                    dist = hal_Rounded(Cam_Distance(&cam->body.frame.pos, &frame->pos));
                    GameObj* obj = Obj_Get(cam->target);
                    if (obj != NULL && obj->inst != NULL) {
                        const f32* sphere = Model_GetBoundingSphere((ModelInst*)obj->inst);
                        long double d = dist - Cam_Fsqrt(sphere[3]);
                        dist = hal_Rounded(d);
                        if (!__builtin_isgreaterequal(d, 0.0L))
                            dist = 0.0f;
                    }
                }
            }
            f32 height = Cam_GroundBelow(&cam->body.frame.pos);
            Frame_ToMatrix(&m, &cam->body.frame, hal_Rounded((long double)g_Gravity * 4.0f));
            Cam_SetGroundNear(dist, height);
        } else {
            Frame_ToMatrix(&m, &cam->body.frame, g_Gravity);
            view->zNear = 0.02f;
            view->zFar = 93.75f;
        }
    } else if (!(ground && !g_InCutscene) && cam->target != 0xffff) {
        HalVec3 p;
        if (cam->target & 0x80000000) {
            ObjFrame actor;
            StaticActor_GetPos(cam->target, &actor);
            p = actor.pos;
        } else {
            p = Obj_Get(cam->target)->frame->pos;
        }
        p.x = hal_Rounded((long double)p.x + cam->targetOffset.x);
        p.y = hal_Rounded((long double)p.y + cam->targetOffset.y);
        p.z = hal_Rounded((long double)p.z + cam->targetOffset.z);
        f32 dist = hal_Rounded(Cam_Distance(&cam->body.frame.pos, &p));
        f32 height = Cam_GroundBelow(&cam->body.frame.pos);
        Frame_ToMatrix(&m, &cam->body.frame, hal_Rounded((long double)g_Gravity * 4.0f));
        Cam_SetGroundNear(dist, height);
        if (g_StartLevel == 0x10)
            view->zNear = 0.375f;
    } else {
        Frame_ToMatrix(&m, &cam->body.frame, g_Gravity);
        view->zNear = 0.04f;
        view->zFar = 93.75f;
    }
    view->width = (s16)w;
    view->centerX = (s16)centerX;
    view->centerY = (s16)centerY;
    memset(view, 0, offsetof(HalView, width));      // nothing to draw yet
    view->height = (s16)h;
    if (g_StartLevel == 0x14) {
        s32 height = (s16)g_AppDescriptor.video.height;
        view->fovDeg = hal_Rounded((long double)height * cam->fov / (s32)(height + g_AppDescriptor.hal.borderTop * 2));
    } else {
        view->fovDeg = cam->fov;
    }
    hal_MtxInverse(&view->view, &m);
    return view;
}
RE_HOOK(0x0044C870, Camera_SetupView);

// Changes the camera's speed towards target by at most maxSpeed * dt, and sets the change.
static void Cam_Accelerate(Camera* cam, long double v, f32 dt)
{
    f32 step = hal_Rounded(__builtin_fabsl(v - cam->speed) * dt);
    long double m = (long double)dt * cam->maxSpeed;
    if (!(m <= (long double)step))
        m = step;
#ifdef RE_ENHANCEMENTS
    if (!__builtin_isgreaterequal(m, (long double)0.01f * g_FrameSteps))
#else
    if (!__builtin_isgreaterequal(m, (long double)0.01f))
#endif
        m = 0.0f;
    if (!(v > (long double)cam->speed))
        m = -m;
    long double t = m + cam->speed;
    f32 speed = hal_Rounded(t);
    cam->speed = speed;
    cam->speedChange = hal_Rounded(m);
    if (!((long double)speed <= v))
        cam->speed = hal_Rounded(v);
    else if (!(speed >= 0.0f))
        cam->speed = 0.0f;
}

// The speed the camera wants with err still to go.
static long double Cam_WantedSpeed(const Camera* cam, long double k)
{
    if (!__builtin_isgreaterequal(k, 0.0L))
        k = 0.0f;
    else if (!(k <= 1.0L))
        k = 1.0f;
    long double v = k * cam->maxSpeed;
    if (!(v <= (long double)cam->maxSpeed))
        v = cam->maxSpeed;
    return v;
}

// d becomes the unit vector along it times speed.
static void Cam_Rescale(HalVec3* d, f32 speed)
{
    long double inv = 1.0f / Cam_Fsqrt((long double)d->z * d->z + (long double)d->y * d->y
                                       + (long double)d->x * d->x);
    d->x = hal_Rounded(inv * d->x);
    d->y = hal_Rounded(inv * d->y);
    long double z = inv * d->z;
    d->x = hal_Rounded((long double)speed * d->x);
    d->y = hal_Rounded((long double)d->y * speed);
    d->z = hal_Rounded(z * speed);
}

static HalVec3 Cam_Scaled(const HalVec3* v, f32 k)
{
    HalVec3 r;
    r.x = hal_Rounded((long double)v->x * k);
    r.y = hal_Rounded((long double)v->y * k);
    r.z = hal_Rounded((long double)v->z * k);
    return r;
}

static u8 Cam_Behind(const HalVec3* d, const HalVec3* fwd)
{
    long double dot = (long double)d->z * fwd->z + (long double)d->y * fwd->y + (long double)d->x * fwd->x;
    return !__builtin_isgreaterequal(dot, 0.0L);
}

// Moves towards the point `wanted` away from the object. Returns the move's result, 1 if there was none.
u8 __fastcall Camera_Follow(Camera* cam, const ObjFrame* frame, f32 wanted, f32 dt, u32 notBehind)
{
    cam->lastDt = dt;
    HalVec3 d = Cam_Delta(&frame->pos, &cam->body.frame.pos);
    if ((u8)notBehind && Cam_Behind(&d, &frame->fwd))
        return 1;
    long double err = hal_VecLength(&d) - wanted;
    u8 r = 1;
    if (__builtin_fabsl(err) <= 0.009999999776482582 || __builtin_isunordered(err, 0.0L))
        return r;
    Cam_Accelerate(cam, Cam_WantedSpeed(cam, __builtin_fabsl(err) * 0.03333333333333333), dt);
    if (!(d.x == 0.0f && d.y == 0.0f && d.z == 0.0f) && __builtin_isgreaterequal(err, (long double)dt * cam->speed)) {
        Cam_Rescale(&d, cam->speed);
        HalVec3 move = Cam_Scaled(&d, dt);
        r = Camera_Move(cam, &move, 1);
    }
    cam->body.vel = d;
    return r;
}
RE_HOOK(0x0044CE10, Camera_Follow);

// The point to look at: the object's position, moved `lead` towards the camera.
static HalVec3 Cam_Look(const Camera* cam, const ObjFrame* frame, f32 lead)
{
    HalVec3 at = frame->pos;
    if (lead != 0.0f) {
        HalVec3 d = Cam_Delta(&cam->body.frame.pos, &frame->pos);
        hal_VecNormalize(&d);
        long double x = (long double)d.x * lead;
        f32 y = hal_Rounded((long double)d.y * lead);
        f32 z = hal_Rounded((long double)d.z * lead);
        at.x = hal_Rounded(at.x + x);
        at.y = hal_Rounded((long double)at.y + y);
        at.z = hal_Rounded((long double)at.z + z);
    }
    return at;
}

// Follows the point of view as it moves: the speed comes from how fast the point moves along the line to it.
u8 __fastcall Camera_FollowRate(Camera* cam, const ObjFrame* frame, f32 lead, f32 dt, u32 notBehind)
{
    HalVec3 at = Cam_Look(cam, frame, lead);
    HalVec3 d = Cam_Delta(&at, &cam->body.frame.pos);
    if ((u8)notBehind && Cam_Behind(&d, &frame->fwd))
        return 1;
    HalVec3* last = &cam->lastPoint;
    f32 len = hal_Rounded(hal_VecLength(&d));
    u8 r = 1;
    if (!(__builtin_fabsl((long double)len) <= 0.009999999776482582 || __builtin_isunordered(len, 0.0f))) {
        long double mx = -1.0f * (long double)d.x;
        long double my = -1.0f * (long double)d.y;
        long double mz = -1.0f * (long double)d.z;
        long double ex = (long double)last->x - at.x;
        f32 ey = hal_Rounded((long double)last->y - at.y);
        f32 ez = hal_Rounded((long double)last->z - at.z);
        long double dot = (long double)ez * dt * mz + (long double)ey * dt * my;
        dot += ex * dt * mx;
        long double v = dot / len * 0.7f - -(long double)len * 3.0f;
        if (!(v <= (long double)cam->maxSpeed)) {
            v = cam->maxSpeed;
        } else {
            f32 low = -cam->maxSpeed;
            if (!__builtin_isgreaterequal(v, (long double)low))
                v = low;
        }
        cam->speed = hal_Rounded(v);
        if (!(v <= (long double)cam->maxSpeed))
            cam->speed = cam->maxSpeed;
        else if (!__builtin_isgreaterequal(v, 0.0L))
            cam->speed = 0.0f;
        if (!(d.x == 0.0f && d.y == 0.0f && d.z == 0.0f) && cam->speed != 0.0f) {
            Cam_Rescale(&d, cam->speed);
            HalVec3 move = Cam_Scaled(&d, dt);
            r = Camera_Move(cam, &move, 1);
        }
        cam->body.vel = d;
    }
    *last = at;
    return r;
}
RE_HOOK(0x0044D180, Camera_FollowRate);

// As Camera_Follow towards the led point, catching up first when the step is longer than the last one.
u8 __fastcall Camera_FollowSmooth(Camera* cam, const ObjFrame* frame, f32 lead, f32 dt, u32 notBehind)
{
    if (!__builtin_isgreaterequal(cam->lastDt, 0.0001f))
        cam->lastDt = 0.0f;
    if (!g_LevelHasRooms && dt > cam->lastDt && cam->lastDt != 0.0f) {
        HalVec3 at = frame->pos;
        long double x = at.x;
        if (lead != 0.0f) {
            HalVec3 d = Cam_Delta(&cam->body.frame.pos, &frame->pos);
            hal_VecNormalize(&d);
            long double lx = (long double)d.x * lead;
            f32 y = hal_Rounded((long double)d.y * lead);
            f32 z = hal_Rounded((long double)d.z * lead);
            x = lx + at.x;
            at.y = hal_Rounded((long double)at.y + y);
            at.z = hal_Rounded((long double)at.z + z);
        }
        x -= cam->body.frame.pos.x;
        f32 y = hal_Rounded((long double)at.y - cam->body.frame.pos.y);
        f32 z = hal_Rounded((long double)at.z - cam->body.frame.pos.z);
        const double tiny = 9.999999747378752e-05;
        if (!(!__builtin_isgreaterequal(__builtin_fabsl(x), tiny) && !__builtin_isgreaterequal(__builtin_fabsl((long double)y), tiny)
              && !__builtin_isgreaterequal(__builtin_fabsl((long double)z), tiny))) {
            long double inv = 1.0f / Cam_Fsqrt((long double)z * z + (long double)y * y + x * x);
            f32 invf = hal_Rounded(inv);
            long double xn = x * inv;
            f32 yn = hal_Rounded((long double)y * invf);
            f32 zn = hal_Rounded((long double)z * invf);
            f32 s = hal_Rounded(((long double)dt - cam->lastDt) * cam->speed);
            HalVec3 move;
            move.x = hal_Rounded(xn * s);
            move.y = hal_Rounded((long double)yn * s);
            move.z = hal_Rounded((long double)zn * s);
            Camera_Move(cam, &move, 1);
        }
        dt = hal_Rounded(((long double)dt - cam->lastDt) * dt * 0.5f + cam->lastDt);
    }
    cam->lastDt = dt;
    HalVec3 at = Cam_Look(cam, frame, lead);
    HalVec3 d = Cam_Delta(&at, &cam->body.frame.pos);
    if ((u8)notBehind && Cam_Behind(&d, &frame->fwd))
        return 1;
    f32 len = hal_Rounded(hal_VecLength(&d));
    u8 r = 1;
    if (!(__builtin_fabsl((long double)len) <= 0.009999999776482582 || __builtin_isunordered(len, 0.0f))) {
        Cam_Accelerate(cam, Cam_WantedSpeed(cam, (long double)len * 0.033333335f), dt);
        if ((long double)dt * cam->speed > (long double)len && __builtin_islessgreater(dt, 0.0f))
            cam->speed = hal_Rounded((long double)len / dt);
        Cam_Rescale(&d, cam->speed);
        HalVec3 move = Cam_Scaled(&d, dt);
        r = Camera_Move(cam, &move, 1);
        cam->body.vel = d;
    }
    cam->lastPoint = at;
    return r;
}
RE_HOOK(0x0044D630, Camera_FollowSmooth);
