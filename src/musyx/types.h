// MusyX 2.2 ("DirectSound, V2.2 (Jan 19 2001)") structures, as Factor 5 built it into Battle for Naboo.
// ghidra: 50
#pragma once
#include "gsys/base.h"

// ---------------------------------------------------------------- GSM speech decoder (gsm.c)

typedef struct GSM_DEC {
    s16 dp0[160];        /* 0x0000 LTP history (120) + current drp (40) */
    s32 v[9];            /* 0x0140 short-term synthesis state */
    s16 msr;             /* 0x0164 de-emphasis state */
    s16 nrp;             /* 0x0166 last valid Nc, init 40 */
    s16 LARpp[2][8];     /* 0x0168 */
    s16 j;               /* 0x0188 LARpp toggle */
    u16 voicedRun;       /* 0x018a frames left in the current voiced run */
    u16 silentRun;       /* 0x018c frames left in the current silent run */
    u8  unk_18e[2];
    u8 *src;             /* 0x0190 MORT stream (header included) */
    s16 *outRing;        /* 0x0194 */
    u32 outRingLen;      /* 0x0198 samples, a multiple of 160 */
    u32 inRing[1024];    /* 0x019c 4 KB input ring (the bit reader masks the word index with 0x3ff) */
    u8  unk_119c[0x3000];
    u16 framesLeft;      /* 0x419c from the header */
    u16 headerRate;      /* 0x419e */
    u32 srcDwordsLeft;   /* 0x41a0 */
    s32 drainLeft;       /* 0x41a4 samples to play after the last frame */
    u32 bitPos;          /* 0x41a8 starts at 96, after the header */
    u32 bytesConsumed;   /* 0x41ac */
    u32 bytesLoaded;     /* 0x41b0 */
    u32 readPos;         /* 0x41b4 samples consumed by the stream */
    u32 writePos;        /* 0x41b8 samples decoded */
    u8  unk_41bc;        /* 0x41bc */
    s8  state;           /* 0x41bd 0 idle, 1 prefill, 2 ready, 3 playing, 4 finished */
    s8  framesPerPump;   /* 0x41be 2 */
    u8  chunkLoaded;     /* 0x41bf */
} GSM_DEC;               /* 0x41c0 */
