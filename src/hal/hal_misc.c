// HAL math: angles, matrices, vectors, quaternions, view culling and splines (0x0040E8F0-0x0041078F).
//
// MSVC __fastcall unless noted. HalMatrix is an affine transform, p' = m * p + t; hal_MtxMul(a, b, out) gives
// out = a * b (b is applied first). Angles are in degrees. The x87 instructions are used directly (fsin, fcos,
// fptan, fsqrt), and values the original keeps in FPU registers are kept in x87 (long double) variables; where it
// stores a float first, the same is done here.
#include "re/hook.h"
#include "hal/hal.h"

#include <math.h>

#define g_halWidth      RE_GLOBAL(0x005F54C0, s16)
#define g_halModeHeight RE_GLOBAL(0x005F54C6, s16)
#define g_halAspect     RE_GLOBAL(0x005F54C8, f32)

// hal_SphereInView caches cot(fov / 2).
#define g_cotFovKey RE_GLOBAL(0x00539570, f32)
#define g_cotFovVal RE_GLOBAL(0x00539574, f32)

#define g_quatNextAxis RE_ARRAY(0x0051E048, u8)        // {1, 2, 0}
#define g_unitDiagonal ((const HalVec3*)RE_ADDR(0x0051E050))
#define g_splineBasis  RE_ARRAY(0x0051E05C, f32)       // 4x4

// A store to a float that the original reloads: keeps the compiler from using the unrounded register value.
static inline f32 Rounded(x87 v)
{
    volatile f32 s = (f32)v;
    return s;
}

static const f32 kDegToRad = 0.017453292f;             // 0051a740
static const f32 kDegToRadHalf = 0.008726646f;         // 0051a798

#ifdef __i386__
static inline x87 x87_sin(x87 a)
{
    x87 r;
    __asm__("fsin" : "=t"(r) : "0"(a));
    return r;
}

static inline x87 x87_cos(x87 a)
{
    x87 r;
    __asm__("fcos" : "=t"(r) : "0"(a));
    return r;
}

static inline x87 x87_sqrt(x87 a)
{
    x87 r;
    __asm__("fsqrt" : "=t"(r) : "0"(a));
    return r;
}
// tan(a), by fptan (which pushes 1.0 on top of the result).
static inline x87 x87_tan(x87 a)
{
    x87 one, r;
    __asm__("fptan" : "=t"(one), "=u"(r) : "0"(a));
    return r;
}
#else
// No x87: the C library's, in the widest type there is.
static inline x87 x87_sin(x87 a) { return __builtin_sinl(a); }
static inline x87 x87_cos(x87 a) { return __builtin_cosl(a); }
static inline x87 x87_sqrt(x87 a) { return __builtin_sqrtl(a); }
static inline x87 x87_tan(x87 a) { return __builtin_tanl(a); }
#endif

// ---------------------------------------------------------------- angles
// Polynomial approximations: asin(v) ~ v + v^3/6 + 0.075 v^5 + 0.0446 v^7 + 0.0474 v^9 (no series for |v| < 0.001);
// outside |x| < 0.7071 it uses asin(x) = +-pi/2 -+ asin(sqrt(1 - x^2)).

static x87 AsinSeries(x87 v)
{
    x87 v2 = v * v;
    x87 v3 = v2 * v;
    x87 v5 = v3 * v2;
    x87 v7 = v5 * v2;
    x87 v9 = v7 * v2;
    x87 s = v9 * (x87)0.0474460013f + v7 * (x87)0.0446428582f;
    s = s + v5 * (x87)0.075f;
    s = s + v3 * (x87)0.1666666716f;
    return v + s;
}

// Radians in [-pi/2, pi/2].
__attribute__((noinline)) x87_ret __stdcall Math_Asin(f32 x)
{
    const f32 kHalfPi = 1.5707963705f;
    if (x > 0.9999989867f)
        return kHalfPi;
    if (!(x >= -0.9999989867f))
        return -kHalfPi;
    x87 v;
    bool direct = false;
    if (x < 0.7071067691f && x > -0.7071067691f) {
        v = x;
        direct = true;
    } else {
        v = x87_sqrt(1.0f - (x87)x * x);
        if (x < 0.0f)
            v = -v;
    }
    if (v >= (x87)0.001f || v <= (x87)-0.001f)
        v = AsinSeries(v);
    if (direct)
        return (x87_ret)v;
    return (x87_ret)(x < 0.0f ? (x87)-kHalfPi - v : (x87)kHalfPi - v);
}
RE_HOOK(0x0040E8F0, Math_Asin);

