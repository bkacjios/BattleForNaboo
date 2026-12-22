// RE_SDL: the game's force feedback (main/rumble.c) as rumble through SDL, on the pads and joysticks it opened
// (sdl/input.c). The original plays one and the same vibration of a quarter of a second for all of its effects; each here is a
// strength for each motor and a length, as the game's tables (k_Types) had planned them.
//
// What plays is sent each time the game polls its sticks, for a moment longer than until the next poll: when the game stops
// polling, the rumble stops on its own.
#include "re/hook.h"
#include "gsys/base.h"

#include <SDL3/SDL.h>

#include "sdl/input.h"

#define g_FFDisabled RE_GLOBAL(0x0057E428, u8)   // force feedback off (the options, or no stick with it)

enum { EFFECTS = 13, RESEND_MS = 100, HOLD_MS = 250 };

// Per effect: the low (big, slow) and high (small, fast) motor, 0..1, and how long in ms. The game plays 0, 4-7, 11 and 12.
typedef struct Profile { f32 low, high; u32 ms; } Profile;
static const Profile s_profiles[EFFECTS] = {
    [0]  = {0.55f, 0.45f, 180},     // hit by a shot
    [4]  = {0.35f, 0.25f, 120},     // touching the ground or a wall: at a flat angle,
    [5]  = {0.55f, 0.35f, 200},     // steeper,
    [6]  = {0.85f, 0.50f, 280},     // head-on
    [7]  = {0.90f, 0.60f, 300},     // rammed, or into an object at speed
    [11] = {0.70f, 0.50f, 500},     // going down: played again every frame until the craft hits the ground
    [12] = {1.00f, 1.00f, 1000},    // exploding
};

static int s_effect = -1;
static u64 s_end;
static u16 s_sentLow, s_sentHigh;
static u64 s_sentAt;

void sdl_FFPlay(unsigned effect)
{
    if (effect >= EFFECTS || g_FFDisabled)
        return;
    if (s_effect != (int)effect)
        s_sentAt = 0;   // now
    s_effect = (int)effect;
    s_end = SDL_GetTicks() + (s_profiles[effect].ms ? s_profiles[effect].ms : 200);
    sdl_FFUpdate();
}

int sdl_FFPlaying(void)
{
    return s_effect;
}

void sdl_FFStopAll(void)
{
    s_effect = -1;
    s_sentAt = 0;
    sdl_FFUpdate();
}

void sdl_FFUpdate(void)
{
    const u64 now = SDL_GetTicks();
    if (g_FFDisabled || now >= s_end)
        s_effect = -1;
    const Profile p = s_effect < 0 ? (Profile){} : s_profiles[s_effect];
    const u16 low = (u16)(p.low * 65535.0f), high = (u16)(p.high * 65535.0f);
    if (low == s_sentLow && high == s_sentHigh && ((!low && !high) || now < s_sentAt + RESEND_MS))
        return;
    s_sentLow = low;
    s_sentHigh = high;
    s_sentAt = now;
    sdl_RumbleAll(low, high, HOLD_MS);
}
