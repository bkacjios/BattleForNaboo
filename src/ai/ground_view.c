// Preparing the ground of a view.
#include "ai/ground_view.h"
#include "ai/ai_local.h"
#include "main/texpool.h"

// As in world/terrain_draw.h, whose includes do not go together with this file's.
typedef struct DrawSpan {
    s16 first, last;
} DrawSpan;
void __fastcall Terrain_FindSpans(const u8* draw, const s32* outline, const f32 (*points)[2]);
void __thiscall Terrain_DrawGround(const u8* draw, f32 dt);

#define g_Map                   RE_GLOBAL(0x00543120, u8* P32)        // GroundMap
#define g_WaterChain            RE_GLOBAL(0x00549E70, HalDLChain)  // the water has a list of its own
RE_VAR(0x00549ED4, u8* P32, g_GroundDL);
RE_VAR_DEF(0x00549ED4, 4, u8* P32, g_GroundDL);
#define g_Time                  RE_GLOBAL(0x00543040, f32)
#define g_OptionFlags2          RE_GLOBAL(0x00543078, u32)
#define g_MapScaleX             RE_GLOBAL(0x00543128, f32)
#define g_MapScaleZ             RE_GLOBAL(0x00543130, f32)
#define g_MapOriginX            RE_GLOBAL(0x00543134, f32)
#define g_MapOriginY            RE_GLOBAL(0x00543138, f32)
#define g_MapOriginZ            RE_GLOBAL(0x0054313C, f32)
#define g_LevelSky              RE_GLOBAL(0x00543140, HalNode)    // the ground's node, its data and object follow
#define g_Columns               RE_ARRAY(0x00549E30, DrawSpan)    // [2] columns the view covers in all
#define g_Unk_549E3C            RE_GLOBAL(0x00549E3C, f32)        // the time the vector below is for
#define g_EyeX                  RE_GLOBAL(0x00549E48, f32)        // the camera, in squares
#define g_EyeZ                  RE_GLOBAL(0x00549E4C, f32)
#define g_Unk_549E50            RE_GLOBAL(0x00549E50, HalVec3)
#define g_Unk_549E7C            RE_GLOBAL(0x00549E7C, u8)
#define g_Pulse                 RE_GLOBAL(0x00549E84, f32)
#define g_ScriptVec             RE_GLOBAL(0x00549E88, HalVec3)
#define g_ScriptVecOld          RE_GLOBAL(0x00549EA0, HalVec3)
#define g_MapOriginCopy         RE_GLOBAL(0x00549EB0, HalVec3)
#define g_Unk_549ECC            RE_GLOBAL(0x00549ECC, u16)
#define g_Unk_549ED8            RE_GLOBAL(0x00549ED8, u16)
#define g_GroundMem             RE_GLOBAL(0x00549EDC, u32)        // here a float, the frame of the water texture
#define g_EyeCellX              RE_GLOBAL(0x00549EF0, s32)
#define g_EyeCellZ              RE_GLOBAL(0x00549EF4, s32)
#define g_ScriptVecTime         RE_GLOBAL(0x00549F00, f32)

RE_FUNC(0x00472E30, void, __cdecl, Ground_Unk_472E30, (void));
RE_FUNC(0x0047C7D0, void, __fastcall, Ground_BeginDraw, (u8* draw, u8* P32* dl, HalDLChain* chain, u32 pass));
RE_FUNC(0x0047CB80, void, __fastcall, Ground_EndDraw, (u8* view, u8* P32* node, u8* P32* dl, HalDLChain* chain));

enum { WATER_FRAMES = 12 };
#define SQUARE_PER_UNIT  0.25f       // a square of the map is four units

// Rounds towards minus infinity, except that whole numbers below zero go one further.
static s32 Ground_Floor(f32 x)
{
    return !(x >= 0.0f) ? (s32)(s64)x - 1 : (s32)(s64)x;
}

void __fastcall Ground_DrawView(DrawView* views)
{
    const f32 seconds = RE_AT((const u8*)views + 0x290, f32);
    f32* frame = (f32*)&g_GroundMem;
    long double advanced = (long double)seconds * 10.0f + *frame;
    *frame = hal_Rounded(advanced);
    if (advanced >= (f32)WATER_FRAMES)
        *frame = hal_Rounded((long double)*frame - (f32)WATER_FRAMES);
    const u8 pass = (u8)(s64)*frame;
    if (g_OptionFlags2 & 1)
        g_Pulse = (f32)((Ai_Fsin((long double)*frame * 0.5) + 1.0f) * 0.5f);

    GroundOutline o;
    u8* draw = (u8*)&g_LevelSky;
    Ground_ClipPyramid((const u8*)views->camera, o.points);
    Ground_Outline(o.points, o.order, o.spans);
    Ground_Window(draw, o.points, o.order, o.spans, o.uv, pass);
    Terrain_FindSpans(draw, o.spans, (const f32 (*)[2])o.uv);
    Terrain_DrawGround(draw, RE_AT((const u8*)views + 0x290, f32));
    Ground_EndDraw((u8*)views, (u8* P32*)draw, &g_GroundDL, &g_WaterChain);
}
RE_HOOK(0x0046F750, Ground_DrawView);

