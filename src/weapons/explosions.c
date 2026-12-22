// Explosions: their looping sound, the queues of effect slots and the functions that create the objects.
#include "re/hook.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"

#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)
#define g_LoopSounds       RE_ARRAY(0x005220B4, LoopSound)
#define g_Debris           RE_GLOBAL(0x0054CCB8, DebrisState*)
#define g_LoopSoundBits    RE_GLOBAL(0x0054CCC0, u8)        // which of the two emitters play
#define g_ExplosionCount   RE_GLOBAL(0x0054CE00, u32)
#define g_LoopEmitters     ((SND_EMITTER*)RE_ADDR(0x0054CC18))  // two of 0x4c bytes, the volume at +0x48
#define g_LoopDir          ((const SND_FVECTOR*)RE_ADDR(0x0051B320))
#define g_LoopDirUpdate    ((const SND_FVECTOR*)RE_ADDR(0x0051B330))

RE_FUNC(0x004556A0, x87_ret, __cdecl, Sfx_GetDistanceUnit, (void));
RE_FUNC(0x0044C840, void*, __fastcall, View_Get, (u32 n));
RE_FUNC(0x004A0910, void, __fastcall, Debris_Draw, (void* context, void* item, u8 link));
RE_FUNC(0x004E4DA0, void, __fastcall, Fx_Flash, (const HalVec3* pos, u32 unused, f32 size, f32 time, f32 scale));

// Puts a slot back into the queue for its range.
void __fastcall Debris_FreeSlot(u32 slot)
{
    DebrisState* d = g_Debris;
    if ((s32)slot >= 16) {
        d->bWrite = (d->bWrite + 1) % 16;
        d->ringB[d->bWrite] = (u8)slot;
    } else {
        d->aWrite = (d->aWrite + 1) % 16;
        d->ringA[d->aWrite] = (u8)slot;
    }
}
RE_HOOK(0x004A0880, Debris_FreeSlot);

// Takes a slot, -1 if there is none.
s32 __fastcall Debris_TakeSlot(u8 upper)
{
    DebrisState* d = g_Debris;
    u8* read = upper ? &d->bRead : &d->aRead;
    u8 write = upper ? d->bWrite : d->aWrite;
    if (*read == write)
        return -1;
    s32 slot = upper ? d->ringB[*read] : d->ringA[*read];
    *read = (*read + 1) % 16;
    return slot;
}
RE_HOOK(0x004A0DA0, Debris_TakeSlot);

// Draws what was queued during the frame and empties the queue.
void __cdecl Debris_DrawPending(void)
{
    u8 context[0x294];
    *(void**)(context + 4) = View_Get(0);
    DebrisState* d = g_Debris;
    for (s32 i = 0; i < d->numPending; i++) {
        Debris_Draw(context, d->pending[i], 0);
        d = g_Debris;
    }
    d->numPending = 0;
}
RE_HOOK(0x004A1560, Debris_DrawPending);

// Starts the looping sound on the emitter. Returns the volume it was given.
s32 __fastcall LoopSound_Start(SND_EMITTER* em, const SND_FVECTOR* pos, u32 sound)
{
    const LoopSound* s = &g_LoopSounds[sound];
    f32 maxDistance = (f32)((long double)Sfx_GetDistanceUnit() * s->maxDistance);
    sndAddEmitter(em, pos, g_LoopDir, maxDistance, s->comp, 1, s->fxId, s->maxVol, s->minVol, NULL);
    return s->maxVol;
}
RE_HOOK(0x004A13F0, LoopSound_Start);

// Starts a sound of the explosions at a position, in the emitter the state gives. Returns its number, 0xff for none.
u8 __fastcall Explosion_StartLoop(const SND_FVECTOR* pos)
{
    if (g_StartLevel == 0x14)
        return 0xff;
    u8 bits = g_LoopSoundBits;
    u8 slot = 0;
    if (bits & 1) {
        slot = bits & 2 ? 0xff : 1;
        if (slot == 0xff)
            return slot;
    }
    if (!(bits & (1 << slot))) {
        u8* em = (u8*)g_LoopEmitters + slot * 0x4c;
        em[0x48] = (u8)LoopSound_Start((SND_EMITTER*)em, pos, 0x3a);
        g_LoopSoundBits |= 1 << slot;
    }
    return slot;
}
RE_HOOK(0x004A1330, Explosion_StartLoop);

