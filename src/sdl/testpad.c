// RE_PAD=SEC:NAME[:MS],...: a pad that is not there, for testing without one (as RE_KEYS, re/testkeys.c). SEC counts from
// the start; NAME is one of s_controls. The rumble it gets goes to the log.
#include "re/hook.h"
#include "gsys/base.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdl/input.h"

enum { MAX_EVENTS = 64, NO_BUTTON = -1 };
static const struct { char name[8]; int button, axis, value; } s_controls[] = {
    {"a", SDL_GAMEPAD_BUTTON_SOUTH}, {"b", SDL_GAMEPAD_BUTTON_EAST}, {"x", SDL_GAMEPAD_BUTTON_WEST},
    {"y", SDL_GAMEPAD_BUTTON_NORTH}, {"back", SDL_GAMEPAD_BUTTON_BACK}, {"start", SDL_GAMEPAD_BUTTON_START},
    {"lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {"rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
    {"up", SDL_GAMEPAD_BUTTON_DPAD_UP}, {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {"left", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
    {"right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
    {"lx-", NO_BUTTON, SDL_GAMEPAD_AXIS_LEFTX, -32768}, {"lx+", NO_BUTTON, SDL_GAMEPAD_AXIS_LEFTX, 32767},
    {"ly-", NO_BUTTON, SDL_GAMEPAD_AXIS_LEFTY, -32768}, {"ly+", NO_BUTTON, SDL_GAMEPAD_AXIS_LEFTY, 32767},
    {"lt", NO_BUTTON, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767}, {"rt", NO_BUTTON, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767},
};
static struct { u64 from, to; int control; } s_events[MAX_EVENTS];
static int s_count;
static SDL_Joystick* P32 s_pad;

static bool SDLCALL Rumble(void* user, Uint16 low, Uint16 high)
{
    (void)user;
    re_Log("test pad: rumble %u %u", low, high);
    return true;
}

void sdl_InitTestPad(void)
{
    const char* p = getenv("RE_PAD");
    if (!p || s_pad)
        return;
    while (s_count < MAX_EVENTS) {
        double at;
        char name[8];
        int ms = 100, used = 0;
        if (sscanf(p, "%lf:%7[^:,]%n:%d%n", &at, name, &used, &ms, &used) < 2)
            break;
        int c = 0;
        while (c < (int)(sizeof s_controls / sizeof *s_controls) && strcmp(s_controls[c].name, name) != 0)
            c++;
        if (c == (int)(sizeof s_controls / sizeof *s_controls)) {
            re_Log("test pad: no control %s", name);
        } else {
            s_events[s_count].from = (u64)(at * 1000.0);
            s_events[s_count].to = s_events[s_count].from + (u64)ms;
            s_events[s_count++].control = c;
        }
        p += used;
        if (*p++ != ',')
            break;
    }
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
    desc.name = "Test pad";
    desc.Rumble = Rumble;
    s_pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&desc));
    re_Log("test pad: %s, %d events", s_pad ? "there" : SDL_GetError(), s_count);
}

void sdl_UpdateTestPad(void)
{
    if (!s_pad)
        return;
    const u64 now = SDL_GetTicks();
    bool buttons[SDL_GAMEPAD_BUTTON_COUNT] = {};
    s16 axes[SDL_GAMEPAD_AXIS_COUNT] = {};
    axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] = axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] = -32768;     // at rest
    for (int i = 0; i < s_count; i++) {
        if (now < s_events[i].from || now >= s_events[i].to)
            continue;
        const int c = s_events[i].control;
        if (s_controls[c].button != NO_BUTTON)
            buttons[s_controls[c].button] = true;
        else
            axes[s_controls[c].axis] = (s16)s_controls[c].value;
    }
    for (int i = 0; i <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; i++)
        SDL_SetJoystickVirtualButton(s_pad, i, buttons[i]);
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++)
        SDL_SetJoystickVirtualAxis(s_pad, i, axes[i]);
}