x87_ret __stdcall Math_Acos(f32 x)
{
    return (x87_ret)((x87)1.5707963705f - (x87)Math_Asin(x));
}
RE_HOOK(0x0040EA20, Math_Acos);

// The angle 0 .. 2*pi whose sine is p / r and cosine q / r, with r = sqrt(p^2 + q^2); 0 if r is 0. So the arguments are
// (y, x). Computed with the arc sine of the component with the smaller magnitude.
x87_ret __stdcall Math_Atan2(f32 p, f32 q)
{
    const f32 pi = 3.1415927410f, twoPi = 6.2831854820f, halfPi = 1.5707963705f, threeHalfPi = 4.7123889923f;
    x87 r2 = (x87)p * p + (x87)q * q;
    if (!(r2 > 0.0L))
        return 0.0f;
    x87 r = x87_sqrt(r2);
    q = (f32)((x87)q / r);
    p = (f32)((x87)p / r);
    if (fabsf(q) > fabsf(p)) {
        if (p >= 0.0f)
            return q >= 0.0f ? Math_Asin(p) : (x87_ret)((x87)pi - Math_Asin(p));
        return q >= 0.0f ? (x87_ret)((x87)twoPi - Math_Asin(-p)) : (x87_ret)((x87)Math_Asin(-p) + pi);
    }
    if (p >= 0.0f)
        return q >= 0.0f ? (x87_ret)((x87)halfPi - Math_Asin(q)) : (x87_ret)((x87)Math_Asin(-q) + halfPi);
    return q >= 0.0f ? (x87_ret)((x87)Math_Asin(q) + threeHalfPi) : (x87_ret)((x87)threeHalfPi - Math_Asin(-q));
}
RE_HOOK(0x0040EA50, Math_Atan2);

// ---------------------------------------------------------------- matrices

// s = 1 / (tan(fov / 2) * zNear): m[0] = s / aspect, m[5] = s, m[10] = 1 / (zFar - zNear),
// m[11] = -zNear / (zFar - zNear), m[14] = 1 / zNear, everything else 0.
void __fastcall Mtx44_Perspective(HalMatrix44* out, f32 fovDeg, f32 aspect, f32 zNear, f32 zFar)
{
    x87 half = (x87)fovDeg * 3.1415927f * 0.0027777778f;
    for (int i = 0; i < 16; i++)
        out->m[i] = 0.0f;
    x87 s = 1.0 / (x87_tan(half) * zNear);
    out->m[0] = (f32)(s / aspect);
    out->m[5] = (f32)s;
    x87 d = (x87)zFar - zNear;
    out->m[10] = (f32)(1.0f / d);
    out->m[11] = (f32)-((x87)zNear / d);
    out->m[14] = (f32)((x87)1.0f / zNear);
}
RE_HOOK(0x0040EBE0, Mtx44_Perspective);

// out = a * b. Both inputs are copied first, so out may alias them.
void __fastcall hal_MtxMul(const HalMatrix* a, const HalMatrix* b, HalMatrix* out)
{
    HalMatrix A = *a;
    HalMatrix B = *b;
    for (int i = 0; i < 3; i++) {
        const f32* row = &A.m[i * 3];
        for (int j = 0; j < 3; j++)
            out->m[i * 3 + j] = (f32)((x87)B.m[j] * row[0] + (x87)B.m[6 + j] * row[2] + (x87)B.m[3 + j] * row[1]);
        (&out->t.x)[i] = (f32)((x87)B.t.x * row[0] + (x87)B.t.z * row[2] + (x87)B.t.y * row[1] + (&A.t.x)[i]);
    }
}
RE_HOOK(0x0040EC70, hal_MtxMul);

// out = proj * [m | t]: a 4x4 row-major projection times the affine matrix.
void __fastcall hal_Mtx44MulMtx(const HalMatrix44* proj, const HalMatrix* m, HalMatrix44* out)
{
    const f32* p = proj->m;
    f32* o = out->m;
    for (int r = 0; r < 4; r++, p += 4, o += 4) {
        for (int j = 0; j < 3; j++)
            o[j] = (f32)((x87)m->m[6 + j] * p[2] + (x87)m->m[j] * p[0] + (x87)m->m[3 + j] * p[1]);
        o[3] = (f32)((x87)m->t.y * p[1] + (x87)m->t.x * p[0] + (x87)m->t.z * p[2] + p[3]);
    }
}
RE_HOOK(0x0040ED50, hal_Mtx44MulMtx);