void __fastcall Explosion_StopLoop(u8 slot)
{
    if (slot == 0xff || !(g_LoopSoundBits & (1 << slot)))
        return;
    hwDisableIrq();
    SND_EMITTER* em = (SND_EMITTER*)((u8*)g_LoopEmitters + slot * 0x4c);
    if (sndEmitterIsPlaying(em))
        sndRemoveEmitter(em);
    hwEnableIrq();
    g_LoopSoundBits &= ~(1 << slot);
}
RE_HOOK(0x004A1470, Explosion_StopLoop);

void __fastcall Explosion_MoveLoop(u8 slot, const SND_FVECTOR* pos)
{
    if (slot == 0xff || !(g_LoopSoundBits & (1 << slot)))
        return;
    u8* em = (u8*)g_LoopEmitters + slot * 0x4c;
    sndUpdateEmitter((SND_EMITTER*)em, pos, g_LoopDirUpdate, em[0x48], NULL);
}
RE_HOOK(0x004A14F0, Explosion_MoveLoop);

static inline void Spawn(u32 handler, ExplosionParams* p)
{
    Obj_Create((void*)RE_CODE(handler), p, 1, 0xa);
}

void __fastcall Explosion_SpawnSmall(const HalVec3* pos)
{
    ExplosionParams p;
    p.pos = pos;
    p.size = 0.05f;
    p.kind = 0;
    p.unk_14 = 0;
    Spawn(0x0040161D, &p);
}
RE_HOOK(0x004A1BF0, Explosion_SpawnSmall);

static inline void SpawnSized(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b, u8 kind)
{
    View_Get(0);
    if (flash) {
        if (g_LevelHasRooms)
            Fx_Flash(pos, 0, 40.0f, 20.0f, 1.0f);
        else
            Fx_Flash(pos, 0, 10.0f, 20.0f, 0.7f);
    }
    g_ExplosionCount++;
    ExplosionParams p;
    p.pos = pos;
    if (!g_LevelHasRooms)
        size = (f32)((long double)size * 0.33f);
    p.size = size;
    p.size2 = size;
    p.unk_14 = a;
    p.unk_18 = b;
    p.kind = kind;
    Spawn(0x0040161D, &p);
}

void __fastcall Explosion_Spawn(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b)
{
    SpawnSized(pos, flash, size, a, b, 0);
}
RE_HOOK(0x004A1C40, Explosion_Spawn);

void __fastcall Explosion_SpawnKind1(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b)
{
    SpawnSized(pos, flash, size, a, b, 1);
}
RE_HOOK(0x004A1D30, Explosion_SpawnKind1);

void __fastcall Explosion_SpawnDouble(const HalVec3* pos, u32 unk, f32 size)
{
    ExplosionParams p;
    p.pos = pos;
    p.unk_04 = unk;
    p.size = size;
    p.size2 = (f32)((long double)size + size);
    p.kind = 0;
    Spawn(0x004A1E70, &p);
}
RE_HOOK(0x004A1E20, Explosion_SpawnDouble);

void __fastcall Explosion_SpawnPair(const HalVec3* pos, u32 unk, f32 size, f32 size2)
{
    ExplosionParams p;
    p.pos = pos;
    p.unk_04 = unk;
    p.size = size;
    p.size2 = size2;
    p.kind = 1;
    Spawn(0x004A1E70, &p);
}
RE_HOOK(0x004A2250, Explosion_SpawnPair);

void __fastcall Explosion_SpawnOther(const HalVec3* pos, u32 b, u32 a, u32 c)
{
    struct { const HalVec3* pos; u32 a, b, c; } p = { pos, a, b, c };
    Obj_Create((void*)RE_CODE(0x004A22F0), &p, 1, 0xa);
}
RE_HOOK(0x004A22A0, Explosion_SpawnOther);
