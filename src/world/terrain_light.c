// The light on the ground: that of the map itself, worked out once per vertex, the lights that move over it, and fog.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/light_set.h"
#include "main/random.h"
#include "world/terrain.h"
#include "world/terrain_local.h"
#include <math.h>
#include <string.h>

RE_VAR_DEF(0x0054A0C8, 4, const FogSettings* P32, g_FogFrom);
RE_VAR_DEF(0x0054A0CC, 4, const FogSettings* P32, g_Fog);

#define g_StartLevel    RE_GLOBAL(0x00542D34, u8)
#define g_WaterTints    ((const u8 (*)[4])RE_ADDR(0x00527F78))  // by level: what the ground under water keeps of its light

// Fog a level starts with; it replaces what the settings hold.
typedef struct LevelFog {
    u8 level;
    u8 rgb[3];
    f32 start;
    u8 amount;
    u8 farRgb[3];
    f32 end;
    u8 farAmount;
} LevelFog;

static const LevelFog kLevelFog[] = {
    {  2, {  89, 149, 193 },  6.0f,  25, { 213, 238, 244 },  4.0f, 25 },
    {  3, {  10,  17,  15 }, 22.0f,  97, { 208, 183, 243 }, 49.8f, 75 },
    {  4, { 150, 100, 110 }, 25.0f,  50, { 215, 160, 175 }, 40.0f, 90 },
    {  5, {  61,  71,  83 }, 24.0f,  94, {  30,  42,  56 }, 56.0f, 88 },
    {  7, {  66, 127, 204 }, 26.0f,  47, {   0,   0,   1 }, 80.0f, 92 },
    {  8, { 255,   0,   0 }, 30.0f,   0, { 255,   0,   0 }, 100.0f, 0 },
    { 10, { 150, 100,  80 }, 25.0f,  50, { 220, 180, 125 }, 60.0f, 80 },
    { 11, { 169, 139, 144 }, 41.0f,  56, { 149, 118, 131 }, 83.0f, 98 },
    { 12, {  49,  51,  64 }, 48.0f,  60, {  20,  34,  38 }, 32.0f, 70 },
    { 13, {  49,  51,  64 }, 48.0f,  93, {   8,  12,  11 }, 19.0f, 98 },
    { 14, { 166, 135, 142 }, 37.0f,  75, {  38,  36,  85 }, 95.0f, 85 },
    { 17, {  22,  20,  14 }, 19.0f,  67, {  46,  23,  45 }, 50.0f, 71 },
    { 19, {  45,  44,  43 }, 15.0f,  64, {  16,  17,  26 }, 60.0f, 100 },
};

void __fastcall Fog_Set(FogSettings* fog)
{
    for (u32 i = 0; i < sizeof kLevelFog / sizeof kLevelFog[0]; i++) {
        const LevelFog* l = &kLevelFog[i];
        if (l->level != g_StartLevel)
            continue;
        fog->red = l->rgb[0];
        fog->green = l->rgb[1];
        fog->blue = l->rgb[2];
        fog->start = l->start;
        fog->amount = l->amount;
        memcpy(fog->farRgb, l->farRgb, 3);
        fog->end = l->end;
        fog->farAmount = l->farAmount;
        fog->time = 0.0f;                                   // so scripts change nothing slowly in these levels
        fog->smooth = 1;
    }
    if (fog->time > 0.0f) {
        g_FogFrom = g_Fog;
        g_Fog = fog;
        g_FogBlend = 0.0f;
    } else {
        g_Fog = fog;
        g_FogBlend = 1.0f;
    }
}
RE_HOOK(0x00478010, Fog_Set);