// out = inverse(in) (cofactors / determinant). It writes out while reading in, so
// out must not alias in. Same as the original.
void __fastcall hal_MtxInverse(HalMatrix* out, const HalMatrix* in)
{
    const f32* s = in->m;
    f32* d = out->m;
    x87 c0 = (x87)s[4] * s[8] - (x87)s[7] * s[5];
    f32 c1 = Rounded(-((x87)s[3] * s[8] - (x87)s[6] * s[5]));
    x87 c2x = (x87)s[7] * s[3] - (x87)s[6] * s[4];
    f32 c2 = Rounded(c2x);
    x87 invx = 1.0f / (c2x * s[2] + (x87)c1 * s[1] + c0 * s[0]);
    f32 inv = Rounded(invx);
    c0 = invx * c0;             // the determinant's inverse is used unrounded here only
    d[0] = (f32)c0;
    c1 = Rounded((x87)inv * c1);
    d[3] = c1;
    c2 = Rounded((x87)inv * c2);
    d[6] = c2;
    d[1] = -((s[1] * s[8] - s[7] * s[2]) * inv);
    d[4] = (s[0] * s[8] - s[6] * s[2]) * inv;
    d[7] = -((s[7] * s[0] - s[6] * s[1]) * inv);
    d[2] = (s[1] * s[5] - s[4] * s[2]) * inv;
    d[5] = -((s[0] * s[5] - s[3] * s[2]) * inv);
    d[8] = (s[4] * s[0] - s[3] * s[1]) * inv;
    const volatile f32* stored = d;                  // as rounded, not as computed
    out->t.x = (f32)((-(c0 * in->t.x) - (x87)in->t.y * stored[1]) - (x87)in->t.z * stored[2]);
    out->t.y = (f32)((-((x87)c1 * in->t.x) - (x87)in->t.y * stored[4]) - (x87)in->t.z * stored[5]);
    out->t.z = (f32)((-((x87)c2 * in->t.x) - (x87)in->t.y * stored[7]) - (x87)stored[8] * in->t.z);
}
RE_HOOK(0x0040EDE0, hal_MtxInverse);

static inline void SetIdentityRotation(HalMatrix* m)
{
    m->m[0] = 1.0f; m->m[1] = 0.0f; m->m[2] = 0.0f;
    m->m[3] = 0.0f; m->m[4] = 1.0f; m->m[5] = 0.0f;
    m->m[6] = 0.0f; m->m[7] = 0.0f; m->m[8] = 1.0f;
}

void __fastcall hal_MtxIdentity(HalMatrix* m)
{
    SetIdentityRotation(m);
    m->t.x = m->t.y = m->t.z = 0.0f;
}
RE_HOOK(0x0040EF90, hal_MtxIdentity);

void __thiscall hal_MtxAddTranslation(HalMatrix* m, f32 x, f32 y, f32 z)
{
    m->t.x = x + m->t.x;
    m->t.y = y + m->t.y;
    m->t.z = z + m->t.z;
}
RE_HOOK(0x0040EFD0, hal_MtxAddTranslation);

// Identity rotation with translation (x, y, z).
void __thiscall hal_MtxSetTranslation(HalMatrix* m, f32 x, f32 y, f32 z)
{
    SetIdentityRotation(m);
    m->t.x = x;
    m->t.y = y;
    m->t.z = z;
}
RE_HOOK(0x0040F010, hal_MtxSetTranslation);

// m = diag(sx, sy, sz) * m (the translation is scaled too).
void __thiscall hal_MtxPreScale(HalMatrix* m, f32 sx, f32 sy, f32 sz)
{
    HalMatrix s;
    s.m[0] = sx; s.m[1] = 0.0f; s.m[2] = 0.0f;
    s.m[3] = 0.0f; s.m[4] = sy; s.m[5] = 0.0f;
    s.m[6] = 0.0f; s.m[7] = 0.0f; s.m[8] = sz;
    s.t.x = s.t.y = s.t.z = 0.0f;
    hal_MtxMul(&s, m, m);
}
RE_HOOK(0x0040F060, hal_MtxPreScale);

void __thiscall hal_MtxSetScale(HalMatrix* m, f32 sx, f32 sy, f32 sz)
{
    m->m[0] = sx; m->m[1] = 0.0f; m->m[2] = 0.0f;
    m->m[3] = 0.0f; m->m[4] = sy; m->m[5] = 0.0f;
    m->m[6] = 0.0f; m->m[7] = 0.0f; m->m[8] = sz;
    m->t.x = m->t.y = m->t.z = 0.0f;
}
RE_HOOK(0x0040F100, hal_MtxSetScale);

