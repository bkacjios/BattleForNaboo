// How the modes turn the camera: aiming, aligning with and easing towards an object's frame, and Euler angles
// (0x44DCF0-0x44F490).
#include "camera/camera_local.h"
#include "camera/camera_update.h"
#include "main/frame_step.h"

#define CAM_DEG 57.29578f

// Matrix columns as a frame's vectors.
static inline HalVec3 Mtx_Fwd(const HalMatrix* m)
{
    HalVec3 v = { m->m[2], m->m[5], m->m[8] };
    return v;
}
static inline HalVec3 Mtx_Up(const HalMatrix* m)
{
    HalVec3 v = { m->m[1], m->m[4], m->m[7] };
    return v;
}

static void Cam_SetFromMtx(ObjFrame* f, const HalMatrix* m)
{
    f->fwd = Mtx_Fwd(m);
    hal_VecNormalize(&f->fwd);
    f->up = Mtx_Up(m);
    hal_VecNormalize(&f->up);
}

// Math_Acos of a sum kept on the x87 stack, in degrees.
static inline long double Cam_AcosDeg(long double dot)
{
    return (long double)Math_Acos(hal_Rounded(dot)) * CAM_DEG;
}

// Turns the camera to look at a point, rolled by `roll` degrees.
void __fastcall Camera_AimAt(Camera* cam, const HalVec3* at, f32 roll)
{
    ObjFrame* f = &cam->body.frame;
    HalVec3 d = Cam_Delta(at, &f->pos);
    hal_VecNormalize(&d);
    f32 pitch = hal_Rounded(-((long double)Math_Asin(d.y) * CAM_DEG));
    f32 yaw = hal_Rounded((long double)Math_Atan2(d.x, d.z) * CAM_DEG);
    HalMatrix m;
    hal_MtxSetRotZ(&m, roll);
    hal_MtxRotateX(&m, pitch);
    hal_MtxRotateY(&m, yaw);
    Cam_SetFromMtx(f, &m);
    if (__builtin_fabsl((long double)hal_VecDot(&f->fwd, &f->up)) > 9.999999747378752e-06) {
        HalVec3 side;
        hal_VecCross(&side, &f->up, &f->fwd);
        hal_VecNormalize(&side);
        hal_VecCross(&f->up, &f->fwd, &side);
    }
}
RE_HOOK(0x0044DCF0, Camera_AimAt);

// Turns the camera to look at the frame's position with the frame's bank; quat: the result, may be NULL.
void __fastcall Camera_AlignTo(Camera* cam, const ObjFrame* to, HalQuat* quat)
{
    ObjFrame* f = &cam->body.frame;
    HalMatrix m, r;
    HalQuat q;
    HalVec3 d, a;
    Frame_ToMatrix(&m, f, 1.0f);
    d = Cam_Delta(&to->pos, &f->pos);
    hal_VecNormalize(&d);
    hal_VecCross(&a, &f->fwd, &d);
    hal_VecNormalize(&a);
    long double turn = Cam_AcosDeg(hal_VecDot(&f->fwd, &d));
    f32 turnf = hal_Rounded(turn);
    if (__builtin_fabsl(turn) > 0.0010000000474974513) {
        hal_QuatFromAxisAngle(&q, &a, turnf);
        hal_QuatToMtx(&q, &r);
        hal_MtxMul(&r, &m, &m);
    }
    HalVec3 fwd = Mtx_Fwd(&m);
    HalVec3 w;
    hal_VecCross(&a, &to->fwd, &fwd);
    hal_VecNormalize(&a);
    long double side = Cam_AcosDeg(hal_VecDot(&fwd, &to->fwd));
    if (__builtin_fabsl(side) > 0.0010000000474974513) {
        hal_QuatFromAxisAngle(&q, &a, hal_Rounded(-side));
        HalVec3 up = Mtx_Up(&m);
        hal_QuatRotateVector(&q, &up, &w);
        hal_VecNormalize(&w);
    } else {
        w = Mtx_Up(&m);
    }
    f32 bank = hal_Rounded(Cam_AcosDeg(hal_VecDot(&w, &to->up)));
    hal_VecCross(&a, &w, &to->up);
    if (!__builtin_isgreaterequal((long double)hal_VecDot(&a, &to->fwd), 0.0L))
        bank = -bank;
    if (__builtin_fabsl((long double)bank) > 0.5) {
        hal_VecNormalize(&fwd);
        hal_QuatFromAxisAngle(&q, &fwd, bank);
        hal_QuatToMtx(&q, &r);
        hal_MtxMul(&r, &m, &m);
    }
    Cam_SetFromMtx(f, &m);
    if (quat != NULL)
        hal_QuatFromMtx(&m, quat);
}
RE_HOOK(0x0044DE60, Camera_AlignTo);

