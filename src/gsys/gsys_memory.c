// gsys memory manager.
//
// Every block is allocated from the process heap on its own, or with VirtualAlloc above 1 MB. It starts with a 16-byte
// header (page, record, two guards); the size is rounded up to 16 bytes, and the slack plus 8 more bytes are filled with
// 0xCD, so that gsys_free can check a guard on both sides. The records are kept in pages of 256, in two lists: the
// temporary one, which gsys_FreeTempMemory empties in one go, and the permanent one (flags 0x20 and 0x80).
#include "re/hook.h"
#include "gsys/gsys.h"
#include "re/junk.h"

#include <windows.h>
#include <string.h>

RE_VAR_DEF(0x0053CC80, 0x34, GsysMemState, g_GsysMem);
#define g_GsysCS  ((CRITICAL_SECTION*)&g_GsysMem.cs)

// Found by gsys_DetectSystem.
#define g_CpuCount RE_GLOBAL(0x005FB864, u8)
#define g_CpuType  RE_GLOBAL(0x005FB86D, u8)
#define g_CpuMHz   RE_GLOBAL(0x005FB86E, u16)

static const u32 kGuard = 0xCDCDCDCD;

u8 __stdcall gsys_InitMemory(u32 budget)
{
    g_GsysMem.freeBytes = budget;
    g_GsysMem.availBytes = budget;
    g_GsysMem.totalBytes = budget;
    g_GsysMem.tempList = NULL;
    g_GsysMem.permList = NULL;
    g_GsysMem.heapBytes = 0;
    InitializeCriticalSection(g_GsysCS);
    g_GsysMem.initialized = 1;
    return 1;
}
RE_HOOK(0x00426870, gsys_InitMemory);

// Frees every block still recorded in the page list, then the pages.
void __fastcall gsys_FreePageList(GsysMemPage** list)
{
    GsysMemPage* page = *list;
    while (page != NULL) {
        for (int i = 0; i < 256; i++) {
            GsysMemRecord* rec = &page->rec[i];
            if (rec->size != 0) {
                re_JunkForget((u8*)rec->block + sizeof(GsysMemBlockHeader));
                g_GsysMem.availBytes += rec->size;
                g_GsysMem.freeBytes += rec->size;
#ifdef RE_FIXES
                if (rec->flags & GSYS_MEM_VIRTUAL)
                    VirtualFree(rec->block, 0, MEM_RELEASE);
                else
                    HeapFree(GetProcessHeap(), 0, rec->block);
#else
                // Quirk: blocks from VirtualAlloc go to HeapFree too, which fails for them: they leak.
                HeapFree(GetProcessHeap(), 0, rec->block);
#endif
                g_GsysMem.heapBytes -= rec->heapSize;
            }
        }
        GsysMemPage* next = page->next;
        HeapFree(GetProcessHeap(), 0, page);
        g_GsysMem.heapBytes -= sizeof(GsysMemPage);
        page = next;
    }
    *list = NULL;
}
RE_HOOK(0x00426910, gsys_FreePageList);

u8 __cdecl gsys_ShutdownMemory(void)
{
    EnterCriticalSection(g_GsysCS);
    gsys_FreePageList(&g_GsysMem.tempList);
    gsys_FreePageList(&g_GsysMem.permList);
    g_GsysMem.initialized = 0;
    LeaveCriticalSection(g_GsysCS);
    DeleteCriticalSection(g_GsysCS);
    return 1;
}
RE_HOOK(0x004268C0, gsys_ShutdownMemory);

u8 __cdecl gsys_FreeTempMemory(void)
{
    EnterCriticalSection(g_GsysCS);
    gsys_FreePageList(&g_GsysMem.tempList);
    LeaveCriticalSection(g_GsysCS);
    return 1;
}
RE_HOOK(0x00426A00, gsys_FreeTempMemory);

// A fresh page: all 256 records on a doubly linked free list (index, next, prev).
GsysMemPage* __cdecl gsys_AllocMemPage(void)
{
    GsysMemPage* page = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(GsysMemPage));
    g_GsysMem.heapBytes += sizeof(GsysMemPage);
    if (page != NULL) {
        for (int i = 0; i < 256; i++) {
            page->rec[i].index = (u16)i;
            page->rec[i].nextFree = (u16)(i + 1);
            page->rec[i].prevFree = (u16)(i - 1);
        }
        page->freeCount = 256;
        page->rec[255].nextFree = 0xFFFF;
        page->rec[0].prevFree = 0xFFFF;
    }
    return page;
}
RE_HOOK(0x00426CF0, gsys_AllocMemPage);

