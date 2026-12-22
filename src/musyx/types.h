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

// ---------------------------------------------------------------- loaded groups

typedef struct MUSYX_GROUP_HEADER {
    u32 size;             /* 0x00 bytes to the next group */
    u16 groupId;          /* 0x04 */
    u16 type;             /* 0x06 0 song group, 1 effect group */
    u32 macroIdsOff;      /* 0x08 u16 id lists, 0xFFFF ends them */
    u32 sampleIdsOff;     /* 0x0c */
    u32 tableIdsOff;      /* 0x10 */
    u32 keymapIdsOff;     /* 0x14 */
    u32 layerIdsOff;      /* 0x18 */
    u32 pageOrFxOff;      /* 0x1c normal page of a song group, table of an effect group */
    u32 drumPageOff;      /* 0x20 */
    u32 midiSetupOff;     /* 0x24 */
} MUSYX_GROUP_HEADER;

typedef struct GROUP_STACK_ENTRY {
    MUSYX_GROUP_HEADER *group;
    u8  *base;            /* the page and setup offsets count from here */
} GROUP_STACK_ENTRY;

// A page lists the instruments of a song group and ends at program 0xFF.
typedef struct MUSYX_PAGE_ENTRY {
    u16 objectId;         /* 0x00 macro, 0x4xxx keymap or 0x8xxx layer */
    u8  priority;         /* 0x02 */
    u8  maxVoices;        /* 0x03 */
    u8  program;          /* 0x04 MIDI program (drum page: key) */
    u8  unk_05;
} MUSYX_PAGE_ENTRY;       /* 6 */

typedef struct MUSYX_MIDISETUP_CHANNEL {
    u8  program;
    u8  volume;           /* controller 7 */
    u8  panning;          /* controller 10 */
    u8  reverb;           /* controller 91 */
    u8  chorus;           /* controller 93 */
} MUSYX_MIDISETUP_CHANNEL;

typedef struct MUSYX_MIDISETUP {
    u16 songId;           /* 0xFFFF ends the list */
    u16 unk_02;
    MUSYX_MIDISETUP_CHANNEL channel[16];
} MUSYX_MIDISETUP;        /* 0x54 */

// ---------------------------------------------------------------- song data (all offsets from the song start)

typedef struct SNG_HEADER {
    u32 trackTableOff;    /* 0x00 u32[64] track offsets, 0 = unused */
    u32 patternTableOff;  /* 0x04 u32[] pattern offsets */
    u32 channelMapOff;    /* 0x08 u8[64] track -> MIDI channel */
    u32 tempoTableOff;    /* 0x0c SNG_TEMPO_ENTRY list, 0 = none */
    u32 initialTempo;     /* 0x10 beats per minute */
    u32 loopStartTick;    /* 0x14 track and tempo clock after a loop entry */
} SNG_HEADER;

typedef struct SNG_TEMPO_ENTRY {
    u32 tick;             /* 0xFFFFFFFF = end */
    u32 bpm;
} SNG_TEMPO_ENTRY;

typedef struct SNG_TRACK_ENTRY {
    u32 tick;             /* 0x00 track clock start time */
    u8  program;          /* 0x04 0xFF = no change */
    u8  volume;           /* 0x05 0xFF = no change, else controller 7 */
    u16 unk_06;
    u16 pattern;          /* 0x08 0xFFFF end, 0xFFFE loop */
    s8  transpose;        /* 0x0a loop entry: u16 here is the entry index to jump to */
    s8  velocityAdd;      /* 0x0b */
} SNG_TRACK_ENTRY;        /* 0x0c */

typedef struct SNG_PATTERN_HEADER {
    u32 unk_00;
    u32 pitchWheelOff;    /* 0 = none, else a delta stream */
    u32 modWheelOff;      /* 0 = none */
} SNG_PATTERN_HEADER;     /* the events follow */

// Events are 4 bytes; notes have the duration too and are 6. key and velocity both 0xFF end the
// pattern, both 0 only pass time.
typedef struct SNG_EVENT {
    u16 delta;            /* ticks after the previous event */
    u8  key;              /* bit 7: program change or controller */
    u8  velocity;
    u16 duration;         /* note length in ticks */
} SNG_EVENT;

// ---------------------------------------------------------------- sequencer (seq.c)

typedef struct SND_PLAYPARA {
    u32 flags;            /* 0x00 1 mute, 2 speed, 4 volume, 8 track groups, 0x10 start paused */
    u32 trackMute[2];     /* 0x04 track enable bits */
    u16 speed;            /* 0x0c 8.8 */
    u16 volTime;          /* 0x0e ms */
    u8  volume;           /* 0x10 */
    u8  unk_11;
    u8  numTrackGroups;   /* 0x12 */
    u8  unk_13;
    u8  *trackGroups;     /* 0x14 pairs of track and group */
    u8  numVolGroups;     /* 0x18 */
    u8  unk_19[3];
    u8  *volGroups;       /* 0x1c */
} SND_PLAYPARA;           /* 0x20 */

