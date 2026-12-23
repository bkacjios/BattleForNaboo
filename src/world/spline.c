// The splines of a level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "world/spline.h"

#include <stdio.h>
#include <string.h>

#define g_LevelResGroup RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId  RE_GLOBAL(0x00543298, u32)
#define g_AppUnk_543418 RE_GLOBAL(0x00543418, u8)     // set: the file is not kept in memory

#define g_SplineSlot    RE_GLOBAL(0x0054A1C8, s32)
#define g_SplineNext    RE_GLOBAL(0x0054A1CC, u16)    // next cache entry to overwrite
#define g_SplineLength  RE_GLOBAL(0x0054A1D0, u32)
#define g_SplineCache   RE_ARRAY(0x0054A1D8, SplineRecord)   // [64]
RE_VAR(0x0054BDD8, u8* P32, g_SplineData);
RE_VAR_DEF(0x0054BDD8, 4, u8* P32, g_SplineData);
#define g_SplineTags    RE_ARRAY(0x0054BDDC, u32)            // [64] handle of each cache entry

// An empty function in this build: the read of a record that is not in memory.
RE_FUNC(0x004290F0, void, __fastcall, Spline_ReadRecord_4290F0, (s32 slot, u32 offset, u32 length, void* dest));

// Record `index` of a set (its records start at the offset in set +8). user +0x44 keeps the handle of its cache entry.
// Without the file in memory nothing ever fills the entries.
void* __fastcall Spline_Get(const void* set, void* user, s32 index)
{
    u32 offset = *(const u32*)((const u8*)set + 8) + index * 0x6c;
    if (g_SplineData != NULL)
        return g_SplineData + offset;

    u32* handle = (u32*)((u8*)user + 0x44);
    u32 slot = *handle & 0x3f;
    if (g_SplineTags[slot] == *handle && g_SplineCache[slot].offset == offset)
        return &g_SplineCache[slot];

    for (s32 i = 0; i < 64; i++) {
        if (g_SplineCache[i].offset == offset) {
#ifdef RE_FIXES
            *handle = g_SplineTags[i];
#else
            *handle = g_SplineTags[64 - i];    // Quirk: the tag of another entry, or what follows the table.
#endif
            return &g_SplineCache[i];
        }
    }

    u32 n = g_SplineNext;
    u32 tag = ((g_SplineTags[n] + 0x40) & ~0x3fu) | n;
    *handle = tag;
    g_SplineTags[n] = tag;
    g_SplineNext = (u16)((n + 1) & 0x3f);
    SplineRecord* rec = &g_SplineCache[n];
    rec->offset = offset;
    Spline_ReadRecord_4290F0(g_SplineSlot, offset, 0x6c, rec);
    return rec;
}
RE_HOOK(0x00481480, Spline_Get);

void __fastcall Spline_LoadFile(const char* level)
{
    memset(g_SplineTags, 0x1f, 64 * sizeof(u32));
    memset(g_SplineCache, 0x1f, 64 * sizeof(SplineRecord));
    g_SplineNext = 0;
    char path[80];
    sprintf(path, "%s/spl", level);
    g_SplineLength = gsys_GetResourceLength(g_LevelResGroup, path);
    g_SplineSlot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, path, 0);
    if (g_AppUnk_543418) {
        g_SplineData = NULL;
    } else {
        g_SplineData = gsys_malloc(g_SplineLength, 0);
        gsys_GetData(g_GameThreadId, NULL, g_SplineSlot, 0, g_SplineLength, g_SplineData);
    }
}
RE_HOOK(0x004815A0, Spline_LoadFile);

void __cdecl Spline_CloseFile(void)
{
    gsys_UnloadResource(g_GameThreadId, g_SplineSlot);
}
RE_HOOK(0x004816B0, Spline_CloseFile);

