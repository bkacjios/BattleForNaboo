// What to draw of the ground: which squares the view covers, row by row, in two levels of detail, and the pieces of
// 8 x 2 squares that are drawn for them.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "world/terrain.h"
#include "world/terrain_local.h"
#include "world/terrain_draw.h"
#include <math.h>

#define g_OptionFlags2  RE_GLOBAL(0x00543078, u32)
#define g_Gravity       RE_GLOBAL(0x005423F0, f32)
RE_VAR(0x0054A114, s8* P32, g_WaveTable);
#define g_WaveX         RE_GLOBAL(0x0054A118, f32)
#define g_WaveZ         RE_GLOBAL(0x0054A11C, f32)
#define g_Pulse         RE_GLOBAL(0x00549E84, f32)
RE_VAR(0x00549E98, u16* P32, g_CornerOrder);

#define g_CameraRow     RE_ARRAY(0x00549E28, s32)               // [2] by level of detail: row of the camera in the lists
#define g_Columns       RE_ARRAY(0x00549E30, DrawSpan)          // [2] columns the view covers in all
#define g_EyeX          RE_GLOBAL(0x00549E48, f32)              // the camera, in squares
#define g_EyeZ          RE_GLOBAL(0x00549E4C, f32)
#define g_FirstRow      RE_ARRAY(0x00549E5C, s32)               // [2] rows to draw: the first is the farthest ahead
#define g_LastRow       RE_ARRAY(0x00549EC4, s32)               // [2]
#define g_EyeCellX      RE_GLOBAL(0x00549EF0, s32)
#define g_EyeCellZ      RE_GLOBAL(0x00549EF4, s32)
RE_VAR(0x00549E94, DrawSpan* P32, g_SpansNear);   // by row: squares to draw
RE_VAR_DEF(0x00549E94, 4, DrawSpan* P32, g_SpansNear);
RE_VAR(0x00549E64, DrawSpan* P32, g_SpansWater);   // the part of them that is near enough for waves
RE_VAR_DEF(0x00549E64, 4, DrawSpan* P32, g_SpansWater);
RE_VAR(0x00549EBC, DrawSpan* P32[2], g_SpansFar);         // [2] double squares, left and right of the near ones
RE_VAR_DEF(0x00549EBC, 0x8, DrawSpan* P32[2], g_SpansFar);
// The circle being walked: distances of the edges of a span from the camera, and their squares.
#define g_CircleRadius2 RE_GLOBAL(0x00549E80, f32)
#define g_CircleZ       RE_GLOBAL(0x00549EE0, f32)
#define g_CircleFirst2  RE_GLOBAL(0x00549EE4, f32)
#define g_CircleLast2   RE_GLOBAL(0x00549EE8, f32)
#define g_CircleFirstX  RE_GLOBAL(0x00549EF8, f32)
#define g_CircleLastX   RE_GLOBAL(0x00549EFC, f32)

#define PAIR(low, high) ((u32)(high) << 16 | ((low) & 0xffff))

static const DrawSpan kNoSpan = { 0x1000, 0 };

static inline s32 FloorOf(f32 v)                                // whole numbers below 0 go one further
{
    return v >= 0.0f ? (s32)v : (s32)v - 1;
}
static inline s16 Min16(s16 a, s16 b) { return a < b ? a : b; }
static inline s16 Max16(s16 a, s16 b) { return a > b ? a : b; }

static inline DrawSpan Join(DrawSpan a, DrawSpan b)
{
    if (a.first > a.last)
        return b;
    if (b.first <= b.last) {
        a.first = Min16(a.first, b.first);
        a.last = Max16(a.last, b.last);
    }
    return a;
}

static inline void Clip(DrawSpan* s, DrawSpan to)
{
    s->first = Max16(s->first, to.first);
    s->last = Min16(s->last, to.last);
}

