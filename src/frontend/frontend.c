// The time of a frame in the menus, and a curve for their movements.
#include "re/hook.h"
#include "hal/hal.h"

#include <math.h>

// The time of the last frame as a whole number of screen refreshes, from 1/60 to 1/6 s.
x87_ret __cdecl Frontend_GetFrameDelta(void)
{
    HalFrameTiming timing;
    hal_GetFrameTiming(&timing);
    long double time = timing.flipTime;
    const long double rest = fmodl(timing.flipTime, timing.refreshPeriod);
    if (rest > 0.0f) {
        if (rest / timing.refreshPeriod < 0.5f)
            time = timing.flipTime - rest;
        else
            time = (long double)timing.refreshPeriod + timing.flipTime - rest;
    }
    if (!(time > 0.0f))
        return 0.016666668f;
    return time > 0.16666667f ? 0.16666667f : time;
}
RE_HOOK(0x004AAD60, Frontend_GetFrameDelta);

// Slow at both ends: 0..1 to 0..1.
x87_ret __stdcall Math_EaseInOut(f32 t)
{
    long double v = t;
    if (v < 0.0f)
        v = 0.0f;
    else if (v > 1.0f)
        v = 1.0f;
    if (v > 0.5f) {
        v = 1.0f - v;
        return 1.0f - (v * v + v * v);
    }
    return v * v + v * v;
}
RE_HOOK(0x004AAE20, Math_EaseInOut);
