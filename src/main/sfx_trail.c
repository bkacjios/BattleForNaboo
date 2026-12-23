// ghidra: 131
// Effects: the ribbon trails of engines and missiles.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/sfx_trail.h"
#include "main/frame_step.h"

#include <stddef.h>

#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_StripLink        RE_ARRAY(0x00558598, u32)
#define g_Unk559324       RE_GLOBAL(0x00559324, u32)

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

enum {
    TRAIL_POINTS = 8,           // the ring of vertex pairs
    TRAIL_SEGMENTS = 7,
    TRAIL_LIFE = 6,             // frames kept after the object is gone
    TRAIL_FADE = 0x80,
    TRAIL_STRIP_SIZE = 0x210,   // the part copied from the effects' shared strip
    TRAIL_LIST = 3,             // of the view
    TRAIL_U_END = 0x1000,
};

// The block both starters fill. A negative group: the trail leaves from offset in the object's frame.
typedef struct TrailCreate {
    u32 obj;                    // copied as a whole word
    s16 count;                  // +04 the phase runs 7 / count points per unit
    u8 locator;                 // +06
    u8 unk_07;
    s32 group;                  // +08
    f32 width;                  // +0c
    const HalVec3* P32 offset;      // +10 may be NULL with a locator
    const u32* P32 color;           // +14 may be NULL
    u8 unk_18;
    u8 perSegment;              // +19 color is a list, one per cross line
} TrailCreate;

typedef struct TrailVertex {
    s16 x, y, z, w;             // 1/64 units about the newest position
} TrailVertex;

typedef struct TrailPrim {
    u8 unk_00[0x0c];
    u16 index[4];               // +0c
    s16 uv[4][2];               // +14
    u8 color[4][4];             // +24
} TrailPrim;                    // 0x34

typedef struct TrailFx {
    u32 target;                 // +00
    u16 points;                 // +04 finished ones
    u16 life;                   // +06
    u8 moved;                   // +08 take a sample at the next draw
    u8 dead;                    // +09
    u8 fade;                    // +0a
    u8 locator;                 // +0b
    s32 group;                  // +0c
    f32 width;                  // +10
    f32 phase;                  // +14
    f32 rate;                   // +18
    HalVec3 pos;                // +1c of the object at the last sample
    HalVec3 last;               // +28 the trail's point then, from pos
    HalVec3 offset;             // +34
    u32 color;                  // +40
    const u8* P32 colors;           // +44
    u8 link[0x14];              // +48 the copy of the shared strip from here
    HalMatrix matrix;           // +5c
    u8 object[0x50];            // +8c
    u8 mesh[0x10];              // +dc
    TrailPrim prim[TRAIL_SEGMENTS]; // +ec
    TrailVertex vertex[TRAIL_POINTS][2]; // +258
} TrailFx;                      // 0x2d8

_Static_assert(offsetof(TrailFx, matrix) == 0x5c, "TrailFx.matrix");
_Static_assert(offsetof(TrailFx, prim) == 0xec, "TrailFx.prim");
_Static_assert(offsetof(TrailFx, vertex) == 0x258, "TrailFx.vertex");
_Static_assert(sizeof(TrailFx) == 0x2d8, "TrailFx");

static s16 Fix(long double v)
{
    return (s16)(s64)v;
}

static void TrailCreateFx(GameObj* obj, const TrailCreate* p)
{
    TrailFx* fx = gsys_malloc(sizeof(TrailFx), 0);
    obj->mem = fx;
    fx->target = p->obj;
    hal_MemCopy(fx->link, g_StripLink, TRAIL_STRIP_SIZE);
    *(void* P32*)(fx->link + 0x0c) = fx->link + 0x10;
    *(void* P32*)(fx->link + 0x10) = fx->object;
    *(void* P32*)(fx->object + 0x20) = fx->mesh;
    *(void* P32*)(fx->object + 0x24) = fx->vertex;
    *(void* P32*)(fx->mesh + 0x08) = fx->prim;
    if (p->color == NULL) {
        u8* c = (u8*)&fx->color;
        c[3] = 0x80;
        c[2] = 0xFF;
        c[1] = 0xFF;
        c[0] = 0xFF;
    } else {
        fx->color = *p->color;
    }
    for (int i = 0; i < TRAIL_SEGMENTS; i++)
        for (int k = 0; k < 4; k++)
            *(u32*)fx->prim[i].color[k] = fx->color;
    fx->moved = 0;
    fx->dead = 0;
    fx->fade = 0;
    fx->colors = p->perSegment ? (const u8*)p->color : NULL;
    fx->points = 0;
    fx->life = TRAIL_LIFE;
    fx->width = p->width;
    fx->group = p->group;
    fx->locator = p->locator;
    if (p->offset != NULL)
        fx->offset = *p->offset;
    fx->phase = 0.0f;
    fx->rate = hal_Rounded(7.0f / (long double)p->count);
    List_Insert(g_FadingList, obj);
    g_Unk559324++;
}

