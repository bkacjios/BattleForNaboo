// The camera modes that watch an object from a place: death, landing, cutscene-like views (0x452B50-0x454CF0).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "craft/craft_vars.h"
#include "main/random.h"

#define g_Unk_543100        RE_GLOBAL(0x00543100, u32)
#define g_StaticActorTable  RE_GLOBAL(0x005499AC, const u8* P32)       // 0x1c per entry, u16 room at +14

// Sweeps a sphere through the rooms, but not against the object skipId.
RE_FUNC(0x004A94F0, u8, __fastcall, World_SweepRoomsSkip,
        (u32 room, u32 skipId, const HalVec3* from, const HalVec3* step, f32 radius, CamHit* hit, u32 mask));

static HalVec3 Cam_Times(const HalVec3* v, f32 k)
{
    HalVec3 r;
    r.x = hal_Rounded((long double)v->x * k);
    r.y = hal_Rounded((long double)v->y * k);
    r.z = hal_Rounded((long double)v->z * k);
    return r;
}

static void Cam_Negate(HalVec3* v)
{
    v->x = hal_Rounded((long double)v->x * -1.0f);
    v->y = hal_Rounded((long double)v->y * -1.0f);
    v->z = hal_Rounded((long double)v->z * -1.0f);
}

// Keeps the camera 10 above the ground (+y is down). Returns the new height when it moved it.
static u8 Cam_AboveGround(Camera* cam, long double* height)
{
    HalVec3* pos = &cam->body.frame.pos;
    if (__builtin_isgreaterequal((long double)Ground_Height(pos, 0xffff, NULL) - pos->y, 10.0L))
        return 0;
    long double h = (long double)Ground_Height(pos, 0xffff, NULL) - 10.0f;
    pos->y = hal_Rounded(h);
    *height = h;
    return 1;
}

// The target's frame. A static actor has no room of its own here.
static u8 Cam_TargetFrame(const Camera* cam, ObjFrame* frame, u16* room)
{
    if (cam->target == 0xffff)
        return 0;
    if (cam->target & 0x80000000) {
        StaticActor_GetPos(cam->target, frame);
        if (room != NULL)
            memcpy(room, g_StaticActorTable + (cam->target & 0xffff) * 0x1c + 0x14, 2);
        return 1;
    }
    const GameObj* obj = Obj_Get(cam->target);
    if (obj == NULL)
        return 0;
    if (room != NULL && obj->inst != NULL)
        memcpy(room, (const u8*)obj->inst + 0xe, 2);
    *frame = *obj->frame;
    return 1;
}

// The first frame indoors: a place around the object with a free way of more than 5.
static void Orbit_StartIndoors(Camera* cam, const ObjFrame* target, u16 room)
{
    cam->unk_134 = 0.0f;
    HalVec3 dir = cam->unk_dc;
    HalMatrix m;
    Frame_ToMatrix(&m, target, 1.0f);
    m.t = (HalVec3){ 0.0f, 0.0f, 0.0f };
    HalVec3 a;
    hal_MtxTransformPoint(&m, &dir, &a);
    // The original's hit record is uninitialized stack: it is read when every sweep misses.
    CamHit hit;
    memset(&hit, 0, sizeof hit);
    u32 i;
    for (i = 0; i < 4; i++) {
        s32 angle = (s16)Random_Next() % 365;
        HalQuat q;
        hal_QuatFromAxisIndex(&q, 1, (f32)angle);
        HalVec3 t;
        hal_QuatRotateVector(&q, &a, &t);
        a = t;
        hal_QuatRotateVector(&q, &dir, &t);
        dir = t;
        if (World_SweepRoomsSkip(room, 0xffff, &target->pos, &a, cam->radius, &hit, 0x7f)) {
            a = Cam_Times(&a, hit.t);
            dir = Cam_Times(&dir, hit.t);
            if (Cam_Fsqrt((long double)a.z * a.z + (long double)a.y * a.y + (long double)a.x * a.x) > 5.0f)
                break;
        }
    }
    if (i == 4) {
        // none: ahead of the object and above it
        dir.x = hal_Rounded((long double)target->fwd.x * 10.0f);
        dir.z = hal_Rounded((long double)target->fwd.z * 10.0f);
        dir.y = -10.0f;
        a = dir;
        if (World_SweepRoomsSkip(room, 0xffff, &target->pos, &a, cam->radius, &hit, 0x7f)) {
            if (!__builtin_islessgreater(hit.t, 0.0f)) {
                dir = target->fwd;
                a = target->fwd;
            } else {
                a = Cam_Times(&a, hit.t);
                dir = Cam_Times(&dir, hit.t);
            }
        }
    }
    cam->unk_dc = dir;
    cam->body.frame.pos = target->pos;
    memcpy(&cam->room, (const u8*)&hit + 0x2c, 2);
    cam->body.frame.pos = Cam_Add(&a, &cam->body.frame.pos);
    cam->body.frame.fwd = a;
    Cam_Negate(&cam->body.frame.fwd);
    hal_VecNormalize(&cam->body.frame.fwd);
    cam->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
}

