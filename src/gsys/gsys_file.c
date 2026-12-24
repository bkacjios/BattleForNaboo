// gsys files: 8 handles over Win32 files, all paths relative to the data dir.
//
// Every function locks g_FileCS and sets g_FileError, see gsys_GetFileError. A handle is looked up in the table, so a bad
// pointer gives an error instead of a crash.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NUM_FILES = 8 };

#define g_FileError          RE_GLOBAL(0x0053B970, u32)
#define g_FileCS             ((CRITICAL_SECTION*)RE_ADDR(0x0053B978))
#define g_DataDir            RE_ARRAY(0x0053B990, char)     // [0x108]
RE_VAR(0x0053BA98, GsysFile[NUM_FILES], g_Files);
RE_VAR_DEF(0x0053BA98, 0x880, GsysFile[NUM_FILES], g_Files);
#define g_FileSysInitialized RE_GLOBAL(0x0053C318, u8)

u8 __stdcall gsys_InitFileSystem(const char* dataDir)
{
    InitializeCriticalSection(g_FileCS);
    memset(g_Files, 0, sizeof(GsysFile) * NUM_FILES);
    strcpy(g_DataDir, dataDir);
    if (g_DataDir[0] != '\0' && g_DataDir[strlen(g_DataDir) - 1] == '\\')
        g_DataDir[strlen(g_DataDir) - 1] = '\0';
    g_FileSysInitialized = 1;
    return 1;
}
RE_HOOK(0x004232B0, gsys_InitFileSystem);

u8 __cdecl gsys_ShutdownFileSystem(void)
{
    EnterCriticalSection(g_FileCS);
    for (int i = 0; i < NUM_FILES; i++) {
        if (g_Files[i].used == 1 && g_Files[i].open == 1)
            CloseHandle(g_Files[i].hFile);
    }
    g_FileSysInitialized = 0;
    LeaveCriticalSection(g_FileCS);
    DeleteCriticalSection(g_FileCS);
    return 1;
}
RE_HOOK(0x00423350, gsys_ShutdownFileSystem);

GsysFile* __fastcall gsys_FindOpenFile(const char* name)
{
    for (int i = 0; i < NUM_FILES; i++) {
        if (g_Files[i].used == 1 && _stricmp(g_Files[i].name, name) == 0)
            return &g_Files[i];
    }
    return NULL;
}
RE_HOOK(0x004237D0, gsys_FindOpenFile);

GsysFile* __fastcall gsys_AllocFile(const char* name)
{
    for (int i = 0; i < NUM_FILES; i++) {
        if (g_Files[i].used == 0) {
            g_Files[i].used = 1;
            strcpy(g_Files[i].name, name);
            return &g_Files[i];
        }
    }
    return NULL;
}
RE_HOOK(0x00423840, gsys_AllocFile);

void __fastcall gsys_ClearFile(GsysFile* f)
{
    memset(f, 0, sizeof(GsysFile));
}
RE_HOOK(0x004238C0, gsys_ClearFile);

