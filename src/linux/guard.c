// Native Linux build, for tests. RE_GUARD=1: every block of the game's memory manager gets pages of its own that end with it,
// and stays locked once freed. The first use after the free, or past the end, crashes there, and the log says who
// allocated the block and who freed it (linux_ExplainAddress, called by the crash handler in testkeys.c).
#include "linux.h"

#include <execinfo.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/mman.h>

#include "linux/guard.h"

enum { PAGE = 4096, MAX_BLOCKS = 1 << 18, DEPTH = 9 };
#define MAX_LOCKED (1200u << 20)            // address space for freed blocks

typedef struct Block { u8* P32 map; u32 length, bytes; void* P32 user; void *made[DEPTH], *freed[DEPTH]; u8 state; } Block;
enum { UNUSED, LIVE, LOCKED };

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static Block* P32 s_blocks;                     // a ring: s_oldest is the first that may still be locked
static u32 s_next, s_oldest, s_locked;
#ifdef RE_64                                    // within the game's addresses (kernel.c), the next one behind the last
#define MAP_AT(size) (void*)(s_at = s_at + (size) > 0x1d0000000 ? 0x150000000 : s_at + (size))
static uintptr_t s_at = 0x150000000;
#else
#define MAP_AT(size) NULL
#endif

int linux_GuardOn(void)
{
    static int on = -1;
    if (on < 0)
        on = getenv("RE_GUARD") != NULL;
    return on;
}

static void Unlock(void)                    // the oldest freed block really goes
{
    Block* b = &s_blocks[s_oldest++ % MAX_BLOCKS];
    if (b->state != LOCKED)
        return;
    munmap(b->map, b->length);
    s_locked -= b->length;
    b->state = UNUSED;
}

void* linux_GuardAlloc(size_t bytes)        // zeros
{
    const u32 whole = (u32)((bytes + PAGE - 1) & ~(size_t)(PAGE - 1)), length = whole + PAGE;
    pthread_mutex_lock(&s_lock);
    if (!s_blocks)
        s_blocks = mmap(MAP_AT(MAX_BLOCKS * sizeof *s_blocks), MAX_BLOCKS * sizeof *s_blocks, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    u8* map;
    while ((map = mmap(MAP_AT(length), length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)) == MAP_FAILED && s_oldest != s_next)
        Unlock();
    if (map == MAP_FAILED) {
        pthread_mutex_unlock(&s_lock);
        return NULL;
    }
    mprotect(map + whole, PAGE, PROT_NONE);
    while (s_blocks[s_next % MAX_BLOCKS].state == LIVE)
        s_next++;
    if (s_next - s_oldest >= MAX_BLOCKS)
        Unlock();
    Block* b = &s_blocks[s_next++ % MAX_BLOCKS];
    if (b->state == LOCKED) {
        munmap(b->map, b->length);
        s_locked -= b->length;
    }
    memset(b, 0, sizeof *b);
    b->map = map;
    b->length = length;
    b->bytes = (u32)bytes;
    b->user = map + whole - bytes;
    b->state = LIVE;
    backtrace(b->made, DEPTH);
    pthread_mutex_unlock(&s_lock);
    return b->user;
}

void linux_GuardFree(void* p)
{
    if (!p)
        return;
    pthread_mutex_lock(&s_lock);
    for (u32 i = 1; i <= MAX_BLOCKS; i++) {
        Block* b = &s_blocks[(s_next - i) % MAX_BLOCKS];
        if (b->state != LIVE || b->user != p)
            continue;
        mmap(b->map, b->length, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0);
        b->state = LOCKED;
        backtrace(b->freed, DEPTH);
        s_locked += b->length;
        while (s_locked > MAX_LOCKED)
            Unlock();
        break;
    }
    pthread_mutex_unlock(&s_lock);
}

static void Trace(const char* what, void* const* at)
{
    char line[DEPTH * 20 + 1] = "";
    for (int i = 2; i < DEPTH && at[i]; i++)
        snprintf(line + strlen(line), sizeof line - strlen(line), " %p", at[i]);
    re_Log("crash: %s from%s", what, line);
}

void linux_ExplainAddress(const void* at)
{
    for (u32 i = 0; s_blocks && i < MAX_BLOCKS; i++) {
        const Block* b = &s_blocks[i];
        if (b->state == UNUSED || (const u8*)at < b->map || (const u8*)at >= b->map + b->length)
            continue;
        re_Log("crash: %p is at +0x%X of a %s block of 0x%X bytes", at, (u32)((const u8*)at - (const u8*)b->user) - 0x10,
               b->state == LIVE ? "live" : "freed", b->bytes);
        Trace("allocated", b->made);
        if (b->state == LOCKED)
            Trace("freed", b->freed);
    }
}
