// The glow and particles of the engines of the craft that flies out of the hangar.
// ghidra: 110
#pragma once
#include "main/model.h"
#include "main/object.h"

enum { ENGINES = 4, ENGINE_EMITTERS = 4, ENGINE_PARTICLES = 32 };

typedef struct EngineParticle {
    s16 x, y, z;
    u8 kind, unk_07;
} EngineParticle;

typedef struct ParticleLife {
    u16 age, life;
    u8 unk_04[4];
} ParticleLife;

typedef struct Emitter {
    u32 unk_00;                     // 0xffffffff
    u8 unk_04[4];
    struct Emitter* P32 next;           // +08
    ParticleLife* P32 lives;            // +0c
    s16 (* P32 velocities)[4];           // +10
    u32 unk_14;
    EngineParticle particles[ENGINE_PARTICLES];   // +18
} Emitter;                          // 0x118
_Static_assert(sizeof(Emitter) == 0x118, "Emitter");

typedef struct EnginePrim {
    u32 flags;                      // 0x223
    u16 material;                   // +04
    u16 unk_06;
    f32 width, height;              // +08
    u8 color[4];                    // +10
    u32 uv;                         // +14
    u16 (* P32 indices)[2];              // +18
    u16 unk_1c, unk_1e;             // +1c
    f32 size, sizeY;                // +20
    Emitter* P32 emitters;              // +28
    f32 frameTime;                  // +2c
    u16 unk_30, unk_32, unk_34;
    u8 unk_36[0x12];
    u16 unk_48, unk_4a, unk_4c, unk_4e, unk_50, unk_52, unk_54;
    u8 unk_56[2];
} EnginePrim;                       // 0x58

typedef struct Engine {
    struct Engine* P32 next;            // +00 in ModelView
    u8 unk_04[8];
    HalObject* P32* P32 objectPtr;          // +0c
    HalObject* P32 object;              // +10
    HalMatrix matrix;               // +14
    HalObject obj;                  // +44
    EnginePrim prim;                // +94
    u8 unk_ec[8];
    Emitter emitters[ENGINE_EMITTERS];     // +f4
    ParticleLife lives[ENGINE_EMITTERS][ENGINE_PARTICLES];   // +554
    u16 indices[4][2];              // +954
    s16 velocities[ENGINE_PARTICLES][4];   // +964
} Engine;                           // 0xa64
_Static_assert(sizeof(Engine) == 0xa64, "Engine");
_Static_assert(__builtin_offsetof(Engine, obj) == 0x44, "Engine");
_Static_assert(__builtin_offsetof(Engine, prim) == 0x94, "Engine");
_Static_assert(__builtin_offsetof(Engine, emitters) == 0xf4, "Engine");
_Static_assert(__builtin_offsetof(Engine, lives) == 0x554, "Engine");
_Static_assert(__builtin_offsetof(Engine, velocities) == 0x964, "Engine");

typedef struct HangarEngines {
    ModelInst* P32 inst;
    ObjFrame frame;                 // +04 scratch: where an engine is
    HalVec3 velocity;               // the frame is copied as a body, 0x30 bytes
    u32 craft;                      // +34
    Engine engines[ENGINES];        // +38
    ModelInstNode* P32 nodes[ENGINES];  // +29c8
    s16 centres[ENGINES][4];        // +29d8
    u8 count;                       // +29f8
    u8 closing;                     // +29f9 frames until freed
    u8 unk_29fa[2];
} HangarEngines;
_Static_assert(sizeof(HangarEngines) == 0x29fc, "HangarEngines");

void __fastcall HangarEngines_Create(ModelInst* inst, const ObjFrame* frame, u32 craft);
void __cdecl HangarEngines_InitParticles(void);
void __fastcall HangarEngines_Draw(ModelView* views);
void __fastcall HangarEngines_Nop(const HalVec3* pos, u32 unused, f32 dt);
