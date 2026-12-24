// The HAL timer hooks, and the texture and material front end of the Direct3D back end. A material is a slot of
// g_halMaterials (flags, texture handle, name); the textures and palettes themselves belong to d3d_texture.c.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "dx_glue/d3d.h"
#include "bgfx_glue/modern_hal.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>


#define g_halDriverType    RE_GLOBAL(0x005F5510, u8)     // 1 Direct3D
#define g_halMaterials     RE_ARRAY(0x00604D00, HalMaterial)    // [0x800]
RE_VAR(0x005F54D4, HalHookFn[8], g_halHooks);
RE_VAR_DEF(0x005F54D4, 0x20, HalHookFn[8], g_halHooks);
RE_VAR(0x00539558, HANDLE, g_halHookSemaphore);
RE_VAR_DEF(0x00539558, 4, HANDLE, g_halHookSemaphore);
RE_VAR(0x0053955C, HANDLE, g_halHookQuitEvent);
RE_VAR_DEF(0x0053955C, 4, HANDLE, g_halHookQuitEvent);
#define g_halHookTimerId   RE_GLOBAL(0x00539560, u32)
RE_VAR(0x00539564, HANDLE, g_halHookDoneEvent);
RE_VAR_DEF(0x00539564, 4, HANDLE, g_halHookDoneEvent);

enum { HAL_MAX_HOOKS = 8, HAL_MAX_MATERIALS = 0x800, HAL_NO_HANDLE = 0xFFFF };

// ---------------------------------------------------------------- hooks: up to 8 functions called every 10 ms

