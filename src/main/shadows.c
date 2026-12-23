// Projected shadows: creation and the two kinds of shadow object. A shadow is a 3 by 3 grid of
// vertices laid on the terrain (flat in rooms).
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/shadows.h"
#include "main/object.h"
#include "main/random.h"
#include "main/frame_step.h"
#include "world/ground.h"
#include "world/move.h"

#define g_ShadowTextures  RE_ARRAY(0x00557E28, u16)         // [16] material per kind, 0xffff = not loaded
#define g_ShadowList      RE_GLOBAL(0x005430E0, u32)
#define g_FadingList      RE_GLOBAL(0x005430D0, u32)

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x00484A80, u8*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));
RE_FUNC(0x00484B00, void, __fastcall, Bitmap_Relocate, (void* base, void* bitmap));
#define g_ShadowProbes    RE_GLOBAL(0x005571B8, u16)        // looks at the camera this frame, at most 3
#define g_ShadowTransform RE_GLOBAL(0x005571C0, const ObjFrame* P32)
#define g_ShadowMask      RE_GLOBAL(0x00557E4C, u16)
#define g_ShadowFrame     RE_GLOBAL(0x00557E50, u32)
#define g_ShadowQuads     RE_ARRAY(0x00532168, HalQuad)     // [4] the template
#define g_FrameCount      RE_GLOBAL(0x00542D28, u32)
#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_Terrain         RE_GLOBAL(0x00543120, const GroundMap* P32)

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00488D00, x87_ret, __fastcall, Ground_Height, (const HalVec3* pos, u32 room, u32 unused));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (u32 a, f32 x, f32 z));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (u32 a, f32 x, f32 z));
RE_FUNC(0x0044C840, const ObjFrame*, __fastcall, Camera_Frame, (u32 camera));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));

// Loads a shadow bitmap; asking for kind 0 also loads kinds 1 to 3.
void __fastcall Shadow_LoadTexture(u32 kind)
{
    if (g_ShadowTextures[kind] != 0xFFFF)
        return;
    char name[0x40];
    crt_sprintf(name, "pl_crafts/sh%02d", kind);
    u8* data = Data_LoadResourceEx(name, 0);
    HalTexInfo* info = (HalTexInfo*)(data + 4);
    Bitmap_Relocate(info, info);
    HalMaterial material;
    *(u32*)(data + 0x34) |= 0x20000000;
    material.flags = 1;
    material.name[0] = 0;
    g_ShadowTextures[kind] = hal_MaterialCreateAuto(&material, info, 0);
    gsys_free(data);
    if (g_ShadowTextures[1] == 0xFFFF)
        Shadow_LoadTexture(1);
    if (g_ShadowTextures[2] == 0xFFFF)
        Shadow_LoadTexture(2);
    if (g_ShadowTextures[3] == 0xFFFF)
        Shadow_LoadTexture(3);
}
RE_HOOK(0x004CE070, Shadow_LoadTexture);

Shadow* __thiscall Shadow_Create(u8 kind, u32 width, u32 length)
{
    Shadow* shadow = gsys_malloc(sizeof(Shadow), 0);
    Shadow_LoadTexture(kind);
    Shadow_InitGeometry(shadow, g_ShadowTextures[kind]);
    shadow->widthBits = width;
    shadow->lengthBits = length;
    shadow->offsetForward = 0.0f;
    shadow->offsetRight = 0.0f;
    shadow->fadeHeight = 100.0f;
    switch (kind) {
    case 0:
    case 4:
    case 5:
    case 6:
    case 7:
    case 9:
    case 10:
    case 12:
    case 14:
    case 15:
        shadow->alpha = 0.5f;
        shadow->sunFactor = 0.5f;
        break;
    default:
        shadow->sunFactor = 0.5f;
        shadow->alpha = 1.0f;
        break;
    }
    shadow->probeTimer = 0;
    shadow->strength = 0xFF;
    return shadow;
}
RE_HOOK(0x004CE160, Shadow_Create);

typedef struct ShadowObj {
    HalVec3 position;
    Shadow* P32 shadow;
    f32 alpha;
    f32 rate;               // alpha lost per unit of time
} ShadowObj;

typedef struct ShadowParams {
    const f32* P32 transform;
    u32 width;
    u32 length;
    u16 kind;
} ShadowParams;

typedef struct FadingParams {
    f32 x;
    f32 z;
    u32 width;
    u32 length;
    f32 rate;
    u16 kind;
} FadingParams;

