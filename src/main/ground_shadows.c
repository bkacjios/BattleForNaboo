// The second set of projected shadows. It works like main/shadows.c, with the slots taken from one pool and the shadow
// drawn as a square turned to the slope of the ground, not as a grid of vertices.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/ground_shadows.h"
#include "main/random.h"
#include "main/shadows.h"
#include "main/frame_step.h"

enum {
    TEXTURES = 18,
    SMALL_SHADOWS = 30,
    LARGE_SHADOWS = 10,
    SHADOWS = SMALL_SHADOWS + LARGE_SHADOWS,
};

#define g_Textures          RE_ARRAY(0x00557E28, u16)       // [18] g_ShadowTextures of main/shadows.c
#define g_Probes            RE_GLOBAL(0x005571B8, u16)      // shared with main/shadows.c: at most 3 looks a frame
#define g_Unk_5571bc        RE_GLOBAL(0x005571BC, u32)
RE_VAR(0x005571C0, const ObjFrame* P32, g_ShadowTransform);
RE_VAR_DEF(0x005571C0, 4, const ObjFrame* P32, g_ShadowTransform);
#define g_ShadowMask        RE_GLOBAL(0x00557E4C, u16)
#define g_ProbeFrame        RE_GLOBAL(0x00557E50, u32)
RE_VAR(0x00557E54, struct GroundShadow* P32, g_Pool);
RE_VAR_DEF(0x00557E54, 4, struct GroundShadow* P32, g_Pool);
#define g_SmallCount        RE_GLOBAL(0x00557E58, u32)
#define g_LargeCount        RE_GLOBAL(0x00557E5C, u32)
#define g_FrameCount        RE_GLOBAL(0x00542D28, u32)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_Terrain           RE_GLOBAL(0x00543120, const u8* P32)

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00488D00, x87_ret, __fastcall, Ground_Height, (const HalVec3* pos, u32 room, void* hit));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Probe, (void* hit, f32 x, f32 z));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));

// The square of one texture: two primitives, their list and the object every shadow of the kind draws through.
typedef struct ShadowTemplate {
    u8 prims[2][0x28];
    u32 list[4];                    // +50 [2] the primitives, [3] their count
    u8 object[0x50];                // +60
} ShadowTemplate;                   // 0xb0
_Static_assert(sizeof(ShadowTemplate) == 0xb0, "ShadowTemplate");

#define g_Templates         ((ShadowTemplate*)RE_ADDR(0x005571C8))

typedef struct GroundShadow {
    u8 used;
    u8 large;                       // of the last ten slots
    u8 fresh;
    u8 keepHeight;                  // in rooms, don't look for the ground again
    f32 offsetRight;                // +04
    f32 offsetForward;
    u32 widthBits;                  // +0c floats
    u32 lengthBits;                 // +10
    f32 sunFactor;                  // +14
    f32 fadeHeight;
    f32 alpha;                      // +1c
    s16 strength;                   // +20 negative: hidden from the camera
    s8 probeTimer;                  // +22
    u8 unk_23;
    f32 height;                     // +24
    HalVec3 lastPos;                // +28 of the transform
    HalVec3 lastFwd;                // +34
    u8* P32 object;                     // +40
    HalMatrix matrix;               // +44
    u32 node[4];                    // +74 the draw list entry: next, unk, 0, the object and matrix above
    u8 obj[0x50];                   // +84
} GroundShadow;                     // 0xd4
_Static_assert(sizeof(GroundShadow) == 0xd4, "GroundShadow");

void __cdecl GroundShadows_ClearPool(void)
{
    if (!g_HasGround && !g_LevelHasRooms) {
        g_Pool = NULL;
    } else {
        g_Pool = gsys_malloc(SHADOWS * sizeof(GroundShadow), 0);
        memset(g_Pool, 0, SHADOWS * sizeof(GroundShadow));
        for (int i = 0; i < SHADOWS; i++) {
            g_Pool[i].used = 0;
            g_Pool[i].large = 0;
        }
    }
    g_SmallCount = 0;
    g_LargeCount = 0;
}
RE_HOOK(0x004CF260, GroundShadows_ClearPool);

