// gsys arena: a second allocator inside one block of memory, used as the resource cache.
//
// The memory is cut into blocks with a 16-byte header, first fit. The list ends in an empty sentinel block (next == NULL).
// owner is the address of the user's pointer variable; it is cleared when the block is freed.
#include "re/hook.h"
#include "gsys/gsys.h"

#define g_ArenaSize RE_GLOBAL(0x0053B958, u32)
#define g_ArenaFree RE_GLOBAL(0x0053B95C, u32)
RE_VAR(0x0053B960, GsysArenaBlock*, g_ArenaEnd);
RE_VAR_DEF(0x0053B960, 4, GsysArenaBlock*, g_ArenaEnd);
RE_VAR(0x0053B964, GsysArenaBlock*, g_ArenaHead);
RE_VAR_DEF(0x0053B964, 4, GsysArenaBlock*, g_ArenaHead);

// size is without the sentinel.
void __fastcall gsys_ArenaReset(GsysArenaBlock* mem, u32 size)
{
    g_ArenaSize = size;
    g_ArenaHead = mem;
    g_ArenaEnd = (GsysArenaBlock*)((u8*)mem + size);
    g_ArenaFree = size - 2 * (u32)sizeof(GsysArenaBlock);
    mem->next = g_ArenaEnd;
    g_ArenaHead->prev = NULL;
    g_ArenaHead->size = g_ArenaSize;
    g_ArenaHead->owner = NULL;
    g_ArenaEnd->next = NULL;
    g_ArenaEnd->prev = g_ArenaHead;
    g_ArenaEnd->size = 0;
    g_ArenaEnd->owner = NULL;
}
RE_HOOK(0x00423060, gsys_ArenaReset);

// NULL memory switches the arena off.
u8 __fastcall gsys_InitArena(void* mem, u32 size)
{
    if (mem == NULL) {
        g_ArenaHead = NULL;
        return 0;
    }
    gsys_ArenaReset(mem, size - (u32)sizeof(GsysArenaBlock));
    return 1;
}
RE_HOOK(0x00423030, gsys_InitArena);

u32 __cdecl gsys_ArenaGetFree(void)
{
    if (g_ArenaHead == NULL)
        return 0;
    return g_ArenaFree - 2 * (u32)sizeof(GsysArenaBlock);
}
RE_HOOK(0x004230F0, gsys_ArenaGetFree);

void* __fastcall gsys_ArenaAllocBlock(u32 size, void* owner)
{
    u32 bytes = ((size + 15) & ~15u) + (u32)sizeof(GsysArenaBlock);
    GsysArenaBlock* block = g_ArenaHead;
    if (block->next == NULL)
        return NULL;
    while (block->size < bytes || block->owner != NULL) {
        block = block->next;
        if (block->next == NULL)
            return NULL;
    }
#ifdef RE_FIXES
    if (block->size == bytes) {
        block->owner = owner;
        g_ArenaFree -= bytes;
        return block + 1;
    }
#endif
    // Split. Quirk: the prev of the old successor should be rest, not block. Also, an exact fit leaves a block of size 0.
    GsysArenaBlock* rest = (GsysArenaBlock*)((u8*)block + bytes);
    rest->size = block->size - bytes;
    rest->prev = block;
    rest->owner = NULL;
    rest->next = block->next;
#ifdef RE_FIXES
    block->next->prev = rest;
    block->size = bytes;
#else
    block->next->prev = block;
    block->size = bytes;
#endif
    block->owner = owner;
    block->next = rest;
    g_ArenaFree -= bytes;
    return block + 1;
}
RE_HOOK(0x00423150, gsys_ArenaAllocBlock);

void* __fastcall gsys_ArenaAlloc(u32 size, void* owner)
{
    if (g_ArenaHead == NULL)
        return NULL;
    return gsys_ArenaAllocBlock(size, owner);
}
RE_HOOK(0x00423120, gsys_ArenaAlloc);

// Clears the owner's pointer and merges the block with free neighbours.
void __fastcall gsys_ArenaFreeBlock(void* ptr)
{
    if (ptr == NULL)
        return;
    GsysArenaBlock* block = (GsysArenaBlock*)ptr - 1;
    g_ArenaFree += block->size;
    *(void**)block->owner = NULL;
    GsysArenaBlock* next = block->next;
    block->owner = NULL;
    if (next->owner == NULL) {
        block->size += next->size;
#ifdef RE_FIXES
        if (next->next != NULL) {
            block->next = next->next;
            next->next->prev = block;
        } else
#else
        if (next->next != NULL)
            block->next = next->next;
        else
#endif
            next->prev = block;     // the sentinel stays
    }
    GsysArenaBlock* prev = block->prev;
    if (prev != NULL && prev->owner == NULL) {
        prev->size += block->size;
        block->prev->next = block->next;
#ifdef RE_FIXES
        block->next->prev = prev;
#endif
    }
}
RE_HOOK(0x00423200, gsys_ArenaFreeBlock);

void __fastcall gsys_ArenaFree(void* ptr)
{
    if (ptr != NULL)
        gsys_ArenaFreeBlock(ptr);
}
RE_HOOK(0x004231E0, gsys_ArenaFree);

// Called after blocks were freed; does nothing.
void __cdecl gsys_Nop(void) {}
RE_HOOK(0x00423290, gsys_Nop);