// The fog of this frame; the amounts are 0..32767.
void __fastcall Fog_Update(u8* rgb, u8* farRgb, f32* start, f32* end, s32* amount, s32* farAmount, f32 dt)
{
    const FogSettings* to = g_Fog;
    if (!(g_FogBlend < 1.0f)) {
        rgb[0] = to->red;
        rgb[1] = to->green;
        rgb[2] = to->blue;
        memcpy(farRgb, to->farRgb, 3);
        *start = to->start;
        *end = to->end;
        *amount = to->amount * 0x7fff / 100;
        *farAmount = to->farAmount * 0x7fff / 100;
        return;
    }
    const FogSettings* from = g_FogFrom;
    long double k = g_FogBlend;
    if (to->smooth)
        k = (3.0f - (k + k)) * g_FogBlend * g_FogBlend;
    const long double j = 1.0f - k;
    rgb[0] = (s32)(from->red * j + to->red * k);
    rgb[1] = (s32)(from->green * j + to->green * k);
    rgb[2] = (s32)(from->blue * j + to->blue * k);
    for (s32 i = 0; i < 3; i++)
        farRgb[i] = (s32)(from->farRgb[i] * j + to->farRgb[i] * k);
    *start = from->start * j + to->start * k;
    *end = from->end * j + to->end * k;
    const f32 farPercent = hal_Rounded(from->farAmount * j + to->farAmount * k);
    *amount = (s32)((from->amount * j + to->amount * k) * 32767.0f * 0.01f);
    *farAmount = (s32)((long double)farPercent * 32767.0f * 0.01f);
    g_FogBlend = hal_Rounded((long double)dt / to->time + g_FogBlend);
}
RE_HOOK(0x00478440, Fog_Update);

static inline s32 ClampColour(long double v)
{
    if (!(v < 255.0f))
        return 255;
    return v > 0.0f ? (s32)v : 0;
}

static inline s32 Water_FindSpan(const WaterDef* w, s32 x, s32 z)
{
    const s32 first = w->rows[z], count = w->rows[z + 1] - first;
    s32 k = 0;
    while (k < count && x > w->spans[first + k].last)
        k++;
    return k != count && x >= w->spans[first + k].first;
}