void* __fastcall gsys_AllocBlock(GsysMemPage** list, u32 size, u32 flags, void* caller)
{
    u32 bytes = ((size + 15) & ~15u) + (u32)sizeof(GsysMemBlockHeader) + 8;

    GsysMemPage* page = *list;
    while (page != NULL && page->freeCount == 0)
        page = page->next;
    if (page == NULL) {
        page = gsys_AllocMemPage();
        if (page == NULL)
            return NULL;
        page->next = *list;
        if (*list != NULL)
            (*list)->prev = page;
        *list = page;
    }

    GsysMemBlockHeader* block;
    if (flags & GSYS_MEM_VIRTUAL)
        block = VirtualAlloc(NULL, bytes, MEM_COMMIT, PAGE_READWRITE);
    else
        block = HeapAlloc(GetProcessHeap(), 0, bytes);
    if (block == NULL)
        return NULL;
    g_GsysMem.heapBytes += bytes;

    // Take the head of the free list.
    GsysMemRecord* rec = &page->rec[page->freeHead];
    if (rec->prevFree != 0xFFFF)
        page->rec[rec->prevFree].nextFree = rec->nextFree;
    if (rec->nextFree != 0xFFFF)
        page->rec[rec->nextFree].prevFree = rec->prevFree;
    page->freeHead = rec->nextFree;
    rec->prevFree = 0xFFFF;
    rec->nextFree = 0xFFFF;
    page->freeCount--;

    rec->caller = caller;
    rec->flags = (u16)flags;
    rec->size = size;
    rec->heapSize = bytes;
    rec->block = block;

    block->record = rec;
    block->page = page;
    block->guard0 = kGuard;
    block->guard1 = kGuard;
    memset((u8*)block + sizeof(GsysMemBlockHeader) + size, 0xCD, bytes - size - sizeof(GsysMemBlockHeader));

    g_GsysMem.freeBytes -= size;
    g_GsysMem.availBytes -= size;
    return (u8*)block + sizeof(GsysMemBlockHeader);
}
RE_HOOK(0x00426B10, gsys_AllocBlock);

// size bytes from the budget given to gsys_InitMemory. The return address is kept for gsys_CheckMemory.
void* __stdcall gsys_malloc(u32 size, u32 flags)
{
    if (size == 0)
        return NULL;
    if (g_GsysMem.availBytes < size)
        return NULL;

    EnterCriticalSection(g_GsysCS);
    if ((flags & (GSYS_MEM_FIXED | GSYS_MEM_MOVEABLE)) == 0)
        flags |= GSYS_MEM_FIXED;
    if (size > 0x100000)
        flags |= GSYS_MEM_VIRTUAL;
    GsysMemPage** list = (flags & (GSYS_MEM_ALT_LIST | GSYS_MEM_PERM)) ? &g_GsysMem.permList : &g_GsysMem.tempList;
    void* p = gsys_AllocBlock(list, size, flags, __builtin_return_address(0));
#ifdef RE_FIXES
    if (p == NULL) {
        LeaveCriticalSection(g_GsysCS);
        return NULL;
    }
#else
    // Quirk: no check for a failed allocation.
#endif
    if (flags & GSYS_MEM_FILL_FF)
        memset(p, 0xFF, size);
    else
        re_JunkFill(p, size, __builtin_return_address(0));
    LeaveCriticalSection(g_GsysCS);
    return p;
}
RE_HOOK(0x00426A40, gsys_malloc);

void __fastcall gsys_FreeBlock(GsysMemBlockHeader* block)
{
    GsysMemRecord* rec = block->record;
    GsysMemPage* page = block->page;
    GsysMemPage** list = (rec->flags & GSYS_MEM_PERM) ? &g_GsysMem.permList : &g_GsysMem.tempList;

    if (g_GsysMem.debugFill) {
        u32* p = (u32*)((u8*)rec->block + sizeof(GsysMemBlockHeader));
        for (u32 n = ((rec->size + 15) & ~15u) >> 2; n != 0; n--)
            *p++ = kGuard;
    }
    if (rec->flags & GSYS_MEM_VIRTUAL)
        VirtualFree(rec->block, 0, MEM_RELEASE);
    else
        HeapFree(GetProcessHeap(), 0, rec->block);
    g_GsysMem.heapBytes -= rec->heapSize;
    g_GsysMem.availBytes += rec->size;
    g_GsysMem.freeBytes += rec->size;

    // Push the record back on the free list. Quirk: when that list was empty, nextFree keeps its 0xFFFF.
    u16 head = page->freeHead;
    if (head != 0xFFFF) {
        page->rec[head].prevFree = rec->index;
        page->rec[rec->index].nextFree = head;
    }
    page->freeHead = rec->index;
    page->rec[rec->index].size = 0;
    page->freeCount++;

    if (page->freeCount == 256) {
        if (page->prev != NULL)
            page->prev->next = page->next;
        if (page->next != NULL)
            page->next->prev = page->prev;
        if (*list == page)
            *list = page->next;
        HeapFree(GetProcessHeap(), 0, page);
        g_GsysMem.heapBytes -= sizeof(GsysMemPage);
    }
}
RE_HOOK(0x00426E20, gsys_FreeBlock);

