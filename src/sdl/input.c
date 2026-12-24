// RE_SDL: the joystick part of DirectInput that gsys/gsys_input_di.c uses, over SDL: DirectInput misses what is only
// XInput, such as the pads of Steam Input, and shows both triggers as one axis. The keyboard and the mouse stay with DirectInput.
// Force feedback is SDL's rumble instead (sdl/rumble.c), on every stick opened here.
// A pad that SDL knows always looks as an Xbox pad does to DirectInput (gsys/input.h, PAD_A ...), whatever its driver
// numbers its axes and buttons.
// The native Linux build has all of DirectInput here: the keyboard and the mouse come from the window's events
// (linux/window.c).
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/base.h"

#include <SDL3/SDL.h>

#include "sdl/input.h"
#ifndef _WIN32
#include "linux/linux.h"
// The data formats only have to be told apart from each other; the game passes their addresses on.
const u8 c_dfDIMouse[1], c_dfDIKeyboard[1], c_dfDIJoystick[1];
#endif

enum { DI_OK_ = 0, DI_FAIL = (s32)0x80004005 };

typedef struct Device {
    void** vtbl;
    LONG refs;
    enum { JOYSTICK, MOUSE, KEYBOARD } kind;
    SDL_Joystick* joystick;
    SDL_Gamepad* pad;              // or NULL: `joystick` as it is
    s32 min[6], max[6], dead[6];   // of each axis; dead zone in 1/10000
} Device;

static s32 __stdcall QueryInterface(Device* d, const void* iid, void** out)   // IDirectInputDevice2
{
    (void)iid;
    InterlockedIncrement(&d->refs);
    *out = d;
    return DI_OK_;
}

static s32 __stdcall AddRef(Device* d) { return InterlockedIncrement(&d->refs); }

enum { RUMBLE_DEVICES = 8 };
static Device* s_sticks[RUMBLE_DEVICES];   // the joysticks and pads open

void sdl_RumbleAll(unsigned short low, unsigned short high, unsigned ms)
{
    for (int i = 0; i < RUMBLE_DEVICES; i++)
        if (s_sticks[i])
            SDL_RumbleJoystick(s_sticks[i]->joystick, low, high, ms);
}

static s32 __stdcall Release(Device* d)
{
    const LONG n = InterlockedDecrement(&d->refs);
    if (n == 0) {
        for (int i = 0; i < RUMBLE_DEVICES; i++)
            if (s_sticks[i] == d) {
                SDL_RumbleJoystick(d->joystick, 0, 0, 0);
                s_sticks[i] = NULL;
            }
        if (d->pad)
            SDL_CloseGamepad(d->pad);                        // `joystick` belongs to it
        else if (d->joystick)
            SDL_CloseJoystick(d->joystick);
        free(d);
    }
    return n;
}

static const u8 s_padButtons[10] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
};

static int Axes(const Device* d)
{
    if (d->pad)
        return 5;
    const int n = SDL_GetNumJoystickAxes(d->joystick);
    return n < 0 ? 0 : n > 6 ? 6 : n;
}

static s32 __stdcall GetCapabilities(Device* d, u32* caps)   // DIDEVCAPS
{
    const u32 size = caps[0];
    memset(caps, 0, size);
    caps[0] = size;
    caps[1] = 1;                   // attached
    if (d->kind != JOYSTICK) {
        caps[2] = d->kind == MOUSE ? 0x202 : 0x403;
        caps[3] = d->kind == MOUSE ? 3 : 0;
        caps[4] = d->kind == MOUSE ? 4 : 256;
        return DI_OK_;
    }
    caps[1] |= SDL_GetBooleanProperty(SDL_GetJoystickProperties(d->joystick), SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false)
                   ? 0x100 : 0;    // DIDC_FORCEFEEDBACK
    caps[2] = 4;
    caps[3] = (u32)Axes(d);
    caps[4] = d->pad ? 12 : (u32)SDL_GetNumJoystickButtons(d->joystick);   // a pad: 10, then both triggers
    caps[5] = d->pad ? 1 : (u32)SDL_GetNumJoystickHats(d->joystick);
    return DI_OK_;
}

static s32 __stdcall GetDeviceInfo(Device* d, u8* info)      // DIDEVICEINSTANCEA
{
    const u32 size = *(u32*)info;
    memset(info, 0, size);
    *(u32*)info = size;
    if (d->kind != JOYSTICK) {
        *(u32*)(info + 0x24) = d->kind == MOUSE ? 0x202 : 0x403;     // traditional mouse, enhanced keyboard
        strcpy((char*)info + 0x28, d->kind == MOUSE ? "Mouse" : "Keyboard");
        strcpy((char*)info + 0x12c, d->kind == MOUSE ? "Mouse" : "Keyboard");
        return DI_OK_;
    }
    const SDL_JoystickType t = SDL_GetJoystickType(d->joystick);
    const u32 type = d->pad || t == SDL_JOYSTICK_TYPE_GAMEPAD ? 0x404 : t == SDL_JOYSTICK_TYPE_WHEEL ? 0x604 :
                     t == SDL_JOYSTICK_TYPE_FLIGHT_STICK ? 0x304 : 0x204;
    const char* name = SDL_GetJoystickName(d->joystick);
    *(u32*)(info + 0x24) = type;
    snprintf((char*)info + 0x28, 260, "%s", name ? name : "Joystick");
    snprintf((char*)info + 0x12c, 260, "%s", name ? name : "Joystick");
    return DI_OK_;
}

