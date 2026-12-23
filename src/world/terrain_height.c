// Height, normal and colour of the ground at a place, with and without the waves of the water.
#include "re/hook.h"
#include "main/hal_helper.h"
#include "world/terrain.h"
#include <math.h>

#define g_SecondPass    RE_GLOBAL(0x005423EC, u8)           // the level has water to draw
#define g_Map           RE_GLOBAL(0x00543120, GroundMap* P32)
#define g_MapScaleX     RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ     RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX    RE_GLOBAL(0x00543134, f32)
#define g_MapOriginZ    RE_GLOBAL(0x0054313C, f32)
#define g_LowMemory     RE_GLOBAL(0x00543418, u8)
#define g_QueryHeights  RE_GLOBAL(0x00549F30, const s8* P32)    // left by the last query
#define g_QueryStride   RE_GLOBAL(0x00549F34, s32)
#define g_VertexStride  RE_GLOBAL(0x00549F4C, s32)
#define g_RingRow       RE_GLOBAL(0x00549F5C, s32)
#define g_NumVertices   RE_GLOBAL(0x0054A030, s32)
#define g_RingTileX     RE_GLOBAL(0x0054A038, s32)
#define g_RingTileZ     RE_GLOBAL(0x0054A040, s32)
#define g_RingBase      RE_GLOBAL(0x0054A060, const u32* P32)
#define g_WaterVertices RE_GLOBAL(0x0054A080, const u32* P32)
#define g_WaveTable     RE_GLOBAL(0x0054A114, const s8* P32)    // [256], then 256 more for something else
#define g_WaveX         RE_GLOBAL(0x0054A118, f32)
#define g_WaveZ         RE_GLOBAL(0x0054A11C, f32)

static inline s32 FloorToInt(long double v)
{
    return v < 0.0f ? (s32)v - 1 : (s32)v;                  // one too low for negative whole numbers
}

// The height alone, water left out.
x87_ret __thiscall Terrain_Height(WorldHit* hit, f32 x, f32 z)
{
    const GroundMap* map = g_Map;
    f32 mx = hal_Rounded(((long double)g_MapOriginX + x) * g_MapScaleX);
    long double mz = ((long double)g_MapOriginZ + z) * g_MapScaleZ;
    if (mx < 0.0f)
        mx = 0.0f;
    else if (mx > map->cols * 4)
        mx = map->cols * 4;
    if (mz < 0.0f)
        mz = 0.0f;
    else if (mz > map->rows * 4)
        mz = map->rows * 4;

    const s32 stride = map->cols + 1;
    const f32 sx = hal_Rounded((long double)mx * 0.25f);
    const long double sz = mz * 0.25f;
    const s32 ix = (s32)sx, iz = (s32)sz;
    const f32 u = hal_Rounded((long double)sx - ix);
    const long double v = sz - iz;
    const s8* p = &map->heights[iz * stride + ix];
    f32 dx, dz;
    long double h;
    s32 base;
    if (u - v < 0.0f) {
        base = p[stride];
        dx = base - p[stride + 1];
        dz = p[0] - base;
        h = (1.0f - v) * dz - (long double)u * dx;
    } else {
        base = p[1];
        dx = p[0] - base;
        dz = base - p[stride + 1];
        h = (1.0L - u) * dx - v * dz;
    }
    h = (h + base) * map->scale.y + map->origin.y;

    if (hit) {
        const long double nx = (long double)map->scale.z * map->scale.y * dx;
        const f32 nz = hal_Rounded((long double)map->scale.x * map->scale.y * dz);
        const long double ny = (long double)map->scale.x * map->scale.z * 4.0f;
        const f32 nyr = hal_Rounded(ny);
        hit->pos.x = x;
        hit->pos.z = z;
        const long double inv = 1.0f / sqrtl(ny * nyr + (long double)nz * nz + nx * nx);
        const f32 invr = hal_Rounded(inv);
        hit->normal.x = inv * nx;
        hit->normal.y = (long double)invr * nyr;
        hit->normal.z = (long double)invr * nz;
        hit->pos.y = h;
    }
    return h;
}
RE_HOOK(0x00472FA0, Terrain_Height);