void __cdecl GroundShadows_Init(void)
{
    memset((void*)g_Textures, 0xFF, TEXTURES * sizeof(u16));
    memset(g_Templates, 0, TEXTURES * sizeof(ShadowTemplate));
    for (int i = 0; i < TEXTURES; i++) {
        ShadowTemplate* t = &g_Templates[i];
        hal_MemCopy(t->prims, (const void*)RE_ADDR(0x005320E8), sizeof t->prims);
        t->list[2] = (u32)(uintptr_t)t->prims;
        t->list[3] = 2;
        *(u32*)(t->object + 8) = 0x2960008;
        *(u32*)(t->object + 0xC) = 1;
        *(void* P32*)(t->object + 0x20) = t->list;
        *(u32*)(t->object + 0x24) = RE_ADDR(0x00532138);     // the vertices
        *(u16*)(t->object + 0x48) = 6;
        hal_ClearObjectViewFlags((HalObject*)t->object);
    }
    g_Unk_5571bc = 0;
    GroundShadows_ClearPool();
}
RE_HOOK(0x004CF1A0, GroundShadows_Init);

void __cdecl GroundShadows_FreePool(void)
{
    if (g_Pool != NULL) {
        gsys_free(g_Pool);
        g_Pool = NULL;
    }
    g_SmallCount = 0;
    g_LargeCount = 0;
}
RE_HOOK(0x004CF300, GroundShadows_FreePool);

GroundShadow* __fastcall GroundShadow_Create(u32 kind, u8 keepHeight, u32 width, u32 length, u8 large)
{
    if ((!g_HasGround && !g_LevelHasRooms) || g_StartLevel == 0x14)
        return NULL;
    GroundShadow* shadow;
    u32 i;
    if (large && g_LargeCount < LARGE_SHADOWS) {
        for (i = SMALL_SHADOWS; i < SHADOWS && g_Pool[i].used; i++) {}
        if (i == SHADOWS)
            return NULL;
        shadow = &g_Pool[i];
        shadow->large = 1;
        g_LargeCount++;
    } else {
        if (g_SmallCount >= SMALL_SHADOWS)
            return NULL;
        for (i = 0; i < SMALL_SHADOWS && g_Pool[i].used; i++) {}
        if (i == SMALL_SHADOWS)
            return NULL;
        shadow = &g_Pool[i];
        shadow->large = 0;
        g_SmallCount++;
    }
    u8 k = (u8)kind;
    Shadow_LoadTexture(k);
    ShadowTemplate* t = &g_Templates[k];
    u32 material = (u32)g_Textures[k] << 16;
    *(u32*)&t->prims[0][8] = material;
    *(u32*)&t->prims[1][8] = material;
    shadow->node[2] = 0;
    shadow->node[3] = (u32)(uintptr_t)&shadow->object;
    shadow->node[0] = 0;
    shadow->object = shadow->obj;
    *(u32*)shadow->obj = 0;
    *(void* P32*)(shadow->obj + 4) = t->object;
    *(u32*)(shadow->obj + 8) = 0x2960005;
    *(u32*)(shadow->obj + 0xC) = 1;
    hal_ClearObjectViewFlags((HalObject*)shadow->obj);
    shadow->widthBits = width;
    shadow->lengthBits = length;
    shadow->offsetForward = 0.0f;
    shadow->offsetRight = 0.0f;
    shadow->fadeHeight = 20.0f;
    switch (k) {
    case 1:
    case 4:
    case 5:
    case 6:
    case 7:
    case 9:
    case 10:
    case 12:
    case 13:
    case 17:
        shadow->alpha = 0.5f;
        break;
    default:
        shadow->alpha = 1.0f;
        break;
    }
    shadow->sunFactor = 0.5f;
    shadow->probeTimer = 0;
    shadow->strength = 0xFF;
    shadow->used = 1;
    shadow->fresh = 1;
    shadow->keepHeight = keepHeight;
    shadow->height = 0.0f;
    memset(&shadow->lastFwd, 0, sizeof shadow->lastFwd);
    memset(&shadow->lastPos, 0, sizeof shadow->lastPos);
    return shadow;
}
RE_HOOK(0x004CF340, GroundShadow_Create);