u8 __fastcall hal_AddHook(HalHookFn fn)
{
    for (int i = 0; i < HAL_MAX_HOOKS; i++) {
        if (g_halHooks[i] == NULL) {
            g_halHooks[i] = fn;
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x0040DC30, hal_AddHook);

void __fastcall hal_RemoveHook(HalHookFn fn)
{
    for (int i = 0; i < HAL_MAX_HOOKS; i++) {
        if (g_halHooks[i] == fn) {
            g_halHooks[i] = NULL;
            return;
        }
    }
}
RE_HOOK(0x0040DC70, hal_RemoveHook);

void __cdecl hal_ClearHooks(void)
{
    memset(g_halHooks, 0, HAL_MAX_HOOKS * sizeof(HalHookFn));
}
RE_HOOK(0x0040DCB0, hal_ClearHooks);

// The multimedia timer callback. When asked to quit it stops the timer itself and signals the done event.
static void CALLBACK hal_HookTimerProc(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
    if (WaitForSingleObject(g_halHookQuitEvent, 0) == WAIT_OBJECT_0) {
        CloseHandle(g_halHookSemaphore);
        timeKillEvent(g_halHookTimerId);
        timeEndPeriod(10);
        SetEvent(g_halHookDoneEvent);
        return;
    }
    WaitForSingleObject(g_halHookSemaphore, INFINITE);
    for (int i = 0; i < HAL_MAX_HOOKS; i++) {
        if (g_halHooks[i] != NULL)
            g_halHooks[i]();
    }
    ReleaseSemaphore(g_halHookSemaphore, 1, NULL);
}
RE_HOOK(0x0040DD60, hal_HookTimerProc);

void __cdecl hal_HookInit(void)
{
    g_halHookQuitEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    g_halHookDoneEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    g_halHookSemaphore = CreateSemaphoreA(NULL, 1, 1, NULL);
    timeBeginPeriod(10);
    g_halHookTimerId = timeSetEvent(10, 0, hal_HookTimerProc, 0, TIME_PERIODIC);
}
RE_HOOK(0x0040DCE0, hal_HookInit);

void __cdecl hal_HookShutdown(void)
{
    SetEvent(g_halHookQuitEvent);
    WaitForSingleObject(g_halHookDoneEvent, INFINITE);
}
RE_HOOK(0x0040DE00, hal_HookShutdown);

// ---------------------------------------------------------------- textures and palettes

void __cdecl hal_TexInit(void)
{
    MODERN(modern_TexInit());
    if (g_halDriverType == 1)
        d3dtex_Init();
}
RE_HOOK(0x0040DE30, hal_TexInit);

void __cdecl hal_TexFreeAll(void)
{
    MODERN(modern_TexFreeAll());
    if (g_halDriverType == 1)
        d3dtex_FreeAll();
}
RE_HOOK(0x0040DE60, hal_TexFreeAll);

void __fastcall hal_TexFree(u16 texture)
{
    MODERN(modern_TexFree(texture));
    if (g_halDriverType == 1)
        d3dtex_FreeTexture(texture);
}
RE_HOOK(0x0040DE90, hal_TexFree);

// A new texture, or oldTexture rewritten when it is not 0xffff. 0xffff on failure.
u16 __fastcall hal_TexCreate(u16 oldTexture, u8** mip, const u8* palette, u16 width, u16 height, u32 flags,
                             u8 mipCount, u8 alphaPlaneShift, u32* colourKey, char* name)
{
    MODERN(return modern_TexCreate(oldTexture, mip, palette, width, height, flags, mipCount, alphaPlaneShift, colourKey,
                                   name));
    if (g_halDriverType == 1)
        return d3dtex_CreateTexture(oldTexture, mip, palette, width, height, flags, mipCount, alphaPlaneShift,
                                    colourKey, name);
    return HAL_NO_HANDLE;
}
RE_HOOK(0x0040DEC0, hal_TexCreate);

// kind 0 (bits 0-2) makes a 16-entry palette, anything else 256 entries.
u16 __fastcall hal_PaletteCreate(u16 oldPalette, const u8* rgb, u32 kind, u32 unused)
{
    MODERN(return d3dtex_CreateSoftPalette(oldPalette, rgb, (kind & HALTEXF_KIND_MASK) ? 0x100 : 0x10));
    if (g_halDriverType == 1)
        return d3dtex_CreatePalette(oldPalette, rgb, (kind & HALTEXF_KIND_MASK) ? 0x100 : 0x10);
    return HAL_NO_HANDLE;
}
RE_HOOK(0x0040DF30, hal_PaletteCreate);

void __fastcall hal_TexGetSize(u16 texture, u16* width, u16* height)
{
    if (HAL_HAS_TEXTURES)
        d3dtex_GetSize(texture, width, height);
}
RE_HOOK(0x0040DF80, hal_TexGetSize);

// Quirk: the back end's answer is ignored.
u8 __fastcall hal_TexCheckFlags(u16 texture, u16 flags)
{
    if (HAL_HAS_TEXTURES)
        d3dtex_FlagsEqual(texture, flags);
    return 1;
}
RE_HOOK(0x0040DFB0, hal_TexCheckFlags);

// ---------------------------------------------------------------- materials

// Releases a material, and its texture if no other material uses it. 0 for slot 0 and free slots.
u8 __fastcall hal_MaterialFree(u16 material)
{
    if (material == 0)
        return 0;
    u16 flags = g_halMaterials[material].flags;
    if (flags == 0)
        return 0;
    g_halMaterials[material].flags = 0;
    if (flags & HALMATF_TEXTURED) {
        u16 texture = g_halMaterials[material].texture;
        for (u16 i = 0; i < HAL_MAX_MATERIALS; i++) {
            if (g_halMaterials[i].flags != 0 && g_halMaterials[i].texture == texture)
                return 1;
        }
        hal_TexFree(texture);
    }
    return 1;
}
RE_HOOK(0x0040DFE0, hal_MaterialFree);

u8 __cdecl hal_MaterialFreeAll(void)
{
    for (int i = 1; i < HAL_MAX_MATERIALS; i++) {
        if (g_halMaterials[i].flags != 0)
            hal_MaterialFree((u16)i);
    }
    return 1;
}
RE_HOOK(0x0040E070, hal_MaterialFreeAll);

u8 __fastcall hal_MaterialGetTexSize(u16 material, u16* width, u16* height)
{
    if (!(g_halMaterials[material].flags & HALMATF_TEXTURED))
        return 0;
    hal_TexGetSize(g_halMaterials[material].texture, width, height);
    return 1;
}
RE_HOOK(0x0040E0B0, hal_MaterialGetTexSize);

// A material in the first free slot; 0xffff if there is none.
u16 __fastcall hal_MaterialCreateAuto(const HalMaterial* desc, const HalTexInfo* tex, u32 unused)
{
    u32 index = 0;
    while (index < HAL_MAX_MATERIALS && g_halMaterials[index].flags != 0)
        index++;
    if (index != HAL_MAX_MATERIALS)
        g_halMaterials[index].texture = HAL_NO_HANDLE;
    return hal_MaterialCreate(index, (HalMaterial*)desc, tex, unused, 0);
}
RE_HOOK(0x0040E0F0, hal_MaterialCreateAuto);

// Stores desc in a slot, creating the texture first if one is given (desc gets the handle and the textured flag).
// reuseTexture rewrites the slot's current texture. Returns the slot, or 0xffff.
u16 __fastcall hal_MaterialCreate(u32 index, HalMaterial* desc, const HalTexInfo* tex, u32 unused, u8 reuseTexture)
{
    if (index == HAL_MAX_MATERIALS || index == HAL_NO_HANDLE)
        return HAL_NO_HANDLE;
    if (tex != NULL) {
        u16 oldTexture = reuseTexture ? g_halMaterials[index].texture : HAL_NO_HANDLE;
        u16 texture = hal_TexCreate(oldTexture, (u8**)tex->mip, tex->palette, tex->width, tex->height, tex->flags,
                                    tex->mipCount, tex->alphaPlaneShift, (u32*)&tex->colourKey, tex->name);
        if (texture == HAL_NO_HANDLE)
            return HAL_NO_HANDLE;
        desc->flags |= HALMATF_TEXTURED;
        desc->texture = texture;
    }
    g_halMaterials[index] = *desc;
    return (u16)index;
}
RE_HOOK(0x0040E160, hal_MaterialCreate);

// Replaces a used material. A texture of the same size is rewritten in place, otherwise the old one is freed first.
u16 __fastcall hal_MaterialReload(u32 index, HalMaterial* desc, const HalTexInfo* tex, u32 unused)
{
    u32 slot = index & 0xFFFF;
    u16 flags = g_halMaterials[slot].flags;
    if (flags == 0)
        return HAL_NO_HANDLE;
    if (flags & HALMATF_TEXTURED) {
        if (tex != NULL) {
            u16 width, height;
            hal_MaterialGetTexSize((u16)index, &width, &height);
            if (width == tex->width && height == tex->height
                && hal_TexCheckFlags(g_halMaterials[slot].texture, (u16)tex->flags))
                return hal_MaterialCreate(slot, desc, tex, unused, 1);
        }
    } else if (tex == NULL) {
        return hal_MaterialCreate(slot, desc, tex, unused, 0);
    }
    if (!hal_MaterialFree((u16)index))
        return HAL_NO_HANDLE;
    return hal_MaterialCreate(slot, desc, tex, unused, 0);
}
RE_HOOK(0x0040E230, hal_MaterialReload);

u16 __fastcall hal_MaterialFind(const char* name)
{
    for (u16 i = 0; i < HAL_MAX_MATERIALS; i++) {
        if (g_halMaterials[i].flags != 0 && strncmp(g_halMaterials[i].name, name, 16) == 0)
            return i;
    }
    return HAL_NO_HANDLE;
}
RE_HOOK(0x0040E350, hal_MaterialFind);

// ---------------------------------------------------------------- palettes

u16 __fastcall hal_PaletteCreateNew(const u8* rgb, u8 entries, u32 unused, u32 unused2)
{
    return hal_PaletteCreate(HAL_NO_HANDLE, rgb, entries != 0x10, unused2);
}
RE_HOOK(0x0040E3C0, hal_PaletteCreateNew);

u16 __fastcall hal_PaletteReplace(u16 palette, const u8* rgb, u8 entries, u32 unused, u32 unused2)
{
    return hal_PaletteCreate(palette, rgb, entries != 0x10, unused2);
}
RE_HOOK(0x0040E3F0, hal_PaletteReplace);

u8 __fastcall hal_PaletteSetColours(u16 palette, const u8* rgb, u32 first, u32 count, u32 hasAlpha, u32 mode)
{
    if (HAL_HAS_TEXTURES)
        return d3dtex_SetPaletteColours(palette, rgb, first, count, hasAlpha, mode);
    return 0;
}
RE_HOOK(0x0040E420, hal_PaletteSetColours);

u8 __fastcall hal_PaletteGetColours(u16 palette, u8* rgb, u32 first, u32 count, u32 hasAlpha)
{
    if (HAL_HAS_TEXTURES)
        return d3dtex_GetPaletteColours(palette, rgb, first, count, hasAlpha);
    return 0;
}
RE_HOOK(0x0040E460, hal_PaletteGetColours);

u8 __fastcall hal_TexRotatePalette(u16 palette, u8 first, u16 count, s8 dir)
{
    if (HAL_HAS_TEXTURES)
        return d3dtex_RotatePalette(palette, first, count, dir);
    return 0;
}
RE_HOOK(0x0040E4A0, hal_TexRotatePalette);

// ---------------------------------------------------------------- textures rewritten at run time

// 0 for a material without a texture.
u8 __fastcall hal_TexAnimBegin(u16 material, HalTexLock* lock)
{
    if (!(g_halMaterials[material].flags & HALMATF_TEXTURED))
        return 0;
    u16 texture = g_halMaterials[material].texture;
    lock->matIdx = material;
    if (HAL_HAS_TEXTURES)
        d3dtex_TexAnimBeginLock(texture, lock);
    return 1;
}
RE_HOOK(0x0040E4E0, hal_TexAnimBegin);

// Begins a lock and reads the texture back into a buffer, allocating one if *buffer is NULL.
// Quirk: the read-back destination passed on is the pointer variable itself, not *buffer.
u8 __fastcall hal_TexAnimLockBuffer(u16 material, HalTexLock* lock, u8** buffer)
{
    if (!hal_TexAnimBegin(material, lock))
        return 0;
    if (*buffer == NULL) {
        *buffer = gsys_malloc(lock->bufferSize, 0);
        if (*buffer == NULL)
            return 0;
        lock->ownsBuffer = 1;
    } else {
        lock->ownsBuffer = 0;
    }
    MODERN(modern_TexReadBack(g_halMaterials[material].texture, *buffer));
    if (g_halDriverType == 1)
        d3dtex_TexAnimReadBack((u8*)buffer, lock);
    return 1;
}
RE_HOOK(0x0040E530, hal_TexAnimLockBuffer);

// Converts a source image into the texture's format at *buffer (allocated if NULL), and the palette of the paletted
// kinds into the end of the buffer. A failed conversion is not reported.
// Quirk: the lock holds only 16 bits of the texture flags, so the colour key and alpha bits (30, 31) are always seen
// as clear here.
u8 __fastcall hal_TexAnimConvertFrame(HalTexLock* lock, u8** buffer, u8** mip, const u8* palette)
{
    if (*buffer == NULL) {
        *buffer = gsys_malloc(lock->bufferSize, 0);
        if (*buffer == NULL)
            return 0;
        lock->ownsBuffer = 1;
    } else {
        lock->ownsBuffer = 0;
    }
    MODERN(modern_TexConvertFrame(g_halMaterials[lock->matIdx].texture, *buffer, mip, palette));
    if (g_halDriverType == 1) {
        u32 flags = lock->texFlags;
        u8 hasAlpha = (u16)flags >> 31;
        const u8* key = (flags & HALTEXF_COLOURKEY) ? lock->colourKey : NULL;
        if (d3dtex_ConvertImage(*buffer, g_halMaterials[lock->matIdx].texture, mip, palette, 1, key)) {
            u16 kind = lock->texFlags & HALTEXF_KIND_MASK;
            if (kind == HALTEX_CI4)
                d3dtex_CopyPaletteRange(*buffer + lock->bufferSize - 0x30, palette, 0, 0x10, hasAlpha, 0);
            else if (kind == HALTEX_CI8)
                d3dtex_CopyPaletteRange(*buffer + lock->bufferSize - 0x300, palette, 0, 0x100, hasAlpha, 0);
        }
    }
    return 1;
}
RE_HOOK(0x0040E5B0, hal_TexAnimConvertFrame);

// Uploads a converted frame and frees it if the HAL allocated it.
u8 __fastcall hal_TexAnimUpload(HalTexLock* lock, u8* frame)
{
    if (!(g_halMaterials[lock->matIdx].flags & HALMATF_TEXTURED))
        return 0;
    MODERN(modern_TexUnlock(lock, frame));
    if (g_halDriverType == 1)
        d3dtex_TexAnimUnlock(lock, frame);
    if (lock->ownsBuffer & 1)
        gsys_free(frame);
    return 1;
}
RE_HOOK(0x0040E6E0, hal_TexAnimUpload);

// Palette handle of a material's texture, or 0xffff.
u16 __fastcall hal_TexGetPalette(u16 material)
{
    if ((g_halMaterials[material].flags & HALMATF_TEXTURED) && HAL_HAS_TEXTURES)
        return d3dtex_GetPaletteIndex(g_halMaterials[material].texture);
    return HAL_NO_HANDLE;
}
RE_HOOK(0x0040E750, hal_TexGetPalette);

// The texture's surface memory. Driver type 0 returns the lock's texture index instead.
void* __fastcall hal_TexLockSurface(u16 material)
{
    HalTexLock lock;
    MODERN(return modern_TexLockSurface(g_halMaterials[material].texture));
    switch (g_halDriverType) {
    case 0:
        if (hal_TexAnimBegin(material, &lock))
            return (void*)(uintptr_t)lock.texIdx;
        break;
    case 1:
        return d3dtex_LockSurface(g_halMaterials[material].texture);
    }
    return NULL;
}
RE_HOOK(0x0040E7A0, hal_TexLockSurface);

u8 __fastcall hal_TexUnlockSurface(u16 material)
{
    MODERN(modern_TexUnlockSurface(g_halMaterials[material].texture));
    if (g_halDriverType == 1)
        d3dtex_UnlockSurface(g_halMaterials[material].texture);
    return 1;
}
RE_HOOK(0x0040E810, hal_TexUnlockSurface);

void __fastcall hal_TexGetPixelFormat(u16 material, void* out)
{
    MODERN(modern_TexGetPixelFormat(g_halMaterials[material].texture, out));
    if (g_halDriverType == 1)
        d3dtex_GetPixelFormatDesc(g_halMaterials[material].texture, out);
}
RE_HOOK(0x0040E850, hal_TexGetPixelFormat);

u8* __fastcall hal_PaletteGetData(u16 palette)
{
    if (HAL_HAS_TEXTURES)
        return d3dtex_GetPaletteData(palette);
    return NULL;
}
RE_HOOK(0x0040E890, hal_PaletteGetData);

u8 __fastcall hal_PaletteUpload(u16 palette)
{
    if (HAL_HAS_TEXTURES)
        d3dtex_UploadPalette(palette);
    return 1;
}
RE_HOOK(0x0040E8C0, hal_PaletteUpload);