static inline s32 Wave(u32 phase, s32 scroll)
{
    return g_WaveTable[((phase >> 24) + scroll) & 0xff];
}

// The surface: the ground or, where that is the one in the way, the water with its waves.
// Quirk: unlike Terrain_Height, the height of the map's origin is not added.
x87_ret __thiscall Terrain_SurfaceHeight(WorldHit* hit, f32 x, f32 z)
{
    const GroundMap* map = g_Map;
    f32 sx = hal_Rounded(((long double)g_MapOriginX + x) * g_MapScaleX * 0.25f);
    long double sz = ((long double)g_MapOriginZ + z) * g_MapScaleZ * 0.25f;
    const long double maxX = (long double)map->cols - 0.001f;
    const f32 maxZ = hal_Rounded((long double)map->rows - 0.001f);
    if (sx < 0.0f)
        sx = 0.0f;
    else if (sx > maxX)
        sx = hal_Rounded(maxX);
    if (sz < 0.0f)
        sz = 0.0f;
    else if (sz > maxZ)
        sz = maxZ;
    const s32 ix = FloorToInt(sx), iz = FloorToInt(sz);
    const f32 u = hal_Rounded((long double)sx - ix);
    const long double v = sz - iz;
    const u8 right = u > v;                                 // the triangle with the corner (1,0)

    u8 water = g_SecondPass != 0;
    const s32 stride = map->cols + 1;
    const s8* p = &map->heights[iz * stride + ix];
    g_QueryStride = stride;
    g_QueryHeights = p;

    f32 wave = 0.0f, waveDx = 0.0f, waveDz = 0.0f;
    if (water) {
        const WaterDef* w = map->water;
        const s32 first = w->rows[iz], count = w->rows[iz + 1] - first;
        s32 k = 0;
        while (k < count && ix > w->spans[first + k].last)
            k++;
        if (k == count || ix < w->spans[first + k].first) {
            water = 0;
        } else {
            const s32 scrollX = (s32)g_WaveX, scrollZ = (s32)g_WaveZ;
            const long double ax = (long double)w->waveX * 0.0078125f, az = (long double)w->waveZ * 0.0078125f;
            const s32 n = g_NumVertices, step = g_VertexStride;
            const u32 *near, *far;                          // phases at (0,0) and (0,1); the other wave's are n on
            if (g_LowMemory) {
                const s32 tiles = step / 4, half = tiles / 2;
                const s32 row = (half + g_RingRow) % tiles;
                s32 dz = iz - (half + g_RingTileZ) * 4 - 3;
                if (dz > 0 || dz < -step)
                    dz = 0;
                near = g_RingBase + (2 * n - step * dz + ix + (half - g_RingTileX) * 4);
                far = near - step;
                const s32 at = dz + row * 4 + 3;
                if (at < 0)
                    near -= step * step;
                if (at + 1 < 0)
                    far -= step * step;
            } else {
                near = g_WaterVertices + ((map->rows - iz) * step + ix);
                far = near - step;
            }
            wave = hal_Rounded(Wave(near[n], scrollZ) * az + Wave(near[0], scrollX) * ax);
            const f32 across = hal_Rounded(Wave(far[n + 1], scrollZ) * az + Wave(far[1], scrollX) * ax);
            if (right) {
                const long double c = Wave(near[n + 1], scrollZ) * az + Wave(near[1], scrollX) * ax;
                waveDx = hal_Rounded(c - wave);
                waveDz = hal_Rounded(across - c);
            } else {
                const long double c = Wave(far[n], scrollZ) * az + Wave(far[0], scrollX) * ax;
                waveDx = hal_Rounded(across - c);
                waveDz = hal_Rounded(c - wave);
            }
        }
    }

    f32 dx, dz, height = p[0], add = 0.0f;
    if (right) {
        dx = p[1] - p[0];
        dz = p[stride + 1] - p[1];
    } else {
        dx = p[stride + 1] - p[stride];
        dz = p[stride] - p[0];
    }
    if (water && ((long double)dz - waveDz) * v + ((long double)dx - waveDx) * u
                     > (long double)wave + map->water->height - height) {
        height = wave;
        add = map->water->height;
        dx = waveDx;
        dz = waveDz;
    } else {
        water = 0;
    }
    const long double h = (v * dz + (long double)u * dx + height + add) * map->scale.y;

    if (hit) {
        const long double kx = (long double)map->scale.x * map->scale.y;
        hit->unk_00 = water ? TERRAIN_WATER : TERRAIN_GROUND;
        hit->pos.x = x;
        hit->pos.y = h;
        hit->pos.z = z;
        hit->normal.x = -(kx * dx);
        hit->normal.y = (long double)map->scale.z * map->scale.x * 4.0f;
        hit->normal.z = -((long double)hal_Rounded(kx) * dz);
        const long double nx = hal_Rounded(hit->normal.x), ny = hal_Rounded(hit->normal.y),
                          nz = hal_Rounded(hit->normal.z);
        const long double inv = 1.0f / sqrtl(nx * nx + ny * ny + nz * nz);
        hit->normal.x = inv * nx;
        hit->normal.y = inv * ny;
        hit->normal.z = inv * nz;
    }
    return h;
}
RE_HOOK(0x00473270, Terrain_SurfaceHeight);

