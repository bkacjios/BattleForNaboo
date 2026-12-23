// gsys: saved games, one file per slot. A new save goes to savegbak.NNN first, which then replaces savegame.NNN.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <stdio.h>
#include <string.h>

#define g_SaveUnused   RE_GLOBAL(0x0053D418, u32)
#define g_SaveFileSize RE_GLOBAL(0x0053D41C, u32)          // header and data
RE_VAR(0x0053D420, GsysSaveHeader* P32, g_SaveBuffer);   // a whole file
RE_VAR_DEF(0x0053D420, 4, GsysSaveHeader* P32, g_SaveBuffer);
#define g_SaveDesc     RE_GLOBAL(0x0053D428, GsysSaveDesc)
RE_VAR(0x0053D448, GsysSaveFn P32, g_SaveCallback);
RE_VAR_DEF(0x0053D448, 4, GsysSaveFn P32, g_SaveCallback);

_Static_assert(sizeof(GsysSaveDesc) == 0x20, "GsysSaveDesc");
_Static_assert(sizeof(GsysSaveHeader) == 0x18, "GsysSaveHeader");

RE_FUNC(0x00418890, u32, __fastcall, hal_Crc32, (const void* data, u32 size));

u8 __stdcall gsys_SaveStub_4290f0(u32 a, u32 b)
{
    (void)a;
    (void)b;
    return 0;   // the original leaves eax alone
}
RE_HOOK(0x004290F0, gsys_SaveStub_4290f0);

// Also deletes what is left of interrupted saves.
u8 __stdcall gsys_InitSaves(const GsysSaveDesc* desc, GsysSaveFn callback)
{
    char path[0x20];
    g_SaveCallback = callback;
    g_SaveDesc = *desc;
    g_SaveFileSize = g_SaveDesc.dataSize + sizeof(GsysSaveHeader);
    g_SaveBuffer = (GsysSaveHeader*)gsys_malloc(g_SaveFileSize + 0x100, GSYS_MEM_PERM | GSYS_MEM_FIXED);
    g_SaveUnused = 0;
    for (s32 i = 0; i < g_SaveDesc.slotCount; i++) {
        sprintf(path, "saves\\savegbak.%03d", i);
        GsysFile* f = gsys_fopen(path, "rb");
        if (f != NULL) {
            gsys_fclose(f);
            gsys_remove(path);
        }
    }
    return 1;
}
RE_HOOK(0x00429110, gsys_InitSaves);

u8 __cdecl gsys_ShutdownSaves(void)
{
    gsys_free(g_SaveBuffer);
    return 1;
}
RE_HOOK(0x004291F0, gsys_ShutdownSaves);

void __stdcall gsys_SetSaveCallback(GsysSaveFn callback)
{
    g_SaveCallback = callback;
}
RE_HOOK(0x00429210, gsys_SetSaveCallback);

static u32 __fastcall save_Callback(u32 error)
{
    return g_SaveCallback != NULL ? g_SaveCallback(error) : 0;
}
RE_HOOK(0x00429440, save_Callback);

// Quirk: after a write error the unfinished savegbak file stays until the next start.
static u32 __fastcall save_Write(u32 slot, const char* name, const void* data, u32 size)
{
    char path[0x20];
    char tempPath[0x18];
    bool exists = false;
    sprintf(path, "saves\\savegame.%03d", slot);
    sprintf(tempPath, "saves\\savegbak.%03d", slot);
    GsysFile* f = gsys_fopen(path, "rb");
    if (f != NULL) {
        gsys_fclose(f);
        if (save_Callback(GSYS_SAVE_EXISTS) == 0)
            return GSYS_SAVE_EXISTS;
        exists = true;
    }
    f = gsys_fopen(tempPath, "wbv");
    if (f == NULL)
        return GSYS_SAVE_NOSPACE;
    GsysSaveHeader* h = g_SaveBuffer;
    memset(h, 0, g_SaveFileSize);
    memcpy(h + 1, data, size);
    strncpy(h->name, name, sizeof(h->name));
    h->nameCrc = hal_Crc32(h->name, sizeof(h->name));
    h->dataCrc = hal_Crc32(h + 1, g_SaveDesc.dataSize);
    if (gsys_fwrite(g_SaveBuffer, 1, g_SaveFileSize, f) != g_SaveFileSize) {
        u32 error = gsys_GetFileError() == GSYS_FERR_DISKFULL ? GSYS_SAVE_NOSPACE : GSYS_SAVE_WRITE;
        gsys_fclose(f);
        return error;
    }
    gsys_fclose(f);
    if (exists)
        gsys_remove(path);
    gsys_rename(tempPath, path);
    return GSYS_SAVE_OK;
}
RE_HOOK(0x00429260, save_Write);

u32 __stdcall gsys_WriteSave(u32 unused0, u32 unused1, u32 slot, const char* name, const void* data, u32 size)
{
    (void)unused0;
    (void)unused1;
    return save_Write(slot, name, data, size);
}
RE_HOOK(0x00429230, gsys_WriteSave);

static u32 __fastcall save_Read(u32 slot, void* data, u32 size)
{
    char path[0x20];
    sprintf(path, "saves\\savegame.%03d", slot);
    GsysFile* f = gsys_fopen(path, "rb");
    if (f == NULL) {
        save_Callback(GSYS_SAVE_NOTFOUND);
        return GSYS_SAVE_NOTFOUND;
    }
    if (gsys_fread(g_SaveBuffer, 1, g_SaveFileSize, f) != g_SaveFileSize) {
        gsys_fclose(f);
        return GSYS_SAVE_CORRUPT;
    }
    gsys_fclose(f);
    GsysSaveHeader* h = g_SaveBuffer;
    if (h->nameCrc != hal_Crc32(h->name, sizeof(h->name)))
        return GSYS_SAVE_CORRUPT;
    if (h->dataCrc != hal_Crc32(h + 1, g_SaveDesc.dataSize))
        return GSYS_SAVE_CORRUPT;
    memcpy(data, h + 1, size);
    return GSYS_SAVE_OK;
}
RE_HOOK(0x00429490, save_Read);

u32 __stdcall gsys_ReadSave(u32 unused0, u32 unused1, u32 slot, void* data, u32 size)
{
    (void)unused0;
    (void)unused1;
    return save_Read(slot, data, size);
}
RE_HOOK(0x00429460, gsys_ReadSave);

// The names of all slots; zeros where there is no valid save. Only the header is checked.
static void __fastcall save_List(char (*names)[16])
{
    char path[0x20];
    for (s32 i = 0; i < g_SaveDesc.slotCount; i++) {
        sprintf(path, "saves\\savegame.%03d", i);
        GsysFile* f = gsys_fopen(path, "rb");
        bool ok = false;
        if (f != NULL) {
            ok = gsys_fread(g_SaveBuffer, sizeof(GsysSaveHeader), 1, f) == 1;
            gsys_fclose(f);
            ok = ok && g_SaveBuffer->nameCrc == hal_Crc32(g_SaveBuffer->name, 16);
        }
        if (ok)
            memcpy(names[i], g_SaveBuffer->name, 16);
        else
            memset(names[i], 0, 16);
    }
}
RE_HOOK(0x004295E0, save_List);

void __stdcall gsys_ListSaves(u32 unused0, u32 unused1, char (*names)[16])
{
    (void)unused0;
    (void)unused1;
    save_List(names);
}
RE_HOOK(0x004295C0, gsys_ListSaves);