void __stdcall gsys_free(void* ptr)
{
    if (ptr == NULL)
        return;
    GsysMemBlockHeader* block = (GsysMemBlockHeader*)((u8*)ptr - sizeof(GsysMemBlockHeader));
    if (block->guard0 != kGuard || block->guard1 != kGuard) {
        gsys_ErrorPrintf("gsys_free(): Memory prologue has been damaged at address 0x%08x!\n", (u32)(uintptr_t)ptr);
        re_Log("memory: prologue of %p damaged or freed twice, freed from %p", ptr, __builtin_return_address(0));
        return;
    }
    const u32* tail = (const u32*)((u8*)ptr + ((block->record->size + 15) & ~15u));
    if (tail[0] != kGuard || tail[1] != kGuard) {
        gsys_ErrorPrintf("gsys_free(): Memory epilogue has been damaged at address 0x%08x!\n", (u32)(uintptr_t)ptr);
        re_Log("memory: epilogue of %p damaged or freed twice (size %u), freed from %p", ptr, block->record ? block->record->size : 0,
               __builtin_return_address(0));
        return;
    }
    re_JunkForget(ptr);
    EnterCriticalSection(g_GsysCS);
    gsys_FreeBlock(block);
    LeaveCriticalSection(g_GsysCS);
}
RE_HOOK(0x00426D80, gsys_free);

u32 __cdecl gsys_GetAvailMemory(void)
{
    return g_GsysMem.availBytes;
}
RE_HOOK(0x00426FD0, gsys_GetAvailMemory);

u32 __cdecl gsys_GetFreeMemory(void)
{
    return g_GsysMem.freeBytes;
}
RE_HOOK(0x00426FF0, gsys_GetFreeMemory);

// Checks the guards of all blocks of a list; with debugList, lists the blocks too, numbered on from *number.
// Returns 0 if one is damaged.
u8 __fastcall gsys_CheckPageList(GsysMemPage* page, int* number)
{
    u8 allOk = 1;
    for (; page != NULL; page = page->next) {
        for (int i = 0; i < 256; i++) {
            GsysMemRecord* rec = &page->rec[i];
            if (rec->size == 0)
                continue;
            GsysMemBlockHeader* block = rec->block;
            u8 ok = 1;
            if (block->guard0 != kGuard || block->guard1 != kGuard)
                ok = 0;
            const u32* tail = (const u32*)((u8*)block + sizeof(GsysMemBlockHeader) + ((rec->size + 15) & ~15u));
            if (tail[0] != kGuard || tail[1] != kGuard)
                ok = 0;
            if (!ok)
                allOk = 0;
            if (!g_GsysMem.debugList)
                continue;

            char flags[128];
            gsys_ErrorPrintf("#%d: @ 0x%08x, Size: %d (0x%08x), Flags: ", (*number)++,
                             (u32)(uintptr_t)((u8*)rec->block + sizeof(GsysMemBlockHeader)), rec->size, rec->size);
            flags[0] = '\0';
            if (rec->flags & GSYS_MEM_PERM)
                strcat(flags, "PERM|");
            if ((rec->flags & GSYS_MEM_FIXED) == 0)
                strcat(flags, "SWAP|");
            if (rec->flags & GSYS_MEM_FIXED)
                strcat(flags, "NOSWAP|");
            flags[strlen(flags) - 1] = '\0';
            gsys_ErrorPrintf("%s, Caller: 0x%08x", flags, (u32)(uintptr_t)rec->caller);
            if (!ok)
                gsys_ErrorPrintf(", DESTROYED!\n");
            else
                gsys_ErrorPrintf(", OK!\n");
        }
    }
    return allOk;
}
RE_HOOK(0x00427090, gsys_CheckPageList);

u8 __cdecl gsys_CheckMemory(void)
{
    int number = 0;
    u8 ok = 1;
    if (!gsys_CheckPageList(g_GsysMem.permList, &number))
        ok = 0;
    if (!gsys_CheckPageList(g_GsysMem.tempList, &number))
        ok = 0;
    if (g_GsysMem.debugList)
        gsys_ErrorPrintf("EOL!\n");
    return ok;
}
RE_HOOK(0x00427010, gsys_CheckMemory);

void __stdcall gsys_SetMemoryDebugFill(u8 on)
{
    g_GsysMem.debugFill = on;
}
RE_HOOK(0x004272F0, gsys_SetMemoryDebugFill);

void __stdcall gsys_SetMemoryDebugList(u8 on)
{
    g_GsysMem.debugList = on;
}
RE_HOOK(0x00427310, gsys_SetMemoryDebugList);

u8 __cdecl gsys_IsMemoryInitialized(void)
{
    return g_GsysMem.initialized;
}
RE_HOOK(0x00427330, gsys_IsMemoryInitialized);

u8 __cdecl gsys_GetMemoryModel(void)
{
    return 3;
}
RE_HOOK(0x00427440, gsys_GetMemoryModel);

u8 __fastcall gsys_GetCpuInfo(GsysCpuInfo* out)
{
    out->count = g_CpuCount;
    out->type = g_CpuType;
    out->mhz = g_CpuMHz;
    out->unk_00 = 0;
    return 0;
}
RE_HOOK(0x00427460, gsys_GetCpuInfo);