static void TrailUpdate(GameObj* obj, TrailFx* fx, const f32* dt)
{
    if (!fx->dead) {
        GameObj* target = Obj_Get((ObjId)fx->target);
        if (target != NULL && Obj_Get((ObjId)fx->target)->inst != NULL) {
            fx->moved = 1;
            if (!fx->fade)
                return;
            long double step = (long double)fx->fade * *dt;
            step += step;
            if (!((long double)fx->prim[0].color[0][3] > step)) {
                Obj_Delete(obj->id);
                return;
            }
#ifdef RE_ENHANCEMENTS
            u8 less = (u8)Frame_Count((s32)(step / g_FrameSteps), g_FrameSteps);
#else
            u8 less = (u8)(s64)step;
#endif
            for (int i = 0; i < TRAIL_SEGMENTS; i++)
                for (int k = 0; k < 4; k++)
                    fx->prim[i].color[k][3] -= less;
            return;
        }
    }
#ifdef RE_ENHANCEMENTS
    fx->life = fx->life > g_FrameTicks ? fx->life - g_FrameTicks : 0;
    if (fx->life == 0)
#else
    if (--fx->life == 0)
#endif
        Obj_Delete(obj->id);
}

// The two vertices of the point from where the object was last sampled.
static void TrailPair(TrailVertex* pair, const HalVec3* at, const HalVec3* side)
{
    pair[0].x = Fix(((long double)at->x - side->x) * 64.0f);
    pair[0].y = Fix(((long double)at->y - side->y) * 64.0f);
    pair[0].z = Fix(((long double)at->z - side->z) * 64.0f);
    pair[1].x = Fix(((long double)side->x + at->x) * 64.0f);
    pair[1].y = Fix(((long double)side->y + at->y) * 64.0f);
    pair[1].z = Fix(((long double)side->z + at->z) * 64.0f);
}

