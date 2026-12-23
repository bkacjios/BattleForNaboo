// Help for test runs. RE_CHECKMEM=1: a thread looks every few milliseconds at the guards around all blocks of the game's
// memory manager, and logs each block that something was written past the end or before the start of, when it happens:
// who allocated it (the caller), its size, and what is there now.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>
#include <stdlib.h>
#include <string.h>

#define g_GsysMem  RE_GLOBAL(0x0053CC80, GsysMemState)
#define g_NumFrame RE_GLOBAL(0x00542D28, unsigned)

enum { GUARD = 0xCD, MAX_SEEN = 64 };

static struct { void* P32 block; void* P32 caller; u32 size; } s_seen[MAX_SEEN];
static int s_numSeen;

static void CheckBlock(const GsysMemRecord* rec)
{
    const u8* data = (const u8*)rec->block + sizeof(GsysMemBlockHeader);
    const GsysMemBlockHeader* head = rec->block;
    const u32 slack = rec->heapSize - sizeof(GsysMemBlockHeader) - rec->size;
    u32 bad = slack;
    for (u32 i = 0; i < slack; i++)
        if (data[rec->size + i] != GUARD) {
            bad = i;
            break;
        }
    const int front = head->guard0 != 0xCDCDCDCD || head->guard1 != 0xCDCDCDCD || head->record != rec;
    if (bad == slack && !front)
        return;
    for (int i = 0; i < s_numSeen; i++)
        if (s_seen[i].block == rec->block && s_seen[i].caller == rec->caller && s_seen[i].size == rec->size)
            return;
    if (s_numSeen == MAX_SEEN)
        return;
    s_seen[s_numSeen].block = rec->block;
    s_seen[s_numSeen].caller = rec->caller;
    s_seen[s_numSeen++].size = rec->size;
    re_Log("memory: frame %u, block %p of 0x%X bytes, allocated from %p: %s; at its end %02X %02X %02X %02X %02X %02X %02X %02X",
           g_NumFrame, data, rec->size, rec->caller, front ? "start overwritten" : "end overwritten", data[rec->size],
           data[rec->size + 1], data[rec->size + 2], data[rec->size + 3], data[rec->size + 4], data[rec->size + 5],
           data[rec->size + 6], data[rec->size + 7]);
}

static DWORD WINAPI CheckThread(LPVOID arg)
{
    (void)arg;
    for (;; Sleep(3)) {
        if (!g_GsysMem.initialized)
            continue;
        EnterCriticalSection((CRITICAL_SECTION*)&g_GsysMem.cs);
        for (int list = 0; list < 2; list++)
            for (const GsysMemPage* page = list ? g_GsysMem.permList : g_GsysMem.tempList; page != NULL; page = page->next)
                for (int i = 0; i < 256; i++)
                    if (page->rec[i].size != 0 && page->rec[i].block != NULL)
                        CheckBlock(&page->rec[i]);
        LeaveCriticalSection((CRITICAL_SECTION*)&g_GsysMem.cs);
    }
    return 0;
}

void re_InstallMemoryCheck(void)
{
    if (getenv("RE_CHECKMEM") != NULL)
        CloseHandle(CreateThread(NULL, 0, CheckThread, NULL, 0, NULL));
}
