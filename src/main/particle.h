// Particles and their emitters.
// ghidra: 85
#pragma once
#include "hal/hal.h"
#include "main/gameloop.h"
#include "main/model.h"
#include "main/object.h"

// What the draw message of the effect objects gets: a DrawView. The visible effects link themselves into its lists.
typedef struct FxView {
    HalView* view;
    const HalVec3* eye;     // +04
    void* lists[3];
    void* instances;        // +14 links through FxInst.next
    u8 unk_18[__builtin_offsetof(DrawView, farObject.prims) - __builtin_offsetof(DrawView, lists[4])];
    HalSprite* sprites;     // +c8
} FxView;
RE_CHECK_LAYOUT32(__builtin_offsetof(FxView, sprites) == __builtin_offsetof(DrawView, farObject.prims), "FxView");

// The update message of the effect objects: the time step, and for some of them the eye position after it.
typedef struct FxUpdate {
    f32 seconds;
    const HalVec3* eye;
} FxUpdate;

// The drawable part of an effect: a scene object with its matrix. A ModelInst with one node, and its object.
typedef struct FxInst {
    ModelDef* def;
    f32* lodDist;
    u16 flags;              // +08 INSTF_
    u8 unk_0a[4];
    u16 unk_0e;
    void* next;             // +10 link in FxView.instances
    void* unk_14;
    void* unk_18;
    HalObject** unk_1c;     // +1c &object
    HalObject* object;      // +20
    HalMatrix matrix;       // +24
    HalObject obj;          // +54
} FxInst;                   // 0xa4
RE_LAYOUT32(FxInst, 0xa4);
RE_CHECK_LAYOUT(sizeof(FxInst) == sizeof(ModelSimpleInst)
                    && offsetof(FxInst, next) == offsetof(ModelSimpleInst, inst.nodes)
                    && offsetof(FxInst, matrix) == offsetof(ModelSimpleInst, inst.nodes[0].draw.local)
                    && offsetof(FxInst, obj) == offsetof(ModelSimpleInst, object),
                "FxInst is a ModelSimpleInst");

enum {
    PF_TRANSLUCENT  = 0x01,
    PF_FOLLOW       = 0x02, // the direction follows the object the emitter is attached to
    PF_RANDOM_FLIP  = 0x08,
    PF_CLAMP_ANIM   = 0x10, // stay on the last frame
    PF_FIXED_RATE   = 0x20, // frameRate instead of one loop per life
    PF_CHILD_OBJECT = 0x40, // the particles are game objects of childHandler
    PF_CHILD_MODE2  = 0x80,
};

typedef struct ParticleParams {
    f32 radius;             // for culling
    HalVec3 pos;            // +04
    HalVec3 vel;            // +10
    f32 speedVar;           // +1c
    HalVec3 dir;            // +20
    HalVec3 side;           // +2c
    f32 spawnRadius;        // +38 particles start on a disc around pos
    s16 spreadDir;          // +3c degrees, about dir
    s16 spreadSide;         // +3e
    f32 rate;               // +40 particles per second
    f32 rateVar;            // +44
    f32 rateDecay;          // +48
    f32 life;               // +4c seconds
    f32 lifeVar;            // +50
    f32 drag;               // +54
    f32 unk_58;
    f32 unk_5c;
    void* childHandler;     // +60
    u16* frames;            // +64 materials
    u32* colors;            // +68
    u8 numFrames;           // +6c
    u8 numColors;
    u16 frameRate;          // +6e
    f32 sizeStart;          // +70
    f32 sizeEnd;            // +74
    u16 maxParticles;       // +78 0: no limit
    u16 unk_7a;
    u32 objFlags;           // +7c flags of the emitter's scene object
    u16 flags;              // +80 PF_
    u16 unk_82;
} ParticleParams;           // 0x84
RE_LAYOUT32(ParticleParams, 0x84);

typedef struct ParticleForce {
    HalVec3 pos;
    HalVec3 accel;          // +0c
    f32 radius2;            // +18
    f32 strength;           // +1c
    u8 isPoint;             // +20 else accel acts on every particle
} ParticleForce;

typedef struct Particle {
    u16 prev;
    u16 next;
    HalVec3 pos;            // +04
    HalVec3 vel;            // +10
    f32 life;               // +1c
    u16 flags;              // +20 PF_
    u16 unk_22;
    union {
        struct {            // PF_CHILD_OBJECT
            ObjId child;    // +24
            f32 childLife;  // +28
        };
        struct {
            u16 frameCount; // +24 8.8, as the next two
            u16 framePos;
            u16 frameSpeed;
            u16 colorCount;
        };
    };
    u16 colorPos;           // +2c 8.8
    u16 colorSpeed;
    f32 sizeSpeed;          // +30 in 1/256 per second
    HalSprite sprite;       // +34
    u16* frames;            // +60
    u32* colors;            // +64
} Particle;                 // 0x68
RE_CHECK_LAYOUT32(sizeof(Particle) == 0x68, "Particle");

typedef struct ParticleEmitter {
    ParticleParams p;
    void* next;             // +84 link in FxView.instances; from here on an FxLink
    void* unk_88;
    void* unk_8c;
    HalObject** unk_90;
    HalObject* object;      // +94
    HalMatrix matrix;       // +98
    HalObject obj;          // +c8
    f32 spawnAccum;         // +118 particles due
    f32 time;               // +11c since the last draw
    u16 particles;          // +120 first of the list, 0xffff: none
    u16 unk_122;
    const ParticleForce* forces[3]; // +124 two used; adding one clears the next word
    ObjId parent;           // +130 object the emitter follows
    HalVec3 offset;         // +134
    HalVec3 parentVel;      // +140 given to new particles
    f32 velInherit;         // +14c
    u8 dead;                // +150 no more particles
    u8 unk_151[3];
} ParticleEmitter;          // 0x154
RE_LAYOUT32(ParticleEmitter, 0x154);

void __fastcall Particle_AddForce(u32 emitter, const ParticleForce* force);
void __fastcall Particle_AttachEmitter(u32 emitter, u32 parent, const HalVec3* offset, f32 velInherit);
void __fastcall Particle_SetEmitterPos(u32 emitter, const HalVec3* pos);
ParticleEmitter* __fastcall Particle_GetEmitter(u32 emitter);
ObjId __fastcall Particle_CreateEmitter(ParticleParams* params);
void __fastcall Particle_DeleteEmitter(u32 emitter);
void __cdecl Particle_InitPool(void);
void __cdecl Particle_FreePool(void);
s32 __fastcall Particle_EmitterHandler(GameObj* obj, s32 msg, void* data);
u16 __fastcall Particle_Spawn(ParticleEmitter* e, const HalVec3* vel, u16* list, const HalVec3* offset);
void __fastcall Particle_UpdateList(ParticleEmitter* e, const HalVec3* move, f32 seconds, HalSprite** sprites,
                                    FxView* view);
void __fastcall Particle_InitParams(ParticleParams* p, const ObjFrame* frame, u32 unused);
void __fastcall Particle_CreateTestEmitter(ObjId obj);