// Projects a new shadow and files its object in the list.
static void Attach(GameObj* obj, ShadowObj* mem, Shadow* shadow, const f32* transform, u32 list)
{
    Shadow_Project(NULL, (const ObjFrame*)transform, shadow, 0xFFFF, 0);
    shadow->obj.flags = (shadow->obj.flags & 0xF9FFFFFF) | 0x08000000;
    mem->position = shadow->nodeData.local.t;
    List_Insert(list, obj);
}

s32 __fastcall ShadowObj_Handler(GameObj* obj, u16 msg, void* data)
{
    ShadowObj* mem = obj->mem;
    switch (msg) {
    case 1: {
        const ShadowParams* params = data;
        Shadow* shadow = Shadow_Create((u8)params->kind, params->width, params->length);
        mem->shadow = shadow;
        if (shadow == NULL) {
            Obj_Delete(obj->id);
            break;
        }
        shadow->sunFactor = 0.0f;
        shadow->fadeHeight = 100.0f;
        Attach(obj, mem, shadow, params->transform, g_ShadowList);
        break;
    }
    case 2:
        gsys_free(mem->shadow);
        break;
    case 4:
        Shadow_Project(data, NULL, mem->shadow, 0xFFFF, 0);
        break;
    }
    return 1;
}
RE_HOOK(0x004CEDD0, ShadowObj_Handler);

void __fastcall ShadowObj_Create(const f32* transform, u16 kind, u32 width, u32 length)
{
    ShadowParams params;
    params.transform = transform;
    params.width = width;
    params.length = length;
    params.kind = kind;
    Obj_Create((void*)RE_CODE(0x004CEDD0), &params, 1, 10);
}
RE_HOOK(0x004CED80, ShadowObj_Create);

// A shadow that fades out and then deletes itself. Only on the levels with this flag set; returns the object's id.
u32 __thiscall ShadowObj_CreateFading(u16 kind, f32 x, f32 z, u32 width, u32 length, f32 rate)
{
    if (RE_GLOBAL(0x0054310C, u8) == 0)
        return 0xFFFF;
    FadingParams params;
    params.x = x;
    params.z = z;
    params.width = width;
    params.length = length;
    params.rate = rate;
    params.kind = kind;
    return Obj_Create((void*)RE_CODE(0x004CEF80), &params, 1, 10);
}
RE_HOOK(0x004CEF00, ShadowObj_CreateFading);

s32 __fastcall ShadowObj_FadingHandler(GameObj* obj, u16 msg, void* data)
{
    ShadowObj* mem = obj->mem;
    switch (msg) {
    case 1: {
        const FadingParams* params = data;
        mem->alpha = 1.0f;
        mem->rate = params->rate;
        Shadow* shadow = Shadow_Create((u8)params->kind, params->width, params->length);
        mem->shadow = shadow;
        if (shadow == NULL) {
            Obj_Delete(obj->id);
            break;
        }
        shadow->sunFactor = 0.0f;
        shadow->alpha = mem->alpha;
        shadow->fadeHeight = 100.0f;
        f32 transform[9] = { params->x, 0.0f, params->z, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f };
        Attach(obj, mem, shadow, transform, g_FadingList);
        break;
    }
    case 2:
        gsys_free(mem->shadow);
        break;
    case 3: {
        double alpha = (double)mem->alpha - (double)mem->rate * *(const f32*)data;
        mem->alpha = (f32)alpha;
        if (!(alpha > 0.0))
            Obj_Delete(obj->id);
        else
            mem->shadow->alpha = (f32)alpha;
        break;
    }
    case 4:
        Shadow_Project(data, NULL, mem->shadow, 0xFFFF, 0);
        break;
    }
    return 1;
}
RE_HOOK(0x004CEF80, ShadowObj_FadingHandler);

// ---- geometry ----