// Letters of mode: r, w, + (both), b (required), v.
GsysFile* __stdcall gsys_fopen(const char* name, const char* mode)
{
    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    if (gsys_FindOpenFile(name) != NULL) {
        g_FileError = GSYS_FERR_ALREADYOPEN;
        LeaveCriticalSection(g_FileCS);
        return NULL;
    }
    GsysFile* f = gsys_AllocFile(name);
    if (f == NULL) {
        g_FileError = GSYS_FERR_NOHANDLE;
        LeaveCriticalSection(g_FileCS);
        return NULL;
    }

    f->modeV = 0;
    f->modeBinary = 0;
    f->modeWrite = 0;
    f->modeRead = 0;
    bool valid = true;
    for (int i = 0; valid && i < (int)strlen(mode); i++) {
        switch (mode[i]) {
        case '+': f->modeWrite = 1; f->modeRead = 1; break;
        case 'r': f->modeRead = 1; break;
        case 'b': f->modeBinary = 1; break;
        case 'v': f->modeV = 1; break;
        case 'w': f->modeWrite = 1; break;
        default: valid = false; break;
        }
    }
    if (!valid || !f->modeBinary) {
        g_FileError = GSYS_FERR_BADMODE;
        gsys_ClearFile(f);
        LeaveCriticalSection(g_FileCS);
        return NULL;
    }

    char path[260];
    sprintf(path, "%s\\%s", g_DataDir, name);

    DWORD disposition;
    if (f->modeWrite && !f->modeRead)
        disposition = CREATE_ALWAYS;
    else if (!f->modeWrite && f->modeRead)
        disposition = OPEN_EXISTING;
    else
        disposition = OPEN_ALWAYS;
    DWORD access;
    if (f->modeRead && f->modeWrite)
        access = GENERIC_READ | GENERIC_WRITE;
    else
        access = f->modeWrite ? GENERIC_WRITE : GENERIC_READ;

    f->hFile = CreateFileA(path, access, FILE_SHARE_READ, NULL, disposition, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, NULL);
    if (f->hFile == INVALID_HANDLE_VALUE) {
        switch (GetLastError()) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
            g_FileError = GSYS_FERR_NOTFOUND;
            break;
        case ERROR_TOO_MANY_OPEN_FILES:
        case ERROR_NO_MORE_FILES:
            g_FileError = GSYS_FERR_NOHANDLE;
            break;
        case ERROR_WRITE_FAULT:
            g_FileError = GSYS_FERR_NOTREADY;
            break;
        case ERROR_SECTOR_NOT_FOUND:
        case ERROR_READ_FAULT:
        case ERROR_FILE_INVALID:
        case ERROR_DISK_CORRUPT:
        case 0x570: // ERROR_FILE_CORRUPT
            g_FileError = GSYS_FERR_IO;
            break;
        default:
            g_FileError = GSYS_FERR_OTHER;
            break;
        }
        gsys_ClearFile(f);
        LeaveCriticalSection(g_FileCS);
        return NULL;
    }
    f->open = 1;
    LeaveCriticalSection(g_FileCS);
    return f;
}
RE_HOOK(0x004233D0, gsys_fopen);

// Locks the file system and checks the handle. If it is not an open file: error, unlocked again, NULL.
static GsysFile* LockFile_(GsysFile* f)
{
    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    for (int i = 0; i < NUM_FILES; i++) {
        if (f == &g_Files[i]) {
            if (f->open)
                return f;
            g_FileError = GSYS_FERR_NOTOPEN;
            LeaveCriticalSection(g_FileCS);
            return NULL;
        }
    }
    g_FileError = GSYS_FERR_BADHANDLE;
    LeaveCriticalSection(g_FileCS);
    return NULL;
}

u8 __stdcall gsys_fclose(GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0;
    CloseHandle(f->hFile);
    gsys_ClearFile(f);
    LeaveCriticalSection(g_FileCS);
    return 1;
}
RE_HOOK(0x004238E0, gsys_fclose);