// Rotation builders. For X and Z the original takes the cosine of the radian value rounded to float, for Y of the
// unrounded one; the sine always uses the unrounded value.
static inline void SetRotX(HalMatrix* m, f32 deg)
{
    x87 rad = (x87)deg * kDegToRad;
    x87 s = x87_sin(rad);
    x87 c = x87_cos(Rounded(rad));
    m->m[0] = 1.0f;     m->m[1] = 0.0f;      m->m[2] = 0.0f;
    m->m[3] = 0.0f;     m->m[4] = (f32)c;    m->m[5] = (f32)-s;
    m->m[6] = 0.0f;     m->m[7] = (f32)s;    m->m[8] = (f32)c;
    m->t.x = m->t.y = m->t.z = 0.0f;
}

static inline void SetRotY(HalMatrix* m, f32 deg)
{
    x87 rad = (x87)deg * kDegToRad;
    f32 s = (f32)x87_sin(rad);
    x87 c = x87_cos(rad);
    m->m[0] = (f32)c;   m->m[1] = 0.0f;      m->m[2] = s;
    m->m[3] = 0.0f;     m->m[4] = 1.0f;      m->m[5] = 0.0f;
    m->m[6] = -s;       m->m[7] = 0.0f;      m->m[8] = (f32)c;
    m->t.x = m->t.y = m->t.z = 0.0f;
}

static inline void SetRotZ(HalMatrix* m, f32 deg)
{
    x87 rad = (x87)deg * kDegToRad;
    x87 s = x87_sin(rad);
    x87 c = x87_cos(Rounded(rad));
    m->m[0] = (f32)c;   m->m[1] = (f32)-s;   m->m[2] = 0.0f;
    m->m[3] = (f32)s;   m->m[4] = (f32)c;    m->m[5] = 0.0f;
    m->m[6] = 0.0f;     m->m[7] = 0.0f;      m->m[8] = 1.0f;
    m->t.x = m->t.y = m->t.z = 0.0f;
}

// m = RotX(deg) * m
void __fastcall hal_MtxRotateX(HalMatrix* m, f32 deg)
{
    HalMatrix r;
    SetRotX(&r, deg);
    hal_MtxMul(&r, m, m);
}
RE_HOOK(0x0040F150, hal_MtxRotateX);

void __fastcall hal_MtxSetRotX(HalMatrix* m, f32 deg)
{
    SetRotX(m, deg);
}
RE_HOOK(0x0040F210, hal_MtxSetRotX);

// m = RotY(deg) * m
void __fastcall hal_MtxRotateY(HalMatrix* m, f32 deg)
{
    HalMatrix r;
    SetRotY(&r, deg);
    hal_MtxMul(&r, m, m);
}
RE_HOOK(0x0040F280, hal_MtxRotateY);

void __fastcall hal_MtxSetRotY(HalMatrix* m, f32 deg)
{
    SetRotY(m, deg);
}
RE_HOOK(0x0040F340, hal_MtxSetRotY);

// m = RotZ(deg) * m
void __fastcall hal_MtxRotateZ(HalMatrix* m, f32 deg)
{
    HalMatrix r;
    SetRotZ(&r, deg);
    hal_MtxMul(&r, m, m);
}
RE_HOOK(0x0040F3B0, hal_MtxRotateZ);

void __fastcall hal_MtxSetRotZ(HalMatrix* m, f32 deg)
{
    SetRotZ(m, deg);
}
RE_HOOK(0x0040F470, hal_MtxSetRotZ);

// out = m * in + t (in is read first, so out may alias it).
void __fastcall hal_MtxTransformPoint(const HalMatrix* m, const HalVec3* in, HalVec3* out)
{
    f32 x = in->x, y = in->y, z = in->z;
    out->x = (f32)((x87)z * m->m[2] + (x87)y * m->m[1] + (x87)x * m->m[0] + m->t.x);
    out->y = (f32)((x87)z * m->m[5] + (x87)y * m->m[4] + (x87)x * m->m[3] + m->t.y);
    out->z = (f32)((x87)z * m->m[8] + (x87)y * m->m[7] + (x87)x * m->m[6] + m->t.z);
}
RE_HOOK(0x0040F4E0, hal_MtxTransformPoint);

// out = m * in
void __fastcall hal_MtxRotateVector(const HalMatrix* m, const HalVec3* in, HalVec3* out)
{
    f32 x = in->x, y = in->y, z = in->z;
    out->x = (f32)((x87)z * m->m[2] + (x87)y * m->m[1] + (x87)x * m->m[0]);
    out->y = (f32)((x87)z * m->m[5] + (x87)y * m->m[4] + (x87)x * m->m[3]);
    out->z = (f32)((x87)z * m->m[8] + (x87)y * m->m[7] + (x87)x * m->m[6]);
}
RE_HOOK(0x0040F580, hal_MtxRotateVector);

