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

// ---------------------------------------------------------------- speech player (speech_player.c)

enum { SPEECH_NUM_SLOTS = 1 };

typedef enum SpeechPlayerFlags {
    SPEECH_STATIC_BUFFERS = 1,   /* one stream buffer per slot, allocated by SpeechPlayer_Init */
} SpeechPlayerFlags;

typedef struct SPEECH_SLOT {
    GSM_DEC dec;
    u8  state;            /* 0x41c0 0 free, 1 decoding/prefill, 2 playing, 3 stopping */
    u8  vol;              /* 0x41c1 */
    u8  pan;              /* 0x41c2 */
    u8  span;             /* 0x41c3 */
    u8  prio;             /* 0x41c4 */
    u8  unk_41c5[3];
    u32 rate;             /* 0x41c8 */
    s32 streamId;         /* 0x41cc -1 none */
    s16 *buffer;          /* 0x41d0 */
    u32 bufferSamples;    /* 0x41d4 */
    u32 samplesPlayed;    /* 0x41d8 */
    f32 durationSec;      /* 0x41dc frames*160/rate */
    u8  stopCountdown;    /* 0x41e0 ticks of the timer */
    u8  auxA;             /* 0x41e1 */
    u8  auxB;             /* 0x41e2 */
    u8  unk_41e3;
    u32 id;               /* 0x41e4 */
} SPEECH_SLOT;            /* 0x41e8 */

// ---------------------------------------------------------------- software mixer (sal.c, sal_mix.c)

typedef struct SND_SAMPLE_INFO {
    u32 info;            /* 0x00 rate (24 bit) | base key << 24 */
    void *addr;          /* 0x04 PCM16 data */
    void *extraData;     /* 0x08 the mixer takes it as the start position; 0 */
    u32 length;          /* 0x0c samples */
    u32 loop;            /* 0x10 */
    u32 loopLength;      /* 0x14 0 = one shot */
    u8  compType;        /* 0x18 */
    u8  unk_19[3];
} SND_SAMPLE_INFO;

enum { SAL_ENV_ATTACK, SAL_ENV_DECAY, SAL_ENV_SUSTAIN, SAL_ENV_RELEASE };

/* A voice of the mixer: g_salVoices, 64 of them. */
typedef struct SAL_VOICE {
    u8  active;          /* 0x00 */
    u8  unk_01;
    u8  keyOn;           /* 0x02 */
    u8  snapGains;       /* 0x03 set by salStart: the first tick takes the gains without a ramp */
    s16 *base;           /* 0x04 */
    u32 posInt;          /* 0x08 sample index */
    u32 posFrac;         /* 0x0c 32-bit fraction */
    u32 loopStart;       /* 0x10 */
    u32 end;             /* 0x14 */
    u32 loopLength;      /* 0x18 0 = one shot */
    u32 pitch;           /* 0x1c 16.16 step, at most 0x40000 */
    s16 gain[4];         /* 0x20 Q15: left, right, surround, aux */
    s32 curGain[4];      /* 0x28 gain * envelope level at the end of the last tick */
    u16 attackMs;        /* 0x38 */
    u16 decayMs;         /* 0x3a */
    f32 sustain;         /* 0x3c */
    u16 releaseMs;       /* 0x40 */
    u16 phaseMs;         /* 0x42 length of the current envelope phase */
    f32 level;           /* 0x44 */
    u32 envTime;         /* 0x48 ms in 16.16 within the phase */
    f32 levelTo;         /* 0x4c */
    f32 levelFrom;       /* 0x50 */
    u8  envState;        /* 0x54 */
    u8  unk_55[3];
    u32 lastOut[8];      /* 0x58 per bus the last output: f32[4], or with MMX s16[4][4] */
} SAL_VOICE;             /* 0x78 */

/* The delay effect of the MMX path, set with salSetReverb. */
typedef struct SAL_REVERB {
    u16 delayMs;         /* 0x00 length of the delay line */
    u16 tapMs[8];        /* 0x02 */
    u8  tapGain[8];      /* 0x12 */
    u8  numTaps;         /* 0x1a */
    u8  feedback;        /* 0x1b */
    u8  unk_1c[2];
    u8  filterOn;        /* 0x1e */
    u8  unk_1f;
    s16 filter[4];       /* 0x20 FIR taps of the feedback path, Q15 */
} SAL_REVERB;            /* 0x28 */

/* The parameter block of the mix kernels, built on salMix's stack. */
typedef struct SalMixParams {
    // ghidra: off
    union {
        struct { float gain[4]; float step[4]; } f;             /* float: gain per bus; step per 4 samples */
        struct { s32 gain[4][4]; s32 step[4][4]; } i;           /* MMX: [bus][lane], staggered, 1.31 */
    };
    // ghidra: on
    s16 *sample;         /* 0x80 */
    void *busLeft;       /* 0x84 the bus pointers advance as samples are written */
    void *busRight;      /* 0x88 */
    void *busSurround;   /* 0x8c */
    void *busAux;        /* 0x90 */
    u32 wrapAt;          /* 0x94 loopStart+loopLength, or end+8 when not looping */
    u32 wrapTo;          /* 0x98 loopStart, or end */
    u32 stepInt;         /* 0x9c pitch >> 16 */
    u32 stepFrac;        /* 0xa0 pitch << 16 */
    u32 posInt;          /* 0xa4 */
    u32 posFrac;         /* 0xa8 */
    u32 numSamples;      /* 0xac a multiple of 4 */
    // ghidra: off
    union {              /* 0xb0 what the voice put out last */
        u32 lastOut[8];
        float lastOutF[4];
        s16 lastOutI[4][4];
    };
    // ghidra: on
} SalMixParams;          /* 0xd0 */

// ---------------------------------------------------------------- streams (stream.c)

typedef struct SND_STREAM {
    u8  active;          /* 0x00 */
    u8  unk_01[3];
    u8 (__fastcall *callback)(s16 *buf1, u32 len1, s16 *buf2, u32 len2, u32 user);  /* 0x04 */
    s16 *buffer;         /* 0x08 */
    u32 numSamples;      /* 0x0c */
    u32 lastPos;         /* 0x10 */
    u32 user;            /* 0x14 */
} SND_STREAM;            /* 0x18 */

// ---------------------------------------------------------------- DirectSound output (ds.c)

typedef struct DS_DEVICE_ENTRY {
    u8   guid[16];
    u8   isDefault;           /* 0x10 the entry has no GUID */
    char description[0x103];  /* 0x11 */
} DS_DEVICE_ENTRY;            /* 0x114 */
