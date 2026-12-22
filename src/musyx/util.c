// MusyX small library helpers.
#include "musyx/lib.h"

void* __fastcall sndMalloc(u32 size)
{
    return crt_malloc(size);
}
RE_HOOK(0x004FF260, sndMalloc);

void __fastcall sndFree(void* ptr)
{
    crt_free(ptr);
}
RE_HOOK(0x004FF270, sndFree);

void* __fastcall sndBSearch(const void* key, const void* base, s32 num, u32 size, SND_COMPARE cmp)
{
    if (num != 0) {
        s32 lo = 1;
        do {
            s32 mid = (lo + num) >> 1;
            const u8* p = (const u8*)base + size * (mid - 1);
            s32 r = cmp(key, p);
            if (r == 0) return (void*)p;
            if (r < 0) num = mid - 1;
            else lo = mid + 1;
        } while (lo <= num);
    }
    return NULL;
}
RE_HOOK(0x004FF310, sndBSearch);
