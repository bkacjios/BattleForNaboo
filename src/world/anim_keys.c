// Tables of the effect and animation data: relocation of a loaded block, the key list of a record and the normalising
// of a four-component value.
#include "re/hook.h"
#include "hal/hal.h"
#include "world/anim_play.h"

// 8-byte entries, searched by key.
typedef struct KeyEntry {
    u16 key, a, b, c;
} KeyEntry;

// What (*obj)->+0x40 points at.
typedef struct KeyList {
    u8 unk_00[0x20];
    f32 unk_20, unk_24;
    u8 unk_28[8];
    u32 count;                  /* +0x30 */
    KeyEntry* P32 entries;          /* +0x34 */
} KeyList;

static inline const KeyList* KeyList_Of(const void* obj)
{
    return RE_AT(RE_AT(obj, const u8* P32) + 0x40, const KeyList* P32);
}

u32 __cdecl Anim_Zero_4A33D0(void)
{
    return 0;
}
RE_HOOK(0x004A33D0, Anim_Zero_4A33D0);

void __cdecl Anim_Nothing_4A33F0(void)
{
}
RE_HOOK(0x004A33F0, Anim_Nothing_4A33F0);

void __cdecl Anim_Nothing_4A6220(void)
{
}
RE_HOOK(0x004A6220, Anim_Nothing_4A6220);

// Makes the offsets of a loaded block into pointers.
void __fastcall Anim_Relocate(u8* block)
{
    RE_AT(block + 0x2c, u32) += (u32)block;
    RE_AT(block, u32) = 0;
    for (u32 i = 0; i < RE_AT(block + 0x28, u32); i++) {
        u8* e = RE_AT(block + 0x2c, u8* P32) + i * 0x20;
        if (RE_AT(e + 0x10, u32) > 0)
            RE_AT(e + 0x14, u32) += (u32)block;
        else
            RE_AT(e + 0x14, u32) = 0;
        if (RE_AT(e + 0x18, u32) > 0)
            RE_AT(e + 0x1c, u32) += (u32)block;
        else
            RE_AT(e + 0x1c, u32) = 0;
    }
    if (RE_AT(block + 0x30, u32) > 0)
        RE_AT(block + 0x34, u32) += (u32)block;
    else
        RE_AT(block + 0x34, u32) = 0;
}
RE_HOOK(0x004A3620, Anim_Relocate);

// Quirk: divides by the length of the last three plus the square of the first, not by the length of all four.
void __fastcall Anim_Normalize4(f32* v)
{
    long double x = v[1], y = v[2], z = v[3];
    long double len = __builtin_sqrtl((x * x + y * y) + z * z);
    long double inv = 1.0f / (len + (long double)v[0] * v[0]);
    v[0] = hal_Rounded(inv * v[0]);
    v[1] = hal_Rounded(inv * v[1]);
    v[2] = hal_Rounded(inv * v[2]);
    v[3] = hal_Rounded(inv * v[3]);
}
RE_HOOK(0x004A3CF0, Anim_Normalize4);

x87_ret __fastcall Anim_Get20(const void* obj)
{
    const KeyList* l = KeyList_Of(obj);
    return l ? l->unk_20 : 0.0f;
}
RE_HOOK(0x004A4220, Anim_Get20);

x87_ret __fastcall Anim_Get24(const void* obj)
{
    const KeyList* l = KeyList_Of(obj);
    return l ? l->unk_24 : 0.0f;
}
RE_HOOK(0x004A4250, Anim_Get24);

// The three values of the entry with this key. The search stops at the first entry below the key.
u8 __fastcall Anim_FindKey(const void* obj, u32 key, u16* a, u16* b, u16* c)
{
    const KeyList* l = KeyList_Of(obj);
    if (!l)
        return 0;
    for (u32 i = 0; i < l->count; i++) {
        u16 k = l->entries[i].key;
        if ((u16)key == k) {
            *a = l->entries[i].a;
            *b = l->entries[i].b;
            *c = l->entries[i].c;
            return 1;
        }
        if ((u16)key > k)
            break;
    }
    return 0;
}
RE_HOOK(0x004A4280, Anim_FindKey);

// Copies the entries with keys from first to last, at most max; returns how many.
u32 __fastcall Anim_CopyKeys(const void* obj, u32 first, u32 last, KeyEntry* out, u32 max)
{
    const KeyList* l = KeyList_Of(obj);
    if (!l)
        return 0;
    u32 i = 0;
    for (; i < l->count; i++)
        if (l->entries[i].key >= (u16)first)
            break;
    if (i == l->count)
        return 0;
    u32 n = 0;
    for (; i < l->count; i++) {
        if (l->entries[i].key > (u16)last || n >= max)
            break;
        out[n++] = l->entries[i];
    }
    return n;
}
RE_HOOK(0x004A4310, Anim_CopyKeys);

// For a key inside a run (from an entry with a = 1 to one with a = 0xffff): the key the run starts at.
u8 __fastcall Anim_FindRunStart(const void* obj, u32 key, u16* out)
{
    const KeyList* l = KeyList_Of(obj);
    if (!l)
        return 0;
    u16 start = 0;
    bool inside = false;
    for (u32 i = 0; i < l->count; i++) {
        const KeyEntry* e = &l->entries[i];
        if (e->a == 1) {
            start = e->key;
            inside = true;
        }
        if (e->key == (u16)key) {
            if (!inside)
                return 0;
            *out = start;
            return 1;
        }
        if (e->a == 0xffff)
            inside = false;
        if (e->key > (u16)key)
            break;
    }
    return 0;
}
RE_HOOK(0x004A43B0, Anim_FindRunStart);

// The key of the first run end at or after this key.
u8 __fastcall Anim_FindRunEnd(const void* obj, u32 key, u16* out)
{
    const KeyList* l = KeyList_Of(obj);
    if (!l)
        return 0;
    for (u32 i = 0; i < l->count; i++) {
        if (l->entries[i].key >= (u16)key && l->entries[i].a == 0xffff) {
            *out = l->entries[i].key;
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x004A4450, Anim_FindRunEnd);

void __fastcall Anim_InitState(AnimState* s, AnimSpan* spans)
{
    s->flags = 0;
    s->frame = 0;
    s->spans = spans;
}
RE_HOOK(0x004A44C0, Anim_InitState);

// The length of entry n of the state's spans.
s32 __fastcall Anim_SpanLength(const AnimState* s, u32 n)
{
    const AnimSpan* e = &s->spans[n];
    return (s32)e->end - (s32)e->start;
}
RE_HOOK(0x004A4960, Anim_SpanLength);