// The eye and the four far corners of the camera. Where the corners are all below or all above the layer of the
// clouds and the eye is inside it, they are moved along their edges to the layer's edge.
void __fastcall Ground_ClipPyramid(const u8* camera, HalVec3* out)
{
    const u8* map = g_Map;
    const f32 low = hal_Rounded(((long double)RE_AT(map + 0x14, f32) - (long double)RE_AT(map + 0x20, f32) * 128.0f));
    const f32 high = hal_Rounded(((long double)RE_AT(map + 0x20, f32) * 127.0f + RE_AT(map + 0x14, f32)));
    const HalVec3* apex = (const HalVec3*)(camera + 0x80);
    const HalVec3* corners = (const HalVec3*)(camera + 0x8c);
    s32 below = 0, above = 0;
    for (s32 i = 0; i < 4; i++) {
        if (!(corners[i].y >= low))
            below++;
        else if (corners[i].y > high)
            above++;
    }
    out[0] = *apex;
    if ((below == 4 || above == 4) && apex->y > low && !(apex->y >= high)) {
        const f32 plane = below == 4 ? low : high;
        for (s32 i = 0; i < 4; i++) {
            long double dx = (long double)corners[i].x - out[0].x;
            const f32 dy = hal_Rounded(((long double)corners[i].y - out[0].y));
            const f32 dz = hal_Rounded(((long double)corners[i].z - out[0].z));
            const f32 t = hal_Rounded((((long double)plane - out[0].y) / dy));
            out[i + 1].x = hal_Rounded((dx * t + out[0].x));
            out[i + 1].y = hal_Rounded(((long double)dy * t + out[0].y));
            out[i + 1].z = hal_Rounded(((long double)dz * t + out[0].z));
        }
    } else {
        for (s32 i = 0; i < 4; i++)
            out[i + 1] = corners[i];
    }
}
RE_HOOK(0x0046F890, Ground_ClipPyramid);

// Which of two corners comes first going round, seen from `from`.
static int Ground_Turns(const HalVec3* from, const HalVec3* a, const HalVec3* b)
{
    return ((long double)b->z - from->z) * ((long double)a->x - from->x)
         > ((long double)b->x - from->x) * ((long double)a->z - from->z);
}

// The outline of the five points seen from above, by walking round from the one with the greatest z.
void __fastcall Ground_Outline(HalVec3* points, s32* order, s32* spans)
{
    // Corners 1 and 4, then 2 and 3, that lie on top of each other become one.
    for (s32 i = 0; i < 2; i++) {
        HalVec3* a = &points[i ? 2 : 1];
        const HalVec3* b = &points[i ? 3 : 4];
        long double dx = (long double)a->x - b->x;
        long double dz = (long double)a->z - b->z;
        if (!(dx * dx + dz * dz >= 1e-05)) {
            a->x = b->x;
            a->z = b->z;
        }
    }

    s32 topTie = 0, top = 0, bottomTie = 0, bottom = 0;
    for (s32 i = 1; i < OUTLINE_POINTS; i++) {
        const HalVec3* p = &points[i];
        const HalVec3* t = &points[top];
        if (p->z >= t->z) {
            if (p->z == t->z) {
                if (p->x > t->x)
                    topTie = top = i;
                else if (!(p->x < t->x))
                    topTie = i;
            } else {
                topTie = top = i;
            }
        }
        const HalVec3* b = &points[bottom];
        if (!(p->z > b->z)) {
            if (!(p->z < b->z) && !(p->x < b->x || p->x > b->x))
                bottomTie = i;
            else
                bottomTie = bottom = i;
        }
    }

    s32 cur = top, prev = -1, count = 1;
    s32* next = order;
    *next++ = cur;
    for (;;) {
        s32 best;
        if (cur == 0) {
            best = 1;
            for (s32 i = 2; i < OUTLINE_POINTS; i++)
                if (i != prev && Ground_Turns(&points[0], &points[best], &points[i]))
                    best = i;
        } else {
            best = 0;
            const s32 before = cur == 1 ? 4 : cur - 1;
            if (before != prev && Ground_Turns(&points[cur], &points[best], &points[before]))
                best = before;
            const s32 after = cur == 4 ? 1 : cur + 1;
            if (after != prev && Ground_Turns(&points[cur], &points[best], &points[after]))
                best = after;
        }
        if (best == bottom || best == bottomTie) {
            spans[3] = count;
            spans[2] = count;
        }
        count++;
        prev = cur;
        *next++ = best;
        cur = best;
        if (best == top || best == topTie)
            break;
    }
    spans[1] = count - 1;
    spans[0] = 0;
}
RE_HOOK(0x0046FA50, Ground_Outline);

