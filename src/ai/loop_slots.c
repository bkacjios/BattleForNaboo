// Two looped 3d sounds shared by the level's vehicles, and a dust emitter they use.
#include "ai/loop_slots.h"
#include "main/particle.h"
#include "sound/sound.h"

RE_VAR_DEF(0x00549AF8, 0x9c, AiLoopSlots, g_VehicleLoops);
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LoopSounds        RE_ARRAY(0x005220B4, LoopSound)
RE_VAR(0x00559B84, u16*, g_ParticleTex);
RE_VAR(0x00559B88, u32*, g_ParticlePal);

void __fastcall AiLoopSlots_Reset(AiLoopSlots* s)
{
    s->used = 0;
}
RE_HOOK(0x0045F710, AiLoopSlots_Reset);

// The slot the sound now plays in, or 0xff: both are taken, or level 20.
u8 __thiscall AiLoopSlots_Start(AiLoopSlots* s, const HalVec3* pos, u32 sound)
{
    if (g_StartLevel == 0x14)
        return 0xff;
    u8 slot = 0;
    if (s->used & 1)
        slot = s->used & 2 ? 0xff : 1;
    if (slot != 0xff && !(s->used & (1 << slot))) {
        s->slots[slot].volume = AiLoop_Add(&s->slots[slot].em, pos, sound);
        s->used |= (u8)(1 << slot);
    }
    return slot;
}
RE_HOOK(0x0045F730, AiLoopSlots_Start);

u8 __fastcall AiLoop_Add(SND_EMITTER* em, const HalVec3* pos, u32 sound)
{
    const LoopSound* s = &g_LoopSounds[sound];
    f32 distance = hal_Rounded(Sfx_GetDistanceUnit() * s->maxDistance);
    sndAddEmitter(em, (const SND_FVECTOR*)pos, RE_ARRAY(0x0051ACE0, SND_FVECTOR), distance, s->comp, 1, s->fxId,
                  s->maxVol, s->minVol, NULL);
    return s->maxVol;
}
RE_HOOK(0x0045F7F0, AiLoop_Add);

void __thiscall AiLoopSlots_Stop(AiLoopSlots* s, u8 slot)
{
    if (slot == 0xff || !(s->used & (1 << slot)))
        return;
    hwDisableIrq();
    if (sndEmitterIsPlaying(&s->slots[slot].em))
        sndRemoveEmitter(&s->slots[slot].em);
    hwEnableIrq();
    s->used &= (u8)~(1 << slot);
}
RE_HOOK(0x0045F870, AiLoopSlots_Stop);

void __thiscall AiLoopSlots_Move(AiLoopSlots* s, u8 slot, const HalVec3* pos)
{
    if (slot != 0xff && (s->used & (1 << slot)))
        sndUpdateEmitter(&s->slots[slot].em, (const SND_FVECTOR*)pos, RE_ARRAY(0x0051ACF0, SND_FVECTOR),
                         s->slots[slot].volume, NULL);
}
RE_HOOK(0x0045F900, AiLoopSlots_Move);

// Quirk: the original leaves childHandler, frameRate and two padding fields unset; they are not read here.
ObjId __fastcall Ai_SpawnDust(const HalVec3* pos)
{
    ParticleParams p = {
        .radius = 5.0f,
        .pos = *pos,
        .vel = { 0.0f, -5.0f, 0.0f },
        .dir = { 0.0f, 0.0f, 1.0f },
        .side = { 1.0f, 0.0f, 0.0f },
        .spawnRadius = 0.1f,
        .rate = 2.0f,
        .life = 1.0f,
        .drag = 0.8f,
        .unk_58 = 1.0f,
        .frames = g_ParticleTex + 0x1c / 2,
        .colors = g_ParticlePal,
        .numFrames = 1,
        .numColors = 0x10,
        .sizeStart = 0.0128f,
        .sizeEnd = 0.064f,
        .maxParticles = 4,
        .objFlags = 0x09000000,
        .flags = PF_TRANSLUCENT,
    };
    return Particle_CreateEmitter(&p);
}
RE_HOOK(0x0045F970, Ai_SpawnDust);