// The first frame outdoors: at the offset from the object.
static void Orbit_StartOutdoors(Camera* cam, const ObjFrame* target)
{
    f32* P32 offset[3] = { &cam->unk_dc.y, &cam->unk_dc.x, &cam->unk_dc.z };
    for (int i = 0; i < 3; i++) {
        if (!__builtin_isgreaterequal(__builtin_fabsl((long double)*offset[i]), (long double)0.001f))
            *offset[i] = *offset[i] > 0.0f ? 1.0f : -1.0f;
    }
    cam->body.frame.pos = Cam_Add(&target->pos, &cam->unk_dc);
    cam->body.frame.fwd = cam->unk_dc;
    Cam_Negate(&cam->body.frame.fwd);
    hal_VecNormalize(&cam->body.frame.fwd);
    long double h;
    if (Cam_AboveGround(cam, &h))
        cam->unk_dc.y = hal_Rounded(h - target->pos.y);
    cam->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
}

// Looks at the object from a fixed offset, circling it at unk_134 degrees a second (mode 11).
void __fastcall Camera_UpdateOrbit(Camera* cam, u8 first, f32 dt)
{
    ObjBody target;
    u16 room = 0xffff;
    if (!Cam_TargetFrame(cam, &target.frame, &room))
        return;
    HalVec3* pos = &cam->body.frame.pos;
    HalVec3* fwd = &cam->body.frame.fwd;
    if (first) {
        if (g_LevelHasRooms)
            Orbit_StartIndoors(cam, &target.frame, room);
        else
            Orbit_StartOutdoors(cam, &target.frame);
    } else if (cam->unk_134 > 0.0f) {
        HalVec3 old = *pos;
        cam->unk_12c = hal_Rounded((long double)dt * cam->unk_134 + cam->unk_12c);
        HalQuat q;
        hal_QuatFromAxisIndex(&q, 1, cam->unk_12c);
        hal_QuatRotateVector(&q, &cam->unk_dc, pos);
        *fwd = *pos;
        Cam_Negate(fwd);
        hal_VecNormalize(fwd);
        *pos = Cam_Add(&target.frame.pos, pos);
        cam->body.vel = Cam_Delta(pos, &old);
    }
    HalVec3 up = { 0.0f, 1.0f, 0.0f };
    if (__builtin_fabsl((long double)fwd->y) > (long double)0.98f)
        up = (HalVec3){ 0.0f, 0.0f, 1.0f };
    HalVec3 side;
    hal_VecCross(&side, &up, fwd);
    hal_VecNormalize(&side);
    hal_VecCross(&cam->body.frame.up, fwd, &side);
    hal_VecNormalize(&cam->body.frame.up);
    Frame_OrthonormalizeSnap(&cam->body.frame);
    // a player's craft is only looked along, anything else turned to
    if (cam->target == 0xffff || (cam->target != g_PlayerObjIds[0] && cam->target != g_PlayerObjIds[1])) {
        Camera_TurnTo(cam, &target.frame, 0.99f, &cam->quat);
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
    Camera_LiftCorners(0, cam);
}
RE_HOOK(0x00452B50, Camera_UpdateOrbit);

// Watches the object from where it was when the view started (mode 12).
void __fastcall Camera_UpdateWatch(Camera* cam, u8 first, f32 dt)
{
    (void)dt;
    ObjBody target;
    if (cam->target != 0xffff && (cam->target & 0x80000000)) {
        StaticActor_GetPos(cam->target, &target.frame);
        target.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
    } else {
        if (cam->target == 0xffff)
            return;
        const GameObj* obj = Obj_Get(cam->target);
        if (obj == NULL)
            return;
        target = *(const ObjBody*)obj->frame;
    }
    HalVec3* pos = &cam->body.frame.pos;
    if (first) {
        // beside the way it is going
        long double dot = (long double)target.frame.fwd.y * target.vel.y + (long double)target.vel.z * target.frame.fwd.z
                          + (long double)target.vel.x * target.frame.fwd.x;
        const double tiny = 9.999999747378752e-05;
        HalVec3 d;
        f32 dz;
        if (!__builtin_isgreaterequal(dot, 0.0L)
            && (__builtin_isgreaterequal(__builtin_fabsl((long double)target.vel.x), tiny)
                || __builtin_isgreaterequal(__builtin_fabsl((long double)target.vel.y), tiny)
                || __builtin_isgreaterequal(__builtin_fabsl((long double)target.vel.z), tiny))) {
            d = target.vel;
            hal_VecNormalize(&d);
            dz = d.z;
            d.y = -10.0f;
        } else {
            d.x = target.frame.fwd.x;
            dz = target.frame.fwd.z;
            d.y = 0.0f;
        }
        long double speed = Cam_Fsqrt((long double)target.vel.z * target.vel.z + (long double)target.vel.y * target.vel.y
                                      + (long double)target.vel.x * target.vel.x);
        long double s = speed + speed;
        f32 stored = hal_Rounded(s);
        long double k = 20.0f;
        if (s > 20.0L)
            k = stored > 200.0f ? 200.0f : (long double)stored;
        if (!__builtin_isgreaterequal((long double)dz * target.vel.z + (long double)d.x * target.vel.x
                                      + (long double)target.vel.y * d.y, 0.0L))
            k = 20.0f;
        d.x = hal_Rounded((long double)d.x * k);
        d.y = hal_Rounded(k * d.y);
        d.z = hal_Rounded((long double)dz * k);
        *pos = d;
        pos->x = hal_Rounded((long double)target.frame.pos.x + pos->x);
        pos->y = hal_Rounded((long double)pos->y - 2.0f + target.frame.pos.y);
        pos->z = hal_Rounded((long double)target.frame.pos.z + pos->z);
    }
    long double h;
    Cam_AboveGround(cam, &h);
    Camera_TurnTo(cam, &target.frame, 0.99f, &cam->quat);
    Camera_LiftCorners(0, cam);
}
RE_HOOK(0x00453630, Camera_UpdateWatch);

// Mode 8 while the level's script runs the game: the camera stays.
void __fastcall Camera_UpdateStill(Camera* cam, u8 first, f32 dt)
{
    (void)cam;
    (void)first;
    (void)dt;
}
RE_HOOK(0x00453F80, Camera_UpdateStill);

// The point `k` ahead of the frame the craft keeps at +348.
static void Flyby_Ahead(const CamCraft* c, HalVec3* out)
{
    f32 k = g_StartLevel == 0xd ? 40.0f : 70.0f;
    out->x = hal_Rounded((long double)c->unk_348.fwd.x * k + out->x);
    out->y = hal_Rounded((long double)c->unk_348.fwd.y * k + out->y);
    out->z = hal_Rounded((long double)c->unk_348.fwd.z * k + out->z);
}

// Ends the craft's special view: flags, the view and the craft's timer.
static void Flyby_End(CraftVars* cfg, CamCraft* c)
{
    Camera_EndFlyby(0);
    cfg->unk_120 &= 0xfd7fffff;
    g_Unk_543100 = 0;
    c->unk_3a4 = 0.0f;
}

// The views of the player's craft from outside, when it takes off, lands or is lost (mode 8).
// Quirk: always the first player.
void __fastcall Camera_UpdateFlyby(Camera* cam, u8 first, f32 dt)
{
    CraftVars* cfg = (CraftVars*)g_GameConfig[0];
    if (cam->target == 0xffff || cfg == NULL)
        return;
    CamCraft* c = (CamCraft*)(uintptr_t)(u32)cfg->unk_6c;
    const GameObj* obj = Obj_Get(cam->target);
    if (obj == NULL)
        return;
    ObjBody target = *(const ObjBody*)obj->frame;
    HalVec3* pos = &cam->body.frame.pos;
    if (first) {
        if (!Cam_IsZero(&cam->unk_dc)) {
            HalMatrix m;
            Frame_ToMatrix(&m, &cam->body.frame, 1.0f);
            m.t = (HalVec3){ 0.0f, 0.0f, 0.0f };
            HalVec3 a;
            hal_MtxTransformPoint(&m, &cam->unk_dc, &a);
            cam->unk_dc = a;
            *pos = Cam_Add(&a, pos);
            long double h;
            if (Cam_AboveGround(cam, &h))
                cam->unk_dc.y = hal_Rounded(h - target.frame.pos.y);
            cam->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        }
    } else if (cam->unk_134 > 0.0f && (cfg->unk_120 & 0x2000000) != 0x2000000 && (cfg->unk_120 & 0x800000) == 0x800000) {
        // circles the craft, unless a blend is going
        if (!(g_Cameras[1].flags & 1)) {
            long double angle = (long double)dt * cam->unk_134 + cam->unk_12c;
            cam->unk_12c = hal_Rounded(angle);
            if (__builtin_fabsl(angle) > 180.0L)
                cam->unk_12c = 180.0f;
        }
        HalVec3 old = *pos;
        if (__builtin_islessgreater(cam->unk_12c, 0.0f)) {
            HalQuat q;
            hal_QuatFromAxisIndex(&q, 1, cam->unk_12c);
            hal_QuatRotateVector(&q, &cam->unk_dc, pos);
            *pos = Cam_Add(pos, &cam->unk_f4);
        }
        cam->body.vel = Cam_Delta(pos, &old);
    }
    if (!(g_LoopFlags & 0x1000)) {
        if ((cfg->unk_120 & 0x2000000) == 0x2000000) {
            HalVec3 d = Cam_Delta(&target.frame.pos, pos);
            HalVec3 side;
            hal_VecCross(&side, &c->unk_348.up, &c->unk_348.fwd);
            hal_VecNormalize(&side);
            ObjBody want = *(const ObjBody*)&c->unk_348;
            want.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
            f32 k = g_StartLevel == 0xd ? 40.0f : 70.0f;
            long double x = (long double)c->unk_348.fwd.x * k + want.frame.pos.x;
            want.frame.pos.y = hal_Rounded((long double)c->unk_348.fwd.y * k + want.frame.pos.y);
            want.frame.pos.z = hal_Rounded((long double)c->unk_348.fwd.z * k + want.frame.pos.z);
            x += (long double)side.x * 20.0f;
            want.frame.pos.y = hal_Rounded((long double)side.y * 20.0f + want.frame.pos.y);
            want.frame.pos.z = hal_Rounded((long double)side.z * 20.0f + want.frame.pos.z);
            want.frame.pos.x = hal_Rounded(x - (long double)c->unk_348.up.x * 20.0f);
            want.frame.pos.y = hal_Rounded((long double)want.frame.pos.y - (long double)c->unk_348.up.y * 20.0f);
            want.frame.pos.z = hal_Rounded((long double)want.frame.pos.z - (long double)c->unk_348.up.z * 20.0f);
            // arrived, moving forwards
            long double rx = (long double)pos->x - want.frame.pos.x;
            long double ry = (long double)pos->y - want.frame.pos.y;
            long double rz = (long double)pos->z - want.frame.pos.z;
            if (!__builtin_isgreaterequal(rx * rx + ry * ry + rz * rz, 2.0L)
                && (long double)d.z * c->unk_348.fwd.z + (long double)d.y * c->unk_348.fwd.y
                       + (long double)d.x * c->unk_348.fwd.x > 0.0L)
                Flyby_End(cfg, c);
            Camera_FollowSmooth(cam, &want.frame, 0.0f, dt, 0);
        } else if ((cfg->unk_120 & 0x800000) != 0x800000 && !(g_Cameras[1].flags & 1)) {
            Flyby_End(cfg, c);
        }
    }
    if ((cfg->unk_120 & 0x2000000) != 0x2000000) {
        target.frame.up = (HalVec3){ 0.0f, 1.0f, 0.0f };
        target.frame.pos = cam->unk_f4;
    }
    if ((cfg->unk_120 & 0x800000) != 0x800000 || (cfg->unk_120 & 0x2000000) == 0x2000000) {
        target.frame.pos = c->unk_348.pos;
        Flyby_Ahead(c, &target.frame.pos);
    }
    Camera_TurnTo(cam, &target.frame, 0.99f, &cam->quat);
}
RE_HOOK(0x00453FA0, Camera_UpdateFlyby);

// Looks at the object from behind, at a fixed distance (mode 9).
void __fastcall Camera_UpdateBehind(Camera* cam, u8 first, f32 dt)
{
    (void)first;
    (void)dt;
    if (g_Unk_548F48)
        return;
    ObjFrame target;
    if (!Cam_TargetFrame(cam, &target, NULL))
        return;
    target.pos = Cam_Add(&target.pos, &cam->unk_e8);
    Camera_TurnTo(cam, &target, 1.0f, &cam->quat);
    f32 k = g_LevelHasRooms ? -4.0f : -40.0f;
    HalVec3* pos = &cam->body.frame.pos;
    const HalVec3* fwd = &cam->body.frame.fwd;
    pos->x = hal_Rounded((long double)k * fwd->x + pos->x);
    pos->y = hal_Rounded((long double)k * fwd->y + pos->y);
    pos->z = hal_Rounded((long double)k * fwd->z + pos->z);
}
RE_HOOK(0x00454B50, Camera_UpdateBehind);