// The segment whose knots enclose `at`: the last one, the next, the first after the last, or found by halving.
s32 __fastcall Spline_FindSegment(const SplineSet* set, SplinePoint* user, f32 at)
{
    const f32* knots = set->knots;
    s32 seg = user->segment;
    if (!(at < knots[seg]) && !(at > knots[seg + 1]))
        return seg;
    s32 num = set->numPoints;
    if (seg == num - 4) {
        if (!(at > knots[1])) {
            user->segment = 0;
            return 0;
        }
    } else if (at > knots[seg + 1] && !(at > knots[seg + 2])) {
        user->segment = seg + 1;
        return seg + 1;
    }
    s32 lo = 0, hi = num - 3;
    if (hi != 1) {
        do {
            s32 mid = (hi - lo) / 2 + lo;
            if (!(at < knots[mid]))
                lo = mid;
            else
                hi = mid;
        } while (lo != hi - 1);
    }
    user->segment = lo;
    return lo;
}
RE_HOOK(0x00480D40, Spline_FindSegment);

// The Chebyshev series of 15 coefficients at x of 0..span.
x87_ret __thiscall Spline_EvalSeries(const f32* coef, f32 span, f32 x)
{
    long double half = (long double)span * 0.5f;
    long double u = ((long double)x - half) / half;
    long double b = 0.0f, before = 0.0f;
    f32 prev = 0.0f;
    for (s32 k = 14; k >= 1; k--) {
        long double n = b * u;
        n = ((n + n) - prev) + coef[k];
        prev = hal_Rounded(b);
        before = b;
        b = n;
    }
    return (long double)coef[0] * 0.5f + (u * b - before);
}
RE_HOOK(0x00480CB0, Spline_EvalSeries);

static inline long double Cubic_Numerator(long double p0, long double p1, long double p2, long double p3,
                                          long double* a, long double* b)
{
    *a = p2 * 3.0f;
    *b = p0 * 3.0f;
    return ((p1 * 3.0f - p0) - *a) + p3;
}