static s32 __stdcall SetProperty(Device* d, uintptr_t property, const u32* p)   // p: size, header size, object, how, values
{
    const u32 axis = p[2] / 4;
    if (property == 9 || p[3] != 1)                          // centring spring
        return DI_OK_;
    if (d->kind != JOYSTICK || axis >= (u32)(Axes(d) < 2 ? 2 : Axes(d)))
        return DI_FAIL;
    if (property == 4) {
        d->min[axis] = (s32)p[4];
        d->max[axis] = (s32)p[5];
    } else if (property == 5) {
        d->dead[axis] = (s32)p[4];
    }
    return DI_OK_;
}

static s32 __stdcall Ok0(Device* d) { (void)d; return DI_OK_; }                    // Acquire, Unacquire
static s32 __stdcall Ok1(Device* d, uintptr_t a) { (void)d, (void)a; return DI_OK_; }    // SetDataFormat
static s32 __stdcall Ok2(Device* d, uintptr_t a, uintptr_t b) { (void)d, (void)a, (void)b; return DI_OK_; }   // SetCooperativeLevel
static s32 __stdcall DevEnumObjects(Device* d, uintptr_t callback, uintptr_t ref, uintptr_t flags)
{
    (void)d, (void)callback, (void)ref, (void)flags;
    return DI_FAIL;                // only asked for to set up force feedback
}

static s32 __stdcall Poll(Device* d)
{
    (void)d;
    sdl_UpdateTestPad();
    SDL_UpdateGamepads();          // and all joysticks
    sdl_FFUpdate();
    return DI_OK_;
}

static s32 RawAxis(const Device* d, int i)                   // -32768..32767
{
    static const u8 sticks[5] = {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, 0, SDL_GAMEPAD_AXIS_RIGHTX,
                                 SDL_GAMEPAD_AXIS_RIGHTY};
    if (i >= Axes(d))
        return 0;
    if (!d->pad)
        return SDL_GetJoystickAxis(d->joystick, i);
    if (i == 2)                                              // both triggers, each 0..32767
        return SDL_GetGamepadAxis(d->pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) -
               SDL_GetGamepadAxis(d->pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    return SDL_GetGamepadAxis(d->pad, sticks[i]);
}

static s32 AxisValue(const Device* d, int i)
{
    const s32 v = RawAxis(d, i);
    const s32 part = d->pad && i != 2 && d->dead[i] < 1200 ? 1200 : d->dead[i];   // thumb sticks do not centre as well
    const s32 dead = (s32)((s64)32768 * part / 10000), mid = (d->min[i] + d->max[i]) / 2;
    if (v > dead)
        return mid + (s32)((s64)(v - dead) * (d->max[i] - mid) / (32767 - dead));
    if (v < -dead)
        return mid - (s32)((s64)(-v - dead) * (mid - d->min[i]) / (32768 - dead));
    return mid;
}

static u8 PadHat(SDL_Gamepad* pad)
{
    return (u8)((SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) ? SDL_HAT_UP : 0) |
                (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? SDL_HAT_RIGHT : 0) |
                (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? SDL_HAT_DOWN : 0) |
                (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? SDL_HAT_LEFT : 0));
}

static u32 HatAngle(u8 hat)        // hundredths of a degree, clockwise from up
{
    static const u32 angle[16] = {[SDL_HAT_UP] = 0, [SDL_HAT_RIGHTUP] = 4500, [SDL_HAT_RIGHT] = 9000, [SDL_HAT_RIGHTDOWN] = 13500,
                                  [SDL_HAT_DOWN] = 18000, [SDL_HAT_LEFTDOWN] = 22500, [SDL_HAT_LEFT] = 27000,
                                  [SDL_HAT_LEFTUP] = 31500};
    return hat == SDL_HAT_CENTERED ? 0xffffffffu : angle[hat & 15];
}

