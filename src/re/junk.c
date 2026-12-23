// RE_JUNK=1: finds variables that are never initialised. Every new block and every object's variables start out as junk;
// two frames later the words that are still junk are logged, by who allocated them. A run with the original code
// (RE_DISABLE=@file with all names but gsys_malloc, gsys_free, gsys_FreeBlock and Obj_AllocMem) shows which of them the
// original leaves alone too.
#include "re/hook.h"
#include "re/junk.h"

#include <windows.h>
#include <stdlib.h>
#include <string.h>

enum { JUNK = 0xC5, BLOCKS = 8192, OWNERS = 1024, WORDS = 0x800 };

typedef struct Block {
    u32* P32 p;
    u32 size;
    const void* P32 who;
    u32 frame;
} Block;

typedef struct Owner {
    const void* P32 who;
    u32 size;
    u32 junk[WORDS / 32];
} Owner;

static Block s_Blocks[BLOCKS];
static Owner s_Owners[OWNERS];
static int s_NumOwners;
static CRITICAL_SECTION s_Lock;
static int s_On = -1;

static bool On(void)
{
    if (s_On < 0) {
        InitializeCriticalSection(&s_Lock);
        s_On = getenv("RE_JUNK") != NULL;
    }
    return s_On;
}

static void Check(Block* b)
{
    int i = 0;
    while (i < s_NumOwners && (s_Owners[i].who != b->who || s_Owners[i].size != b->size))
        i++;
    if (i == OWNERS)
        return;
    Owner* o = &s_Owners[i];
    if (i == s_NumOwners) {
        s_NumOwners++;
        o->who = b->who;
        o->size = b->size;
        re_Log("junk %p %x: seen", b->who, (unsigned)b->size);
    }
    for (u32 w = 0; w < b->size / 4; w++) {
        if (b->p[w] == 0xC5C5C5C5 && !(o->junk[w / 32] >> (w & 31) & 1)) {
            o->junk[w / 32] |= 1u << (w & 31);
            re_Log("junk %p %x: +%x", b->who, (unsigned)b->size, (unsigned)w * 4);
        }
    }
}

void re_JunkForget(const void* p)
{
    if (!On() || p == NULL)
        return;
    EnterCriticalSection(&s_Lock);
    for (int i = 0; i < BLOCKS; i++)
        if (s_Blocks[i].p == p)
            s_Blocks[i].p = NULL;
    LeaveCriticalSection(&s_Lock);
}

void re_JunkFill(void* p, u32 size, const void* who)
{
    if (!On() || p == NULL)
        return;
    EnterCriticalSection(&s_Lock);
    memset(p, JUNK, size);
    u32 frame = RE_GLOBAL(0x00542D28, u32);
    Block* free = NULL;
    for (int i = 0; i < BLOCKS; i++) {
        Block* b = &s_Blocks[i];
        if (b->p != NULL && (b->p == p || frame - b->frame >= 2)) {
            if (b->p != p)
                Check(b);
            b->p = NULL;
        }
        if (b->p == NULL)
            free = b;
    }
    if (free != NULL && size <= WORDS * 4)
        *free = (Block){p, size, who, frame};
    LeaveCriticalSection(&s_Lock);
}