// Moves the map's origin for a shake of the script, finds the columns of squares under the outline, and starts
// the display list of the ground.
void __fastcall Ground_Window(u8* draw, const HalVec3* points, const s32* order, const s32* spans, f32 (*uv)[2],
                           u32 pass)
{
    if (g_Unk_549E7C) {
        const f32 since = hal_Rounded(((long double)g_Time - g_ScriptVecTime));
        const f32 whole = hal_Rounded(((long double)g_Unk_549E3C - g_ScriptVecTime));
        if (!(since >= whole) && (whole < 0.0f || whole > 0.0f)) {
            long double t = (long double)since / whole;
            g_Unk_549E50.x = hal_Rounded((((long double)g_ScriptVec.x - g_ScriptVecOld.x) * t + g_ScriptVecOld.x));
            g_Unk_549E50.y = hal_Rounded((((long double)g_ScriptVec.y - g_ScriptVecOld.y) * t + g_ScriptVecOld.y));
            g_Unk_549E50.z = hal_Rounded((((long double)g_ScriptVec.z - g_ScriptVecOld.z) * t + g_ScriptVecOld.z));
        } else {
            g_Unk_549E50 = g_ScriptVec;
        }
    } else {
        g_Unk_549E50.z = 0.0f;
        g_Unk_549E50.y = 0.0f;
        g_Unk_549E50.x = 0.0f;
    }

    HalVec3* origin = (HalVec3*)(g_Map + 0x10);
    *origin = g_MapOriginCopy;
    origin->x = hal_Rounded((long double)g_Unk_549E50.x + origin->x);
    origin->y = hal_Rounded(((long double)g_Unk_549E50.y + origin->y));
    origin->z = hal_Rounded(((long double)g_Unk_549E50.z + origin->z));
    origin = (HalVec3*)(g_Map + 0x10);
    g_MapOriginX = -origin->x;
    g_MapOriginY = -origin->y;
    g_MapOriginZ = -origin->z;

    g_EyeX = hal_Rounded((((long double)g_MapOriginX + points[0].x) * g_MapScaleX * SQUARE_PER_UNIT));
    g_EyeZ = hal_Rounded((((long double)g_MapOriginZ + points[0].z) * g_MapScaleZ * SQUARE_PER_UNIT));
    for (s32 i = 0; i <= spans[1]; i++) {
        uv[i][0] = hal_Rounded((((long double)g_MapOriginX + points[order[i]].x) * g_MapScaleX * SQUARE_PER_UNIT));
        uv[i][1] = hal_Rounded((((long double)g_MapOriginZ + points[order[i]].z) * g_MapScaleZ * SQUARE_PER_UNIT));
    }
    g_EyeCellX = Ground_Floor(g_EyeX);
    g_EyeCellZ = Ground_Floor(g_EyeZ);

    // The least and the greatest column of the two sides of the outline.
    s16 column = (s16)Ground_Floor(uv[spans[1]][0]);
    g_Columns[0].first = column;
    for (s32 i = spans[2]; i < spans[1]; i++) {
        const s32 v = Ground_Floor(uv[i][0]);
        if (!(column < v))
            column = (s16)Ground_Floor(uv[i][0]);
        g_Columns[0].first = column;
    }
    g_Columns[0].first = column > 0 ? column : 0;
    column = (s16)Ground_Floor(uv[spans[2]][0]);
    g_Columns[0].last = column;
    for (s32 i = spans[0]; i < spans[2]; i++) {
        const s32 v = Ground_Floor(uv[i][0]);
        if (!(column > v))
            column = (s16)Ground_Floor(uv[i][0]);
        g_Columns[0].last = column;
    }
    const s32 last = (s32)RE_AT(g_Map, u16) - 1;
    g_Columns[0].last = column;
    if (!(column < last))
        g_Columns[0].last = (s16)last;
    Ground_Unk_472E30();

    HalNodeData* nodeData = (HalNodeData*)(draw + 0x10);
    HalObject* object = (HalObject*)(draw + 0x44);
    nodeData->objects = object;
    const f32* scale = (const f32*)(g_Map + 0x1c);
    hal_MtxSetScale(&nodeData->local, (f32)((long double)scale[0] * 4.0f), (f32)((long double)scale[1] * 4.0f),
                    (f32)((long double)scale[2] * 4.0f));
    const u8* map = g_Map;
    const f32 z = (f32)((long double)g_EyeCellZ * RE_AT(map + 0x24, f32) * 4.0f + RE_AT(map + 0x18, f32));
    const f32 y = (f32)((long double)RE_AT(map + 0x14, f32) - (long double)RE_AT(map + 0x20, f32) * 128.0f);
    const f32 x = (f32)((long double)g_EyeCellX * RE_AT(map + 0x1c, f32) * 4.0f + RE_AT(map + 0x10, f32));
    hal_MtxAddTranslation(&nodeData->local, x, y, z);
    HalNode* node = (HalNode*)draw;
    node->data = nodeData;
    node->children = NULL;
    node->prev = NULL;
    node->next = NULL;
    Nop_439BA0();
    Ground_BeginDraw(draw, &g_GroundDL, &g_WaterChain, pass);
    g_Unk_549ECC = 0xffff;
    g_Unk_549ED8 = 0xffff;
}
RE_HOOK(0x0046FD90, Ground_Window);