// ---------------------------------------------------------------- vectors

static inline x87 VecLengthX(const HalVec3* v)
{
    return x87_sqrt((x87)v->x * v->x + (x87)v->y * v->y + (x87)v->z * v->z);
}

x87_ret __fastcall hal_VecLength(const HalVec3* v)
{
    return (x87_ret)VecLengthX(v);
}
RE_HOOK(0x0040F620, hal_VecLength);

// Returns the old length (in st0); a zero vector stays as it is.
x87_ret __fastcall hal_VecNormalize(HalVec3* v)
{
    x87 len = VecLengthX(v);
    if (len > 0.0f) {
        v->x = (f32)(v->x / len);
        v->y = (f32)(v->y / len);
        v->z = (f32)(v->z / len);
    }
    return (x87_ret)len;
}
RE_HOOK(0x0040F660, hal_VecNormalize);

// out = in / |in|, or a copy of in if it is zero. Returns the length.
x87_ret __fastcall hal_VecNormalizeTo(HalVec3* out, const HalVec3* in)
{
    x87 len = VecLengthX(in);
    if (len > 0.0f) {
        out->x = (f32)(in->x / len);
        out->y = (f32)(in->y / len);
        out->z = (f32)(in->z / len);
    } else {
        *out = *in;
    }
    return (x87_ret)len;
}
RE_HOOK(0x0040F6D0, hal_VecNormalizeTo);

x87_ret __fastcall hal_VecDot(const HalVec3* a, const HalVec3* b)
{
    return (x87_ret)((x87)a->z * b->z + (x87)a->y * b->y + (x87)a->x * b->x);
}
RE_HOOK(0x0040F750, hal_VecDot);

// out = a x b (the inputs are read first, so out may alias them).
void __fastcall hal_VecCross(HalVec3* out, const HalVec3* a, const HalVec3* b)
{
    f32 ax = a->x, ay = a->y, az = a->z;
    f32 bx = b->x, by = b->y, bz = b->z;
    out->x = (f32)((x87)bz * ay - (x87)by * az);
    out->y = (f32)((x87)bx * az - (x87)ax * bz);
    out->z = (f32)((x87)ax * by - (x87)bx * ay);
}
RE_HOOK(0x0040F780, hal_VecCross);

// a.x * b.y - a.y * b.x
x87_ret __fastcall hal_VecCross2D(const f32* a, const f32* b)
{
    return (x87_ret)((x87)b[1] * a[0] - (x87)a[1] * b[0]);
}
RE_HOOK(0x0040F820, hal_VecCross2D);

// ---------------------------------------------------------------- quaternions

// axis 0/1/2 = +X/+Y/+Z, 3/4/5 = -X/-Y/-Z; any other value gives a zero axis.
void __fastcall hal_QuatFromAxisIndex(HalQuat* q, u8 axis, f32 deg)
{
    q->z = 0.0f;
    q->y = 0.0f;
    q->x = 0.0f;
    switch (axis) {
    case 0: q->x = 1.0f; break;
    case 1: q->y = 1.0f; break;
    case 2: q->z = 1.0f; break;
    case 3: q->x = -1.0f; break;
    case 4: q->y = -1.0f; break;
    case 5: q->z = -1.0f; break;
    }
    x87 half = (x87)deg * kDegToRadHalf;
    q->w = (f32)x87_cos(half);
    x87 s = x87_sin(half);
    q->x = (f32)(s * q->x);
    q->y = (f32)(s * q->y);
    q->z = (f32)(s * q->z);
}
RE_HOOK(0x0040F840, hal_QuatFromAxisIndex);

// axis need not be unit length. A zero angle or zero axis gives the identity.
void __fastcall hal_QuatFromAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg)
{
    f32 half = Rounded((x87)deg * kDegToRadHalf);
    f32 len = Rounded(hal_VecLength(axis));
    if (!__builtin_islessgreater(half, 0.0f) || !__builtin_islessgreater(len, 0.0f)) {
        q->w = 1.0f;
        q->z = 0.0f;
        q->y = 0.0f;
        q->x = 0.0f;
        return;
    }
    q->w = (f32)x87_cos(half);
    x87 s = x87_sin(half) / (x87)len;
    q->x = (f32)(s * axis->x);
    q->y = (f32)(s * axis->y);
    q->z = (f32)(s * axis->z);
}
RE_HOOK(0x0040F910, hal_QuatFromAxisAngle);