// Turns by the fraction t towards looking at the frame's position, level with the frame's up.
void __fastcall Camera_TurnTo(Camera* cam, const ObjFrame* to, f32 t, HalQuat* quat)
{
    ObjFrame* f = &cam->body.frame;
    HalMatrix m0, m1, m;
    HalQuat q0, q1, q;
    HalVec3 d, side;
    Frame_ToMatrix(&m0, f, 1.0f);
    d = Cam_Delta(&to->pos, &f->pos);
    hal_VecNormalize(&d);
    hal_VecCross(&side, &to->up, &d);
    ObjFrame want;
    memset(&want, 0, sizeof want);      // the original leaves the position unset; only the rotation is used
    want.fwd = d;
    hal_VecNormalize(&side);
    hal_VecCross(&want.up, &d, &side);
    Frame_ToMatrix(&m1, &want, 1.0f);
    hal_QuatFromMtx(&m0, &q0);
    hal_QuatFromMtx(&m1, &q1);
    hal_QuatSlerp(&q0, &q1, t, &q);
    hal_QuatToMtx(&q, &m);
    Cam_SetFromMtx(f, &m);
    if (quat != NULL)
        *quat = q;
}
RE_HOOK(0x0044E1B0, Camera_TurnTo);

// True when the two positions count as the same.
// Quirk: z is compared with 0, so in practice never.
static u8 Cam_SamePos(const HalVec3* a, const HalVec3* b)
{
    return !__builtin_isgreaterequal(__builtin_fabsl((long double)a->x - b->x), 0.009999999776482582)
           && !__builtin_isgreaterequal(__builtin_fabsl((long double)a->y - b->y), 0.009999999776482582)
           && !__builtin_isgreaterequal(__builtin_fabsl((long double)a->z - b->z), 0.0);
}

// As Camera_TurnTo for any frame, keeping level; with roll, leaning into the turn by the camera's unk_158.
void __fastcall Camera_LevelTo(Camera* cam, ObjFrame* f, const ObjFrame* to, f32 t, f32 roll, HalQuat* quat)
{
    HalMatrix m0, m1, m;
    if (Cam_SamePos(&f->pos, &to->pos)) {
        f->fwd = to->fwd;
        f->up = to->up;
        if (quat != NULL) {
            Frame_ToMatrix(&m, to, 1.0f);
            hal_QuatFromMtx(&m, quat);
        }
        return;
    }
    HalQuat q0, q1, q;
    HalVec3 d, r;
    Frame_ToMatrix(&m0, f, 1.0f);
    d = Cam_Delta(&to->pos, &f->pos);
    hal_VecNormalize(&d);
    hal_VecCross(&r, &to->up, &d);
    ObjFrame want;
    memset(&want, 0, sizeof want);
    want.fwd = d;
    if (__builtin_fabsl((long double)r.y) > 0.9900000095367432)
        r = to->up;
    else
        r.y = 0.0f;
    hal_VecNormalize(&r);
    hal_VecCross(&want.up, &d, &r);
    Frame_ToMatrix(&m1, &want, 1.0f);
    hal_QuatFromMtx(&m0, &q0);
    hal_QuatFromMtx(&m1, &q1);
    hal_QuatSlerp(&q0, &q1, t, &q);
    if (__builtin_islessgreater(roll, 0.0f)) {
        HalVec3 level = r;
        hal_VecCross(&r, &to->up, &d);
        f32 lean = hal_Rounded((long double)Math_Acos(hal_Rounded(hal_VecDot(&r, &level))) * CAM_DEG);
        hal_VecCross(&want.up, &d, &r);
        Frame_ToMatrix(&m1, &want, 1.0f);
        q0 = q;
        hal_QuatFromMtx(&m1, &q1);
        memcpy(&cam->unk_154, &lean, 4);
        hal_QuatSlerp(&q0, &q1, cam->unk_158, &q);
    }
    hal_QuatToMtx(&q, &m);
    Cam_SetFromMtx(f, &m);
    if (quat != NULL)
        *quat = q;
}
RE_HOOK(0x0044E380, Camera_LevelTo);

// The unit vector along (x, y, z), as the inlined code computes it.
static HalVec3 Cam_Unit(const HalVec3* v)
{
    long double inv = 1.0f / Cam_Fsqrt((long double)v->z * v->z + (long double)v->y * v->y
                                       + (long double)v->x * v->x);
    HalVec3 r;
    r.x = hal_Rounded(inv * v->x);
    r.y = hal_Rounded(inv * v->y);
    r.z = hal_Rounded(inv * v->z);
    return r;
}