typedef struct SND_CROSSFADE {
    u32 seqId1;           /* 0x00 */
    u16 time1;            /* 0x04 */
    u16 unk_06;
    u32 seqId2;           /* 0x08 the paused sequence to continue (flag 2) */
    u16 time2;            /* 0x0c */
    u16 unk_0e;
    void *songData2;      /* 0x10 */
    u16 groupId2;         /* 0x14 */
    u16 songId2;          /* 0x16 */
    u8  volume2;          /* 0x18 */
    u8  studio2;          /* 0x19 */
    u8  unk_1a[2];
    u32 trackMute2[2];    /* 0x1c */
    u16 speed2;           /* 0x24 */
    u8  flags;            /* 0x26 1 pause the first, 2 continue the second, 4 wait for controller 104,
                             8 start paused, 0x10 mute, 0x20 speed, 0x40 mute the first,
                             0x80 mute the second after starting it */
    u8  unk_27;
} SND_CROSSFADE;          /* 0x28 */

typedef struct SEQ_NOTE {
    struct SEQ_NOTE *next;
    struct SEQ_NOTE *prev;
    u32 vid;
    u32 endTick;
    u32 frac;
    u32 tick;
} SEQ_NOTE;               /* 0x18 */

typedef struct SEQ_TRACK_STATE {
    SNG_TRACK_ENTRY *base;
    SNG_TRACK_ENTRY *cur; /* NULL = track finished */
    u32 frac;
    u32 tick;
} SEQ_TRACK_STATE;

typedef struct SEQ_PATTERN_STATE {
    u32 frac;             /* 0x00 */
    u32 tick;             /* 0x04 */
    u32 eventTick;        /* 0x08 time of the last event played */
    u8  *event;           /* 0x0c next SNG_EVENT, NULL = idle */
    u8  *pitchStream;     /* 0x10 */
    u8  *modStream;       /* 0x14 */
    u16 pitchValue;       /* 0x18 starts at 0x2000 */
    u16 modValue;         /* 0x1a */
    u32 pitchTick;        /* 0x1c */
    u32 modTick;          /* 0x20 */
    u8  channel;          /* 0x24 */
    s8  velocityAdd;      /* 0x25 */
    s8  transpose;        /* 0x26 */
    u8  track;            /* 0x27 */
} SEQ_PATTERN_STATE;      /* 0x28 */

typedef struct SEQ_INSTANCE {
    u32 seqId;                   /* 0x000 */
    MUSYX_PAGE_ENTRY *normPage;  /* 0x004 */
    u8  normMap[128];            /* 0x008 program -> page entry, 0xFF = none */
    MUSYX_PAGE_ENTRY *drumPage;  /* 0x088 */
    u8  drumMap[128];            /* 0x08c */
    SNG_HEADER *song;            /* 0x10c */
    u32 trackEnable[2];          /* 0x110 */
    u32 tickStepFrac;            /* 0x118 ticks per mixed block, 16.16 */
    u32 tickStepInt;             /* 0x11c */
    u32 tickLookahead;           /* 0x120 */
    u32 bpm;                     /* 0x124 */
    SEQ_TRACK_STATE track[64];   /* 0x128 */
    u8  trackVolGroup[64];       /* 0x528 */
    SEQ_PATTERN_STATE pattern[64]; /* 0x568 */
    SNG_TEMPO_ENTRY *tempoTable; /* 0xf68 */
    SNG_TEMPO_ENTRY *tempoCur;   /* 0xf6c */
    u32 tempoFrac;               /* 0xf70 */
    u32 tempoTick;               /* 0xf74 */
    SEQ_NOTE *activeNotes;       /* 0xf78 */
    SEQ_NOTE *releasedNotes;     /* 0xf7c */
    u32 chanProgram[16];         /* 0xf80 object id << 16 | priority << 8 | max voices, -1 none */
    u8  playing;                 /* 0xfc0 */
    u8  isFree;                  /* 0xfc1 */
    u16 speed;                   /* 0xfc2 8.8 */
    u8  defVolGroup;             /* 0xfc4 0x17 + slot */
    u8  noLoop;                  /* 0xfc5 */
    u16 loopCount;               /* 0xfc6 */
    SND_CROSSFADE pendingFade;   /* 0xfc8 */
    u32 *pendingFadeResult;      /* 0xff0 */
    u8  pendingFadeActive;       /* 0xff4 */
    u8  studio;                  /* 0xff5 */
    u8  unk_ff6[2];
} SEQ_INSTANCE;                  /* 0xff8 */

// ---------------------------------------------------------------- synth voices (only the fields
// that are understood so far; the synth layer is not ported)

typedef struct SYNTH_VOICE {
    u8  unk_00[0x18];
    u32 flags;            /* 0x18 2 start pending, 8 key-off received */
    u32 childVid;         /* 0x1c next voice of the chain, -1 none */
    u8  unk_20[4];
    u32 vid;              /* 0x24 internal voice id, low byte = voice index; -1 none */
    u8  unk_28[8];
    u8  midiSet;          /* 0x30 controller set in use */
    u8  unk_31[0xb6];
    u8  orgMidiSet;       /* 0xe7 controller set of a voice that has not started yet */
    u8  unk_e8[0xc8];
} SYNTH_VOICE;            /* 0x1b0 */

// ---------------------------------------------------------------- effect table (data.c, fx.c)

typedef struct FX_TAB {
    u16 id;               /* 0x00 */
    u16 macro;            /* 0x02 */
    u8  maxVoices;        /* 0x04 */
    u8  priority;         /* 0x05 */
    u8  volume;           /* 0x06 */
    u8  panning;          /* 0x07 */
    u8  key;              /* 0x08 */
    u8  vGroup;           /* 0x09 */
} FX_TAB;