// axis must be unit length.
void __fastcall hal_QuatFromUnitAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg)
{
    x87 half = (x87)deg * kDegToRadHalf;
    q->w = (f32)x87_cos(half);
    x87 s = x87_sin(half);
    q->x = (f32)(s * axis->x);
    q->y = (f32)(s * axis->y);
    q->z = (f32)(s * axis->z);
}
RE_HOOK(0x0040F9D0, hal_QuatFromUnitAxisAngle);

// out = a * b. out must not be a or b: out->w is written before the vector parts are read again.
void __fastcall hal_QuatMul(const HalQuat* a, const HalQuat* b, HalQuat* out)
{
    HalVec3 cross;
    f32 ww = Rounded((x87)a->w * b->w);
    out->w = (f32)((x87)ww - (x87)hal_VecDot((const HalVec3*)&a->x, (const HalVec3*)&b->x));
    hal_VecCross(&cross, (const HalVec3*)&a->x, (const HalVec3*)&b->x);
    out->x = (f32)((x87)a->w * b->x + (x87)a->x * b->w + cross.x);
    out->y = (f32)((x87)b->y * a->w + (x87)a->y * b->w + cross.y);
    out->z = (f32)((x87)b->z * a->w + (x87)a->z * b->w + cross.z);
}
RE_HOOK(0x0040FA10, hal_QuatMul);

// out = q * (0, v) * conj(q), q of unit length. The four partial products stay in FPU registers.
void __fastcall hal_QuatRotateVector(const HalQuat* q, const HalVec3* v, HalVec3* out)
{
    x87 w = -((x87)q->y * v->y + (x87)v->z * q->z + (x87)q->x * v->x);
    x87 a = (x87)q->w * v->x + (x87)q->y * v->z - (x87)q->z * v->y;
    x87 b = (x87)q->w * v->y + (x87)v->x * q->z - (x87)q->x * v->z;
    x87 c = (x87)q->w * v->z + (x87)q->x * v->y - (x87)q->y * v->x;
    out->x = (f32)(a * q->w - w * q->x + c * q->y - b * q->z);
    out->y = (f32)(b * q->w - w * q->y + a * q->z - c * q->x);
    out->z = (f32)(c * q->w - w * q->z + b * q->x - a * q->y);
}
RE_HOOK(0x0040FAB0, hal_QuatRotateVector);

// Rotation matrix of a quaternion that need not have unit length; translation 0.
void __fastcall hal_QuatToMtx(const HalQuat* q, HalMatrix* m)
{
    x87 s = (x87)2.0f / ((x87)q->w * q->w + (x87)q->x * q->x + (x87)q->y * q->y + (x87)q->z * q->z);
    f32 xs = Rounded(s * q->x);
    f32 ys = Rounded(s * q->y);
    x87 zs = s * q->z;
    f32 wx = Rounded((x87)xs * q->w);
    f32 wy = Rounded((x87)ys * q->w);
    f32 wz = Rounded(zs * q->w);
    f32 xx = Rounded((x87)xs * q->x);
    f32 xy = Rounded((x87)ys * q->x);
    f32 xz = Rounded(zs * q->x);
    f32 yy = Rounded((x87)ys * q->y);
    f32 yz = Rounded(zs * q->y);
    x87 zz = zs * q->z;
    m->m[0] = (f32)(1.0f - (zz + yy));
    m->m[3] = (f32)((x87)xy + wz);
    m->m[6] = (f32)((x87)xz - wy);
    m->m[1] = (f32)((x87)xy - wz);
    m->m[4] = (f32)(1.0f - (zz + xx));
    m->m[7] = (f32)((x87)yz + wx);
    m->m[2] = (f32)((x87)xz + wy);
    m->m[5] = (f32)((x87)yz - wx);
    m->t.z = 0.0f;
    m->t.y = 0.0f;
    m->t.x = 0.0f;
    m->m[8] = (f32)(1.0f - ((x87)yy + xx));
}
RE_HOOK(0x0040FB90, hal_QuatToMtx);