void __fastcall Draw_SetGround(u8* P32* dl, const u16* cornerOrder, s32 eyeX, s32 eyeZ, u32 fadeStart, s32 fadeStartHi,
                               u32 fadeSlope, s32 fadeSlopeHi, u32 fogStart, s32 fogStartHi, u32 fogSlope,
                               s32 fogSlopeHi, u32 farStart, s32 farStartHi, u32 farSlope, s32 farSlopeHi, u8 fogR,
                               u8 fogG, u8 fogB, u8 farR, u8 farG, u8 farB, s32 fogMax, s32 farMax, u32 sink,
                               s32 sinkHi)
{
    (void)dl, (void)cornerOrder;
    g_DrawEyeX = eyeX;
    g_DrawEyeZ = eyeZ;
    g_DrawFadeStart = PAIR(fadeStart, fadeStartHi);
    g_DrawFadeSlope = PAIR(fadeSlope, fadeSlopeHi);
    g_DrawFogStart = PAIR(fogStart, fogStartHi);
    g_DrawFogSlope = PAIR(fogSlope, fogSlopeHi);
    g_DrawFarStart = PAIR(farStart, farStartHi);
    g_DrawFarSlope = PAIR(farSlope, farSlopeHi);
    g_DrawFogRgb[0] = fogR;
    g_DrawFogRgb[1] = fogG;
    g_DrawFogRgb[2] = fogB;
    g_DrawFogRgb[3] = 0xff;
    g_DrawFarRgb[0] = farR;
    g_DrawFarRgb[1] = farG;
    g_DrawFarRgb[2] = farB;
    g_DrawFarRgb[3] = 0xff;
    g_DrawFogMax = fogMax;
    g_DrawFarMax = farMax;
    g_DrawSink = PAIR(sink, sinkHi);
}
RE_HOOK(0x0047A820, Draw_SetGround);

// For each level of detail.
void __fastcall Draw_SetDetail(u8* P32* dl, s16 stride, u8 step, u8 step2, u16 lift, u32 start, s32 startHi, u32 slope,
                               s32 slopeHi)
{
    (void)dl, (void)step2;
    g_DrawStep = step;
    g_DrawLift = lift;
    g_DrawStride = stride >> 2;
    g_DrawBlend[0] = PAIR(start, startHi);
    g_DrawBlend[1] = PAIR(slope, slopeHi);
}
RE_HOOK(0x0047A9B0, Draw_SetDetail);

// The same for water; empty in this version.
void __fastcall Draw_SetWaterDetail(u8* P32* dl, s16 stride, u8 step, u8 step2, u16 lift, u32 start, s32 startHi,
                                    u32 slope, s32 slopeHi)
{
    (void)dl, (void)stride, (void)step, (void)step2, (void)lift, (void)start, (void)startHi, (void)slope, (void)slopeHi;
}
RE_HOOK(0x0047AAD0, Draw_SetWaterDetail);

// Most of it was given to Draw_SetGround already.
void __fastcall Draw_SetWater(u8* P32* dl, u8 phaseX, u8 phaseZ, s32 level, const u16* cornerOrder, s32 eyeX, s32 eyeZ,
                              s8* waves, u32 fadeStart, s32 fadeStartHi, u32 fadeSlope, s32 fadeSlopeHi, u32 fogStart,
                              s32 fogStartHi, u32 fogSlope, s32 fogSlopeHi, u32 farStart, s32 farStartHi, u32 farSlope,
                              s32 farSlopeHi, u8 fogR, u8 fogG, u8 fogB, u8 farR, u8 farG, u8 farB, s32 fogMax,
                              s32 farMax, u32 waveX, s32 waveXHi, u32 waveZ, s32 waveZHi, u32 sink, s32 sinkHi)
{
    (void)dl, (void)cornerOrder, (void)eyeX, (void)eyeZ, (void)fadeStart, (void)fadeStartHi, (void)fadeSlope;
    (void)fadeSlopeHi, (void)fogStart, (void)fogStartHi, (void)fogSlope, (void)fogSlopeHi, (void)farStart;
    (void)farStartHi, (void)farSlope, (void)farSlopeHi, (void)fogR, (void)fogG, (void)fogB, (void)farR, (void)farG;
    (void)farB, (void)fogMax, (void)farMax, (void)sink, (void)sinkHi;
    g_DrawPhaseX = phaseX;
    g_DrawPhaseZ = phaseZ;
    g_DrawLevel = level;
    g_DrawRest = (level + 0xff) & 0xff00;
    g_DrawWaves = waves;
    g_DrawWaveX = PAIR(waveX, waveXHi);
    g_DrawWaveZ = PAIR(waveZ, waveZHi);
}
RE_HOOK(0x0047AA30, Draw_SetWater);

// A ramp over the squared distance between two distances, in 16.16: where it starts, and what it gains.
// Quirk: a steep one overflows; the low half is kept.
void __fastcall Terrain_Ramp(s32 sign, s32 amount, f32 from, f32 to, s32* start, s32* startHi, s32* slope, s32* slopeHi)
{
    const long double from2 = (long double)from * from;
    *start = (s32)(s64)(from2 * 65536.0f);
    *startHi = *start >> 16;
    *slope = (s32)(s64)(amount / ((long double)to * to - from2) * (sign << 16));
    *slopeHi = *slope >> 16;
}
RE_HOOK(0x004717D0, Terrain_Ramp);