void __fastcall Shadow_InitGeometry(Shadow* shadow, u16 material)
{
    shadow->node.children = NULL;
    shadow->node.next = NULL;
    shadow->node.data = &shadow->nodeData;
    shadow->nodeData.objects = &shadow->obj;
    shadow->obj.next = NULL;
    shadow->obj.source = NULL;
    shadow->obj.flags = 0x2960001;
    shadow->obj.renderFlags = 0;
    shadow->obj.unk_18 = 0;
    shadow->obj.lights = NULL;
    shadow->obj.prims = &shadow->mesh;
    shadow->obj.verts = shadow->verts;
    shadow->obj.normals = NULL;
    hal_ClearObjectViewFlags(&shadow->obj);
    shadow->obj.numVerts = 9;
    shadow->mesh.unk_04 = 0;
    shadow->mesh.next = NULL;
    shadow->mesh.polys = (u32*)shadow->quads;
    shadow->mesh.numPolys = 4;
    hal_MemCopy(shadow->quads, g_ShadowQuads, sizeof(shadow->quads));
    u32 tex = (u32)material << 16;
    for (s32 i = 3; i >= 0; i--)
        shadow->quads[i].material = tex;
    if (material == g_ShadowTextures[3]) {
        // This bitmap is half the size.
        #define U_OF(quad, corner) __builtin_offsetof(Shadow, quads[quad].uv[corner][0])
        static const u16 halves[8] = { U_OF(0, 2), U_OF(0, 3), U_OF(1, 0), U_OF(1, 1),
                                       U_OF(2, 2), U_OF(2, 3), U_OF(3, 0), U_OF(3, 1) };
        static const u16 wholes[4] = { U_OF(1, 2), U_OF(1, 3), U_OF(3, 2), U_OF(3, 3) };
        for (s32 i = 0; i < 8; i++)
            *(u16*)((u8*)shadow + halves[i]) = 0x800;
        for (s32 i = 0; i < 4; i++)
            *(u16*)((u8*)shadow + wholes[i]) = 0x1000;
    }
    g_ShadowMask = 0xFFFF;
}
RE_HOOK(0x004CE250, Shadow_InitGeometry);

void __fastcall Shadow_SetAlpha(HalMesh* mesh, u8 alpha)
{
    HalQuad* quad = (HalQuad*)mesh->polys;
    for (u32 i = 0; i < mesh->numPolys; i++, quad++)
        quad->rgba[3] = alpha;
}
RE_HOOK(0x004CED40, Shadow_SetAlpha);

// The height of the ground under a vertex, relative to the centre.
static f32 Drop(const HalVec3* pos, long double x, long double z)
{
    f32 wz = hal_Rounded(z + pos->z);
    f32 wx = hal_Rounded(x + pos->x);
    return (f32)(Terrain_Height(0, wx, wz) - (long double)pos->y);
}

// The grid: the corners are width to the sides of the transform's forward direction and length along it.
void __fastcall Shadow_SetCorners(const HalVec3* pos, Shadow* shadow, const ObjFrame* transform, u8 flat)
{
    f32 width = shadow->width;
    long double length = shadow->length;
    const HalVec3 *fwd = &transform->fwd, *up = &transform->up;
    long double sideX = ((long double)up->y * fwd->z - (long double)up->z * fwd->y) * width;
    long double sideZ = ((long double)up->x * fwd->y - (long double)up->y * fwd->x) * width;
    if (!(up->y >= 0.0f)) {
        sideX = -sideX;
        sideZ = -sideZ;
    }
    f32 side = hal_Rounded(sideZ);
    HalVec3* v = shadow->verts;
    v[0].x = (f32)(length * fwd->x - sideX);
    v[0].z = (f32)(length * fwd->z - side);
    v[2].x = (f32)(length * fwd->x + sideX);
    v[2].z = (f32)(length * fwd->z + side);
    v[6].x = (f32)(-(length * fwd->x) - sideX);
    v[6].z = (f32)(-(length * fwd->z) - side);
    v[8].x = (f32)(sideX - length * fwd->x);
    v[8].z = (f32)(side - length * fwd->z);
    if (flat) {
        v[0].y = 0.0f;
        v[2].y = 0.0f;
        v[6].y = 0.0f;
        v[8].y = 0.0f;
    } else {
        for (s32 i = 0; i <= 8; i += 2)
            if (i != 4)
                v[i].y = Drop(pos, v[i].x, v[i].z);
    }
    long double x1 = ((long double)v[2].x - v[0].x) * 0.5f + v[0].x;
    v[1].x = hal_Rounded(x1);
    long double z1 = ((long double)v[2].z - v[0].z) * 0.5f + v[0].z;
    v[1].z = hal_Rounded(z1);
    static const u8 mids[4][3] = { { 3, 6, 0 }, { 4, 8, 0 }, { 5, 2, 8 }, { 7, 6, 8 } };
    for (s32 i = 0; i < 4; i++) {
        HalVec3* m = &v[mids[i][0]];
        const HalVec3 *a = &v[mids[i][1]], *b = &v[mids[i][2]];
        m->x = (f32)(((long double)a->x - b->x) * 0.5f + b->x);
        m->z = (f32)(((long double)a->z - b->z) * 0.5f + b->z);
    }
    if (flat) {
        v[1].y = 0.0f;
        v[3].y = 0.0f;
        v[4].y = 0.0f;
        v[5].y = 0.0f;
        v[7].y = 0.0f;
    } else {
        v[1].y = Drop(pos, x1, z1);
        v[3].y = Drop(pos, v[3].x, v[3].z);
        v[4].y = Drop(pos, v[4].x, v[4].z);
        v[5].y = Drop(pos, v[5].x, v[5].z);
        v[7].y = Drop(pos, v[7].x, v[7].z);
    }
}
RE_HOOK(0x004CE870, Shadow_SetCorners);