// Quaternion of a rotation matrix.
void __fastcall hal_QuatFromMtx(const HalMatrix* m, HalQuat* q)
{
    const f32* r = m->m;
    f32* v = &q->w;
    x87 trace = (x87)r[4] + r[0] + r[8];
    if (trace > 0.0) {
        x87 root = x87_sqrt(trace + 1.0);
        v[0] = (f32)(root * 0.5);
        x87 s = 0.5 / root;
        v[1] = (f32)(((x87)r[7] - r[5]) * s);
        v[2] = (f32)(((x87)r[2] - r[6]) * s);
        v[3] = (f32)(((x87)r[3] - r[1]) * s);
        return;
    }
    int i = 0;
    if (r[4] > r[0])
        i = 1;
    if (r[8] > r[i * 4])
        i = 2;
    int j = g_quatNextAxis[i];
    int k = g_quatNextAxis[j];
    x87 root = x87_sqrt((x87)r[i * 4] - ((x87)r[k * 4] + r[j * 4]) + 1.0f);
    v[i + 1] = (f32)(root * 0.5);
    x87 s = 0.5 / root;
    v[0] = (f32)(((x87)r[k * 3 + j] - r[j * 3 + k]) * s);
    v[j + 1] = (f32)(((x87)r[i * 3 + j] + r[j * 3 + i]) * s);
    v[k + 1] = (f32)(((x87)r[i * 3 + k] + r[k * 3 + i]) * s);
}
RE_HOOK(0x0040FD00, hal_QuatFromMtx);

// Spherical interpolation from a to b, the shorter way round.
void __fastcall hal_QuatSlerp(const HalQuat* a, const HalQuat* b, f32 t, HalQuat* out)
{
    HalQuat neg;
    x87 dotx = (x87)a->y * b->y + (x87)a->x * b->x + (x87)b->z * a->z + (x87)a->w * b->w;
    f32 dot = (f32)dotx;
    if (dotx < 0.0f) {
        dot = -dot;
        neg.x = -a->x;
        neg.y = -a->y;
        neg.z = -a->z;
        neg.w = -a->w;
        a = &neg;
    }
    if (dot > 1.0f)
        dot = 1.0f;
    x87 s1, s2;     // weights of a and b
    if (1.0f - (x87)dot > 1e-05f) {
        x87 angle = Math_Acos(dot);
        f32 theta = (f32)angle;
        f32 sn = (f32)x87_sin(angle);
        s1 = x87_sin((1.0f - (x87)t) * theta) / sn;
        s2 = x87_sin((x87)theta * t) / sn;
    } else {
        s1 = 1.0f - (x87)t;
        s2 = t;
    }
    out->x = (f32)(s1 * a->x + s2 * b->x);
    out->y = (f32)(s1 * a->y + s2 * b->y);
    out->z = (f32)(s1 * a->z + s2 * b->z);
    out->w = (f32)(s1 * a->w + s2 * b->w);
}
RE_HOOK(0x0040FEC0, hal_QuatSlerp);

// m = QuatToMtx(q) * m
void __fastcall hal_MtxMulQuat(HalMatrix* m, const HalQuat* q)
{
    HalMatrix r;
    hal_QuatToMtx(q, &r);
    hal_MtxMul(&r, m, m);
}
RE_HOOK(0x00410040, hal_MtxMulQuat);

// ---------------------------------------------------------------- view culling

static inline x87 CotHalfFov(f32 fovDeg)
{
    if (fovDeg == g_cotFovKey)
        return g_cotFovVal;
    g_cotFovKey = fovDeg;
    x87 half = (x87)fovDeg * kDegToRadHalf;
    x87 c = x87_cos(half) / x87_sin(half);
    g_cotFovVal = (f32)c;
    return c;
}

// Width of the frustum at unit distance, relative to its height.
static inline x87 ViewAspect(const HalView* view)
{
    return ((x87)view->width / view->height) * ((x87)g_halModeHeight / g_halWidth) * g_halAspect;
}

