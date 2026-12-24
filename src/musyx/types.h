// MusyX 2.2 ("DirectSound, V2.2 (Jan 19 2001)") structures, as Factor 5 built it into Battle for Naboo.
// ghidra: 50
#pragma once
#include "gsys/base.h"

// ---------------------------------------------------------------- GSM speech decoder (gsm.c)

enum { GSM_IDLE, GSM_PREFILL, GSM_READY, GSM_PLAYING, GSM_FINISHED };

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
    u8 * src;             /* 0x0190 MORT stream (header included) */
    s16 * outRing;        /* 0x0194 */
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
    s8  state;           /* 0x41bd GSM_* */
    s8  framesPerPump;   /* 0x41be 2 */
    u8  chunkLoaded;     /* 0x41bf */
} GSM_DEC;               /* 0x41c0 */

// ---------------------------------------------------------------- speech player (speech_player.c)

enum { SPEECH_NUM_SLOTS = 1 };

typedef enum SpeechPlayerFlags {
    SPEECH_STATIC_BUFFERS = 1,   /* one stream buffer per slot, allocated by SpeechPlayer_Init */
} SpeechPlayerFlags;

enum { SPEECH_FREE, SPEECH_PREFILL, SPEECH_PLAYING, SPEECH_STOPPING };

typedef struct SPEECH_SLOT {
    GSM_DEC dec;
    u8  state;            /* 0x41c0 SPEECH_* */
    u8  vol;              /* 0x41c1 */
    u8  pan;              /* 0x41c2 */
    u8  span;             /* 0x41c3 */
    u8  prio;             /* 0x41c4 */
    u8  unk_41c5[3];
    u32 rate;             /* 0x41c8 */
    s32 streamId;         /* 0x41cc -1 none */
    s16 * buffer;          /* 0x41d0 */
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
    void * addr;          /* 0x04 PCM16 data */
    u32 extraData;       /* 0x08 the sample to start at */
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
    s16 * base;           /* 0x04 */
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
    s16 * sample;         /* 0x80 */
    void * busLeft;       /* 0x84 the bus pointers advance as samples are written */
    void * busRight;      /* 0x88 */
    void * busSurround;   /* 0x8c */
    void * busAux;        /* 0x90 */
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
    u8 (__fastcall * callback)(s16 *buf1, u32 len1, s16 *buf2, u32 len2, u32 user);  /* 0x04 */
    s16 * buffer;         /* 0x08 */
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
    MUSYX_GROUP_HEADER * group;
    u8  * base;            /* the page and setup offsets count from here */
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

/* SND_PLAYPARA.flags: which of the fields count. */
enum {
    SND_PLAYPARA_TRACKMUTE = 0x01,
    SND_PLAYPARA_SPEED     = 0x02,
    SND_PLAYPARA_VOLUME    = 0x04,
    SND_PLAYPARA_GROUPS    = 0x08,  /* trackGroups */
    SND_PLAYPARA_PAUSE     = 0x10   /* starts paused */
};

typedef struct SND_PLAYPARA {
    u32 flags;            /* 0x00 SND_PLAYPARA_* */
    u32 trackMute[2];     /* 0x04 track enable bits */
    u16 speed;            /* 0x0c 8.8 */
    u16 volTime;          /* 0x0e ms */
    u8  volume;           /* 0x10 */
    u8  unk_11;
    u8  numTrackGroups;   /* 0x12 */
    u8  unk_13;
    u8  * trackGroups;     /* 0x14 pairs of track and group */
    u8  numVolGroups;     /* 0x18 */
    u8  unk_19[3];
    u8  * volGroups;       /* 0x1c */
} SND_PLAYPARA;           /* 0x20 */

/* SND_CROSSFADE.flags */
enum {
    SND_CROSSFADE_PAUSE1    = 0x01, /* pauses the first at the end, else stops it */
    SND_CROSSFADE_CONTINUE2 = 0x02, /* the second is one that was paused */
    SND_CROSSFADE_WAIT      = 0x04, /* for controller 104 of the first */
    SND_CROSSFADE_PAUSE2    = 0x08, /* starts the second paused */
    SND_CROSSFADE_TRACKMUTE = 0x10, /* trackMute2 counts */
    SND_CROSSFADE_SPEED     = 0x20, /* speed2 counts */
    SND_CROSSFADE_MUTE1     = 0x40, /* mutes the first at the end */
    SND_CROSSFADE_MUTE2     = 0x80  /* mutes the second after its start */
};

typedef struct SND_CROSSFADE {
    u32 seqId1;           /* 0x00 */
    u16 time1;            /* 0x04 */
    u16 unk_06;
    u32 seqId2;           /* 0x08 the paused sequence to continue (flag 2) */
    u16 time2;            /* 0x0c */
    u16 unk_0e;
    void * songData2;      /* 0x10 */
    u16 groupId2;         /* 0x14 */
    u16 songId2;          /* 0x16 */
    u8  volume2;          /* 0x18 */
    u8  studio2;          /* 0x19 */
    u8  unk_1a[2];
    u32 trackMute2[2];    /* 0x1c */
    u16 speed2;           /* 0x24 */
    u8  flags;            /* 0x26 SND_CROSSFADE_* */
    u8  unk_27;
} SND_CROSSFADE;          /* 0x28 */

typedef struct SEQ_NOTE {
    struct SEQ_NOTE * next;
    struct SEQ_NOTE * prev;
    u32 vid;
    u32 endTick;
    u32 frac;
    u32 tick;
} SEQ_NOTE;               /* 0x18 */

typedef struct SEQ_TRACK_STATE {
    SNG_TRACK_ENTRY * base;
    SNG_TRACK_ENTRY * cur; /* NULL = track finished */
    u32 frac;
    u32 tick;
} SEQ_TRACK_STATE;

typedef struct SEQ_PATTERN_STATE {
    u32 frac;             /* 0x00 */
    u32 tick;             /* 0x04 */
    u32 eventTick;        /* 0x08 time of the last event played */
    u8  * event;           /* 0x0c next SNG_EVENT, NULL = idle */
    u8  * pitchStream;     /* 0x10 */
    u8  * modStream;       /* 0x14 */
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
    MUSYX_PAGE_ENTRY * normPage;  /* 0x004 */
    u8  normMap[128];            /* 0x008 program -> page entry, 0xFF = none */
    MUSYX_PAGE_ENTRY * drumPage;  /* 0x088 */
    u8  drumMap[128];            /* 0x08c */
    SNG_HEADER * song;            /* 0x10c */
    u32 trackEnable[2];          /* 0x110 */
    u32 tickStepFrac;            /* 0x118 ticks per mixed block, 16.16 */
    u32 tickStepInt;             /* 0x11c */
    u32 tickLookahead;           /* 0x120 */
    u32 bpm;                     /* 0x124 */
    SEQ_TRACK_STATE track[64];   /* 0x128 */
    u8  trackVolGroup[64];       /* 0x528 */
    SEQ_PATTERN_STATE pattern[64]; /* 0x568 */
    SNG_TEMPO_ENTRY * tempoTable; /* 0xf68 */
    SNG_TEMPO_ENTRY * tempoCur;   /* 0xf6c */
    u32 tempoFrac;               /* 0xf70 */
    u32 tempoTick;               /* 0xf74 */
    SEQ_NOTE * activeNotes;       /* 0xf78 */
    SEQ_NOTE * releasedNotes;     /* 0xf7c */
    u32 chanProgram[16];         /* 0xf80 object id << 16 | priority << 8 | max voices, -1 none */
    u8  playing;                 /* 0xfc0 */
    u8  isFree;                  /* 0xfc1 */
    u16 speed;                   /* 0xfc2 8.8 */
    u8  defVolGroup;             /* 0xfc4 0x17 + slot */
    u8  noLoop;                  /* 0xfc5 */
    u16 loopCount;               /* 0xfc6 */
    SND_CROSSFADE pendingFade;   /* 0xfc8 */
    u32 * pendingFadeResult;      /* 0xff0 */
    u8  pendingFadeActive;       /* 0xff4 */
    u8  studio;                  /* 0xff5 */
    u8  unk_ff6[2];
} SEQ_INSTANCE;                  /* 0xff8 */

// ---------------------------------------------------------------- controller routing

typedef struct CTRL_SOURCE {
    u8  midiCtrl;         /* MIDI controller, 0x80 pitch wheel, 0x83 surround pan, 0x84 doppler, 0xa0/0xa1 LFO */
    u8  combine;          /* 0 set, 1 add, 2 multiply */
    s16 scale;            /* 8.8 */
} CTRL_SOURCE;

typedef struct CTRL_DEST {
    CTRL_SOURCE source[4];
    u8  numSource;        /* 0x10 */
    u8  unk_11;
} CTRL_DEST;              /* 0x12 */

/* Controllers: those of MIDI, and MusyX's own from 0x80. */
enum {
    MIDI_CTRL_MODULATION = 0x01,
    MIDI_CTRL_VOLUME     = 0x07,
    MIDI_CTRL_PAN        = 0x0a,
    MIDI_CTRL_PEDAL      = 0x40,
    MIDI_CTRL_PORTAMENTO = 0x41,
    MIDI_CTRL_REVERB     = 0x5b,
    MIDI_CTRL_CHORUS     = 0x5d,
    MIDI_CTRL_PITCHBEND  = 0x80,    /* and 0x81 */
    MIDI_CTRL_SURPAN     = 0x83,
    MIDI_CTRL_DOPPLER    = 0x84,    /* and 0x85 */
    MIDI_CTRL_LFO1       = 0xa0,
    MIDI_CTRL_LFO2       = 0xa1
};

enum { CTRL_DEST_VOLUME, CTRL_DEST_PAN, CTRL_DEST_SURPAN, CTRL_DEST_PITCHBEND, CTRL_DEST_DOPPLER,
       CTRL_DEST_MODULATION, CTRL_DEST_PEDAL, CTRL_DEST_PORTAMENTO, CTRL_DEST_REVERB, CTRL_DEST_COUNT };

typedef struct SYNTH_LFO {
    u32 time;
    u32 period;           /* 0 = off */
    s16 value;            /* controller 0xa0 / 0xa1 */
    u16 unk_0a;
} SYNTH_LFO;              /* 0x0c */

/* Sound macro commands. */
typedef enum MAC_OPCODE {
    MCMD_END = 0x00,
    MCMD_STOP = 0x01,
    MCMD_SPLITKEY = 0x02,
    MCMD_SPLITVEL = 0x03,
    MCMD_WAIT_TICKS = 0x04,
    MCMD_LOOP = 0x05,
    MCMD_GOTO = 0x06,
    MCMD_WAIT_MS = 0x07,
    MCMD_PLAYMACRO = 0x08,
    MCMD_SENDKEYOFF = 0x09,
    MCMD_SPLITMOD = 0x0a,
    MCMD_PIANOPAN = 0x0b,
    MCMD_SETADSR = 0x0c,
    MCMD_SCALEVOLUME = 0x0d,
    MCMD_PANNING = 0x0e,
    MCMD_ENVELOPE = 0x0f,
    MCMD_STARTSAMPLE = 0x10,
    MCMD_STOPSAMPLE = 0x11,
    MCMD_KEYOFF = 0x12,
    MCMD_SPLITRND = 0x13,
    MCMD_FADEIN = 0x14,
    MCMD_SURPANNING = 0x15,
    MCMD_RNDNOTE = 0x17,
    MCMD_ADDNOTE = 0x18,
    MCMD_SETNOTE = 0x19,
    MCMD_LASTNOTE = 0x1a,
    MCMD_PORTAMENTO = 0x1b,
    MCMD_VIBRATO = 0x1c,
    MCMD_PITCHSWEEP1 = 0x1d,      /* the first of two */
    MCMD_PITCHSWEEP2 = 0x1e,
    MCMD_SETPITCH = 0x1f,
    MCMD_TRAP_KEYOFF = 0x28,
    MCMD_UNTRAP_KEYOFF = 0x29,
    MCMD_ADDAGECOUNT = 0x30,
    MCMD_SETAGECOUNT = 0x31,
    MCMD_SENDFLAG = 0x32,
    MCMD_PITCHWHEELR = 0x33,
    MCMD_SCALEREVERB = 0x34,
    MCMD_KEEP_WHEEL = 0x35,       /* the pitch wheel still acts after the key-off */
    MCMD_SETPRIORITY = 0x36,
    MCMD_ADDPRIORITY = 0x37,
    MCMD_AGECNTSPEED = 0x38,
    MCMD_AGECNTVEL = 0x39,        /* the age from the volume */
    MCMD_VOL_SELECT = 0x40,
    MCMD_PAN_SELECT = 0x41,
    MCMD_PITCHW_SELECT = 0x42,
    MCMD_MODW_SELECT = 0x43,
    MCMD_PEDAL_SELECT = 0x44,
    MCMD_PORTA_SELECT = 0x45,
    MCMD_REVERB_SELECT = 0x46,
    MCMD_SURPAN_SELECT = 0x47,
    MCMD_DOPPLER_SELECT = 0x48,
    MCMD_SETUP_LFO = 0x50,
    MCMD_ADDVARS = 0x60,
    MCMD_SUBVARS = 0x61,
    MCMD_MULVARS = 0x62,
    MCMD_DIVVARS = 0x63,
    MCMD_ADDIVARS = 0x64,         /* adds a constant */
    MCMD_SETVAR = 0x65,
    MCMD_IFEQUAL = 0x70,
    MCMD_IFLESS = 0x71
} MAC_OPCODE;

/* A sound macro command; the opcode (MCMD_*) is w0 & 0x7f. */
typedef struct MAC_CMD {
    u32 w0;
    u32 w1;
} MAC_CMD;

// ---------------------------------------------------------------- synth voices

typedef enum SynthVoiceFlags {
    VOICE_HW_BUSY     = 0x1,       /* the mixer voice still plays the previous sound */
    VOICE_START       = 0x2,       /* the macro has not started yet */
    VOICE_WAIT_KEYOFF = 0x4,
    VOICE_KEYOFF      = 0x8,
    VOICE_PLAYING     = 0x10,
    VOICE_START_HW    = 0x20,      /* a sample was set up and waits for hwStart */
    VOICE_KILL        = 0x40,
    VOICE_SEND_KEYOFF = 0x80,
    VOICE_FIXED_PITCH = 0x100,     /* SETPITCH */
    VOICE_OWN_ADSR    = 0x200,     /* SETADSR */
    VOICE_PORTAMENTO  = 0x800,
    VOICE_PORTA_OFF   = 0x1000,
    VOICE_UPDATED     = 0x2000,    /* the voice was updated at least once */
    VOICE_VIBRATO     = 0x4000,
    VOICE_VIB_MODW    = 0x8000,    /* vibrato depth follows the modulation wheel */
    VOICE_ENVELOPE    = 0x10000,
    VOICE_FLAG_20000  = 0x20000,   /* opcode 0x35 */
    VOICE_LEGATO      = 0x40000,   /* retuned to a new note */
    VOICE_WAIT_SAMPLE = 0x80000,
    /* the macro chose the controllers of a destination (MCMD_*_SELECT) */
    VOICE_VOL_SELECT     = 0x100000,
    VOICE_PAN_SELECT     = 0x200000,
    VOICE_PITCHW_SELECT  = 0x400000,
    VOICE_MODW_SELECT    = 0x800000,
    VOICE_REVERB_SELECT  = 0x1000000,
    VOICE_PORTA_SELECT   = 0x2000000,
    VOICE_PEDAL_SELECT   = 0x4000000,
    VOICE_SURPAN_SELECT  = 0x8000000,
    VOICE_DOPPLER_SELECT = 0x10000000,
    VOICE_SUSTAINED   = 0x20000000 /* sustain pedal down: key-off is held back */
} SynthVoiceFlags;

typedef struct VID_LIST VID_LIST;

typedef struct SYNTH_VOICE {
    MAC_CMD * macStart;    /* 0x000 running macro, NULL = idle */
    MAC_CMD * macPC;       /* 0x004 */
    MAC_CMD * retMacStart; /* 0x008 return address of the last GOTO */
    MAC_CMD * retMacPC;    /* 0x00c */
    MAC_CMD * trapMacStart;/* 0x010 TRAP_KEYOFF target */
    MAC_CMD * trapMacPC;   /* 0x014 */
    u32 flags;            /* 0x018 SynthVoiceFlags */
    u32 childVid;         /* 0x01c next voice of the chain, -1 none */
    u32 parentVid;        /* 0x020 */
    u32 vid;              /* 0x024 internal id: macro << 16 | key << 8 | voice index; -1 none */
    VID_LIST * vidList;    /* 0x028 public id node of the root voice */
    u8  blocked;          /* 0x02c reserved by voiceBlock */
    u8  vGroup;           /* 0x02d volume group */
    u8  studio;           /* 0x02e */
    u8  midi;             /* 0x02f MIDI channel, 0xff none */
    u8  midiSet;          /* 0x030 controller set, 0xff = per-voice effect controllers */
    u8  isFX;             /* 0x031 */
    u8  trackId;          /* 0x032 0xff none */
    u8  prio;             /* 0x033 */
    u16 ageSpeed;         /* 0x034 */
    u16 unk_36;
    u32 age;              /* 0x038 17.15, the lowest is stolen first */
    void * sampleAddr;     /* 0x03c */
    u32 sampleInfo;       /* 0x040 rate | base key << 24 */
    u16 allocId;          /* 0x044 sound id for the maxVoices limit */
    u16 macroId;          /* 0x046 */
    u16 unk_48;
    u16 curNote;          /* 0x04a */
    u16 orgNote;          /* 0x04c */
    s8  detune;           /* 0x04e cents */
    u8  lastNote;         /* 0x04f */
    u32 volume;           /* 0x050 16.16 */
    u32 orgVolume;        /* 0x054 */
    s32 envStep;          /* 0x058 per ms */
    u32 envTarget;        /* 0x05c */
    u32 envTime;          /* 0x060 */
    u32 pan[2];           /* 0x064 16.16: pan, surround pan */
    s32 panStep[2];       /* 0x06c */
    u32 panTime[2];       /* 0x074 */
    u32 panTarget[2];     /* 0x07c */
    s32 sweepCur[2];      /* 0x084 */
    s32 sweepAdd[2];      /* 0x08c */
    u8  sweepNum[2];      /* 0x094 0 = off */
    u8  sweepCnt[2];      /* 0x096 */
    SYNTH_LFO lfo[2];     /* 0x098 */
    u8  vibKeyRange;      /* 0x0b0 */
    u8  vibCentRange;     /* 0x0b1 */
    u16 unk_b2;
    u32 vibTime;          /* 0x0b4 */
    u32 vibPeriod;        /* 0x0b8 */
    s32 vibOffset;        /* 0x0bc */
    u32 portTime;         /* 0x0c0 */
    u32 portDuration;     /* 0x0c4 */
    u32 portCurPitch;     /* 0x0c8 */
    u8  portType;         /* 0x0cc */
    u8  pbDownRange;      /* 0x0cd semitones */
    u8  pbUpRange;        /* 0x0ce */
    u8  unk_cf;
    u16 curPitchWheel;    /* 0x0d0 0x2000 = centre */
    u8  revVolScale;      /* 0x0d2 0x80 = 1.0 */
    u8  revVolOffset;     /* 0x0d3 */
    u16 loopCnt;          /* 0x0d4 */
    u16 unk_d6;
    u32 waitTime;         /* 0x0d8 voice time the wait ends at, 0 none, -1 forever */
    u32 macTime;          /* 0x0dc start of the current wait */
    u32 time;             /* 0x0e0 voice clock, 1/256 ms */
    u8  orgVol;           /* 0x0e4 the values the voice takes over when it starts */
    u8  orgPan;           /* 0x0e5 */
    u8  orgMidi;          /* 0x0e6 */
    u8  orgMidiSet;       /* 0x0e7 */
    u8  orgTrackId;       /* 0x0e8 */
    u8  orgVGroup;        /* 0x0e9 */
    u8  orgStudio;        /* 0x0ea */
    u8  unk_eb;
    CTRL_DEST ctrlDest[9];/* 0x0ec */
    s16 vars[16];         /* 0x18e macro variables 0..15 */
    u16 outVolume;        /* 0x1ae */
} SYNTH_VOICE;            /* 0x1b0 */

struct VID_LIST {
    VID_LIST * next;
    VID_LIST * prev;
    u32 vid;              /* public id */
    u32 root;             /* internal id of the first voice of the chain */
};                        /* 0x10 */

/* Position of a voice in the list of its priority. */
typedef struct VOICE_PRIO_NODE {
    u8  prev;             /* voice index, 0xff none */
    u8  next;
    u16 used;             /* 1 = in a priority list */
} VOICE_PRIO_NODE;

/* Position of a used priority in the ascending list of used priorities. */
typedef struct PRIO_LINK {
    u16 next;             /* 0xffff none */
    u16 prev;
} PRIO_LINK;

/* Position of a voice in the free list. */
typedef struct VOICE_FREE_NODE {
    u8  prev;             /* 0xff none */
    u8  next;
    u16 free;
} VOICE_FREE_NODE;

/* What happens to the sequence at the end of a fade. */
enum { SEQ_END_NONE, SEQ_END_STOP, SEQ_END_PAUSE, SEQ_END_MUTE };

typedef struct SYNTH_VOLGROUP {
    s32 volume;           /* 0x00 16.16 */
    s32 target;
    s32 step;             /* per ms */
    s32 time;             /* 1/256 ms left of the fade */
    u32 seqId;            /* 0x10 for endAction */
    u8  type;             /* 0x14 0..3, 4 unused */
    u8  endAction;        /* SEQ_END_* */
    u8  unk_16[2];
    s32 volume2;          /* 0x18 second factor */
    s32 target2;
    s32 step2;
    s32 time2;
} SYNTH_VOLGROUP;         /* 0x28 */

// ---------------------------------------------------------------- data tables (data.c)

/* Macro, keymap and curve tables, sorted by id. */
typedef struct DATA_REF {
    void * ptr;
    u16 id;
    u16 refCount;
} DATA_REF;               /* 8 */

typedef struct DATA_LAYER_REF {
    void * ptr;
    u16 id;
    u16 count;            /* layer entries */
    u16 refCount;
    u16 unk_0a;
} DATA_LAYER_REF;         /* 12 */

typedef struct MACRO_BUCKET {
    u16 num;              /* macros with id >> 6 == index */
    u16 start;            /* first of them in the macro table */
} MACRO_BUCKET;

/* Entry of a sample directory; id 0xFFFF ends the list. */
typedef struct SDIR_ENTRY {
    u16 id;
    u16 refCount;
    u32 offset;           /* into the sample data */
    // ghidra: off
#if UINTPTR_MAX > 0xffffffffu
    u32 unusedAddr;       /* the file has room for 32 bits only: dataGetSample works the address out */
#else
    // ghidra: on
    void * addr;           /* set while loaded */
    // ghidra: off
#endif
    // ghidra: on
    u32 info;             /* 0x0c rate | base key << 24 */
    u32 length;           /* 0x10 samples | compression type << 24 */
    u32 loop;             /* 0x14 */
    u32 loopLength;       /* 0x18 */
} SDIR_ENTRY;             /* 0x1c */

typedef struct DATA_SDIR {
    SDIR_ENTRY * entries;
    u8  * samples;
    u16 count;
    u16 unk_0a;
} DATA_SDIR;              /* 12 */

typedef struct KEYMAP_ENTRY {
    u16 id;               /* macro or 0x8xxx layer, 0xffff none */
    s8  transpose;
    u8  pan;              /* 0x40 = no change, bit 7 = surround */
    s16 prioOffset;
    u8  unk_06[2];
} KEYMAP_ENTRY;           /* 8, 128 per keymap */

typedef struct LAYER_ENTRY {
    u16 id;               /* 0xffff none */
    u8  keyLow;
    u8  keyHigh;
    s8  transpose;
    u8  volume;           /* 0x7f = 1.0 */
    s16 prioOffset;
    u8  pan;
    u8  unk_09[3];
} LAYER_ENTRY;            /* 12 */

typedef struct FX_GROUP {
    u16 id;
    u16 count;
    struct FX_TAB * table;
} FX_GROUP;               /* 8 */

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

// ---------------------------------------------------------------- 3D sound (snd3d.c)

typedef struct SND_FVECTOR {
    f32 x, y, z;
} SND_FVECTOR;

/* out = m * in + t */
typedef struct SND_FMATRIX {
    f32 m[9];             /* rows */
    f32 t[3];
} SND_FMATRIX;            /* 0x30 */

/* Input of a studio from another studio (a door between two rooms). */
typedef struct SND_STUDIO_INPUT {
    u8  vol;              /* 0x00 */
    u8  volAux;           /* 0x01 */
    u8  srcStudio;        /* 0x02 */
    u8  unk_03;
    s16 filter[4];        /* 0x04 */
} SND_STUDIO_INPUT;       /* 0x0c */

enum { SND_ROOM_FADE_OUT = 0x40000000, SND_ROOM_FADE_IN = (s32)0x80000000 };

typedef struct SND_ROOM {
    struct SND_ROOM * next;    /* 0x00 */
    struct SND_ROOM * prev;    /* 0x04 */
    u32 flags;                /* 0x08 SND_ROOM_* */
    const SAL_REVERB * reverb; /* 0x0c may be NULL */
    u8  studio;               /* 0x10 0xff none */
    u8  inputStudio;          /* 0x11 studio fed into this one, 0xff none */
    u8  inputVol;             /* 0x12 full volumes of the input */
    u8  inputVolAux;          /* 0x13 */
    SND_STUDIO_INPUT * input;  /* 0x14 */
    u32 fade;                 /* 0x18 16.16 */
} SND_ROOM;                   /* 0x1c */

/* How a door's opening sets the studio input behind it. */
typedef struct SND_DOOR {
    u8  unk_00[0x0c];
    f32 open;             /* 0x0c 0..1 */
    f32 filterScale;      /* 0x10 */
    u8  vol;              /* 0x14 volume when closed, 0..127 */
    u8  volAux;           /* 0x15 volume when open */
    u8  filtered;         /* 0x16 */
    u8  unk_17;
    s16 filter[4];        /* 0x18 filter of the closed door */
} SND_DOOR;               /* 0x20 */

/* SND_EMITTER.flags: the low word from the caller, the high word is the state. */
enum {
    SND_EMITTER_LIMITED = 0x01,      /* its group limits how many are heard */
    SND_EMITTER_RESTART = 0x02,      /* begins again when its voice ends */
    SND_EMITTER_SLEEP   = 0x04,      /* has no voice while it is silent */
    SND_EMITTER_DOPPLER = 0x08,
    SND_EMITTER_LINKED  = 0x10000,
    SND_EMITTER_START   = 0x20000,   /* to be started */
    SND_EMITTER_REMOVE  = 0x40000,   /* to be removed */
    SND_EMITTER_ASLEEP  = 0x80000,
    SND_EMITTER_FADE_IN = 0x100000
};

typedef struct SND_EMITTER {
    struct SND_EMITTER * next;  /* 0x00 */
    struct SND_EMITTER * prev;  /* 0x04 */
    SND_ROOM * room;            /* 0x08 may be NULL */
    u32 flags;                 /* 0x0c SND_EMITTER_* */
    SND_FVECTOR pos;           /* 0x10 */
    SND_FVECTOR dir;           /* 0x1c velocity per second */
    f32 maxDis;                /* 0x28 */
    f32 maxVol;                /* 0x2c 0..1 */
    f32 minVol;                /* 0x30 */
    f32 comp;                  /* 0x34 shape of the distance curve */
    u32 vid;                   /* 0x38 */
    u32 groupId;               /* 0x3c emitters of a group compete for voices */
    u16 fxId;                  /* 0x40 */
    u16 restartCnt;            /* 0x42 */
    f32 fadeIn;                /* 0x44 */
} SND_EMITTER;                 /* 0x48 */

enum { SND_LISTENER_DOPPLER = 1 };    /* SND_LISTENER.flags: for all emitters */

typedef struct SND_LISTENER {
    struct SND_LISTENER * next; /* 0x00 */
    struct SND_LISTENER * prev; /* 0x04 */
    u32 flags;                 /* 0x08 SND_LISTENER_DOPPLER */
    SND_FVECTOR pos;           /* 0x0c */
    SND_FVECTOR dir;           /* 0x18 */
    SND_FVECTOR heading;       /* 0x24 */
    SND_FVECTOR right;         /* 0x30 */
    SND_FVECTOR up;            /* 0x3c negated */
    SND_FMATRIX mat;           /* 0x48 world to listener */
    f32 surroundDisFront;      /* 0x78 */
    f32 surroundDisBack;       /* 0x7c */
    f32 soundSpeed;            /* 0x80 */
    f32 vol;                   /* 0x84 0..1 */
} SND_LISTENER;                /* 0x88 */

typedef struct S3D_START_NODE {
    struct S3D_START_NODE * next;
    f32 vol;
    f32 pan;
    f32 unused;
    f32 span;
    f32 doppler;
    SND_EMITTER * em;
} S3D_START_NODE;              /* 0x1c */

typedef struct S3D_RUN_NODE {
    struct S3D_RUN_NODE * next;
    f32 vol;
    SND_EMITTER * em;
} S3D_RUN_NODE;                /* 0x0c */

typedef struct S3D_EMITTER_GROUP {
    u32 groupId;
    S3D_START_NODE * startList;
    S3D_RUN_NODE * runList;
} S3D_EMITTER_GROUP;           /* 0x0c */

// ---------------------------------------------------------------- pools (group.c, util.c)

// A pool starts with the offsets of its sections; a section is a chain of objects {size, id, data},
// ended by size -1.
typedef struct POOL_OBJECT {
    s32 size;
    u16 id;
    u16 unk_06;
} POOL_OBJECT;

typedef s32(__cdecl* SND_COMPARE)(const void* a, const void* b);

// ghidra: off
RE_LAYOUT32(GSM_DEC, 0x41c0);
RE_LAYOUT32(SPEECH_SLOT, 0x41e8);
RE_LAYOUT32(SND_SAMPLE_INFO, 0x1c);
RE_LAYOUT32(SAL_VOICE, 0x78);
RE_LAYOUT32(SalMixParams, 0xd0);
RE_LAYOUT32(SND_STREAM, 0x18);
RE_LAYOUT32(GROUP_STACK_ENTRY, 8);
RE_LAYOUT32(SND_PLAYPARA, 0x20);
RE_LAYOUT32(SND_CROSSFADE, 0x28);
RE_LAYOUT32(SEQ_NOTE, 0x18);
RE_LAYOUT32(SEQ_TRACK_STATE, 0x10);
RE_LAYOUT32(SEQ_PATTERN_STATE, 0x28);
RE_LAYOUT32(SEQ_INSTANCE, 0xff8);
RE_LAYOUT32(SYNTH_VOICE, 0x1b0);
RE_LAYOUT32(VID_LIST, 0x10);
RE_LAYOUT32(DATA_REF, 8);
RE_LAYOUT32(DATA_LAYER_REF, 12);
RE_LAYOUT32(DATA_SDIR, 12);
RE_LAYOUT32(FX_GROUP, 8);
RE_LAYOUT32(SND_ROOM, 0x1c);
RE_LAYOUT32(SND_EMITTER, 0x48);
RE_LAYOUT32(SND_LISTENER, 0x88);
RE_LAYOUT32(S3D_START_NODE, 0x1c);
RE_LAYOUT32(S3D_RUN_NODE, 0x0c);
RE_LAYOUT32(S3D_EMITTER_GROUP, 0x0c);
RE_LAYOUT(SAL_REVERB, 0x28);
RE_LAYOUT(DS_DEVICE_ENTRY, 0x114);
RE_LAYOUT(MUSYX_GROUP_HEADER, 0x28);
RE_LAYOUT(MUSYX_PAGE_ENTRY, 6);
RE_LAYOUT(MUSYX_MIDISETUP, 0x54);
RE_LAYOUT(SNG_HEADER, 0x18);
RE_LAYOUT(SNG_TEMPO_ENTRY, 8);
RE_LAYOUT(SNG_TRACK_ENTRY, 0x0c);
RE_LAYOUT(SNG_PATTERN_HEADER, 0x0c);
RE_LAYOUT(SNG_EVENT, 6);
RE_LAYOUT(CTRL_DEST, 0x12);
RE_LAYOUT(SYNTH_LFO, 0x0c);
RE_LAYOUT(MAC_CMD, 8);
RE_LAYOUT(SYNTH_VOLGROUP, 0x28);
RE_LAYOUT(MACRO_BUCKET, 4);
RE_LAYOUT(SDIR_ENTRY, 0x1c);
RE_LAYOUT(KEYMAP_ENTRY, 8);
RE_LAYOUT(LAYER_ENTRY, 12);
RE_LAYOUT(FX_TAB, 10);
RE_LAYOUT(SND_FMATRIX, 0x30);
RE_LAYOUT(SND_STUDIO_INPUT, 0x0c);
RE_LAYOUT(SND_DOOR, 0x20);
RE_LAYOUT(POOL_OBJECT, 8);
// ghidra: on