static void TrailSample(TrailFx* fx, const ModelView* view, const ObjFrame* frame)
{
    if (fx->points == 0) {
        fx->pos = frame->pos;
        hal_MtxSetScale(&fx->matrix, 4.0f, 4.0f, 4.0f);
        hal_MtxAddTranslation(&fx->matrix, fx->pos.x, fx->pos.y, fx->pos.z);
    }
    HalVec3 at, side;
    if (fx->group >= 0) {
        ObjFrame locator;
        Model_GetLocatorFrameEx((ModelInst*)Obj_Get((ObjId)fx->target)->inst, NULL, fx->locator, &fx->group, &locator,
                                NULL, 0);
        hal_VecCross(&side, &locator.fwd, &locator.up);
        at = locator.pos;
    } else {
        HalMatrix m;
        Frame_ToMatrix(&m, frame, 1.0f);
        hal_MtxTransformPoint(&m, &fx->offset, &at);
        const HalVec3* eye = &view->camera->pos;
        side.x = hal_Rounded((long double)at.x - eye->x);
        side.y = hal_Rounded((long double)at.y - eye->y);
        side.z = hal_Rounded((long double)at.z - eye->z);
        hal_VecCross(&side, &frame->fwd, &side);
        hal_VecNormalize(&side);
        if (side.x > 0.0f) {
            side.x = -side.x;
            side.y = -side.y;
            side.z = -side.z;
        }
    }

    // the point from the last sample
    at.x = hal_Rounded((long double)at.x - fx->pos.x);
    at.y = hal_Rounded((long double)at.y - fx->pos.y);
    at.z = hal_Rounded((long double)at.z - fx->pos.z);
    if ((long double)at.z * at.z + (long double)at.y * at.y + (long double)at.x * at.x > 65536.0f) {
        // The object went too far for the vertices: move their origin to it.
        HalVec3 shift;
        shift.x = hal_Rounded(((long double)frame->pos.x - fx->pos.x) * 64.0f);
        shift.y = hal_Rounded(((long double)frame->pos.y - fx->pos.y) * 64.0f);
        shift.z = hal_Rounded(((long double)frame->pos.z - fx->pos.z) * 64.0f);
        at.x = hal_Rounded(at.x - ((long double)frame->pos.x - fx->pos.x));
        at.y = hal_Rounded(at.y - ((long double)frame->pos.y - fx->pos.y));
        at.z = hal_Rounded(at.z - ((long double)frame->pos.z - fx->pos.z));
        fx->last.x = hal_Rounded(fx->last.x - ((long double)frame->pos.x - fx->pos.x));
        fx->last.y = hal_Rounded(fx->last.y - ((long double)frame->pos.y - fx->pos.y));
        fx->last.z = hal_Rounded(fx->last.z - ((long double)frame->pos.z - fx->pos.z));
        fx->pos = frame->pos;
        hal_MtxSetScale(&fx->matrix, 4.0f, 4.0f, 4.0f);
        hal_MtxAddTranslation(&fx->matrix, fx->pos.x, fx->pos.y, fx->pos.z);
        for (int i = 0; i < TRAIL_POINTS * 2; i++) {
            TrailVertex* v = &fx->vertex[0][0] + i;
            v->x = (s16)(v->x - Fix(shift.x));
            v->y = (s16)(v->y - Fix(shift.y));
            v->z = (s16)(v->z - Fix(shift.z));
        }
    }
    side.x = hal_Rounded((long double)side.x * fx->width);
    side.y = hal_Rounded((long double)side.y * fx->width);
    side.z = hal_Rounded((long double)side.z * fx->width);

    if (fx->points == 0) {
        TrailPair(fx->vertex[0], &at, &side);
        fx->points++;
        fx->phase = 0.0f;
        fx->last = at;
        return;
    }
    long double dz = (long double)fx->last.z - at.z;
    long double dy = (long double)fx->last.y - at.y;
    long double dx = (long double)fx->last.x - at.x;
    fx->last = at;
    long double phase = __builtin_sqrtl(dx * dx + dy * dy + dz * dz) * fx->rate + fx->phase;
    if (phase > 1.0f) {
        // points from the last one towards this one
        const TrailVertex* newest = fx->vertex[(fx->points - 1) % TRAIL_POINTS];
        TrailVertex from[2] = { newest[0], newest[1] };
        HalVec3 toA, toB;
        toA.x = hal_Rounded(((long double)at.x - side.x) * 64.0f - from[0].x);
        toA.y = hal_Rounded(((long double)at.y - side.y) * 64.0f - from[0].y);
        toA.z = hal_Rounded(((long double)at.z - side.z) * 64.0f - from[0].z);
        toB.x = hal_Rounded(((long double)side.x + at.x) * 64.0f - from[1].x);
        toB.y = hal_Rounded(((long double)side.y + at.y) * 64.0f - from[1].y);
        toB.z = hal_Rounded(((long double)side.z + at.z) * 64.0f - from[1].z);
        long double t = 1.0f;
        while (phase - t > 0.0f) {
            long double f = t / phase;
            TrailVertex* v = fx->vertex[fx->points % TRAIL_POINTS];
            v[0].x = (s16)(Fix(f * toA.x) + from[0].x);
            v[0].y = (s16)(Fix(f * toA.y) + from[0].y);
            v[0].z = (s16)(Fix(f * toA.z) + from[0].z);
            v[1].x = (s16)(Fix(f * toB.x) + from[1].x);
            v[1].y = (s16)(Fix(f * toB.y) + from[1].y);
            v[1].z = (s16)(Fix(f * toB.z) + from[1].z);
            fx->points++;
            t += 1.0f;
        }
        phase -= t - 1.0f;
    }
    // the tip, which the next sample moves again
    if (phase > 0.0f)
        TrailPair(fx->vertex[fx->points % TRAIL_POINTS], &at, &side);
    fx->phase = hal_Rounded(phase);
}