// Colour and height of the 16 vertices of a cell: light by slope and by the map's own lights, times the mean colour of
// the squares around the vertex. Vertices under water get the water's height and tint instead. The second copy, that of
// the moving lights, is without the colours of the squares.
void __fastcall Terrain_LightCell(u32* out, u8 single, s32 stride, s32 cx, s32 cz, const HalVec3* normals)
{
    const GroundMap* map = g_Map;
    const s32 x0 = cx * 4, z0 = cz * 4, columns = map->cols + 1;
    u8 under[6][6];                                         // one more vertex on each side
    s8 level = 0;
    u32* water = NULL;
    if (g_SecondPass) {
        const WaterDef* w = map->water;
        water = g_WaterVertices[0] + (out - g_Vertices[0]);
        level = (s32)((long double)w->height * 256.0f + 255.0f) >> 8;
        for (s32 z = z0 - 1; z <= z0 + 4; z++)
            for (s32 x = x0 - 1; x <= x0 + 4; x++)
                under[z - z0 + 1][x - x0 + 1] = x >= 0 && x <= map->cols && z >= 0 && z <= map->rows
                                                && Water_FindSpan(w, x, z) && map->heights[columns * z + x] > level;
    }

    for (s32 z = z0; z < z0 + 4; z++) {
        for (s32 x = x0; x < x0 + 4; x++) {
            const s8 height = map->heights[columns * z + x];
            const HalVec3* n = &normals[(z - z0) * 4 + x - x0];
            const f32 px = hal_Rounded((long double)(x * 4) * map->scale.x);
            const f32 py = hal_Rounded((long double)height * map->scale.y);
            const f32 pz = hal_Rounded((long double)(z * 4) * map->scale.z);
            long double r = map->ambient.x, g = map->ambient.y, b = map->ambient.z;
            const long double slope = (long double)n->z * map->lightDir.z + (long double)n->y * map->lightDir.y
                                      + (long double)n->x * map->lightDir.x;
            if (slope > 0.0f) {
                r += slope * map->light.x;
                g += slope * map->light.y;
                b += slope * map->light.z;
            }
            if (map->numLights > 0) {
                const u16* list = &map->lightLists[map->lightCells[map->width * cz + cx]];
                for (s32 i = 1; i <= list[0]; i++) {
                    const MapLight* l = &map->lights[list[i]];
                    const f32 r2 = hal_Rounded((long double)l->radius * l->radius);
                    const long double dx = (long double)px - l->pos.x;
                    const f32 dy = hal_Rounded((long double)py - l->pos.y), dz = hal_Rounded((long double)pz - l->pos.z);
                    long double k;
                    if (l->flags & 2) {
                        const long double ax = fabsl(dx), az = fabsl((long double)dz);
                        const long double d = ax > az ? ax : az;
                        if (!(d * d < r2))
                            continue;
                        k = 1.0f - d * d / r2;
                    } else {
                        const long double d2 = (long double)dz * dz + (long double)dy * dy + dx * dx;
                        const f32 d2r = hal_Rounded(d2);
                        if (!(d2 < r2))
                            continue;
                        const long double dot = (long double)dy * n->y + (long double)dz * n->z + dx * n->x;
                        if (!(dot > 0.0f))
                            continue;
                        k = (1.0f - (long double)d2r / r2) * dot / sqrtl(d2r);
                    }
                    if (l->flags & 1)
                        k = -k;
                    r += l->rgb[0] * k;
                    g += l->rgb[1] * k;
                    b += l->rgb[2] * k;
                }
            }
            const f32 gr = hal_Rounded(g), br = hal_Rounded(b);

            const s32 at = (z0 - z + 3) * stride - x0 + x;
            const u32 top = (u32)(u8)(height + 0x80) << 24;
            u32 plain = 0;
            if (!single) {
                plain = ClampColour(r) | ClampColour(g) << 8 | ClampColour(br) << 16;
                out[at + g_NumVertices] = plain | top;
            }

            const u8* u = &under[z - z0 + 1][x - x0 + 1];
            f32 g2, b2;
            u8 alpha;
            if (g_SecondPass && u[0] && u[-1] && u[1] && u[-6] && u[6]) {
                const u8* tint = g_WaterTints[g_StartLevel];
                r = r * tint[0] * 0.003921569f;
                g2 = hal_Rounded((long double)tint[1] * gr * 0.003921569f);
                b2 = hal_Rounded((long double)tint[2] * br * 0.003921569f);
                alpha = level + 0x80;
            } else {
                s32 sum[3] = { 0, 0, 0 };
                for (s32 i = 0; i < 4; i++) {
                    s32 sx = x - (i & 1), sz = z - (i >> 1), corner = i;
                    if (sx < 0)
                        corner--;
                    if (sz < 0)
                        corner -= 2;
                    if (sx >= map->cols)
                        corner++;
                    if (sz >= map->rows)
                        corner += 2;
                    if (sx < 0)
                        sx = 0;
                    if (sz < 0)
                        sz = 0;
                    const MapCell* cell = &map->cells[sz / 4 * map->width + sx / 4];
                    const u8* c = (const u8*)&map->colours[cell->tile[sz & 3][sx & 3]] + corner * 3;
                    sum[0] += c[0];
                    sum[1] += c[1];
                    sum[2] += c[2];
                }
                r = r * sum[0] * 0.0009803922f;
                g2 = hal_Rounded((long double)sum[1] * gr * 0.0009803922f);
                b2 = hal_Rounded((long double)sum[2] * br * 0.0009803922f);
                alpha = (g_SecondPass && u[0] ? level : height) + 0x80;
            }
            const u32 colour = ClampColour(r) | ClampColour(g2) << 8 | ClampColour(b2) << 16;
            out[at] = colour | (u32)alpha << 24;
            if (!single && g_SecondPass) {                  // the waves start anywhere
                const u8 phaseX = Random_Next() >> 7, phaseZ = Random_Next() >> 7;
                water[at] = colour | (u32)phaseX << 24;
                water[at + g_NumVertices] = plain | (u32)phaseZ << 24;
            }
        }
    }
}
RE_HOOK(0x004792C0, Terrain_LightCell);

