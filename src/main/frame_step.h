// RE_ENHANCEMENTS: steps that the original takes once per frame, at the speed they have at 30 frames per second. Not
// original code.
#pragma once
#include "re/hook.h"
#include "gsys/base.h"

#ifdef RE_ENHANCEMENTS

#define FRAME_RATE 30.0f            // the frame rate that the steps per frame are meant for

// Both are 1 except in a level.
extern f32 g_FrameSteps;            // the length of this frame in steps of 1/30 s: multiply a step per frame by it
extern s32 g_FrameTicks;            // the whole steps that end in this frame, for counters of frames

// The start of a level, a frame of it (dt: the one its objects get), and its end.
void Frame_Begin(void);
void Frame_Advance(f32 dt);
void Frame_End(void);

// What to add in this frame to a whole number that grows by perStep in a step. Nothing is lost by rounding.
s32 Frame_Count(s32 perStep, f32 steps);

// Of player n's damage from what it touches: the original does it once a frame, here it is once a step. 0: not now.
u8 Frame_TouchHurts(u32 n);

// Waits until the frame is as long as RE_MAX_FPS asks for.
void Frame_Limit(void);

// The time of a frame with RE_FIXED_FPS (tests): the same for all, whatever it took.
f32 Frame_FixedTime(f32 dt);

// A factor per step: factor ^ steps.
static inline f32 Frame_Factor(f32 factor, f32 steps)
{
    return factor > 0.0f ? __builtin_powf(factor, steps) : 0.0f;
}

// The part of the way to a goal that is gone in a step.
static inline f32 Frame_Blend(f32 part, f32 steps)
{
    return part < 1.0f ? 1.0f - __builtin_powf(1.0f - part, steps) : 1.0f;
}

// A timer ends with a frame: at 30 per second it takes whole steps. The same time when the frames are shorter.
static inline f32 Frame_WholeTime(f32 time)
{
    return g_FrameSteps < 1.0f && time > 0.0f ? __builtin_ceilf(time * FRAME_RATE - 0.01f) / FRAME_RATE : time;
}

#endif
