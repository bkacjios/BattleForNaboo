// The glow and particles of the engines of the craft that flies out of the hangar.
// ghidra: 110
#pragma once
#include "main/model.h"
#include "main/object.h"

enum { ENGINES = 4, ENGINE_EMITTERS = 4, ENGINE_PARTICLES = 32 };

// The scene node of an engine, its particles and what they need.
typedef struct Engine {
    HalNode node;                   // +00 in ModelView
    HalNodeData draw;               // +10
    HalObject obj;                  // +44
    HalHeightmap prim;              // +94
    HalHeightCell emitters[ENGINE_EMITTERS];                // +f4
    HalPointState lives[ENGINE_EMITTERS][ENGINE_PARTICLES]; // +554
    u16 sizes[4][2];                // +954
    s16 velocities[ENGINE_PARTICLES][4];   // +964
} Engine;                           // 0xa64
RE_LAYOUT32(Engine, 0xa64);
RE_CHECK_LAYOUT32(__builtin_offsetof(Engine, emitters) == 0xf4, "Engine");

typedef struct HangarEngines {
    ModelInst* inst;
    ObjFrame frame;                 // +04 scratch: where an engine is
    HalVec3 velocity;               // the frame is copied as a body, 0x30 bytes
    u32 craft;                      // +34
    Engine engines[ENGINES];        // +38
    ModelInstNode* nodes[ENGINES];  // +29c8
    s16 centres[ENGINES][4];        // +29d8
    u8 count;                       // +29f8
    u8 closing;                     // +29f9 frames until freed
    u8 unk_29fa[2];
} HangarEngines;
RE_CHECK_LAYOUT32(sizeof(HangarEngines) == 0x29fc, "HangarEngines");

void __fastcall HangarEngines_Create(ModelInst* inst, const ObjFrame* frame, u32 craft);
void __cdecl HangarEngines_InitParticles(void);
void __fastcall HangarEngines_Draw(ModelView* views);
void __fastcall HangarEngines_Nop(const HalVec3* pos, u32 unused, f32 dt);