static s32 __stdcall GetDeviceState(Device* d, uintptr_t size, void* out)
{
    memset(out, 0, size);
#ifndef _WIN32
    if (d->kind == MOUSE) {
        struct { s32 x, y, z; u8 buttons[4]; }* m = out;
        linux_TakeMouse(&m->x, &m->y, &m->z);
        for (int i = 0; i < 4; i++)
            m->buttons[i] = linux_mouseButtons[i];
        return DI_OK_;
    }
    if (d->kind == KEYBOARD) {
        for (u32 i = 0; i < 256 && i < size; i++)
            ((u8*)out)[i] = linux_keys[i];
        return DI_OK_;
    }
#endif
    struct { s32 axis[6], slider[2]; u32 pov[4]; u8 buttons[32]; }* j = out;
    if (!SDL_JoystickConnected(d->joystick))
        return DI_FAIL;
    for (int i = 0; i < 6; i++)
        j->axis[i] = AxisValue(d, i);
    if (d->pad) {
        for (int i = 0; i < 4; i++)
            j->pov[i] = i == 0 ? HatAngle(PadHat(d->pad)) : 0xffffffffu;
        for (int i = 0; i < 10; i++)
            j->buttons[i] = SDL_GetGamepadButton(d->pad, s_padButtons[i]) ? 0x80 : 0;
        // The triggers also as buttons 10 and 11 (PAD_LT, PAD_RT), pulled half way.
        j->buttons[10] = SDL_GetGamepadAxis(d->pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16384 ? 0x80 : 0;
        j->buttons[11] = SDL_GetGamepadAxis(d->pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16384 ? 0x80 : 0;
        return DI_OK_;
    }
    for (int i = 0; i < 4; i++)
        j->pov[i] = i < SDL_GetNumJoystickHats(d->joystick) ? HatAngle(SDL_GetJoystickHat(d->joystick, i)) : 0xffffffffu;
    for (int i = 0; i < 32 && i < SDL_GetNumJoystickButtons(d->joystick); i++)
        j->buttons[i] = SDL_GetJoystickButton(d->joystick, i) ? 0x80 : 0;
    return DI_OK_;
}

static void* s_deviceVtbl[27] = {
    [0] = QueryInterface, [1] = AddRef, [2] = Release, [3] = GetCapabilities, [6] = SetProperty, [7] = Ok0, [8] = Ok0,
    [9] = GetDeviceState, [11] = Ok1, [13] = Ok2, [15] = GetDeviceInfo, [19] = DevEnumObjects, [25] = Poll,
};

// ---- IDirectInput ----

typedef struct Input { void** vtbl; } Input;

static s32 __stdcall CreateDevice(Input* di, const u32* guid, Device** out, void* outer)
{
    (void)di, (void)outer;
    Device* d = calloc(1, sizeof *d);
    d->vtbl = s_deviceVtbl;
    d->refs = 1;
    if (guid[0] == 0x6f1d2b60 || guid[0] == 0x6f1d2b61) {    // GUID_SysMouse, GUID_SysKeyboard
        d->kind = guid[0] == 0x6f1d2b60 ? MOUSE : KEYBOARD;
        *out = d;
        return DI_OK_;
    }
    d->pad = SDL_IsGamepad(guid[0]) ? SDL_OpenGamepad(guid[0]) : NULL;
    d->joystick = d->pad ? SDL_GetGamepadJoystick(d->pad) : SDL_OpenJoystick(guid[0]);
    if (!d->joystick) {
        free(d);
        return DI_FAIL;
    }
    for (int i = 0; i < RUMBLE_DEVICES; i++)
        if (!s_sticks[i]) {
            s_sticks[i] = d;
            break;
        }
    *out = d;
    return DI_OK_;
}

// The joysticks the game last enumerated (sdl_JoysticksChanged).
static SDL_JoystickID s_seen[16];
static int s_seenCount = -1;

static s32 __stdcall EnumDevices(Input* di, uintptr_t type, s32(__stdcall* callback)(u8* instance, void* ref), void* ref, uintptr_t flags)
{
    (void)di, (void)type, (void)flags;
    int n = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&n);
    s_seenCount = n < 16 ? n : 16;
    for (int i = 0; i < s_seenCount; i++)
        s_seen[i] = ids[i];
    for (int i = 0; i < 2 * n; i++) {                        // pads first: the game takes the first one
        if ((i < n) != SDL_IsGamepad(ids[i % n]))
            continue;
        u8 instance[0x23c] = {0};  // DIDEVICEINSTANCEA; SDL's number stands in for the GUID
        *(u32*)instance = sizeof instance;
        *(u32*)(instance + 4) = ids[i % n];
        if (!callback(instance, ref))
            break;
    }
    SDL_free(ids);
    return DI_OK_;
}

int sdl_JoysticksChanged(void)
{
    if (s_seenCount < 0)   // not enumerated yet
        return 0;
    SDL_UpdateJoysticks();   // SDL finds the ones plugged in or out
    int n = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&n);
    int changed = (n < 16 ? n : 16) != s_seenCount;
    for (int i = 0; !changed && i < s_seenCount; i++)
        changed = ids[i] != s_seen[i];
    SDL_free(ids);
    return changed;
}

static s32 __stdcall ReleaseInput(Input* di) { (void)di; return 0; }

void* sdl_JoystickInput(void)
{
    static void* vtbl[8] = {[2] = ReleaseInput, [3] = CreateDevice, [4] = EnumDevices};
    static Input input = {vtbl};
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");   // SDL has no window here; the game reads the focus itself
    if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
        re_Log("input: no joysticks: %s", SDL_GetError());
    sdl_InitTestPad();
    return &input;
}

#ifndef _WIN32
s32 WINAPI DirectInputCreateA(void* instance, u32 version, void** out, void* outer)
{
    (void)instance, (void)version, (void)outer;
    *out = sdl_JoystickInput();
    return DI_OK_;
}
#endif