void __fastcall GroundShadow_Free(GroundShadow* shadow)
{
    if ((!g_HasGround && !g_LevelHasRooms) || !shadow->used)
        return;
    if (shadow->large)
        g_LargeCount--;
    else
        g_SmallCount--;
    shadow->used = 0;
}
RE_HOOK(0x004CF5C0, GroundShadow_Free);

// The matrix of a square at pos, its length along fwd and its face along up.
static void SetMatrix(GroundShadow* shadow, const HalVec3* pos, const HalVec3* fwd, const HalVec3* normal)
{
    ObjFrame frame;
    frame.pos = *pos;
    frame.fwd = *fwd;
    frame.up = *normal;
    HalVec3 side;
    hal_VecCross(&side, &frame.up, &frame.fwd);
    hal_VecCross(&frame.up, &frame.fwd, &side);
    hal_VecNormalize(&frame.up);
    HalVec3 scale;
    *(u32*)&scale.x = shadow->widthBits;
    scale.y = 1.0f;
    *(u32*)&scale.z = shadow->lengthBits;
    Frame_ToMatrixScaled(&shadow->matrix, &frame, &scale);
}

static int Same(f32 a, f32 b)
{
    return !__builtin_islessgreater(a, b);
}

void __fastcall GroundShadow_Project(ModelView* view, const ObjFrame* transform, GroundShadow* shadow, u32 mask)
{
    u8 rooms = g_LevelHasRooms;
    if (!g_HasGround && !rooms)
        return;
    u8 changed = 1;
    const HalVec3* stored = (const HalVec3*)&shadow->matrix.m[9];
    if (!shadow->fresh && Same(transform->pos.x, shadow->lastPos.x) && Same(transform->pos.y, shadow->lastPos.y)
        && Same(transform->pos.z, shadow->lastPos.z) && Same(transform->fwd.x, shadow->lastFwd.x)
        && Same(transform->fwd.y, shadow->lastFwd.y) && Same(transform->fwd.z, shadow->lastFwd.z)
        && Same(transform->pos.x, stored->x) && Same(transform->pos.z, stored->z))
        changed = 0;
    g_ShadowTransform = transform;
    g_ShadowMask = (u16)mask;

    HalVec3 pos, normal = {0.0f, 1.0f, 0.0f};
    u32 hit[13];
    if (transform != NULL && changed) {
        const HalVec3 *fwd = &transform->fwd, *up = &transform->up;
        pos.x = (f32)(((long double)fwd->z * up->y - (long double)up->z * fwd->y) * shadow->offsetRight
                      + (long double)shadow->offsetForward * fwd->x + transform->pos.x);
        pos.z = (f32)(((long double)up->x * fwd->y - (long double)up->y * fwd->x) * shadow->offsetRight
                      + (long double)shadow->offsetForward * fwd->z + transform->pos.z);
        if (rooms) {
            if (shadow->keepHeight && !shadow->fresh) {
                pos.y = shadow->height;
                normal.x = shadow->matrix.m[1];
                normal.y = shadow->matrix.m[4];
                normal.z = shadow->matrix.m[7];
                hal_VecNormalize(&normal);
            } else {
                pos.y = (f32)((long double)transform->pos.y - 1.0f);
                long double y = Ground_Height(&pos, mask, hit);
                pos.y = hal_Rounded(y);
                if (y == -690000.0f)
                    return;
                normal = *(const HalVec3*)&hit[4];
            }
        } else {
            pos.y = hal_Rounded(Terrain_Probe(hit, pos.x, pos.z));
            long double shift = ((long double)pos.y - transform->pos.y) * shadow->sunFactor;
            const u8* terrain = g_Terrain;
            pos.x = hal_Rounded(shift * *(const f32*)(terrain + 0x34) + pos.x);
            pos.z = hal_Rounded(shift * *(const f32*)(terrain + 0x3C) + pos.z);
            pos.y = hal_Rounded(Terrain_Probe(hit, pos.x, pos.z));
            normal = *(const HalVec3*)&hit[4];
        }
        shadow->height = pos.y;
        shadow->lastPos = transform->pos;
        shadow->lastFwd = transform->fwd;
    } else {
        pos = *stored;
    }

    u8 built = 0;
    if (shadow->fresh) {
        SetMatrix(shadow, &pos, &transform->fwd, &normal);
        built = 1;
    }
    if (view != NULL) {
        f32 width, length;
        *(u32*)&width = shadow->widthBits;
        *(u32*)&length = shadow->lengthBits;
        f32 radius = width > length ? width : length;
        if (Model_SphereVisibleViews(view, &pos, radius) == 0) {
            shadow->fresh = 0;
            return;
        }
    }
    shadow->fresh = 0;

#ifdef RE_ENHANCEMENTS
    shadow->probeTimer = (s8)(shadow->probeTimer - g_FrameTicks);
    if (shadow->probeTimer <= 0) {
#else
    if (--shadow->probeTimer <= 0) {
#endif
        u16 count = 0;
        u8 look = 1;
        if (g_ProbeFrame == g_FrameCount) {
            count = g_Probes;
            look = count < 3;
        } else {
            g_ProbeFrame = g_FrameCount;
        }
#ifdef RE_FIXES
        if (view == NULL)
            look = 0;
#endif
        if (look) {
            g_Probes = (u16)(count + 1);
            // Quirk: the view is read here without the check above.
            const HalVec3* camera = &view->camera->pos;
            HalVec3 toCamera;
            toCamera.x = (f32)((long double)camera->x - pos.x);
            toCamera.y = (f32)((long double)camera->y - pos.y);
            toCamera.z = (f32)((long double)camera->z - pos.z);
            u8 hidden = g_LevelHasRooms
                            ? World_HitRoom(*(const u32*)&g_ShadowMask, &pos, &toCamera, hit, 0x20)
                            : Ground_HitSegment(&pos, &toCamera, hit, 0x20);
            if (hidden) {
                s32 s = shadow->strength;
                shadow->strength = (s16)-(s < 0 ? -s : s);
            } else if (shadow->strength == 0) {
                shadow->strength = 1;
            } else if (shadow->strength < 0) {
                shadow->strength = (s16)-shadow->strength;
            }
            shadow->probeTimer = (s8)((Random_Next() & 7) + 4);
        } else {
            shadow->probeTimer = (s8)(Random_Next() & 7);
        }
    }

    if (shadow->strength == 0)
        return;
    if (shadow->strength < 0) {
#ifdef RE_ENHANCEMENTS
        shadow->strength = (s16)(shadow->strength + Frame_Count(0x20, g_FrameSteps));
#else
        shadow->strength = (s16)(shadow->strength + 0x20);
#endif
        if (shadow->strength >= 0)
            shadow->strength = 0;
    } else {
#ifdef RE_ENHANCEMENTS
        shadow->strength = (s16)(shadow->strength + Frame_Count(0x20, g_FrameSteps));
#else
        shadow->strength = (s16)(shadow->strength + 0x20);
#endif
        if (shadow->strength > 0xFF)
            shadow->strength = 0xFF;
    }

    s32 strength = shadow->strength < 0 ? -shadow->strength : shadow->strength;
    if (transform != NULL && changed) {
        long double k = 1.0f - ((long double)pos.y - transform->pos.y) / shadow->fadeHeight;
        if (!(k >= 0.0f))
            return;
        shadow->obj[0x17] = (u8)(s32)((long double)strength * shadow->alpha);
        if (!built)
            SetMatrix(shadow, &pos, &transform->fwd, &normal);
    } else {
        shadow->obj[0x17] = (u8)(s32)((long double)strength * shadow->alpha);
    }
    if (view != NULL) {
        shadow->node[0] = (u32)(uintptr_t)view->lists[1];
        view->lists[1] = (HalNode*)shadow->node;
    }
}
RE_HOOK(0x004CF610, GroundShadow_Project);