void __thiscall Terrain_SetDraw(const u8* draw, f32 dt)
{
    const s32 eyeX = (s32)(((long double)g_EyeX - g_EyeCellX) * 65536.0f);
    const s32 eyeZ = (s32)(((long double)g_EyeZ - g_EyeCellZ) * 65536.0f);
    s32 fade[4], sink[4], fog[4], far[4], amount, farAmount;
    u8 rgb[4], farRgb[4];
    f32 start, end;
    Terrain_Ramp(-1, 0x7fff, RE_AT(draw + 0x98, f32), RE_AT(draw + 0x94, f32), &fade[0], &fade[1], &fade[2], &fade[3]);
    Terrain_Ramp(1, 0x7fff, 0.0f, hal_Rounded((long double)g_MapScaleX * RE_AT(draw + 0xa8, f32) * g_Gravity * 0.25f + 5.0f),
                 &sink[0], &sink[1], &sink[2], &sink[3]);
    Fog_Update(rgb, farRgb, &start, &end, &amount, &farAmount, dt);
    Terrain_Ramp(-1, amount, 0.0f, hal_Rounded((long double)g_MapScaleX * g_Gravity * start * 0.25f), &fog[0], &fog[1], &fog[2],
                 &fog[3]);
    Terrain_Ramp(-1, farAmount, 0.0f, hal_Rounded((long double)g_MapScaleX * g_Gravity * end * 0.25f), &far[0], &far[1], &far[2],
                 &far[3]);
    Draw_SetGround(&g_GroundDL, g_CornerOrder, eyeX, eyeZ, fade[0], fade[1], fade[2], fade[3], fog[0], fog[1], fog[2],
                   fog[3], far[0], far[1], far[2], far[3], rgb[0], rgb[1], rgb[2], farRgb[0], farRgb[1], farRgb[2],
                   amount, farAmount, sink[2], sink[3]);
    if (g_SecondPass) {
        const WaterDef* w = g_Map->water;
        const s32 waveX = (s32)(((long double)w->waveX + w->waveX) * 65536.0f);
        const s32 waveZ = (s32)(((long double)w->waveZ + w->waveZ) * 65536.0f);
        Draw_SetWater(&g_WaterDL, (u8)(s32)g_WaveX, (u8)(s32)g_WaveZ, (s32)(((long double)w->height + 128.0f) * 256.0f),
                      g_CornerOrder, eyeX, eyeZ, g_WaveTable, fade[0], fade[1], fade[2], fade[3], fog[0], fog[1],
                      fog[2], fog[3], far[0], far[1], far[2], far[3], rgb[0], rgb[1], rgb[2], farRgb[0], farRgb[1],
                      farRgb[2], amount, farAmount, waveX, waveX >> 16, waveZ, waveZ >> 16, sink[2], sink[3]);
    }
}
RE_HOOK(0x00471410, Terrain_SetDraw);

void __fastcall Terrain_SetDetail(const u8* draw, s32 lod)
{
    const s32 step = 1 << lod;
    s32 lift = lod == 1 ? 0xd000 : 0xb000;
    if (g_OptionFlags2 & 1)
        lift = (s32)((long double)lift * g_Pulse);
    const long double diagonal = sqrtl(2.0);
    const s32 amount = lod >= 1 ? 0 : 0x7fff;
    s32 blend[4];
    Terrain_Ramp(-1, amount, hal_Rounded(diagonal * step + RE_AT(draw + 0x9c + lod * 4, f32)), RE_AT(draw + 0xa0 + lod * 4, f32),
                 &blend[0], &blend[1], &blend[2], &blend[3]);
    Draw_SetDetail(&g_GroundDL, g_VertexStride[lod] << 2, step, step * step, lift, blend[0], blend[1], blend[2],
                   blend[3]);
    if (lod == 0 && g_SecondPass) {
        Terrain_Ramp(-1, amount, 5.0f, 7.0f, &blend[0], &blend[1], &blend[2], &blend[3]);
        Draw_SetWaterDetail(&g_WaterDL, g_VertexStride[0] << 2, step, step * step, lift, blend[0], blend[1], blend[2],
                            blend[3]);
    }
}
RE_HOOK(0x00471860, Terrain_SetDetail);

