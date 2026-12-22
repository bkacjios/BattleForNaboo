// The clock of the steps in frame_step.h, the frame limit, and a log for comparing runs. Not original code.
//   RE_MAX_FPS=n     no more than n frames per second (RE_ENHANCEMENTS)
//   RE_FIXED_FPS=n   tests: every frame of a level counts as 1/n s, whatever it took
//   RE_PER_FRAME=1   tests: a step per frame again, as in the original, whatever the frame rate
//   RE_FRAMELOG=s    tests: logs the first player's craft every s seconds of game time
#include "main/frame_step.h"

#ifdef RE_ENHANCEMENTS

#include "camera/camera.h"
#include "main/object.h"

#include <math.h>
#include <stdlib.h>
#include <windows.h>

#define g_Time          RE_GLOBAL(0x00543040, f32)
#define g_FrameCount    RE_GLOBAL(0x00542D28, u32)
#define g_InCutscene    RE_GLOBAL(0x005430FC, u8)
#define g_PlayerObjIds  RE_ARRAY(0x0054C708, u32)               // [2]
#define g_PlayerShots   RE_GLOBAL(0x00543810, u32)

f32 g_FrameSteps = 1.0f;
s32 g_FrameTicks = 1;

static u8 s_running;
static double s_clock, s_before;            // in steps, at the end and the start of this frame
static double s_hurt[2], s_hurtFrame[2];

static double EnvNumber(const char* name)
{
    const char* s = getenv(name);
    return s != NULL ? atof(s) : 0.0;
}

void Frame_Begin(void)
{
    s_running = 1;
    // Not 0: with frames of just 1/30 s the clock must not hover about a whole number.
    s_clock = s_before = 0.501;
    s_hurt[0] = s_hurt[1] = s_hurtFrame[0] = s_hurtFrame[1] = -1000.0;
}

void Frame_End(void)
{
    s_running = 0;
    g_FrameSteps = 1.0f;
    g_FrameTicks = 1;
}

static void Log(void)
{
    static double every = -1.0, next;
    if (every < 0.0)
        every = EnvNumber("RE_FRAMELOG");
    if (every <= 0.0)
        return;
    if (g_Time < next - every - 1.0)
        next = 0.0;                         // a new level
    if (g_Time < next)
        return;
    next = (floor(g_Time / every) + 1.0) * every;
    GameObj* obj = Obj_Get(g_PlayerObjIds[0]);
    if (obj == NULL || obj->frame == NULL)
        return;
    const HalVec3* p = &obj->frame->pos;
    const HalVec3* v = &((const ObjBody*)obj->frame)->vel;
    const HalVec3* c = &Camera_Get(0)->body.frame.pos;
    re_Log("frame: time %.3f, frames %u, steps %.3f, craft %.2f %.2f %.2f, speed %.3f, camera %.3f, shots %u, cutscene %u",
           (double)g_Time, g_FrameCount, (double)g_FrameSteps, (double)p->x, (double)p->y, (double)p->z,
           sqrt(v->x * v->x + v->y * v->y + v->z * v->z),
           sqrt((c->x - p->x) * (c->x - p->x) + (c->y - p->y) * (c->y - p->y) + (c->z - p->z) * (c->z - p->z)),
           g_PlayerShots, g_InCutscene);
}

void Frame_Advance(f32 dt)
{
    static int perFrame = -1;
    if (perFrame < 0)
        perFrame = EnvNumber("RE_PER_FRAME") != 0.0;
    if (perFrame) {
        s_running = 0;
        Log();
        return;
    }
    g_FrameSteps = dt * FRAME_RATE;
    s_before = s_clock;
    s_clock += (double)dt * FRAME_RATE;
    g_FrameTicks = (s32)(floor(s_clock) - floor(s_before));
    Log();
}

s32 Frame_Count(s32 perStep, f32 steps)
{
    if (!s_running || fabsf(steps - g_FrameSteps) > 0.001f * steps)
        return (s32)((f32)perStep * steps);     // not the time of the frame
    return (s32)(floor(s_clock * perStep) - floor(s_before * perStep));
}

u8 Frame_TouchHurts(u32 n)
{
    if (!s_running || n >= 2 || s_hurtFrame[n] == s_clock)
        return 1;
    const double since = s_clock - s_hurt[n];
    if (since < 0.99 && g_FrameSteps < 0.99f)
        return 0;
    s_hurt[n] = since < 2.0 ? s_hurt[n] + 1.0 : s_clock;
    s_hurtFrame[n] = s_clock;
    return 1;
}

f32 Frame_FixedTime(f32 dt)
{
    static double fps = -1.0;
    if (fps < 0.0)
        fps = EnvNumber("RE_FIXED_FPS");
    return fps > 0.0 ? (f32)(1.0 / fps) : dt;
}

void Frame_Limit(void)
{
    static double fps = -1.0;
    static LARGE_INTEGER freq, next;
    if (fps < 0.0) {
        fps = EnvNumber("RE_MAX_FPS");
        if (!QueryPerformanceFrequency(&freq))
            fps = 0.0;
    }
    if (fps <= 0.0)
        return;
    const LONGLONG length = (LONGLONG)((double)freq.QuadPart / fps);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (now.QuadPart - next.QuadPart > length)
        next = now;                         // late (or the first frame): not made up for
    while (now.QuadPart < next.QuadPart) {
        Sleep((next.QuadPart - now.QuadPart) * 1000 / freq.QuadPart > 2 ? 1 : 0);
        QueryPerformanceCounter(&now);
    }
    next.QuadPart += length;
}

#endif