// Unit vector of v and its dot product with e; the z of v enters the sum unrounded.
static long double Cam_UnitDot(const HalVec3* v, const HalVec3* e, HalVec3* unit)
{
    long double inv = 1.0f / Cam_Fsqrt((long double)v->z * v->z + (long double)v->y * v->y
                                       + (long double)v->x * v->x);
    unit->x = hal_Rounded(inv * v->x);
    unit->y = hal_Rounded(inv * v->y);
    long double z = inv * v->z;
    unit->z = hal_Rounded(z);
    return z * e->z + (long double)unit->y * e->y + (long double)unit->x * e->x;
}

// Eases towards looking at the frame's position: first the turn (99% of it), then the yaw and the bank.
void __fastcall Camera_EaseTo(Camera* cam, const ObjFrame* to, u32 limit)
{
    ObjFrame* f = &cam->body.frame;
    HalMatrix a, b, r;
    HalQuat q, q2, q3;
    if (Cam_SamePos(&f->pos, &to->pos)) {
        f->fwd = to->fwd;
        f->up = to->up;
        Frame_ToMatrix(&a, to, 1.0f);
        hal_QuatFromMtx(&a, &cam->quat);
        return;
    }
    Frame_ToMatrix(&a, f, 1.0f);
    Frame_ToMatrix(&b, to, 1.0f);
    HalVec3 e = f->fwd, ax, g, d;
    d = Cam_Delta(&to->pos, &f->pos);
    if ((long double)hal_VecNormalize(&d) > (long double)1e-05f) {
        long double turn = Cam_AcosDeg((long double)d.z * e.z + (long double)d.y * e.y + (long double)d.x * e.x);
        f32 turnf = hal_Rounded(turn);
        if (__builtin_fabsl(turn) > 0.009999999776482582) {
            hal_VecCross(&ax, &e, &d);
            ax = Cam_Unit(&ax);
            hal_QuatFromAxisAngle(&q, &ax, turnf);
            hal_QuatToMtx(&q, &r);
            r.t.x = r.t.y = r.t.z = 0.0f;
            HalVec3 pos = f->pos;
            hal_MtxMul(&r, &a, &a);
            a.t = pos;
            hal_QuatFromMtx(&a, &q);
            hal_QuatSlerp(&cam->quat, &q, 0.99f, &q2);
            hal_QuatToMtx(&q2, &a);
        }
        HalVec3 fa = Mtx_Fwd(&a);
        e = Cam_Unit(&fa);
        HalVec3 fb = Mtx_Fwd(&b);
        long double dot = Cam_UnitDot(&fb, &e, &g);
        long double yaw = Cam_AcosDeg(dot);
        f32 ang = hal_Rounded(yaw);
        if (__builtin_fabsl(yaw) >= 0.009999999776482582) {
            hal_VecCross(&ax, &g, &e);
            ax = Cam_Unit(&ax);
            hal_QuatFromAxisAngle(&q, &ax, -ang);
            HalVec3 ua = Mtx_Up(&a);
            g = Cam_Unit(&ua);
            hal_QuatRotateVector(&q, &g, &e);
            e = Cam_Unit(&e);
            HalVec3 ub = Mtx_Up(&b);
            long double bdot = Cam_UnitDot(&ub, &e, &g);
            long double bank = Cam_AcosDeg(bdot);
            ang = hal_Rounded(bank);
            if (__builtin_fabsl(bank) >= 0.009999999776482582) {
                hal_VecCross(&e, &e, &g);
                if (!__builtin_isgreaterequal(Cam_UnitDot(&fb, &e, &g), 0.0L))
                    ang = -ang;
                if ((u8)limit)
#ifdef RE_ENHANCEMENTS
                    ang *= Frame_Blend(cam->unk_15c, g_FrameSteps);
#else
                    ang = hal_Rounded((long double)ang * cam->unk_15c);
#endif
                if (__builtin_fabsl((long double)ang) > 0.009999999776482582) {
                    HalVec3 axis;
                    fa = Mtx_Fwd(&a);
                    axis = Cam_Unit(&fa);
                    hal_QuatFromAxisAngle(&q, &axis, ang);
                    hal_QuatToMtx(&q, &b);
                    HalVec3 pos = a.t;
                    b.t.x = b.t.y = b.t.z = 0.0f;
                    hal_QuatFromMtx(&a, &q3);
                    hal_MtxMul(&b, &a, &a);
                    hal_QuatFromMtx(&a, &q2);
                    hal_QuatSlerp(&q3, &q2, 0.99f, &q);
                    hal_QuatToMtx(&q, &a);
                    a.t = pos;
                }
            }
        }
        Cam_SetFromMtx(f, &a);
    }
    hal_QuatFromMtx(&a, &cam->quat);
}
RE_HOOK(0x0044E7C0, Camera_EaseTo);

