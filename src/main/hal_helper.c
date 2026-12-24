// Loading resources and turning bitmap resources into materials.
//
// A bitmap resource is a u32 size followed by a HalTexInfoFile; a set is such records one after
// the other, each aligned to 4 bytes. Resources are read into a gsys_malloc block and freed once the textures exist.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"

#include <stdio.h>
#include <string.h>

#define g_LevelResGroup RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId  RE_GLOBAL(0x00543298, u32)

// The whole resource `name` of the level group, in a new block with the given gsys_malloc flags.
void* __fastcall Data_LoadResourceEx(const char* name, u32 memFlags)
{
    u32 length = gsys_GetResourceLength(g_LevelResGroup, name);
    void* data = gsys_malloc(length, memFlags);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, length, data);
    gsys_UnloadResource(g_GameThreadId, slot);
    return data;
}
RE_HOOK(0x00484A80, Data_LoadResourceEx);

// Offsets to pointers: the eight levels, the palette and the name. Zero stays zero.
void __fastcall Bitmap_Relocate(HalTexInfo* tex, uintptr_t base)
{
    for (int i = 0; i < 8; i++) {
        if (tex->mip[i] != NULL)
            tex->mip[i] += base;
    }
    if (tex->palette != NULL)
        tex->palette += base;
    if (tex->name != NULL)
        tex->name += base;
}
RE_HOOK(0x00484B00, Bitmap_Relocate);

// Creates a material from one bitmap resource. The material is named texName, or as the bitmap (16 characters, not
// terminated when longer). Returns the material id.
u16 __fastcall Texture_LoadResource(const char* resName, const char* texName, u32 flags)
{
    BitmapRes* data = Data_LoadResourceEx(resName, 0);
    HalTexInfo copy;
    HalTexInfo* tex = Bitmap_Native(&data->tex, &copy);
    HalMaterial mat;                    // only flags and name are set
    mat.flags = 1;
    tex->flags |= flags;
    if (texName != NULL) {
        strncpy(mat.name, texName, 16);
        tex->name = mat.name;
    } else {
        strncpy(mat.name, tex->name, 16);
    }
    u16 id = hal_MaterialCreateAuto(&mat, tex, 0);
    gsys_free(data);
    return id;
}
RE_HOOK(0x00484B50, Texture_LoadResource);

// Creates a material for every bitmap of a set, named "<nameFmt><index>" when nameFmt is given. With shareEvery only
// every shareEvery-th bitmap is created and the following ones get its id. The ids go to `ids`; without it a new array
// ending in 0xFFFF is returned.
u16* __fastcall Texture_LoadSet(const char* resName, const char* nameFmt, u16* ids, u32 flags, s32 shareEvery,
                                BitmapPrepareFn prepare)
{
    u32 length = gsys_GetResourceLength(g_LevelResGroup, resName);
    u8* data = gsys_malloc(length, 4);
    if (data == NULL)
        data = gsys_malloc(length, 0);
    u32 size = gsys_GetResourceSize(g_LevelResGroup, resName);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, resName, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, size, data);
    gsys_UnloadResource(g_GameThreadId, slot);

    // Count the records. Quirk: unsigned, so a set shorter than 16 bytes is walked far past its end.
    s32 count = 0;
    BitmapRes* rec = (BitmapRes*)data;
#ifdef RE_FIXES
    for (u32 off = 0; off + 0x10 < size; count++) {
#else
    for (u32 off = 0; off < size - 0x10; count++) {
#endif
        off += (rec->size + 7) & ~3u;
        rec = (BitmapRes*)(data + off);
    }

    u16* out = ids != NULL ? ids : gsys_malloc((count + 1) * sizeof(u16), 0);

    HalMaterial mat;
    mat.flags = 1;
    rec = (BitmapRes*)data;
    u32 off = 0;
    s32 i;
    for (i = 0; i < count; i++) {
        HalTexInfo copy;
        HalTexInfo* tex = Bitmap_Native(&rec->tex, &copy);
        if (shareEvery != 0 && i % shareEvery != 0) {
            out[i] = out[i - i % shareEvery];
        } else {
            tex->flags |= flags;
            if (nameFmt != NULL) {
                sprintf(mat.name, "%s%d", nameFmt, i);
                tex->name = mat.name;
            } else {
                strncpy(mat.name, tex->name, 16);
            }
            if (prepare != NULL)
                prepare(tex);
            out[i] = hal_MaterialCreateAuto(&mat, tex, 0);
        }
        off += (rec->size + 7) & ~3u;
        rec = (BitmapRes*)(data + off);
    }
    if (ids == NULL)
        out[i] = 0xFFFF;
    gsys_free(data);
    return out;
}
RE_HOOK(0x00484BF0, Texture_LoadSet);

// Cuts a tall bitmap into frames of frameHeight rows, one material each, named "<baseName>_<n>" (written into the
// bitmap's own name). At most maxFrames.
void __fastcall Texture_LoadStrip(const char* resName, const char* baseName, u16 frameHeight, u16* ids, s32 maxFrames,
                                  u32 flags)
{
    u32 length = gsys_GetResourceLength(g_LevelResGroup, resName);
    BitmapRes* data = gsys_malloc(length, 0);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, resName, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, length, data);
    gsys_UnloadResource(g_GameThreadId, slot);
    HalTexInfo copy;
    HalTexInfo* tex = Bitmap_Native(&data->tex, &copy);

    s32 frames = (s16)tex->height / (s32)frameHeight;
    if (frames > maxFrames)
        frames = maxFrames;
    tex->height = frameHeight;

    s32 rowBytes;
    s32 width = (s16)tex->width;
    switch (tex->flags & 7) {
    case 0:  rowBytes = (width + 1) >> 1; break;
    case 1:
    case 5:  rowBytes = width; break;
    case 2:  rowBytes = width * 2; break;
    case 3:  rowBytes = (tex->flags & 0x80000000) ? width * 4 : width * 3; break;
    case 4:  rowBytes = (tex->flags & 0x80000000) ? width : (width + 1) >> 1; break;
    default: rowBytes = 0; break;
    }
    s32 frameBytes = frameHeight * rowBytes;

    HalMaterial mat;
    mat.flags = 1;
    tex->flags |= flags;
    for (s32 i = 0; i < frames; i++) {
        sprintf(mat.name, "%s_%d", baseName, i);
        strcpy(tex->name, mat.name);
        ids[i] = hal_MaterialCreateAuto(&mat, tex, 0);
        tex->mip[0] += frameBytes;
    }
    gsys_free(data);
}
RE_HOOK(0x00484E20, Texture_LoadStrip);