// ---- projection ----

// Every few frames, and at most three times a frame, a shadow looks whether the camera can see it: while it can't, its
// strength falls. mask is the room, for levels with rooms.
void __fastcall Shadow_Project(ModelView* view, const ObjFrame* transform, Shadow* shadow, u32 mask, u32 flat)
{
    g_ShadowTransform = transform;
    g_ShadowMask = (u16)mask;
    HalVec3 pos;
    if (transform != NULL) {
        const HalVec3 *fwd = &transform->fwd, *up = &transform->up;
        pos.x = (f32)(((long double)fwd->z * up->y - (long double)up->z * fwd->y) * shadow->offsetRight
                      + (long double)shadow->offsetForward * fwd->x + transform->pos.x);
        pos.z = (f32)(((long double)up->x * fwd->y - (long double)up->y * fwd->x) * shadow->offsetRight
                      + (long double)fwd->z * shadow->offsetForward + transform->pos.z);
        if (g_LevelHasRooms) {
            pos.y = transform->pos.y;
            long double y = Ground_Height(&pos, mask, 0);
            pos.y = hal_Rounded(y);
            if (y == -690000.0f)
                return;
        } else {
            pos.y = hal_Rounded(Terrain_Height2(0, pos.x, pos.z));
            long double shift = ((long double)pos.y - transform->pos.y) * shadow->sunFactor;
            const GroundMap* terrain = g_Terrain;
            pos.x = hal_Rounded(shift * terrain->lightDir.x + pos.x);
            pos.z = hal_Rounded(shift * terrain->lightDir.z + pos.z);
            pos.y = hal_Rounded(Terrain_Height2(0, pos.x, pos.z));
        }
    } else {
        pos = shadow->nodeData.local.t;
    }

    HalVec3 camera;
    if (view != NULL) {
        f32 radius = shadow->width > shadow->length ? shadow->width : shadow->length;
        if (Model_SphereVisibleViews(view, &pos, radius) == 0)
            return;
        camera = view->camera->pos;
    } else {
        camera = Camera_Frame(0)->pos;
    }

#ifdef RE_ENHANCEMENTS
    shadow->probeTimer = (s8)(shadow->probeTimer - g_FrameTicks);
    if (shadow->probeTimer <= 0) {
#else
    if (--shadow->probeTimer <= 0) {
#endif
        bool look = true;
        u16 count = 0;
        if (g_ShadowFrame == g_FrameCount) {
            count = g_ShadowProbes;
            look = count < 3;
        } else {
            g_ShadowFrame = g_FrameCount;
        }
        if (look) {
            g_ShadowProbes = (u16)(count + 1);
            HalVec3 toCamera;
            toCamera.x = (f32)((long double)camera.x - pos.x);
            toCamera.y = (f32)((long double)camera.y - pos.y);
            toCamera.z = (f32)((long double)camera.z - pos.z);
            WorldHit hit;
            u8 hidden = g_LevelHasRooms
                            ? World_HitRoom(*(const u32*)&g_ShadowMask, &pos, &toCamera, &hit, 0x20)
                            : Ground_HitSegment(&pos, &toCamera, &hit, 0x20);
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
    if (transform == NULL) {
        Shadow_SetAlpha(&shadow->mesh, (u8)(s32)((long double)strength * shadow->alpha));
    } else {
        long double k = 1.0f - ((long double)pos.y - transform->pos.y) / shadow->fadeHeight;
        if (!(k >= 0.0f))
            k = 0.0f;
        else if (k > 1.0f)
            k = 1.0f;
        Shadow_SetAlpha(&shadow->mesh, (u8)(s32)((long double)strength * shadow->alpha * k));
        Shadow_SetCorners(&pos, shadow, transform, g_LevelHasRooms || (u8)flat);
        hal_MtxSetTranslation(&shadow->nodeData.local, pos.x, pos.y, pos.z);
    }
    if (view != NULL) {
        shadow->node.next = view->lists[1];
        view->lists[1] = &shadow->node;
    }
}
RE_HOOK(0x004CE3D0, Shadow_Project);
