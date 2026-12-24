// Tables of the effect and animation data: relocation of a loaded block, the key list of a record and the normalising
// of a four-component value.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "world/anim.h"

#include <string.h>

static inline const AnimData* AnimData_Of(const ModelInst* inst)
{
    return inst->def->anim;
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

#if UINTPTR_MAX > 0xffffffffu
// AnimTrack and AnimData as the file has them: offsets, from the start of the file.
typedef struct AnimTrackFile {
    u32  node;
    char name[8];
    u32  unk_0c;
    u32  numPos;                // +10
    u32  pos;
    u32  numRot;
    u32  rot;                   // +1c
} AnimTrackFile;
RE_LAYOUT(AnimTrackFile, 0x20);

typedef struct AnimFile {
    u32  def;                   // filled when it is loaded
    char name[0x10];
    f32  scale[3];              // +14
    f32  start, end;            // +20
    u32  numTracks;             // +28
    u32  tracks;
    u32  numEntries;
    u32  entries;               // +34
} AnimFile;
RE_LAYOUT(AnimFile, 0x38);

AnimData* Anim_Build(void* data)
{
    const AnimFile* file = data;
    u8* const base = data;
    AnimData* anim = gsys_malloc(sizeof(AnimData) + file->numTracks * sizeof(AnimTrack), 0);
    anim->def = NULL;
    memcpy(anim->name, file->name, sizeof(anim->name));
    memcpy(anim->scale, file->scale, sizeof(anim->scale));
    anim->start = file->start;
    anim->end = file->end;
    anim->numTracks = file->numTracks;
    anim->tracks = (AnimTrack*)(anim + 1);
    anim->numEntries = file->numEntries;
    anim->entries = file->numEntries > 0 ? (AnimEntry*)(base + file->entries) : NULL;
    const AnimTrackFile* from = (const AnimTrackFile*)(base + file->tracks);
    for (u32 i = 0; i < file->numTracks; i++, from++) {
        AnimTrack* e = &anim->tracks[i];
        e->node = from->node;
        memcpy(e->name, from->name, sizeof(e->name));
        e->unk_0c = from->unk_0c;
        e->numPos = from->numPos;
        e->pos = from->numPos > 0 ? (AnimKey*)(base + from->pos) : NULL;
        e->numRot = from->numRot;
        e->rot = from->numRot > 0 ? (AnimKey*)(base + from->rot) : NULL;
    }
    return anim;
}
#else
// Makes the offsets of a loaded block into pointers.
void __fastcall Anim_Relocate(AnimData* block)
{
    *(u32*)&block->tracks += (u32)block;
    block->def = NULL;
    for (u32 i = 0; i < block->numTracks; i++) {
        AnimTrack* e = &block->tracks[i];
        if (e->numPos > 0)
            *(u32*)&e->pos += (u32)block;
        else
            e->pos = NULL;
        if (e->numRot > 0)
            *(u32*)&e->rot += (u32)block;
        else
            e->rot = NULL;
    }
    if (block->numEntries > 0)
        *(u32*)&block->entries += (u32)block;
    else
        block->entries = NULL;
}
RE_HOOK(0x004A3620, Anim_Relocate);
#endif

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

x87_ret __fastcall Anim_GetStart(const ModelInst* inst)
{
    const AnimData* l = AnimData_Of(inst);
    return l ? l->start : 0.0f;
}
RE_HOOK(0x004A4220, Anim_GetStart);

x87_ret __fastcall Anim_GetEnd(const ModelInst* inst)
{
    const AnimData* l = AnimData_Of(inst);
    return l ? l->end : 0.0f;
}
RE_HOOK(0x004A4250, Anim_GetEnd);

// The three values of the entry with this key. The search stops at the first entry below the key.
u8 __fastcall Anim_FindKey(const ModelInst* inst, u32 key, u16* a, u16* b, u16* c)
{
    const AnimData* l = AnimData_Of(inst);
    if (!l)
        return 0;
    for (u32 i = 0; i < l->numEntries; i++) {
        u16 k = l->entries[i].frame;
        if ((u16)key == k) {
            *a = l->entries[i].end;
            *b = l->entries[i].unk_04;
            *c = l->entries[i].mark;
            return 1;
        }
        if ((u16)key > k)
            break;
    }
    return 0;
}
RE_HOOK(0x004A4280, Anim_FindKey);

// Copies the entries with keys from first to last, at most max; returns how many.
u32 __fastcall Anim_CopyKeys(const ModelInst* inst, u32 first, u32 last, AnimEntry* out, u32 max)
{
    const AnimData* l = AnimData_Of(inst);
    if (!l)
        return 0;
    u32 i = 0;
    for (; i < l->numEntries; i++)
        if (l->entries[i].frame >= (u16)first)
            break;
    if (i == l->numEntries)
        return 0;
    u32 n = 0;
    for (; i < l->numEntries; i++) {
        if (l->entries[i].frame > (u16)last || n >= max)
            break;
        out[n++] = l->entries[i];
    }
    return n;
}
RE_HOOK(0x004A4310, Anim_CopyKeys);

// For a key inside a run (from an entry with end = 1 to one with 0xffff): the key the run starts at.
u8 __fastcall Anim_FindRunStart(const ModelInst* inst, u32 key, u16* out)
{
    const AnimData* l = AnimData_Of(inst);
    if (!l)
        return 0;
    u16 start = 0;
    bool inside = false;
    for (u32 i = 0; i < l->numEntries; i++) {
        const AnimEntry* e = &l->entries[i];
        if (e->end == 1) {
            start = e->frame;
            inside = true;
        }
        if (e->frame == (u16)key) {
            if (!inside)
                return 0;
            *out = start;
            return 1;
        }
        if (e->end == 0xffff)
            inside = false;
        if (e->frame > (u16)key)
            break;
    }
    return 0;
}
RE_HOOK(0x004A43B0, Anim_FindRunStart);

// The key of the first run end at or after this key.
u8 __fastcall Anim_FindRunEnd(const ModelInst* inst, u32 key, u16* out)
{
    const AnimData* l = AnimData_Of(inst);
    if (!l)
        return 0;
    for (u32 i = 0; i < l->numEntries; i++) {
        if (l->entries[i].frame >= (u16)key && l->entries[i].end == 0xffff) {
            *out = l->entries[i].frame;
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x004A4450, Anim_FindRunEnd);

void __fastcall Anim_InitState(AnimState* state, AnimSpan* spans)
{
    state->flags = 0;
    state->frame = 0;
    state->spans = spans;
}
RE_HOOK(0x004A44C0, Anim_InitState);

// The length of span n of the state's table.
s32 __fastcall Anim_SpanLength(const AnimState* state, u32 n)
{
    const AnimSpan* e = &state->spans[n];
    return (s32)e->end - (s32)e->start;
}
RE_HOOK(0x004A4960, Anim_SpanLength);
