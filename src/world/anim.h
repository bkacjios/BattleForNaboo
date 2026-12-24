// Animations of models: the loaded file and the state of playing it.
#pragma once
#include "hal/hal.h"
#include "main/model.h"

// A key of a curve of three values: up to the next key each value is a cubic of the time since this one, and at the
// time of the key it is value.
typedef struct AnimKey {
    f32 t;                      // +00
    f32 c[3][4];                // +04 for each value, highest power first
    f32 value[3];               // +34
} AnimKey;                      // 0x40
RE_LAYOUT(AnimKey, 0x40);

// The curves of one node.
typedef struct AnimTrack {
    u32      node;              // +00 of the skeleton
    char     name[8];           // +04 of the node
    u32      unk_0c;
    u32      numPos;            // +10
    AnimKey* pos;               // +14
    u32      numRot;            // +18
    AnimKey* rot;               // +1c radians
} AnimTrack;                    // 0x20
RE_LAYOUT32(AnimTrack, 0x20);

// A frame that something is said about.
typedef struct AnimEntry {
    u16 frame;
    u16 end;                    // 1 a span starts here, 0xffff it ends
    u16 unk_04;
    u16 mark;                   // whether it is a mark
} AnimEntry;

// What ModelDef.unk_40 points at: a "_ANM" file, or what Anim_Build makes of it.
typedef struct AnimData {
    ModelDef* def;             // +00
    char       name[0x10];      // +04
    f32        scale[3];        // +14 of the positions
    f32        start;           // +20
    f32        end;             // +24
    u32        numTracks;       // +28
    AnimTrack* tracks;          // +2c
    u32        numEntries;      // +30
    AnimEntry* entries;         // +34 by frame
} AnimData;
RE_LAYOUT32(AnimData, 0x38);

// A stretch of the animation that is played as one, with the frames in it that are told of.
typedef struct AnimSpan {
    u16 start, end;
    u16 numMarks;
    u16 marks[5];
} AnimSpan;                     // 0x10

enum {
    ANIM_PLAYING      = 0x1,
    ANIM_LOOP         = 0x2,
    ANIM_NEXT_LOOPS   = 0x4,
    ANIM_BLENDING     = 0x8,    // towards the next span
    ANIM_NEW_FRAME    = 0x10,
    ANIM_WRAPPED      = 0x10000,
    ANIM_ENDED        = 0x20000,
    ANIM_MARKED       = 0x40000
};

typedef struct AnimState {
    u32       flags;            // +00
    AnimSpan* spans;            // +04
    u16       span, nextSpan;   // +08
    u16       mark, nextMark;   // +0c
    f32       time, nextTime;   // +10 frames
    f32       rate, nextRate;   // +18
    f32       blend;            // +20 of the way to the next span
    f32       blendRate;        // +24
    u32       frame;            // +28 the times in 1/64, the next one in the high half
    u32       unk_2c;
} AnimState;                    // 0x30
RE_LAYOUT32(AnimState, 0x30);

#if UINTPTR_MAX > 0xffffffffu
AnimData* Anim_Build(void* file);                       // the curves and entries stay in the file
#else
void __fastcall Anim_Relocate(AnimData* block);
#endif
void __fastcall Anim_InitState(AnimState* state, AnimSpan* spans);
s32 __fastcall Anim_SpanLength(const AnimState* state, u32 n);

// anim_play.c
void __fastcall Anim_ReadSpans(const char* model, AnimSpan* spans, u32 max);
// ghidra: off
void __thiscall Anim_Advance(AnimState* s, f32 dt);
// ghidra: on
void __fastcall Anim_Apply(AnimState* s, ModelInst* inst);
void __fastcall Anim_Play(AnimState* s, u32 span, u8 loop, f32 rate, f32 offset, f32 blendTime);
