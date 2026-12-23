// The pieces the ground and the water are drawn in: 9 x 3 vertices for 8 x 2 squares, and a command per square.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"
#include "world/terrain.h"
#include "world/terrain_draw.h"

RE_VAR_DEF(0x0054A17C, 4, s8* P32, g_DrawWaves);

#define g_EyeCellX      RE_GLOBAL(0x00549EF0, s32)
#define g_EyeCellZ      RE_GLOBAL(0x00549EF4, s32)

typedef struct Rgba {
    u8 r, g, b, a;
} Rgba;

// Where the vertices of a piece are, as both functions work it out.
typedef struct Piece {
    PieceVertex* P32 out;
    s8 x, z;
    s32 step;
    s32 distance[3];            // squared, of the vertex being made in each row
    s32 gain;                   // of the first one to the second
} Piece;

// Commands that both write.
enum { DL_VERTICES = 0xb, DL_QUAD = 0x30, DL_TEXTURED_QUAD = 0x31 };

static Piece Piece_Start(u16 buffer, s8 x, s8 z, s32 first, const u32* P32* vertices, const u32* P32* second)
{
    Piece p;
    p.out = &g_PieceVertices[g_NumPieces++ * 27];
    p.step = g_DrawStep;
    p.x = x - p.step * first;
    p.z = z;
    if (buffer >= 3) {
        p.z -= p.step;
        *vertices += g_DrawStride;
        *second += g_DrawStride;
    }
    const s32 dx = (p.x << 16) - g_DrawEyeX;
    for (s32 i = 0; i < 3; i++) {
        const s32 dz = (p.z << 16) + i * (p.step << 16) - g_DrawEyeZ;
        p.distance[i] = (dz >> 8) * (dz >> 8) + (dx >> 8) * (dx >> 8);
    }
    p.gain = ((p.step << 15) + dx) * p.step * 2;
    return p;
}

static inline u32 Limit(s32 v, u32 max)                         // below 0 is far above it
{
    return (u32)v < max ? (u32)v : max;
}

// How far the ground has gone to the height it has at the horizon.
static inline u32 Piece_Sink(s32 distance)
{
    const u32 v = (u32)(distance >> 8) * (g_DrawSink >> 8) >> 16;
    return Limit(v * v >> 16, 0x7fff);
}

static inline u32 Piece_Fog(s32 distance, s32 start, s32 slope, u32 max)
{
    const s32 d = start - distance;
    return Limit(d < 0 ? (d >> 12) * (slope >> 12) >> 8 : 0, max);
}

static inline void Quad_Corners(u8* p, u8 i, const Rgba* colours)
{
    RE_AT(p + 8, u16) = i;
    RE_AT(p + 0xa, u16) = i + 1;
    RE_AT(p + 0xc, u16) = i + 10;
    RE_AT(p + 0xe, u16) = i + 9;
    RE_AT(p + 0x10, u32) = 0;
    RE_AT(p + 0x14, u32) = 0;
    RE_AT(p + 0x18, Rgba) = colours[i];
    RE_AT(p + 0x1c, Rgba) = colours[i + 1];
    RE_AT(p + 0x20, Rgba) = colours[i + 10];
    RE_AT(p + 0x24, Rgba) = colours[i + 9];
}

static inline void Quad_Texture(u8* p, const f32* uv)
{
    for (s32 i = 0; i < 8; i++)
        RE_AT(p + 0x28 + i * 4, f32) = uv[i];
}

static inline void Vertices_Command(u8* p, const PieceVertex* vertices)
{
    DLCmdVertices* c = (DLCmdVertices*)p;
    c->op = DL_VERTICES;
    c->floatVerts = 0;
    c->floatNormals = 0;
    c->verts = vertices;
    c->normals = NULL;
    c->numVerts = 27;
    c->numNormals = 0;
}

static inline u8* Ground_Command(u8* P32* dl, u32 size)
{
    u8* p = DLReserve(*dl, size);
    *dl = p + size;
    return p;
}

static inline void Ground_Command3(u8* P32* dl, u8 id, u8 a)        // 0xe and 9: blending, and writing depth
{
    u8* p = Ground_Command(dl, 4);
    p[0] = id;
    p[1] = a;
    if (id == 9)
        p[2] = 0;
}