// Starts walking down the rows of a circle around the camera; the span starts empty, at the camera.
void __fastcall Circle_Start(DrawSpan* span, s32 lod, f32 radius)
{
    const s32 step = 1 << lod, column = g_EyeCellX & ~(step - 1), rows = g_CameraRow[0] - g_FirstRow[0] + 1;
    const f32 half = step * 0.5f;
    g_CircleFirstX = hal_Rounded((long double)column - half - g_EyeX);
    g_CircleLastX = hal_Rounded((long double)half + column - g_EyeX);
    const long double z = ((long double)rows - half) - ((long double)g_EyeZ - g_EyeCellZ);
    g_CircleZ = hal_Rounded(z);
    const long double z2 = z * g_CircleZ;
    g_CircleFirst2 = hal_Rounded((long double)g_CircleFirstX * g_CircleFirstX + z2);
    g_CircleLast2 = hal_Rounded((long double)g_CircleLastX * g_CircleLastX + z2);
    g_CircleRadius2 = hal_Rounded((long double)radius * radius);
    span->first = column;
    span->last = column - 1;
}
RE_HOOK(0x00471F60, Circle_Start);

// The columns of the next row that are within the circle.
void __fastcall Circle_NextRow(DrawSpan* span, s32 lod)
{
    const s32 step = 1 << lod, column = g_EyeCellX & ~(step - 1);
    const f32 step2 = step * step, twice = step + step;
    while (g_CircleFirst2 < g_CircleRadius2) {
        g_CircleFirst2 = hal_Rounded(g_CircleFirst2 - ((long double)twice * g_CircleFirstX - step2));
        g_CircleFirstX = hal_Rounded((long double)g_CircleFirstX - step);
        span->first -= step;
    }
    while (span->first < column) {
        const long double d = (long double)twice * g_CircleFirstX + step2 + g_CircleFirst2;
        if (d < g_CircleRadius2)
            break;
        g_CircleFirst2 = hal_Rounded(d);
        g_CircleFirstX = hal_Rounded((long double)step + g_CircleFirstX);
        span->first += step;
    }
    while (g_CircleLast2 < g_CircleRadius2) {
        g_CircleLast2 = hal_Rounded((long double)twice * g_CircleLastX + step2 + g_CircleLast2);
        g_CircleLastX = hal_Rounded((long double)step + g_CircleLastX);
        span->last += step;
    }
    while (span->last >= column) {
        const long double d = g_CircleLast2 - ((long double)twice * g_CircleLastX - step2);
        if (d < g_CircleRadius2)
            break;
        g_CircleLast2 = hal_Rounded(d);
        g_CircleLastX = hal_Rounded((long double)g_CircleLastX - step);
        span->last -= step;
    }
    const long double down = (long double)twice * g_CircleZ - step2;
    g_CircleFirst2 = hal_Rounded(g_CircleFirst2 - down);
    g_CircleLast2 = hal_Rounded(g_CircleLast2 - down);
    g_CircleZ = hal_Rounded((long double)g_CircleZ - step);
}
RE_HOOK(0x00472080, Circle_NextRow);

// Puts one side of the outline on its next edge. The two ratios say how much of the edge's square is left in x and z.
void __fastcall Outline_NextEdge(s32 side, const s32* outline, const f32 (*points)[2], f32* leftX, f32* leftZ,
                                 f32* stepX, f32* stepZ, s32* column, s32* before, s32* row, s32* right, s32* edge)
{
    if (edge[side] == -1) {
        edge[side] = outline[1 - side];
        before[side] = FloorOf(points[edge[side]][0]);
        column[side] = before[side];
        *row = FloorOf(points[edge[side]][1]);
    }
    const s32 at = edge[side], next = side ? at + 1 : edge[0] - 1;
    edge[side] = next;
    if (at == outline[2]) {
        stepZ[side] = 0.0f;
        leftZ[side] = 0.0f;
        leftX[side] = 0.0f;
        return;
    }
    const f32 x = points[at][0], z = points[at][1];
    const long double dx = (long double)points[next][0] - x;
    const f32 dz = hal_Rounded((long double)points[next][1] - z);
    const s32 toRight = dx > 0.0f;
    if (toRight != right[side]) {
        before[side] = column[side];
        right[side] = toRight;
    }
    if (dx == 0.0f) {
        stepX[side] = 0.0f;
        leftX[side] = 1.0f;
    } else {
        const long double k = 1.0f / dx;
        stepX[side] = hal_Rounded(k);
        leftX[side] = hal_Rounded(((long double)(column[side] + toRight) - x) * k);
    }
    if (dz == 0.0f) {
        stepZ[side] = 0.0f;
        leftZ[side] = 1.0f;
    } else {
        const long double k = 1.0f / (long double)dz;
        stepZ[side] = hal_Rounded(k);
        const long double t = ((long double)*row - z) * k;
        leftZ[side] = t < 1.0f ? hal_Rounded(t) : 1.0f;
    }
    stepX[side] = fabsf(stepX[side]);
    stepZ[side] = fabsf(stepZ[side]);
}
RE_HOOK(0x004727C0, Outline_NextEdge);

