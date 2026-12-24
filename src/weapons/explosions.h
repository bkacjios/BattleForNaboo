// Explosions: the looping sounds, the queues of free effect slots and the functions that spawn them.
// ghidra: 99
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "musyx/lib.h"

// One record of the table of looping effect sounds at 0x5220B4, by sound number.
typedef struct LoopSound {
    u16 fxId;
    u8 maxVol, minVol;
    f32 maxDistance;            /* a factor on a distance of the game */
    f32 comp;
} LoopSound;                    /* 0xc */
RE_LAYOUT(LoopSound, 0xc);

// One quad of a bolt as the renderer draws it, a polygon record of a HalMesh.
typedef struct BoltQuad {
    u32 flags;
    u32 mode;
    u32 texture;                /* in the upper half */
    u16 vertex[4];
    u16 unk_14[3];
    u16 uv[4];
    u16 unk_22;
    u8 rgba[4];
} BoltQuad;                     /* 0x28 */
RE_LAYOUT(BoltQuad, 0x28);

// The drawing data of one laser bolt.
typedef struct BoltRecord {
    HalNode node;
    HalNodeData data;           /* +0x10 */
    HalObject object;           /* +0x44 */
    HalMesh mesh;               /* +0x94 of the two quads */
    BoltQuad quad[2];           /* +0xa4 */
    s16 vertex[6][4];           /* +0xf4 front, middle and tail pairs, in 1/256 from the front */
} BoltRecord;                   /* 0x124 */
RE_CHECK_LAYOUT32(sizeof(BoltRecord) == 0x124, "BoltRecord");

// The laser bolts: what they are drawn with, and the free slots.
typedef struct DebrisState {
    BoltRecord bolts[32];
    u8 ringA[16];               /* +0x2480 free slots 0 to 15 */
    u8 aRead, aWrite;           /* +0x2490 */
    u8 ringB[16];               /* +0x2492 free slots 16 and up */
    u8 bRead, bWrite;           /* +0x24a2 */
    void* pending[32];          /* +0x24a4 to draw at the end of the frame */
    u8 numPending;              /* +0x2524 */
} DebrisState;
RE_CHECK_LAYOUT32(sizeof(DebrisState) == 0x2528, "DebrisState");

RE_VAR(0x0054CCB8, DebrisState*, g_Debris);

// Creation record of an explosion object.
typedef struct ExplosionParams {
    const HalVec3* pos;         /* +0x00 */
    const u8* color;            /* +0x04 red, green, blue of a ring; NULL = white */
    f32 size;                   /* +0x08 */
    f32 size2;                  /* +0x0c */
    u8 kind;                    /* +0x10 */
    u8 pad_11[3];
    u32 unk_14;
    u32 unk_18;
} ExplosionParams;              /* 0x1c */
RE_LAYOUT32(ExplosionParams, 0x1c);

void __fastcall Debris_FreeSlot(u32 slot);
s32 __fastcall Debris_TakeSlot(u8 upper);
u8 __fastcall Explosion_StartLoop(const SND_FVECTOR* pos);
void __fastcall Explosion_StopLoop(u8 slot);
void __fastcall Explosion_MoveLoop(u8 slot, const SND_FVECTOR* pos);
void __fastcall Explosion_SpawnSmall(const HalVec3* pos);
void __fastcall Explosion_Spawn(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b);
void __fastcall Explosion_SpawnKind1(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b);
void __fastcall Explosion_SpawnDouble(const HalVec3* pos, const u8* color, f32 size);
u32 __fastcall Explosion_SpawnPair(const HalVec3* pos, const u8* color, f32 size, f32 size2);
void __fastcall Explosion_SpawnOther(const HalVec3* pos, const u8* color, f32 size, f32 wait);
s32 __fastcall LoopSound_Start(SND_EMITTER* em, const SND_FVECTOR* pos, u32 sound);
s32 __fastcall Explosion_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall ExplosionRing_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall Puff_Handler(GameObj* obj, s32 msg, void* data);
void __cdecl Explosions_Init(void);
void __cdecl Explosion_LoadTextures(void);
void __fastcall Explosion_SpawnCluster(const HalVec3* pos, u32 count, f32 spread, f32 range, f32 base);
void __fastcall Explosion_SpawnSeries(const HalVec3* pos, u32 count, f32 spread, f32 range, f32 base, f32 step,
                                      u32 sound);
