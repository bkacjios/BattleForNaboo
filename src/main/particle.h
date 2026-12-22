// Particles and their emitters.
// ghidra: 85
#pragma once
#include "hal/hal.h"

typedef struct Particle {
    u16 prev;
    u16 next;
    u8 unk_04[0x64];
} Particle;                 // 0x68

typedef struct ParticleEmitter {
    u32 unk_00;
    HalVec3 pos;            // +04
    u8 unk_10[0x114];
    void* forces[3];        // +124 two used; adding one clears the next word
    u32 parent;             // +130 object the emitter follows
    HalVec3 offset;         // +134
    u8 unk_140[0xc];
    f32 unk_14c;
} ParticleEmitter;

void __fastcall Particle_AddForce(u32 emitter, void* force);
void __fastcall Particle_AttachEmitter(u32 emitter, u32 parent, const HalVec3* offset, f32 unk);
void __fastcall Particle_SetEmitterPos(u32 emitter, const HalVec3* pos);
ParticleEmitter* __fastcall Particle_GetEmitter(u32 emitter);
void __fastcall Particle_CreateEmitter(void* params);
void __fastcall Particle_DeleteEmitter(u32 emitter);
void __cdecl Particle_InitPool(void);
void __cdecl Particle_FreePool(void);