// Splits the rows of the near list: what is within the second circle stays, what is outside goes to the far lists, as
// double squares. Rows are taken in pairs.
void __fastcall Terrain_SplitSpans(const u8* draw)
{
    DrawSpan all = kNoSpan, circle;
    s32 k = 3, side = 1, empty[2] = { 0, 0 };
    Circle_Start(&circle, 1, hal_Rounded(sqrtl(2.0) + RE_AT(draw + 0xa0, f32)));
    for (s32 row = g_FirstRow[0]; row <= g_LastRow[0]; row += 2, k++) {
        Circle_NextRow(&circle, 1);
        all = Join(all, circle);
        DrawSpan* near = &g_SpansNear[row];
        const DrawSpan both = Join(near[0], near[1]);
        Clip(&near[0], circle);
        Clip(&near[1], circle);
        DrawSpan* left = &g_SpansFar[0][k];
        DrawSpan* right = &g_SpansFar[1][k];
        left->first = Min16(both.first, circle.first);
        left->last = circle.first - 1;
        right->first = circle.last + 1;
        right->last = Max16(both.last, circle.last);
        Clip(left, both);
        Clip(right, both);
        left->first >>= 1;
        left->last >>= 1;
        right->first >>= 1;
        right->last >>= 1;
        if (row == g_CameraRow[0] || row + 1 == g_CameraRow[0]) {
            g_CameraRow[1] = k;
            side = 0;
        } else {
            const DrawSpan* s = &g_SpansNear[row + side];
            if (s->first > s->last)
                empty[side] += 2;
        }
    }
    for (s32 i = 0; i < 3; i++) {
        g_SpansFar[0][2 - i] = kNoSpan;
        g_SpansFar[0][k + i] = kNoSpan;
        g_SpansFar[1][2 - i] = kNoSpan;
        g_SpansFar[1][k + i] = kNoSpan;
    }
    g_FirstRow[1] = (u32)(g_EyeCellZ - g_FirstRow[0] + g_CameraRow[0]) >> 1 & 1;
    g_LastRow[1] = (g_EyeCellZ - g_LastRow[0] + g_CameraRow[0]) & 2 ? k + 1 : k;
    const s32 above = (empty[1] - 2) & ~2, below = (empty[0] - 2) & ~2;
    g_FirstRow[0] += above > 0 ? above : 0;
    g_LastRow[0] -= below > 0 ? below : 0;
    g_Columns[1].first = g_Columns[0].first >> 1;
    g_Columns[1].last = g_Columns[0].last >> 1;
    g_Columns[0] = all;
}
RE_HOOK(0x00472320, Terrain_SplitSpans);