static void Ground_DrawSquare(u8* P32* dl, s32 mapX, s32 mapZ, u8 i, u8 shaped, u8 square, const Rgba* fogged,
                              const Rgba* plain)
{
    static const f32 uv[8] = { 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f };
    s32 flags = 8, state = 1;
    if (shaped & 0x80) {
        const GroundMap* map = g_Map;
        const u8 tile = map->cells[mapZ / 4 * map->width + mapX / 4].tile[mapZ & 3][mapX & 3];
        if (tile != 0) {
            g_PieceMaterial = map->materials[tile - 1];
            if (g_PieceMaterial != g_LastMaterial) {
                u8* p = Ground_Command(dl, 4);
                p[0] = 0xf;
                RE_AT(p + 2, u16) = g_PieceMaterial;
                g_LastMaterial = g_PieceMaterial;
            }
            u8* p = Ground_Command(dl, 0x48);
            p[0] = DL_TEXTURED_QUAD;
            RE_AT(p + 4, u32) = 0xc;
            Quad_Corners(p, i, plain);
            Quad_Texture(p, uv);
            if (!(fogged[i + 9].a | fogged[i + 10].a | fogged[i + 1].a | fogged[i].a))
                return;
            flags = 0xa;                                        // blended over it with distance
        }
    } else {
        if (!(square & 0x80))
            return;
        state = g_LastMaterial != 0;
    }
    if (state) {
        u8* p = Ground_Command(dl, 4);
        p[0] = 0xa;
        RE_AT(p + 2, u16) = 0;
        if (flags & 2) {
            Ground_Command3(dl, 0xe, 1);
            Ground_Command3(dl, 9, 0);
        }
        g_LastMaterial = 0;
    }
    u8* p = Ground_Command(dl, 0x28);
    p[0] = DL_QUAD;
    RE_AT(p + 4, u32) = flags;
    Quad_Corners(p, i, fogged);
    if (flags & 2) {
        Ground_Command3(dl, 0xe, 0);
        Ground_Command3(dl, 9, 1);
    }
}

static inline u32 Mix2(u32 sum, u32 own, u32 k)                 // half of a sum of two, and its own value
{
    return (sum * k + (own & 0xffff) * (0x7fff - k) * 2) >> 16;
}

// Near vertices between those of the coarse shape move onto it with distance; far ones fade to fog and sink.
void __fastcall Ground_DrawPiece(u8* P32* dl, u8 start, s32 unk, u16 buffer, s8 x, s8 stepX, s8 z, s32 firstA, s32 countA,
                                 s32 firstB, s32 countB, u8 shapedA, u8 squaresA, u8 shapedB, u8 squaresB, s32 first,
                                 const u32* P32 vertices, s32 last, const u32* P32 unlit)
{
    (void)unk, (void)firstA, (void)countA, (void)firstB, (void)countB, (void)last;
    if (!squaresA && !squaresB)
        return;
    Piece piece = Piece_Start(buffer, x, z, first, &vertices, &unlit);
    s32 mapX = start + piece.x + g_EyeCellX;
    const s32 mapZ = g_EyeCellZ + piece.z;
    const s32 stride = g_DrawStride;
    Rgba fogged[40], plain[40] = { 0 };                         // Quirk: the original does not set the plain alpha
    for (s32 r = 0; r < 3; r++) {
        s32 gain = piece.gain;
        for (s32 c = 0; c < 9; c++) {
            const s32 at = (1 - r) * stride + c;
            const u8* P32 p[2] = { (const u8*)&vertices[at], (const u8*)&unlit[at] };
            u32 v[2][4];
            for (s32 i = 0; i < 2; i++) {
                v[i][0] = p[i][0];
                v[i][1] = p[i][1];
                v[i][2] = p[i][2];
                v[i][3] = p[i][3] << 6;
            }
            const s32 distance = piece.distance[r];
            const s32 past = g_DrawBlend[0] - distance;
            if ((r == 1 || c & 1) && g_DrawStep == 1 && past < 0) {
                // the two neighbours on the edge of the coarse shape
                const s32 d = r == 1 ? (c & 1 ? stride - 1 : stride) : -1;
                const u32 k = Limit((past >> 8) * (g_DrawBlend[1] >> 8) >> 16, 0x7fff);
                for (s32 i = 0; i < 2; i++) {
                    const u8 *a = p[i] + d * 4, *b = p[i] - d * 4;
                    for (s32 j = 0; j < 3; j++)
                        v[i][j] = Mix2(a[j] + b[j], v[i][j], k);
                    v[i][3] = Mix2((a[3] + b[3]) << 6, v[i][3], k);
                }
            }

            const s32 fadePast = g_DrawFadeStart - distance;
            const u32 fade = fadePast < 0 ? Limit((fadePast >> 9) * (g_DrawFadeSlope >> 9) >> 14, 0x7fff) : 0;
            const u32 height = ((0x7fff - fade) * (s16)v[1][3] + (s16)v[0][3] * fade) >> 15;
            const u32 sink = Piece_Sink(distance);
            const u32 fog = Piece_Fog(distance, g_DrawFogStart, g_DrawFogSlope, g_DrawFogMax);
            const u32 far = Piece_Fog(distance, g_DrawFarStart, g_DrawFarSlope, g_DrawFarMax);
            const u32 own = 0xfffe - far - fog;

            PieceVertex* o = &piece.out[r * 9 + c];
            o->x = (piece.step * c + piece.x) << 8;
            o->z = (piece.step * r + piece.z) << 8;
            o->y = (g_DrawLift * sink + (0x7fff - sink) * (s16)height * 2) >> 16;
            Rgba* f = &fogged[r * 9 + c];
            f->r = (g_DrawFarRgb[0] * far + g_DrawFogRgb[0] * fog + (v[0][0] & 0xffff) * own) >> 16;
            f->g = (g_DrawFarRgb[1] * far + g_DrawFogRgb[1] * fog + (v[0][1] & 0xffff) * own) >> 16;
            f->b = (g_DrawFarRgb[2] * far + g_DrawFogRgb[2] * fog + (v[0][2] & 0xffff) * own) >> 16;
            f->a = fade >> 7;
            Rgba* l = &plain[r * 9 + c];
            l->r = v[1][0];
            l->g = v[1][1];
            l->b = v[1][2];
            piece.distance[r] += gain;
            gain += piece.step * piece.step << 17;
        }
    }
    Vertices_Command(Ground_Command(dl, 0x14), piece.out);

    const s32 low = buffer >= 3;                                // the first mask is for the first row
    u8 a = low ? start : start + 9, b = low ? start + 9 : start;
    while (squaresA | squaresB) {
        Ground_DrawSquare(dl, mapX, low ? mapZ : mapZ + 1, a, shapedA, squaresA, fogged, plain);
        Ground_DrawSquare(dl, mapX, low ? mapZ + 1 : mapZ, b, shapedB, squaresB, fogged, plain);
        shapedA <<= 1;
        squaresA <<= 1;
        shapedB <<= 1;
        squaresB <<= 1;
        a += stepX;
        b += stepX;
        mapX += stepX;
    }
}
RE_HOOK(0x0047AAF0, Ground_DrawPiece);

