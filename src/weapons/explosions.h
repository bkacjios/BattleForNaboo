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

// The part of the state at *0x54CCB8 used here.
typedef struct DebrisState {
    u8 unk_00[0x2480];
    u8 ringA[16];               /* +0x2480 free slots 0 to 15 */
    u8 aRead, aWrite;           /* +0x2490 */
    u8 ringB[16];               /* +0x2492 free slots 16 and up */
    u8 bRead, bWrite;           /* +0x24a2 */
    void* pending[32];          /* +0x24a4 to draw at the end of the frame */
    u8 numPending;              /* +0x2524 */
} DebrisState;

// Creation record of an explosion object.
typedef struct ExplosionParams {
    const HalVec3* pos;         /* +0x00 */
    u32 unk_04;
    f32 size;                   /* +0x08 */
    f32 size2;                  /* +0x0c */
    u8 kind;                    /* +0x10 */
    u8 pad_11[3];
    u32 unk_14;
    u32 unk_18;
} ExplosionParams;              /* 0x1c */

s32 __fastcall LoopSound_Start(SND_EMITTER* em, const SND_FVECTOR* pos, u32 sound);