// The point of a uniform cubic B-spline at `at` along it, with the direction, the curvature and the banked up vector.
void __fastcall Spline_Eval(const SplineSet* set, SplinePoint* out, f32 at)
{
    s32 seg = Spline_FindSegment(set, out, at);
    const u8* rec = Spline_Get(set, out, seg);
    const HalVec3* p = (const HalVec3*)rec;
    const f32* knots = set->knots;
    f32 into = hal_Rounded((long double)at - knots[seg]);
    f32 span = hal_Rounded((long double)knots[seg + 1] - knots[seg]);
    f32 u = hal_Rounded((long double)Spline_EvalSeries((const f32*)(rec + 0x30), span, into) * 0.16666667f);

    f32 p0[3] = { p[0].x, p[0].y, p[0].z }, p1[3] = { p[1].x, p[1].y, p[1].z };
    f32 p2[3] = { p[2].x, p[2].y, p[2].z }, p3[3] = { p[3].x, p[3].y, p[3].z };

    f32* pos = &out->pos.x;
    for (s32 i = 0; i < 3; i++) {
        long double a, b;
        long double e = Cubic_Numerator(p0[i], p1[i], p2[i], p3[i], &a, &b);
        long double v = e * u * 6.0f + (b - (long double)p1[i] * 6.0f);
        v = (v + a) * u * 6.0f;
        long double s = i == 0 ? (v + a) - b : v + (a - b);
        pos[i] = hal_Rounded(s * u + (((long double)p1[i] * 4.0f + p2[i]) + p0[i]) * 0.16666667f);
    }

    f32 tan[3];
    for (s32 i = 0; i < 3; i++) {
        long double a, b;
        long double d = Cubic_Numerator(p0[i], p1[i], p2[i], p3[i], &a, &b);
        long double v = (d * u * 3.0f + p2[i]) * 3.0f + (b - (long double)p1[i] * 6.0f);
        v = v * u;
        v = v + v;
        tan[i] = hal_Rounded(v + (a - b) * 0.16666667f);
    }

    long double inv = 1.0f / __builtin_sqrtl(((long double)tan[2] * tan[2] + (long double)tan[1] * tan[1]) +
                                             (long double)tan[0] * tan[0]);
    f32 invR = hal_Rounded(inv);
    f32 inv2 = hal_Rounded(inv * invR);
    long double nx = (long double)invR * tan[0];
    out->fwd.x = hal_Rounded(nx);
    long double nyw = (long double)invR * tan[1];
    f32 ny = hal_Rounded(nyw);
    out->fwd.y = ny;
    f32 nz = hal_Rounded((long double)invR * tan[2]);
    out->fwd.z = nz;
    out->dir.x = hal_Rounded(nx);
    out->dir.z = nz;
    out->dir.y = ny;

    long double qx = 0;
    f32 qy = 0, qz = 0;
    for (s32 i = 0; i < 3; i++) {
        long double a = (long double)p2[i] * 3.0f;
        long double k = (((long double)p0[i] * 3.0f - (long double)p1[i] * 6.0f) + a) * 0.33333334f;
        long double v = ((((long double)p1[i] * 3.0f - p0[i]) - a) + p3[i]) * u * 6.0f + k;
        if (i == 0)
            qx = v;
        else if (i == 1)
            qy = hal_Rounded(v);
        else
            qz = hal_Rounded(v);
    }
    long double dot = (((long double)qz * tan[2] + (long double)qy * tan[1]) + qx * tan[0]) * inv2;
    f32 dx = hal_Rounded(dot * tan[0]);
    f32 dy = hal_Rounded(dot * tan[1]);
    f32 dz = hal_Rounded(dot * tan[2]);
    long double cx = (qx - dx) * inv2;
    out->turn.x = hal_Rounded(cx);
    out->turn.y = hal_Rounded(((long double)qy - dy) * inv2);
    long double cz = ((long double)qz - dz) * inv2;
    out->turn.z = hal_Rounded(cz);

    f32 angle = hal_Rounded(((long double)nz * cx - nx * cz) * out->bank * 0.5f);
    long double s = __builtin_sinl(angle);
    f32 c = hal_Rounded(__builtin_cosl(angle));
    long double y = ny;
    long double nx2 = nx * nx;
    f32 rest = hal_Rounded(1.0f - (long double)c);
    f32 zrest = hal_Rounded((long double)nz * rest);
    f32 xz = hal_Rounded(nx * zrest);
    f32 ys = hal_Rounded(y * s);
    out->up.x = hal_Rounded(((1.0f - nx2) * c + nx2) * nz - ((long double)ys + xz) * nx);
    long double py = (y * nx * rest + (long double)nz * s) * nz;
    long double q = y * zrest - nx * s;
    out->up.y = hal_Rounded(py - q * nx);
    long double nz2 = (long double)nz * nz;
    long double r = ((long double)xz - ys) * nz;
    out->up.z = hal_Rounded(r - ((1.0f - nz2) * c + nz2) * nx);
    hal_VecNormalize(&out->up);
}
RE_HOOK(0x00480600, Spline_Eval);

// The cubic and the rest of the Catmull-Rom polynomial.
static inline void Cubic_Through(long double p0, long double p1, long double p2, long double p3, long double* a,
                                 long double* b)
{
    *a = ((p1 * 3.0f - p0) - p2 * 3.0f) + p3;
    *b = (((p0 + p0) - p1 * 5.0f) + p2 * 4.0f) - p3;
}