// Goes down the outline of the view, a polygon in squares, and notes the columns of each row.
void __fastcall Terrain_FindSpans(const u8* draw, const s32* outline, const f32 (*points)[2])
{
    s32 edge[2] = { -1, -1 }, column[2] = { 0, 0 }, before[2], right[2] = { 0, 0 }, at = 0;
    f32 leftX[2] = { 1.0f, 1.0f }, leftZ[2] = { 1.0f, 1.0f }, stepX[2] = { 0.0f, 0.0f }, stepZ[2] = { 0.0f, 0.0f };
    s32 top = FloorOf(points[outline[1]][1]);
    s32 bottom = FloorOf(points[outline[2]][1]);
    g_FirstRow[0] = 3;
    g_CameraRow[0] = top - g_EyeCellZ + 3;
    DrawSpan circle;
    Circle_Start(&circle, 0, hal_Rounded(sqrtl(2.0) * 0.5f + RE_AT(draw + 0x94, f32)));
    const s32 end = top - bottom + 4;
    s32 row = 3;
    for (; row < end; row++) {
        before[0] = column[0];
        before[1] = column[1];
        for (s32 i = 0; i < 2; i++) {
            for (;;) {
                if (leftX[i] < leftZ[i]) {
                    const s32 step = right[i] * 2 - 1;
                    long double x;
                    do {
                        x = (long double)leftX[i] + stepX[i];
                        column[i] += step;
                        leftX[i] = hal_Rounded(x);
                    } while (x < leftZ[i]);
                }
                if (leftX[i] < 1.0f || leftZ[i] < 1.0f)
                    break;
                Outline_NextEdge(i, outline, points, leftX, leftZ, stepX, stepZ, column, before, &at, right, edge);
            }
        }
        DrawSpan* s = &g_SpansNear[row];
        s->first = before[0] < column[0] ? before[0] : column[0];
        s->last = before[1] > column[1] ? before[1] : column[1];
        Circle_NextRow(&circle, 0);
        g_SpansWater[row] = circle;
        Clip(s, g_Columns[0]);
        Clip(&g_SpansWater[row], *s);
        for (s32 i = 0; i < 2; i++) {
            const long double z = (long double)stepZ[i] + leftZ[i];
            leftZ[i] = z < 1.0f ? hal_Rounded(z) : 1.0f;
        }
        at--;
    }

    s32 first = top - g_Map->rows + 4;                          // rows outside the map
#ifdef RE_ENHANCEMENTS
    first = first <= 3 ? 3 : first < GROUND_SPAN_ROWS - 8 ? first : GROUND_SPAN_ROWS - 8;
#else
    first = first <= 3 ? 3 : first < 100 ? first : 100;
#endif
    s32 last = top + 3 < row - 1 ? top + 3 : row - 1;
    if (last <= 0)
        last = 0;
    for (s32 i = 0; i < 3; i++) {
        g_SpansNear[first - 1 - i] = kNoSpan;
        g_SpansNear[last + 1 + i] = kNoSpan;
        g_SpansWater[first - 1 - i] = kNoSpan;
        g_SpansWater[last + 1 + i] = kNoSpan;
    }
    if (top >= g_Map->rows - 1)
        top = g_Map->rows - 1;
    if (bottom <= 0)
        bottom = 0;
    g_FirstRow[0] = top & 1 ? first - 2 : first - 3;
    g_LastRow[0] = bottom & 1 ? last + 2 : last + 1;
    Terrain_SplitSpans(draw);
}
RE_HOOK(0x00471A10, Terrain_FindSpans);

// Which of 8 columns, from `column` on or back, are in a span; the first one is the highest bit.
u32 __fastcall Span_Mask(s32 column, const DrawSpan* span, s32 step)
{
    if (span->first > span->last)
        return 0;
    u32 mask = 0;
    for (s32 i = 0; i < 8; i++, column += step)
        mask = mask << 1 | (column >= span->first && column <= span->last);
    return mask;
}
RE_HOOK(0x00471370, Span_Mask);

// The squares under water among the 8 of `squares` in each of two rows.
void __fastcall Water_Mask(u8 right, u8 up, s32 x, s32 z, const u32* squares, u32* out)
{
    const WaterDef* w = g_Map->water;
    out[1] = 0;
    out[0] = 0;
    s32 second = up;
    for (s32 i = 0; i < 2; i++, second ^= 1) {
        const u16* row = &w->rows[z + second];
        const s32 count = row[1] - row[0];
        const WaterSpan* s = &w->spans[row[0]];
        s32 column = x;
        if (count == 0)
            continue;
        if (right) {
            s32 k = 0;
            for (u32 bit = 0x80; bit; bit >>= 1, column++) {
                if (!(squares[i] & bit))
                    continue;
                while (k < count && column > s[k].last)
                    k++;
                if (k == count)
                    break;
                if (column >= s[k].first)
                    out[i] |= bit;
            }
        } else {
            s32 k = count - 1;
            for (u32 bit = 0x80; bit; bit >>= 1, column--) {
                if (!(squares[i] & bit))
                    continue;
                while (k >= 0 && column < s[k].first)
                    k--;
                if (k < 0)
                    break;
                if (column <= s[k].last)
                    out[i] |= bit;
            }
        }
    }
}
RE_HOOK(0x0047A2B0, Water_Mask);

void __fastcall Mask_Both(s32 step, u8 up, s32 x, s32 z, u32* a, u32* b)
{
    (void)step, (void)up, (void)x, (void)z;
    b[0] &= a[0];
    b[1] &= a[1];
    a[0] &= b[0];
    a[1] &= b[1];
}
RE_HOOK(0x004713C0, Mask_Both);

static inline DrawSpan ClipFrom(DrawSpan s, DrawSpan to, s32 origin)
{
    Clip(&s, to);
    s.first -= origin;
    s.last -= origin;
    return s;
}

static inline s32 AtLeast2(s32 n) { return n < 2 ? 0 : n; }

