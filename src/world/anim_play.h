// The animation player: the state of one animation and the spans it plays.
// ghidra: off
#pragma once
#include "hal/hal.h"
#include "main/model.h"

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
    AnimSpan* P32 spans;            // +04
    u16       span, nextSpan;   // +08
    u16       mark, nextMark;   // +0c
    f32       time, nextTime;   // +10 frames
    f32       rate, nextRate;   // +18
    f32       blend;            // +20 of the way to the next span
    f32       blendRate;        // +24
    u32       frame;            // +28 the times in 1/64, the next one in the high half
    u32       unk_2c;
} AnimState;                    // 0x30
RE_LAYOUT(AnimState, 0x30);

// anim_play.c
void __fastcall Anim_ReadSpans(const char* model, AnimSpan* spans, u32 max);
void __thiscall Anim_Advance(AnimState* s, f32 dt);
void __fastcall Anim_Apply(AnimState* s, ModelInst* inst);
void __fastcall Anim_Play(AnimState* s, u32 span, u8 loop, f32 rate, f32 offset, f32 blendTime);

// anim_keys.c
void __fastcall Anim_InitState(AnimState* s, AnimSpan* spans);
s32 __fastcall Anim_SpanLength(const AnimState* s, u32 n);
