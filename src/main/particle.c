// Particles and their emitters. The emitter handler, spawning and the per-frame update are still the original ones.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/particle.h"

#define g_Particles      RE_GLOBAL(0x00559BB4, Particle*)     // [128]
#define g_ParticleFree   RE_GLOBAL(0x00559B80, u16)
#define g_ParticleTex    RE_GLOBAL(0x00559B84, void*)
#define g_ParticlePal    RE_GLOBAL(0x00559B88, u8*)

RE_FUNC(0x0042FB70, s32, __fastcall, msg_SendToList, (u32 list, s32 msg, void* data));
RE_FUNC(0x0042FE60, u32, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));
RE_FUNC(0x00430130, void, __fastcall, Obj_Delete, (u32 id));
RE_FUNC(0x00484A80, void*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));
RE_FUNC(0x00484BF0, void*, __fastcall, Texture_LoadSet, (const char* name, u32 flags));

enum { MSG_EMITTER_GET = 0x1000, PARTICLES = 128 };

// An emitter answers this message with a pointer to its variables.
ParticleEmitter* __fastcall Particle_GetEmitter(u32 emitter)
{
    ParticleEmitter* e = NULL;
    if (emitter != 0xFFFF)
        msg_SendToList(emitter, MSG_EMITTER_GET, &e);
    return e;
}
RE_HOOK(0x004DFC20, Particle_GetEmitter);

void __fastcall Particle_AddForce(u32 emitter, void* force)
{
    ParticleEmitter* e = Particle_GetEmitter(emitter);
    if (e == NULL)
        return;
    for (int i = 0; i < 2; i++) {
        if (e->forces[i] == NULL) {
            e->forces[i] = force;
            e->forces[i + 1] = NULL;
            return;
        }
    }
}
RE_HOOK(0x004DFAA0, Particle_AddForce);

void __fastcall Particle_AttachEmitter(u32 emitter, u32 parent, const HalVec3* offset, f32 unk)
{
    if (emitter == 0xFFFF || parent == 0xFFFF)
        return;
    ParticleEmitter* e = NULL;
    msg_SendToList(emitter, MSG_EMITTER_GET, &e);
    if (e == NULL)
        return;
    e->parent = parent;
    if (offset != NULL)
        e->offset = *offset;
    e->unk_14c = unk;
}
RE_HOOK(0x004DFB20, Particle_AttachEmitter);

void __fastcall Particle_SetEmitterPos(u32 emitter, const HalVec3* pos)
{
    ParticleEmitter* e = Particle_GetEmitter(emitter);
    if (e != NULL)
        e->pos = *pos;
}
RE_HOOK(0x004DFBB0, Particle_SetEmitterPos);

void __fastcall Particle_CreateEmitter(void* params)
{
    Obj_Create((void*)RE_CODE(0x004DFC60), params, 4, 15);
}
RE_HOOK(0x004DFA50, Particle_CreateEmitter);

void __fastcall Particle_DeleteEmitter(u32 emitter)
{
    Obj_Delete(emitter);
}
RE_HOOK(0x004DFA80, Particle_DeleteEmitter);

// The particle records, linked into the free list, and their texture and palette.
void __cdecl Particle_InitPool(void)
{
    g_Particles = gsys_malloc(PARTICLES * sizeof(Particle), 0);
    for (int i = 0; i < PARTICLES; i++) {
        g_Particles[i].prev = i != 0 ? (u16)(i - 1) : 0xFFFF;
        g_Particles[i].next = i < PARTICLES - 1 ? (u16)(i + 1) : 0xFFFF;
    }
    g_ParticleFree = 0;
    g_ParticleTex = Texture_LoadSet("genrc/part", 0);
    g_ParticlePal = Data_LoadResourceEx("genrc/part_pal", 0);
    // The alpha of the first 128 colours is the red of the second 128.
    for (int i = 0; i < 0x200; i += 4)
        g_ParticlePal[i + 3] = g_ParticlePal[i + 0x200];
}
RE_HOOK(0x004DF930, Particle_InitPool);

void __cdecl Particle_FreePool(void)
{
    gsys_free(g_Particles);
    gsys_free(g_ParticleTex);
    gsys_free(g_ParticlePal);
}
RE_HOOK(0x004DFA10, Particle_FreePool);