// Draws the pieces of 8 columns, two rows at a time, away from the camera or towards it.
void __fastcall Terrain_DrawColumn(u8 right, u8 up, s32 row, s32 x, s32 z, s32 lod, s32 eyeX, s32 eyeZ, s32 cellZ,
                                   s32 ring, const DrawSpan* columns, const DrawSpan* spans, u32* vertices)
{
    const s32 step = 1 << lod, stepX = right ? 1 : -1, rows = up ? 2 : -2;
    const s32 before = up ? 2 : -1, after = up ? 3 : -2, buffers = up ? 0 : 3, odd = cellZ & 1;
    s32 end, buffer = buffers;
    if (up) {
        end = g_CameraRow[lod] - odd;
        if (end >= g_LastRow[lod])
            end = g_LastRow[lod];
    } else {
        end = g_CameraRow[lod] - odd + 1;
        if (end <= g_FirstRow[lod])
            end = g_FirstRow[lod];
    }
    const s32 origin = columns->first & ~1;
    while (up ? row <= end : row >= end) {
        const DrawSpan s0 = ClipFrom(spans[row], *columns, origin), s1 = ClipFrom(spans[row + 1], *columns, origin);
        const DrawSpan s2 = ClipFrom(spans[row + before], *columns, origin);
        const DrawSpan s3 = ClipFrom(spans[row + after], *columns, origin);
        DrawSpan all = Join(s0, s1);
        const s32 start = (right ? all.first : all.last) & 0xf;
        all = Join(Join(all, s2), s3);
        if (all.first <= all.last) {
            const s32 first = all.first & ~1;
            const s16 last = (all.last + 2) & ~1;
            s32 firstA, firstB, countA, countB;
            const s32 inner = Min16(s0.first, s1.first) & ~1, innerCount = Max16(s0.last, s1.last) - inner + 2;
            if (up) {
                firstA = inner;
                countA = innerCount;
                firstB = first;
                countB = last - first + 1;
            } else {
                firstA = first;
                countA = last - first + 1;
                firstB = inner;
                countB = innerCount;
            }
            countA = AtLeast2(countA);
            countB = AtLeast2(countB);
            // [0] the row nearer to the end of the walk
            u32 squares[2] = { Span_Mask(start, &s0, stepX), Span_Mask(start, &s1, stepX) }, blend[2] = { 0, 0 };
            if (lod == 0) {
                const DrawSpan w0 = ClipFrom(g_SpansWater[row], *columns, origin);
                const DrawSpan w1 = ClipFrom(g_SpansWater[row + 1], *columns, origin);
                blend[0] = Span_Mask(start, &w0, stepX);
                blend[1] = Span_Mask(start, &w1, stepX);
            }
            if (!up) {
                u32 t = squares[0];
                squares[0] = squares[1];
                squares[1] = t;
                t = blend[0];
                blend[0] = blend[1];
                blend[1] = t;
            }
            u32* unlit = vertices + (lod == 0 ? g_NumVertices : 0);
            Ground_DrawPiece(&g_GroundDL, start, 0x8000, buffer, step * (x + first) - eyeX, stepX, step * z - eyeZ,
                             firstA, countA, firstB, countB, blend[0], squares[0], blend[1], squares[1], first,
                             vertices, last, unlit);
            if (lod == 0 && g_SecondPass) {
                const s32 mapZ = g_CameraRow[0] - row + cellZ - 1;
                u32 water[2];
                Water_Mask(right, up, start + origin, mapZ, squares, water);
                if (water[0] | water[1])
                    Mask_Both(stepX, up, start + origin, mapZ, water, blend);
                const s32 at = vertices - g_Vertices[0];
                Water_DrawPiece(&g_WaterDL, start, 0x8000, buffer, x + first, stepX, z, firstA, countA, firstB, countB,
                                blend[0], water[0], blend[1], water[1], first, g_WaterVertices[0] + at, last,
                                g_WaterColours + at);
            }
        }
        buffer = (buffer + 1) % 3 + buffers;
        z -= rows;
        ring -= rows;
        vertices += g_VertexStride[lod] * rows;
        if (ring == -1)
            vertices -= g_VertexStride[0] * g_VertexStride[0];
        else if (ring == 0)
            vertices += g_VertexStride[0] * g_VertexStride[0];
        row += rows;
    }
}
RE_HOOK(0x00470A30, Terrain_DrawColumn);