static void TrailDraw(TrailFx* fx, ModelView* view)
{
    if (fx->moved) {
        const ObjFrame* frame = Obj_GetFrame((ObjId)fx->target);
        if (frame != NULL && Obj_Get((ObjId)fx->target) != NULL && Obj_Get((ObjId)fx->target)->inst != NULL) {
            TrailSample(fx, view, frame);
            fx->moved = 0;
        }
    }
    s32 points = fx->points;
    if (points <= 1 && (points == 0 || !(fx->phase > 0.0f)))
        return;
    s32 count, first, newest;
    if (fx->phase > 0.0f) {
        count = points;
        if (count > fx->life + 1)
            count = fx->life + 1;
        first = points - count;
        newest = points % TRAIL_POINTS;
    } else {
        count = points - 1;
        if (count > fx->life)
            count = fx->life;
        first = points - count - 1;
        newest = (points - 1) % TRAIL_POINTS;
    }
    u32 slot = first % TRAIL_POINTS;
    const TrailVertex* a = &fx->vertex[slot][0];
    const TrailVertex* b = &fx->vertex[newest][0];
    HalVec3 half, center;
    half.x = hal_Rounded((long double)(a->x - b->x) * (1.0f / 128));
    half.y = hal_Rounded((long double)(a->y - b->y) * (1.0f / 128));
    half.z = hal_Rounded((long double)(a->z - b->z) * (1.0f / 128));
    center.x = hal_Rounded((long double)b->x * (1.0f / 64) + fx->pos.x + half.x);
    center.y = hal_Rounded((long double)b->y * (1.0f / 64) + fx->pos.y + half.y);
    center.z = hal_Rounded((long double)b->z * (1.0f / 64) + fx->pos.z + half.z);
    f32 radius = hal_Rounded(__builtin_sqrtl((long double)half.z * half.z + (long double)half.y * half.y
                                             + (long double)half.x * half.x));
    if (!(u8)hal_SphereInView((const HalView*)(uintptr_t)view->unk_00, NULL, &center, radius, NULL))
        return;
    s32 u = TRAIL_U_END;
    const u8* color = fx->colors;
    *(s32*)(fx->mesh + 0x0c) = count;
    s32 step = TRAIL_U_END / count;
    for (s32 i = 0; i < count; i++) {
        TrailPrim* p = &fx->prim[i];
        p->index[0] = (u16)(slot * 2);
        p->index[1] = (u16)(slot * 2 + 1);
        slot = (slot + 1) % TRAIL_POINTS;
        p->index[3] = (u16)(slot * 2);
        p->index[2] = (u16)(slot * 2 + 1);
        p->uv[1][1] = (s16)u;
        p->uv[0][1] = (s16)u;
        u -= step;
        p->uv[3][1] = (s16)u;
        p->uv[2][1] = (s16)u;
        if (color != NULL) {
            for (int k = 0; k < 3; k++) {
                p->color[0][k] = p->color[1][k] = color[k];
                p->color[2][k] = p->color[3][k] = color[4 + k];
            }
            color += 4;
        }
    }
    *(u32*)fx->link = (u32)(uintptr_t)view->lists[TRAIL_LIST];
    view->lists[TRAIL_LIST] = (HalNode*)fx->link;
}

u32 __fastcall Sfx_TrailHandler(GameObj* obj, s32 msg, void* data)
{
    TrailFx* fx = obj->mem;
    switch ((u16)msg) {
    case 1:
        TrailCreateFx(obj, data);
        break;
    case 2:
        g_Unk559324--;
        break;
    case 3:
        TrailUpdate(obj, fx, data);
        break;
    case 4:
        TrailDraw(fx, data);
        break;
    case 9:
        fx->fade = TRAIL_FADE;
        break;
    }
    return 1;
}
RE_HOOK(0x004D3560, Sfx_TrailHandler);