// Lights a cell for this frame, in a copy of its vertices; at most 50 cells.
void __fastcall Terrain_AddLightToCell(const GroundLight* light, s32 cx, s32 cz)
{
    const GroundMap* map = g_Map;
    const s32 cell = map->width * cz + cx;
    const u32* from;
    u32* to;
    s32 stride = 4;
    if (g_LitMap[cell] != 0) {
        to = &g_LitVertices[(g_LitMap[cell] - 1) * 16];
        from = to;
    } else {
        if (g_NumLit >= 50)
            return;
        g_LitMap[cell] = g_NumLit + 1;
        g_LitCells[g_NumLit] = (u8)cz << 8 | cx;
        to = &g_LitVertices[g_NumLit * 16];
        g_NumLit++;
        if (g_LitMapBefore[cell] != 0) {                    // the map's own are in the copy of the frame before
            from = &g_LitVerticesBefore[(g_LitMapBefore[cell] - 1) * 16];
        } else {
            from = g_LowMemory ? Terrain_WindowCell(cx, cz, 0)
                               : g_UnlitVertices + ((map->height - cz) * 4 - 3) * g_VertexStride[0] + cx * 4;
            stride = g_VertexStride[0];
        }
    }

    const f32 r2 = hal_Rounded((long double)light->radius * light->radius);
    for (s32 j = 0; j < 4; j++) {
        for (s32 i = 0; i < 4; i++) {
            const s32 x = cx * 4 + i, z = cz * 4 + j;
            const u32 old = from[(3 - j) * stride + i];
            const s8 h = map->heights[(map->cols + 1) * z + x];
            const f32 py = hal_Rounded((long double)h * map->scale.y);
            const f32 pz = hal_Rounded((long double)(z * 4) * map->scale.z);
            const f32 dz = hal_Rounded(light->pos.z - ((long double)pz + map->origin.z));
            const f32 dy = hal_Rounded(light->pos.y - ((long double)py + map->origin.y));
            const long double dx = light->pos.x - ((long double)(x * 4) * map->scale.x + map->origin.x);
            const long double d2 = dx * dx + (long double)dy * dy + (long double)dz * dz;
            u32 v = old;
            if (d2 < r2) {
                const long double k = 1.0f - d2 / r2;
                const f32 r = hal_Rounded(light->rgb[0] * k), g = hal_Rounded(light->rgb[1] * k);
                const long double red = (long double)(old & 0xff) + r, green = (long double)(old >> 8 & 0xff) + g,
                                  blue = k * light->rgb[2] + (old >> 16 & 0xff);
                v = (red < 255.0f ? (s32)red : 255) | (green < 255.0f ? (s32)green : 255) << 8
                    | (blue < 255.0f ? (s32)blue : 255) << 16 | (old & 0xff000000);
            }
            to[(3 - j) * 4 + i] = v;
        }
    }
}
RE_HOOK(0x00478A50, Terrain_AddLightToCell);

// A light on the ground for this frame, in the cells up to 7 away from the camera.
void __fastcall Terrain_AddLight(const GroundLight* light)
{
    const GroundMap* map = g_Map;
    const long double x = ((long double)g_MapOriginX + light->pos.x) * g_MapScaleX * 0.0625f;
    f32 y = hal_Rounded((long double)g_MapOriginY + light->pos.y);
    f32 z = hal_Rounded((long double)g_MapOriginZ + light->pos.z);
    y = hal_Rounded((long double)g_MapScaleY * y);
    z = hal_Rounded((long double)g_MapScaleZ * z);
    z = hal_Rounded((long double)z * 0.0625f);
    const f32 rx = hal_Rounded((long double)hal_Rounded((long double)g_MapScaleX * light->radius) * 0.0625f);
    const f32 ry = hal_Rounded((long double)g_MapScaleY * light->radius);
    const f32 rz = hal_Rounded((long double)light->radius * g_MapScaleZ * 0.0625f);
    s32 x0 = (s32)(x - rx), z0 = (s32)((long double)z - rz), x1 = (s32)(x + rx), z1 = (s32)((long double)rz + z);
    if (x0 < 0)
        x0 = 0;
    if (z0 < 0)
        z0 = 0;
    if (x1 > map->width - 1)
        x1 = map->width - 1;
    if (z1 > map->height - 1)
        z1 = map->height - 1;
    for (s32 cz = z0; cz <= z1; cz++) {
        for (s32 cx = x0; cx <= x1; cx++) {
            const s32 dx = cx - g_RingTileX[0], dz = cz - g_RingTileZ[0];
            if (dx > 7 || dx < -7 || dz > 7 || dz < -7)
                continue;
            if (map->cells[map->width * cz + cx].top < (long double)ry + y)
                Terrain_AddLightToCell(light, cx, cz);
        }
    }
}
RE_HOOK(0x00478820, Terrain_AddLight);