// Both halves of 8 columns, from the edges of the view to the camera. An odd camera row puts the upper one first.
void __fastcall Terrain_DrawColumns(u8 right, s32 lod, s32 x, s32 firstZ, s32 lastZ, s32 eyeX, s32 eyeZ, s32 cellZ,
                                    s32 firstRing, s32 lastRing, const DrawSpan* columns, const DrawSpan* spans,
                                    u32* firstVertices, u32* lastVertices)
{
    for (s32 i = 0; i < 2; i++) {
        if (i == !(cellZ & 1))
            Terrain_DrawColumn(right, 1, g_FirstRow[lod], x, firstZ, lod, eyeX, eyeZ, cellZ, firstRing, columns, spans,
                               firstVertices);
        else
            Terrain_DrawColumn(right, 0, g_LastRow[lod], x, lastZ, lod, eyeX, eyeZ, cellZ, lastRing, columns, spans,
                               lastVertices);
    }
}
RE_HOOK(0x004708D0, Terrain_DrawColumns);

// The far ground, then the near one; of each what is left of the camera, from the edge inwards, then the right.
void __thiscall Terrain_DrawGround(const u8* draw, f32 dt)
{
    Terrain_SetDraw(draw, dt);
    for (s32 lod = 1; lod >= 0; lod--) {
        const s32 cellX = g_EyeCellX >> lod, cellZ = g_EyeCellZ >> lod;
        const s32 eyeX = g_EyeCellX - (cellX << lod), eyeZ = g_EyeCellZ - (cellZ << lod);
        Terrain_SetDetail(draw, lod);
        const s32 odd = cellX & 1, evenUp = cellX + odd, evenDown = cellX - odd;
        const s32 firstZ = g_CameraRow[lod] - g_FirstRow[lod] - 1, lastZ = g_CameraRow[lod] - g_LastRow[lod];
        const s32 between = (g_LastRow[lod] - g_FirstRow[lod] - 1) * g_VertexStride[lod];
        const s32 window = lod == 0 && g_LowMemory;
        s32 firstRing = 100, lastRing = 100;
        s32 i = -((evenUp - g_Columns[lod].first + 7) & ~7);
        u32 *first, *last, *firstLeft = NULL, *lastLeft = NULL;
        const s32 cells = g_VertexStride[0] / 4, half = cells / 2;
        if (window) {
            const s32 column = (cellX & 3) + half * 4 + odd + i;
            const s32 rowsDown = half * 4 - (cellZ & 3) - firstZ + 2;
            firstRing = (half + g_RingRow[0]) % cells * 4 - rowsDown + 3;
            lastRing = g_FirstRow[0] - g_LastRow[0] + firstRing + 1;
            first = g_RingBase[0] + g_VertexStride[0] * rowsDown + column;
            last = first + between;
            if (firstRing < 0)
                first -= g_VertexStride[0] * g_VertexStride[0];
            if (lastRing < 0)
                last -= g_VertexStride[0] * g_VertexStride[0];
            firstLeft = first - column;
            lastLeft = last - column;
        } else {
            first = g_Vertices[lod] + ((g_Map->rows >> lod) - firstZ - cellZ - 1) * g_VertexStride[lod] + i + evenUp;
            last = first + between;
        }
        const DrawSpan* spans = lod == 0 ? g_SpansNear : g_SpansFar[0];
        DrawSpan columns;
        for (; i < 0; i += 8, first += 8, last += 8) {
            columns.first = evenUp + i;
            columns.last = evenUp + i + 7 < cellX - 1 ? evenUp + i + 7 : cellX - 1;
            Terrain_DrawColumns(1, lod, i + odd, firstZ, lastZ, eyeX, eyeZ, cellZ, firstRing, lastRing, &columns, spans,
                                first, last);
        }

        i = (g_Columns[lod].last - evenDown) & ~7;
        if (window) {
            const s32 column = (cellX & 3) + half * 4 - odd + i;
            first = firstLeft + column;
            last = lastLeft + column;
        } else {
            first = g_Vertices[lod] + ((g_Map->rows >> lod) - firstZ - cellZ - 1) * g_VertexStride[lod] + i + evenDown;
            last = first + between;
        }
        spans = lod == 0 ? g_SpansNear : g_SpansFar[1];
        for (; i >= 0; i -= 8, first -= 8, last -= 8) {
            columns.first = i > 0 ? evenDown + i : cellX;
            columns.last = evenDown + i + 7;
            Terrain_DrawColumns(0, lod, i - odd, firstZ, lastZ, eyeX, eyeZ, cellZ, firstRing, lastRing, &columns, spans,
                                first, last);
        }
    }
}
RE_HOOK(0x00470360, Terrain_DrawGround);