// Is a bounding sphere inside the view frustum? The centre is in the space of m (NULL: the view matrix), the radius in
// world units (0: a point). outDepth, if given, receives the view-space z of the centre. The sphere is treated as a
// circle in the projected plane. The original answers in al; the upper bits of eax are not defined.
u32 __fastcall hal_SphereInView(const HalView* view, const HalMatrix* m, const HalVec3* center, f32 radius, f32* outDepth)
{
    if (m == NULL)
        m = &view->view;
    HalVec3 p;
    hal_MtxTransformPoint(m, center, &p);
    if (outDepth != NULL)
        *outDepth = p.z;

    if (!__builtin_islessgreater(radius, 0.0f)) {
        if (!(p.z > 0.0f) || !(p.z < view->zFar))
            return 0;
        x87 k = CotHalfFov(view->fovDeg) / p.z;
        f32 fx = (f32)((x87)p.x * k / ViewAspect(view));
        f32 fy = (f32)((x87)p.y * k);
        if (!(-1.0f < fx) || !(1.0f > fx) || !(-1.0f < fy))
            return 0;
        return 1.0f > fy;
    }

    HalVec3 axis;
    hal_MtxRotateVector(m, g_unitDiagonal, &axis);
    f32 r = (f32)(x87_sqrt((x87)axis.z * axis.z + (x87)axis.y * axis.y + (x87)axis.x * axis.x) * radius);
    if ((x87)p.z + r <= 0.0f)
        return 0;
    if (p.z < view->zNear)
        p.z = view->zNear;
    if (!((x87)p.z - r < view->zFar))
        return 0;
    x87 k = CotHalfFov(view->fovDeg) / p.z;
    f32 px = (f32)((x87)p.x * k);
    f32 py = (f32)((x87)p.y * k);
    x87 rad = k * r;                                    // projected radius
    x87 aspect = ViewAspect(view);
    f32 left = (f32)(-aspect - px);                     // > 0: the centre is left of the screen
    f32 bottom = -1.0f - py;
    x87 right = aspect - px;                            // < 0: right of the screen
    f32 top = 1.0f - py;

    // Compare the radius with the distance from the centre to the nearest edge or corner.
    if (right >= 0.0f) {
        if (left > 0.0f) {
            if (top < 0.0f)
                return rad * rad > (x87)top * top + (x87)left * left;
            if (!(bottom <= 0.0f))
                return rad * rad > (x87)bottom * bottom + (x87)left * left;
            return rad > left;
        }
        if (top < 0.0f)
            return rad > (x87)fabsf(top);
        if (!(bottom <= 0.0f))
            return rad > bottom;
        return 1;                                       // centre on the screen
    }
    if (top < 0.0f)
        return rad * rad > (x87)top * top + right * right;
    if (!(bottom <= 0.0f))
        return rad * rad > (x87)bottom * bottom + right * right;
    return rad > (right < 0 ? -right : right);
}
RE_HOOK(0x00410080, hal_SphereInView);

// ---------------------------------------------------------------- splines

// The segment of a keyed spline that holds time t. Quirk: a t below times[0] reads times[-1].
void __fastcall hal_SplineEval(const HalSpline* spline, HalVec3* out, f32 t)
{
    const f32* times = spline->times;
    int i = 0;
    if (t >= times[0]) {
        do
            i++;
        while (t >= times[i]);
    }
    hal_SplineSegment(spline, i + 2, (t - times[i - 1]) / (times[i] - times[i - 1]), out);
}
RE_HOOK(0x00410550, hal_SplineEval);

// One cubic segment through the keys index-3 .. index, t in 0..1: out = (t^3, t^2, t, 1) * basis * keys.
void __fastcall hal_SplineSegment(const HalSpline* spline, int index, f32 t, HalVec3* out)
{
    f32 pts[16];
    for (int i = 0; i < 4; i++) {
        const HalVec3* k = &spline->keys[index - 3 + i];
        pts[i * 4 + 0] = k->x;
        pts[i * 4 + 1] = k->y;
        pts[i * 4 + 2] = k->z;
        pts[i * 4 + 3] = 0.0f;
    }
    x87 t2 = (x87)t * t;
    f32 tv[4] = {(f32)(t2 * t), (f32)t2, t, 1.0f};
    f32 coef[4], res[4];
    hal_Mtx44MulVec4(coef, g_splineBasis, tv);
    hal_Mtx44MulVec4(res, pts, coef);
    out->x = res[0];
    out->y = res[1];
    out->z = res[2];
}
RE_HOOK(0x004105D0, hal_SplineSegment);

// Row vector times 4x4 matrix: out[j] = sum of vec[i] * mat[i * 4 + j]. out must not be vec.
void __fastcall hal_Mtx44MulVec4(f32* out, const f32* mat, const f32* vec)
{
    out[0] = (f32)((x87)mat[12] * vec[3] + (x87)mat[8] * vec[2] + (x87)mat[4] * vec[1] + (x87)mat[0] * vec[0]);
    out[1] = (f32)((x87)mat[13] * vec[3] + (x87)mat[1] * vec[0] + (x87)mat[9] * vec[2] + (x87)mat[5] * vec[1]);
    out[2] = (f32)((x87)mat[14] * vec[3] + (x87)mat[2] * vec[0] + (x87)mat[10] * vec[2] + (x87)mat[6] * vec[1]);
    out[3] = (f32)((x87)mat[15] * vec[3] + (x87)mat[3] * vec[0] + (x87)mat[11] * vec[2] + (x87)mat[7] * vec[1]);
}
RE_HOOK(0x00410710, hal_Mtx44MulVec4);