// The same for a spline through its control points (Catmull-Rom).
void __fastcall Spline_EvalThrough(const SplineSet* set, SplinePoint* out, f32 at)
{
    s32 seg = Spline_FindSegment(set, out, at);
    const u8* rec = Spline_Get(set, out, seg);
    const HalVec3* p = (const HalVec3*)rec;
    const f32* knots = set->knots;
    f32 into = hal_Rounded((long double)at - knots[seg]);
    f32 span = hal_Rounded((long double)knots[seg + 1] - knots[seg]);
    f32 u = hal_Rounded((long double)Spline_EvalSeries((const f32*)(rec + 0x30), span, into) * 0.5f);

    f32 p0[3] = { p[0].x, p[0].y, p[0].z }, p1[3] = { p[1].x, p[1].y, p[1].z };
    f32 p2[3] = { p[2].x, p[2].y, p[2].z }, p3[3] = { p[3].x, p[3].y, p[3].z };

    f32* pos = &out->pos.x;
    for (s32 i = 0; i < 3; i++) {
        long double a, b;
        Cubic_Through(p0[i], p1[i], p2[i], p3[i], &a, &b);
        long double v = a * u;
        v = ((v + v) + b) * u;
        v = v + v;
        pos[i] = hal_Rounded(((v + p2[i]) - p0[i]) * u + p1[i]);
    }

    f32 tan[3];
    long double tanZ = 0;
    for (s32 i = 0; i < 3; i++) {
        long double a, b;
        Cubic_Through(p0[i], p1[i], p2[i], p3[i], &a, &b);
        long double v = (a * u * 3.0f + b) * u;
        v = v + v;
        long double t = v + ((long double)p2[i] - p0[i]) * 0.5f;
        tan[i] = hal_Rounded(t);
        if (i == 2)
            tanZ = t;
    }

    long double inv = 1.0f / __builtin_sqrtl((tanZ * tan[2] + (long double)tan[1] * tan[1]) +
                                             (long double)tan[0] * tan[0]);
    f32 invR = hal_Rounded(inv);
    f32 inv2 = hal_Rounded(inv * invR);
    long double nx = (long double)invR * tan[0];
    out->fwd.x = hal_Rounded(nx);
    long double nyw = (long double)invR * tan[1];
    f32 ny = hal_Rounded(nyw);
    out->fwd.y = ny;
    f32 nz = hal_Rounded((long double)invR * tan[2]);
    out->fwd.z = nz;
    out->dir.x = hal_Rounded(nx);
    out->dir.z = nz;
    out->dir.y = ny;

    long double qx = 0, qzw = 0;
    f32 qy = 0, qz = 0;
    for (s32 i = 0; i < 3; i++) {
        long double a, b;
        Cubic_Through(p0[i], p1[i], p2[i], p3[i], &a, &b);
        long double v = a * u * 6.0f + b;
        if (i == 0)
            qx = v;
        else if (i == 1)
            qy = hal_Rounded(v);
        else {
            qzw = v;
            qz = hal_Rounded(v);
        }
    }
    long double dot = ((qzw * tan[2] + (long double)qy * tan[1]) + qx * tan[0]) * inv2;
    f32 dx = hal_Rounded(dot * tan[0]);
    f32 dy = hal_Rounded(dot * tan[1]);
    f32 dz = hal_Rounded(dot * tan[2]);
    long double cx = (qx - dx) * inv2;
    out->turn.x = hal_Rounded(cx);
    out->turn.y = hal_Rounded(((long double)qy - dy) * inv2);
    long double cz = ((long double)qz - dz) * inv2;
    out->turn.z = hal_Rounded(cz);

    f32 angle = hal_Rounded(((long double)nz * cx - nx * cz) * out->bank * 0.5f);
    long double s = __builtin_sinl(angle);
    f32 c = hal_Rounded(__builtin_cosl(angle));
    long double y = ny;
    long double nx2 = nx * nx;
    long double restw = 1.0f - (long double)c;
    f32 rest = hal_Rounded(restw);
    long double zw = restw * nz;
    f32 zrest = hal_Rounded(zw);
    f32 xz = hal_Rounded(zw * nx);
    f32 ys = hal_Rounded(y * s);
    out->up.x = hal_Rounded(((1.0f - nx2) * c + nx2) * nz - ((long double)ys + xz) * nx);
    long double py = ((long double)rest * y * nx + (long double)nz * s) * nz;
    long double q = y * zrest - nx * s;
    out->up.y = hal_Rounded(py - q * nx);
    long double nz2 = (long double)nz * nz;
    long double r = ((long double)xz - ys) * nz;
    out->up.z = hal_Rounded(r - ((1.0f - nz2) * c + nz2) * nx);
    hal_VecNormalize(&out->up);
}
RE_HOOK(0x00480E50, Spline_EvalThrough);
