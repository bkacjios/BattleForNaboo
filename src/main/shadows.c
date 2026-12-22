// Projected shadows: creation and the two kinds of shadow object. The geometry setup and projection are still original.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/shadows.h"

#define g_ShadowTextures  RE_ARRAY(0x00557E28, u16)         // [16] material per kind, 0xffff = not loaded
#define g_ShadowList      RE_GLOBAL(0x005430E0, u32)
#define g_FadingList      RE_GLOBAL(0x005430D0, u32)

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x00484A80, u8*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));
RE_FUNC(0x00484B00, void, __fastcall, Bitmap_Relocate, (void* base, void* bitmap));
RE_FUNC(0x004CE250, void, __fastcall, Shadow_InitGeometry, (Shadow * shadow, u16 material));
RE_FUNC(0x004CE3D0, void, __fastcall, Shadow_Project, (const f32* transform, u32 unused, Shadow* shadow, u32 mask, u32 flags));
RE_FUNC(0x0042FE60, u32, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));
RE_FUNC(0x00430130, void, __fastcall, Obj_Delete, (u32 id));
RE_FUNC(0x0042F6C0, u32, __fastcall, List_Insert, (u32 list, void* obj));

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
    shadow->width = width;
    shadow->length = length;
    shadow->unk_04 = 0;
    shadow->unk_00 = 0;
    shadow->unk_014 = 100.0f;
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
        shadow->unk_010 = 0.5f;
        break;
    default:
        shadow->unk_010 = 0.5f;
        shadow->alpha = 1.0f;
        break;
    }
    shadow->unk_01e = 0;
    shadow->unk_01c = 0xFF;
    return shadow;
}
RE_HOOK(0x004CE160, Shadow_Create);

typedef struct ShadowObj {
    u32 position[3];
    Shadow* shadow;
    f32 alpha;
    f32 rate;               // alpha lost per unit of time
} ShadowObj;

typedef struct ShadowParams {
    const f32* transform;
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
static void Attach(u8* obj, ShadowObj* mem, Shadow* shadow, const f32* transform, u32 list)
{
    Shadow_Project(transform, 0, shadow, 0xFFFF, 0);
    shadow->flags = (shadow->flags & 0xF9FFFFFF) | 0x08000000;
    mem->position[0] = shadow->position[0];
    mem->position[1] = shadow->position[1];
    mem->position[2] = shadow->position[2];
    List_Insert(list, obj);
}

s32 __fastcall ShadowObj_Handler(u8* obj, u16 msg, void* data)
{
    ShadowObj* mem = *(ShadowObj**)(obj + 4);
    switch (msg) {
    case 1: {
        const ShadowParams* params = data;
        Shadow* shadow = Shadow_Create((u8)params->kind, params->width, params->length);
        mem->shadow = shadow;
        if (shadow == NULL) {
            Obj_Delete(*(u32*)(obj + 0x14));
            break;
        }
        shadow->unk_010 = 0.0f;
        shadow->unk_014 = 100.0f;
        Attach(obj, mem, shadow, params->transform, g_ShadowList);
        break;
    }
    case 2:
        gsys_free(mem->shadow);
        break;
    case 4:
        Shadow_Project(data, 0, mem->shadow, 0xFFFF, 0);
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

s32 __fastcall ShadowObj_FadingHandler(u8* obj, u16 msg, void* data)
{
    ShadowObj* mem = *(ShadowObj**)(obj + 4);
    switch (msg) {
    case 1: {
        const FadingParams* params = data;
        mem->alpha = 1.0f;
        mem->rate = params->rate;
        Shadow* shadow = Shadow_Create((u8)params->kind, params->width, params->length);
        mem->shadow = shadow;
        if (shadow == NULL) {
            Obj_Delete(*(u32*)(obj + 0x14));
            break;
        }
        shadow->unk_010 = 0.0f;
        shadow->alpha = mem->alpha;
        shadow->unk_014 = 100.0f;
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
            Obj_Delete(*(u32*)(obj + 0x14));
        else
            mem->shadow->alpha = (f32)alpha;
        break;
    }
    case 4:
        Shadow_Project(data, 0, mem->shadow, 0xFFFF, 0);
        break;
    }
    return 1;
}
RE_HOOK(0x004CEF80, ShadowObj_FadingHandler);