// origin: GsysSeek.
u8 __stdcall gsys_fseek(GsysFile* f, s32 offset, u32 origin)
{
    if (LockFile_(f) == NULL)
        return 0;
    DWORD method;
    if (origin == GSYS_SEEK_SET) {
        method = FILE_BEGIN;
    } else if (origin == GSYS_SEEK_END) {
        method = FILE_END;
    } else if (origin == GSYS_SEEK_CUR) {
        method = FILE_CURRENT;
    } else {
        g_FileError = GSYS_FERR_BADHANDLE;
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    f->pos = SetFilePointer(f->hFile, offset, NULL, method);
    if (f->pos == 0xFFFFFFFF) {
        g_FileError = GSYS_FERR_SEEK;
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    LeaveCriticalSection(g_FileCS);
    return 1;
}
RE_HOOK(0x004239C0, gsys_fseek);

// 0xFFFFFFFF = error.
u32 __stdcall gsys_ftell(GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0xFFFFFFFF;
    LeaveCriticalSection(g_FileCS);
    return f->pos;
}
RE_HOOK(0x00423AF0, gsys_ftell);

// Returns the number of whole items read.
u32 __stdcall gsys_fread(void* buf, u32 size, u32 count, GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0;
    DWORD got;
    u32 bytes = size * count;
    if (!ReadFile(f->hFile, buf, bytes, &got, NULL)) {
        if (got == 0) {
            g_FileError = GSYS_FERR_READ;
            LeaveCriticalSection(g_FileCS);
            return 0;
        }
        g_FileError = GetLastError() != ERROR_HANDLE_EOF ? GSYS_FERR_IO : GSYS_FERR_READ;
    } else if (got != bytes) {
        g_FileError = GSYS_FERR_READ;
    }
    f->pos += got;
    LeaveCriticalSection(g_FileCS);
    return got / size;
}
RE_HOOK(0x00423BC0, gsys_fread);

// Returns the number of whole items written.
u32 __stdcall gsys_fwrite(const void* buf, u32 size, u32 count, GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0;
    if (!f->modeWrite) {
        g_FileError = GSYS_FERR_NOTWRITABLE;
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    DWORD written;
    if (!WriteFile(f->hFile, buf, size * count, &written, NULL)) {
        DWORD e = GetLastError();
        if (e == ERROR_WRITE_PROTECT)
            g_FileError = GSYS_FERR_PROTECTED;
        else
            g_FileError = e == ERROR_DISK_FULL ? GSYS_FERR_DISKFULL : GSYS_FERR_NOTREADY;
    }
    f->pos += written;
    LeaveCriticalSection(g_FileCS);
    return written / size;
}
RE_HOOK(0x00423D50, gsys_fwrite);

// Also 1 for a bad handle.
u8 __stdcall gsys_feof(GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 1;
    u8 end = f->pos >= GetFileSize(f->hFile, NULL);
    LeaveCriticalSection(g_FileCS);
    return end;
}
RE_HOOK(0x00423F00, gsys_feof);

u8 __stdcall gsys_fflush(GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0;
    if (!f->modeWrite) {
        g_FileError = GSYS_FERR_NOTWRITABLE;
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    FlushFileBuffers(f->hFile);
    LeaveCriticalSection(g_FileCS);
    return 1;
}
RE_HOOK(0x00423FF0, gsys_fflush);

// g_FileError after a failed rename or delete.
static void SetNameError(void)
{
    DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_DRIVE)
        g_FileError = GSYS_FERR_NOTFOUND;
    else
        g_FileError = GSYS_FERR_OTHER;
}

u8 __stdcall gsys_rename(const char* from, const char* to)
{
    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    if (from == NULL || from[0] == '\0') {
        g_FileError = GSYS_FERR_NOTFOUND;
    } else if (to == NULL || to[0] == '\0') {
        g_FileError = GSYS_FERR_BADHANDLE;
    } else if (_stricmp(from, to) == 0) {
        LeaveCriticalSection(g_FileCS);
        return 1;
    } else if (gsys_FindOpenFile(from) != NULL || gsys_FindOpenFile(to) != NULL) {
        g_FileError = GSYS_FERR_INUSE;
    } else {
        char fromPath[260];
        char toPath[260];
        sprintf(fromPath, "%s\\%s", g_DataDir, from);
        sprintf(toPath, "%s\\%s", g_DataDir, to);
        u8 ok = (u8)MoveFileA(fromPath, toPath);
        if (!ok)
            SetNameError();
        LeaveCriticalSection(g_FileCS);
        return ok != 0;
    }
    LeaveCriticalSection(g_FileCS);
    return 0;
}
RE_HOOK(0x00424100, gsys_rename);

u8 __stdcall gsys_remove(const char* name)
{
    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    if (name == NULL || name[0] == '\0') {
        g_FileError = GSYS_FERR_NOTFOUND;
    } else if (gsys_FindOpenFile(name) != NULL) {
        g_FileError = GSYS_FERR_INUSE;
    } else {
        char path[260];
        sprintf(path, "%s\\%s", g_DataDir, name);
        u8 ok = (u8)DeleteFileA(path);
        if (!ok)
            SetNameError();
        LeaveCriticalSection(g_FileCS);
        return ok != 0;
    }
    LeaveCriticalSection(g_FileCS);
    return 0;
}
RE_HOOK(0x004242D0, gsys_remove);

// Name (without any path) and size of the file found.
static void StoreFound(GsysFind* find, const WIN32_FIND_DATAA* data)
{
    char drive[4], dir[260], base[256], ext[256];
    char name[260];
    _splitpath(data->cFileName, drive, dir, base, ext);
    strcpy(name, base);
    if (ext[0] != '\0')
        strcat(name, ext);
    strcpy(find->name, name);
    find->size = data->nFileSizeLow;
}

// Returns 1 if a file was found. Quirk: also 0 when the first match is a directory, though the search is active then.
u8 __stdcall gsys_FindFirst(const char* pattern, GsysFind* find)
{
    u8 found = 0;
    char path[260];
    WIN32_FIND_DATAA data;

    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    sprintf(path, "%s\\%s", g_DataDir, pattern);
    data.dwFileAttributes = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_ARCHIVE;
    find->hFind = FindFirstFileA(path, &data);
    if (find->hFind == INVALID_HANDLE_VALUE) {
        find->active = 0;
    } else {
        find->active = 1;
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            StoreFound(find, &data);
            found = 1;
        }
    }
    LeaveCriticalSection(g_FileCS);
    return found;
}
RE_HOOK(0x004243F0, gsys_FindFirst);

// 0 = no more files, and then the search is closed; or, as above, a directory.
u8 __stdcall gsys_FindNext(GsysFind* find)
{
    WIN32_FIND_DATAA data;

    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
#ifdef RE_FIXES
    if (!find->active) {
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
#else
    if (!find->active)
        return 0;   // Quirk: the file system stays locked, for the other threads.
#endif
    if (!(u8)FindNextFileA(find->hFind, &data)) {
        if (GetLastError() == ERROR_NO_MORE_FILES) {
            FindClose(find->hFind);
            find->active = 0;
        }
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    u8 found = 0;
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        StoreFound(find, &data);
        found = 1;
    }
    LeaveCriticalSection(g_FileCS);
    return found;
}
RE_HOOK(0x004245C0, gsys_FindNext);

// Quirk: leaves find->active set.
u8 __stdcall gsys_FindClose(GsysFind* find)
{
    EnterCriticalSection(g_FileCS);
    g_FileError = GSYS_FERR_NONE;
    if (!find->active) {
        LeaveCriticalSection(g_FileCS);
        return 0;
    }
    FindClose(find->hFind);
    LeaveCriticalSection(g_FileCS);
    return 1;
}
RE_HOOK(0x00424790, gsys_FindClose);

u32 __stdcall gsys_filelength(GsysFile* f)
{
    if (LockFile_(f) == NULL)
        return 0;
    u32 size = GetFileSize(f->hFile, NULL);
    LeaveCriticalSection(g_FileCS);
    return size;
}
RE_HOOK(0x00424800, gsys_filelength);

u32 __cdecl gsys_GetFileError(void)
{
    return g_FileError;
}
RE_HOOK(0x004248E0, gsys_GetFileError);

u8 __cdecl gsys_IsFileSystemInitialized(void)
{
    return g_FileSysInitialized;
}
RE_HOOK(0x00424900, gsys_IsFileSystemInitialized);