// A matrix's translation and its Euler angles in degrees.
void __fastcall Mtx_ToEuler(const HalMatrix* m, HalVec3* pos, HalVec3* angles)
{
    *pos = m->t;
    ObjFrame fr;
    Frame_FromMatrix(&fr, m);
    long double lenl = Cam_Fsqrt((long double)fr.fwd.z * fr.fwd.z + (long double)fr.fwd.x * fr.fwd.x);
    f32 len = hal_Rounded(lenl);
    f32 m0 = m->m[0], m3 = m->m[3], m6 = m->m[6];
    if (!__builtin_isgreaterequal(lenl, (long double)0.001f)) {
        long double roll = Cam_AcosDeg(-(long double)m0);
        u32 up = m6 > 0.0f, fup = fr.fwd.y > 0.0f;
        if (up == fup)
            roll = -roll;
        angles->z = hal_Rounded(roll);
        angles->x = 0.0f;
    } else {
        long double x = Cam_AcosDeg((long double)fr.fwd.z / len);
        if (fr.fwd.x > 0.0f)
            x = -x;
        angles->x = hal_Rounded(x);
    }
    if (!__builtin_isgreaterequal(len, 0.001f)) {
        angles->y = 90.0f;
    } else {
        long double v = ((long double)fr.fwd.z * fr.fwd.z + (long double)fr.fwd.x * fr.fwd.x) / len;
        if (!__builtin_isgreaterequal(v, 1.0L))
            angles->y = hal_Rounded(Cam_AcosDeg(v));
        else
            angles->y = 0.0f;
    }
    if (!__builtin_isgreaterequal(fr.fwd.y, 0.0f))
        angles->y = -angles->y;
    if (__builtin_isgreaterequal((long double)len, 0.001)) {
        long double nx = -(long double)fr.fwd.x;
        long double num = nx * m6 + (long double)fr.fwd.z * m0;
        long double v = num / Cam_Fsqrt(nx * nx + (long double)fr.fwd.z * fr.fwd.z);
        f32 vf = hal_Rounded(v);
        if (!__builtin_isgreaterequal(v, 1.0L)) {
            if (vf > -1.0f)
                angles->z = hal_Rounded(Cam_AcosDeg(vf));
            else
                angles->z = 180.0f;
        } else {
            angles->z = 0.0f;
        }
        if (m3 > 0.0f)
            angles->z = -angles->z;
    }
}
RE_HOOK(0x0044F0B0, Mtx_ToEuler);

// The rotation of the Euler angles, in degrees.
void __thiscall Mtx_FromEuler(HalMatrix* m, f32 a, f32 b, f32 c)
{
    long double ra = (long double)a * 0.017453292f;
    f32 ca = hal_Rounded(Cam_Fcos(ra));
    long double sa = Cam_Fsin(ra);
    long double rb = (long double)b * 0.017453292f;
    f32 cb = hal_Rounded(Cam_Fcos(rb));
    f32 sb = hal_Rounded(Cam_Fsin(rb));
    long double rc = (long double)c * 0.017453292f;
    m->m[5] = sb;
    f32 cc = hal_Rounded(Cam_Fcos(rc));
    long double sc = Cam_Fsin(rc);
    f32 ccca = hal_Rounded((long double)cc * ca);
    f32 scca = hal_Rounded(sc * ca);
    f32 ccsa = hal_Rounded(cc * sa);
    long double t = sc * sa;
    f32 scsa = hal_Rounded(t);
    m->m[0] = hal_Rounded(ccca - t * sb);
    m->m[3] = hal_Rounded(-(sc * cb));
    m->m[6] = hal_Rounded((long double)scca * sb + ccsa);
    m->m[2] = hal_Rounded(-(cb * sa));
    m->m[8] = hal_Rounded((long double)cb * ca);
    m->m[1] = hal_Rounded((long double)ccsa * sb + scca);
    m->m[4] = hal_Rounded((long double)cc * cb);
    m->m[7] = hal_Rounded(scsa - (long double)ccca * sb);
}
RE_HOOK(0x0044F370, Mtx_FromEuler);