// The colour of the ground, blended between the corners of the square.
void __thiscall Terrain_GetColour(u8* rgb, f32 x, f32 z)
{
    const GroundMap* map = g_Map;
    const long double sx = ((long double)g_MapOriginX + x) * g_MapScaleX * 0.25f;
    const f32 sz = hal_Rounded(((long double)g_MapOriginZ + z) * g_MapScaleZ * 0.25f);
    const s32 ix = FloorToInt(sx), iz = FloorToInt(sz);
    const f32 u = hal_Rounded(sx - ix), v = hal_Rounded((long double)sz - iz);
    const MapCell* cell = &map->cells[iz / 4 * map->width + ix / 4];
    const TileColours* c = &map->colours[cell->tile[iz & 3][ix & 3]];
    long double side, origin;
    const u8* corner;
    f32 far;
    if (u > v) {
        side = (long double)u - v;
        origin = 1.0L - u;
        corner = c->corner[1];
        far = v;
    } else {
        side = (long double)v - u;
        origin = 1.0L - v;
        corner = c->corner[2];
        far = u;
    }
    rgb[0] = (s32)(corner[0] * side + (long double)c->corner[3][0] * far + c->corner[0][0] * origin);
    rgb[1] = (s32)(c->corner[0][1] * origin + corner[1] * side + (long double)c->corner[3][1] * far);
    rgb[2] = (s32)(c->corner[0][2] * origin + corner[2] * side + (long double)c->corner[3][2] * far);
}
RE_HOOK(0x00479F70, Terrain_GetColour);

// Moves the two waves on.
void __stdcall Water_Scroll(f32 dt)
{
    g_WaveX = hal_Rounded((long double)dt * g_Map->water->scrollX * 30.0f + g_WaveX);
    g_WaveZ = hal_Rounded((long double)dt * g_Map->water->scrollZ * 30.0f + g_WaveZ);
    if (g_WaveX >= 256.0f)
        g_WaveX = hal_Rounded((long double)g_WaveX - 256.0f);
    if (g_WaveZ >= 256.0f)
        g_WaveZ = hal_Rounded((long double)g_WaveZ - 256.0f);
}
RE_HOOK(0x0047A490, Water_Scroll);