static u8* Water_Command(u8* P32* dl, u32 size)
{
    u8* p = *dl;
    if (p + size >= g_WaterChain.tail->data + 0x1000) {
        *p = 0xff;
        hal_DLChainAlloc(&g_WaterChain);
        p = *dl;
    }
    *dl = p + size;
    return p;
}

static void Water_DrawSquare(u8* P32* dl, u8 i, const Rgba* colours)
{
    static const f32 uv[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    u8* p = Water_Command(dl, 0x48);
    p[0] = DL_TEXTURED_QUAD;
    RE_AT(p + 4, u32) = 0xe;
    Quad_Corners(p, i, colours);
    Quad_Texture(p, uv);
}

void __fastcall Water_DrawPiece(u8* P32* dl, u8 start, s32 unk, u16 buffer, s8 x, s8 stepX, s8 z, s32 firstA, s32 countA,
                                s32 firstB, s32 countB, u8 shapedA, u8 squaresA, u8 shapedB, u8 squaresB, s32 first,
                                const u32* P32 vertices, s32 last, const u32* P32 colours)
{
    (void)unk, (void)firstA, (void)countA, (void)firstB, (void)countB, (void)shapedA, (void)shapedB, (void)last;
    if (!squaresA && !squaresB)
        return;
    Piece piece = Piece_Start(buffer, x, z, first, &vertices, &colours);
    const s8* waves = g_DrawWaves;
    Rgba out[40];
    for (s32 r = 0; r < 3; r++) {
        s32 gain = piece.gain;
        for (s32 c = 0; c < 9; c++) {
            const s32 at = (1 - r) * g_DrawStride + c;
            const u8* q = (const u8*)&colours[at];
            const s32 distance = piece.distance[r];
            const s8 waveZ = waves[(u8)(q[3] + g_DrawPhaseZ)];
            const s8 waveX = waves[(u8)(((const u8*)&vertices[at])[3] + g_DrawPhaseX)];
            const s32 height = (waveX * g_DrawWaveX + waveZ * g_DrawWaveZ >> 16) + g_DrawLevel;
            const s32 fadePast = g_DrawFadeStart - distance;
            const u32 fade = fadePast < 0 ? Limit((fadePast >> 8) * (g_DrawFadeSlope >> 8) >> 16, 0x7fff) : 0;
            const u32 near = 0x7fff - fade, sink = Piece_Sink(distance);
            const u32 still = (g_DrawRest * fade + near * height) >> 16;
            PieceVertex* o = &piece.out[r * 9 + c];
            o->x = (piece.step * c + piece.x) << 8;
            o->z = (piece.step * r + piece.z) << 8;
            o->y = ((0x7fff - sink) * still + g_DrawLift * sink) >> 16;

            const u32 crest = (u8)waves[waveZ + 0x17f];         // white, by the height of the wave
            const s32 white = near * crest >> 15;
            Rgba* f = &out[r * 9 + c];
            f->r = (q[0] * (0xff - white) + white * 0xff) >> 8;
            f->g = (q[1] * (0xff - white) + white * 0xff) >> 8;
            f->b = (q[2] * (0xff - white) + white * 0xff) >> 8;
            f->a = (crest + 0x50) * near >> 15;
            piece.distance[r] += gain;
            gain += piece.step * piece.step << 17;
        }
    }
    Vertices_Command(Water_Command(dl, 0x14), piece.out);

    u8 a = buffer >= 3 ? start : start + 9, b = buffer >= 3 ? start + 9 : start;
    while (squaresA | squaresB) {
        if (squaresA & 0x80)
            Water_DrawSquare(dl, a, out);
        if (squaresB & 0x80)
            Water_DrawSquare(dl, b, out);
        squaresA <<= 1;
        squaresB <<= 1;
        a += stepX;
        b += stepX;
    }
}
RE_HOOK(0x0047BF70, Water_DrawPiece);
