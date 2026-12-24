// Input of the menus: the devices as one set of buttons, and waiting for a key, button or axis to assign to an action.
// Joystick axes are numbered as in the settings: 1 x, 2 y, 3 z, 4 rx, 5 ry, 6 rz, 7 the first hat.
#include "re/hook.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "main/controller.h"
#include "pc/pad.h"

#include <math.h>
#include <string.h>

typedef struct MenuButton { u32 menu, joystick; } MenuButton;
typedef struct PadInput { u8 unk_00[4]; u8 valid; u8 unk_05; } PadInput;

#ifdef RE_64
u32 __stdcall timeGetTime(void);
#define game_timeGetTime    timeGetTime
#else
typedef u32 (__stdcall* TimeGetTimeFn)(void);
#define game_timeGetTime    RE_GLOBAL(0x0062B838, TimeGetTimeFn)     // import of the EXE
#endif

#define g_Joystick          RE_GLOBAL(0x0055E0C8, u8)
#define g_JoystickEnabled   RE_GLOBAL(0x00533260, u8)
#define g_JoyStates         RE_ARRAY(0x005433A8, GsysJoystickState)
#define g_KeyState          RE_GLOBAL(0x00542A20, GsysKeyboardState)
#define g_Mouse             RE_GLOBAL(0x00542F58, GsysMouseState)
#define g_PadInputs         RE_ARRAY(0x00542D38, PadInput)              // [4]
#define g_InputLocked       RE_GLOBAL(0x00543080, u8)
#define g_JoyMenuButtons    RE_ARRAY(0x0052BDCC, MenuButton)            // [8]
#define g_MenuPressed       RE_ARRAY(0x00555700, u32)                   // [4] players: since the last poll
#define g_MenuHeld          RE_ARRAY(0x00555A30, u32)                   // [4]
#define g_MouseStepX        RE_GLOBAL(0x00555AB0, u32)                  // time of the last step, 0 = may step
#define g_MouseStepY        RE_GLOBAL(0x00555AB4, u32)
#define g_BindMouse         RE_GLOBAL(0x00555710, GsysMouseState)       // the devices when last looked at
#define g_BindCancelHeld    RE_GLOBAL(0x00555720, u8)
#define g_BindKeys          RE_GLOBAL(0x00555728, GsysKeyboardState)
#define g_BindConfirmHeld   RE_GLOBAL(0x00555A2C, u8)
#define g_BindClearHeld     RE_GLOBAL(0x00555A2D, u8)
#define g_BindJoysticks     RE_ARRAY(0x00555A40, GsysJoystickState)     // [4]
#define g_BindMouseTime     RE_ARRAY(0x00555AB8, u32)                   // [3] axes: time of the last movement

enum { DIK_ESC = 0x01, DIK_ENTER = 0x1c, DIK_SHIFT_L = 0x2a, DIK_SHIFT_R = 0x36, DIK_SPACEBAR = 0x39, DIK_KEYPAD_ENTER = 0x9c,
       DIK_CURSOR_UP = 0xc8, DIK_CURSOR_LEFT = 0xcb, DIK_CURSOR_RIGHT = 0xcd, DIK_CURSOR_DOWN = 0xd0, DIK_DEL = 0xd3 };

void __cdecl Input_ClearQueue(void)
{
    for (u32 i = 0; i < 4; i++) {
        g_MenuHeld[i] = 0;
        g_MenuPressed[i] = 0;
    }
}
RE_HOOK(0x004AEA80, Input_ClearQueue);

// Never on the PC, where the pads are only cleared.
u8 __fastcall Input_HasPad(u8 player)
{
    return g_PadInputs[player].valid == 1;
}
RE_HOOK(0x004AEAD0, Input_HasPad);

void __cdecl Input_Poll(void)
{
    if (g_InputLocked)
        return;
    for (u32 i = 0; i < 4; i++) {
        const u32 now = Input_ReadDevices(i);
        const u32 before = g_MenuHeld[i];
        g_MenuHeld[i] = now;
        g_MenuPressed[i] = ~before & now;
    }
#ifdef RE_ENHANCEMENTS
    pointer_Poll(g_MenuHeld[0], &g_MenuPressed[0]);
#endif
}
RE_HOOK(0x004AEB00, Input_Poll);

u32 __fastcall Input_Buttons(u32 player)
{
    return g_MenuPressed[player & 0xff];
}
RE_HOOK(0x004AEB50, Input_Buttons);

// A mouse axis may step again half a second after its last step.
static void ExpireStep(u32* time)
{
    if (*time != 0 && fabsl((long double)(game_timeGetTime() - *time)) > 500.0)
        *time = 0;
}

// The same for all players. The mouse works as cursor keys.
u32 __fastcall Input_ReadDevices(u8 player)
{
    u32 buttons = 0;
    const GsysJoystickState* joy = &g_JoyStates[g_Joystick];
    if (joy->valid == 1) {
        for (u32 i = 0; i < 8; i++)
            if (joy->buttons & g_JoyMenuButtons[i].joystick)
                buttons |= g_JoyMenuButtons[i].menu;
        if (joy->x < -512)
            buttons |= MENU_LEFT;
        if (joy->x > 512)
            buttons |= MENU_RIGHT;
        if (joy->y < -512)
            buttons |= MENU_UP;
        if (joy->y > 512)
            buttons |= MENU_DOWN;
    }
#ifdef RE_ENHANCEMENTS
    buttons |= pad_MenuButtons();
#endif
    if (g_KeyState.valid == 1) {
        const u8* keys = g_KeyState.keys;
        if (keys[DIK_ENTER] || keys[DIK_KEYPAD_ENTER])
            buttons |= MENU_CONFIRM;
        if (keys[DIK_ESC])
            buttons |= MENU_CANCEL;
        if (keys[DIK_SPACEBAR])
            buttons |= MENU_SPACE;
        if (keys[DIK_CURSOR_LEFT])
            buttons |= MENU_LEFT;
        if (keys[DIK_CURSOR_RIGHT])
            buttons |= MENU_RIGHT;
        if (keys[DIK_CURSOR_DOWN])
            buttons |= MENU_DOWN;
        if (keys[DIK_CURSOR_UP])
            buttons |= MENU_UP;
    }
    if (g_Mouse.valid == 1) {
        if (g_Mouse.buttons & 1)
            buttons |= MENU_CONFIRM;
        if (g_Mouse.buttons & 2)
            buttons |= MENU_CANCEL;
#ifndef RE_ENHANCEMENTS                         // there moving the mouse only moves the pointer
        ExpireStep(&g_MouseStepX);
        ExpireStep(&g_MouseStepY);
        if (fabsl((long double)g_Mouse.dx) > 30.0 && g_MouseStepX == 0) {
            g_MouseStepX = game_timeGetTime();
            if (g_Mouse.dx < -30)
                buttons |= MENU_LEFT;
            else if (g_Mouse.dx > 30)
                buttons |= MENU_RIGHT;
        }
        if (fabsl((long double)g_Mouse.dy) > 30.0 && g_MouseStepY == 0) {
            g_MouseStepY = game_timeGetTime();
            if (g_Mouse.dy < -30)
                buttons |= MENU_UP;
            if (g_Mouse.dy > 30)
                buttons |= MENU_DOWN;
        }
#endif
    }
    return buttons;
}
RE_HOOK(0x004AEB70, Input_ReadDevices);

// With "alsoHeld" a button that is still down counts as pressed again at the next poll.
void __fastcall Input_ClearButtons(u32 player, u32 buttons, u8 alsoHeld)
{
    g_MenuPressed[player & 0xff] &= ~buttons;
    if (alsoHeld)
        g_MenuHeld[player & 0xff] &= ~buttons;
}
RE_HOOK(0x004AEE60, Input_ClearButtons);

void __fastcall Input_WaitRelease(u8 player)
{
    while (Input_ReadDevices(player) & 0xffff)
        gsys_PollInput();
}
RE_HOOK(0x004AEEA0, Input_WaitRelease);

f32 __cdecl Input_JoystickX(void)
{
    return g_JoyStates[g_Joystick].x * 0.0009765625f;
}
RE_HOOK(0x004AEEE0, Input_JoystickX);

f32 __cdecl Input_JoystickY(void)
{
    return g_JoyStates[g_Joystick].y * 0.0009765625f;
}
RE_HOOK(0x004AEF20, Input_JoystickY);

static u8 ClearKeysDown(void)
{
    return (g_KeyState.keys[DIK_SHIFT_L] || g_KeyState.keys[DIK_SHIFT_R]) && g_KeyState.keys[DIK_DEL];
}

static void StartKeys(void)
{
    g_BindCancelHeld = g_KeyState.keys[DIK_ESC] != 0;
    g_BindClearHeld = ClearKeysDown();
    g_BindConfirmHeld = g_KeyState.keys[DIK_ENTER] != 0;
}

void __cdecl Bind_StartJoystick(void)
{
    const u32 i = g_Joystick;
    if (g_JoyStates[i].valid == 1)
        g_JoystickEnabled = 1;
    g_BindJoysticks[i] = g_JoyStates[i];
    StartKeys();
}
RE_HOOK(0x004AEF60, Bind_StartJoystick);

void __cdecl Bind_StartMouse(void)
{
    g_BindMouse = g_Mouse;
    StartKeys();
}
RE_HOOK(0x004AF020, Bind_StartMouse);

void __cdecl Bind_StartKeyboard(void)
{
    g_BindKeys = g_KeyState;
    StartKeys();
}
RE_HOOK(0x004AF0C0, Bind_StartKeyboard);

u32 __cdecl Bind_NewJoyButtons(void)
{
    const u32 i = g_Joystick;
    const u32 now = Ctrl_GetPovButtons() | g_JoyStates[i].buttons;
    const u32 pressed = ~g_BindJoysticks[i].buttons & now;
    g_BindJoysticks[i].buttons = now;
    return pressed;
}
RE_HOOK(0x004AF140, Bind_NewJoyButtons);

// The lowest button, counted from 1. Quirk: button 32 is not found.
u32 __fastcall Bind_FirstButton(u32 buttons)
{
    if (buttons != 0)
        for (u32 i = 0; i < 31; i++)
            if (buttons & 1u << i)
                return i + 1;
    return 0;
}
RE_HOOK(0x004AF190, Bind_FirstButton);

s16 __fastcall Joy_GetAxis(const GsysJoystickState* joy, u32 axis)
{
    if (joy->valid != 1)
        return 0;
    switch (axis) {
    case 1: return joy->x;
    case 2: return joy->y;
    case 3: return joy->z;
    case 4: return joy->rx;
    case 5: return joy->ry;
    case 6: return joy->rz;
    case 7: return joy->pov[0];
    }
    return 0;
}
RE_HOOK(0x004AF1C0, Joy_GetAxis);

void __fastcall Joy_SetAxis(GsysJoystickState* joy, u32 axis, s16 value)
{
    switch (axis) {
    case 1: joy->x = value; break;
    case 2: joy->y = value; break;
    case 3: joy->z = value; break;
    case 4: joy->rx = value; break;
    case 5: joy->ry = value; break;
    case 6: joy->rz = value; break;
    case 7: joy->pov[0] = value; break;
    }
}
RE_HOOK(0x004AF240, Joy_SetAxis);

// The axis itself when it is off its centre and has moved since the last call, else 0.
u32 __fastcall Bind_AxisMoved(u32 axis)
{
    const u32 i = g_Joystick;
    if (g_JoyStates[i].valid != 1)
        return 0;
    const s16 now = Joy_GetAxis(&g_JoyStates[i], axis);
    const s16 before = Joy_GetAxis(&g_BindJoysticks[i], axis);
    Joy_SetAxis(&g_BindJoysticks[i], axis, now);
    const long double value = (long double)now * 0.0009765625f;
    if (fabsl(value) > (double)0.015f && fabsl(value - (long double)before * 0.0009765625f) > (double)0.015f)
        return axis;
    return 0;
}
RE_HOOK(0x004AF2E0, Bind_AxisMoved);

// Bit n: axis n.
u32 __cdecl Bind_MovedAxes(void)
{
    if (g_JoyStates[g_Joystick].valid != 1)
        return 0;
    u32 axes = 0;
    for (u32 axis = 1; axis <= 7; axis++)
        axes |= 1u << Bind_AxisMoved(axis);
    return axes & ~1u;
}
RE_HOOK(0x004AF3F0, Bind_MovedAxes);

u32 __fastcall Bind_LargestAxis(u32 axes)
{
    if (axes == 0)
        return 0;
    u32 best = 0, largest = 0;
    for (u32 axis = 1; axis <= 7; axis++) {
        if (!(axes & 1u << axis))
            continue;
        const s32 value = Joy_GetAxis(&g_JoyStates[g_Joystick], axis);
        const s16 size = value < 0 ? -value : value;
        if ((u32)size > largest) {
            largest = size;
            best = axis;
        }
    }
    return best;
}
RE_HOOK(0x004AF4E0, Bind_LargestAxis);

u32 __fastcall Bind_FirstMouseAxis(u32 axes)
{
    for (u32 axis = 1; axis <= 7; axis++)
        if (axes & 1u << axis)
            return axis;
    return 0;
}
RE_HOOK(0x004AF570, Bind_FirstMouseAxis);

u32 __cdecl Bind_NewMouseButtons(void)
{
    const u32 pressed = ~g_BindMouse.buttons & g_Mouse.buttons;
    g_BindMouse.buttons = g_Mouse.buttons;
    return pressed;
}
RE_HOOK(0x004AF5E0, Bind_NewMouseButtons);

// Bit n: axis n, 3 is the wheel.
u32 __cdecl Bind_MovedMouseAxes(void)
{
    u32 axes = 0;
    if (g_Mouse.valid == 1) {
        const s32 moves[3] = { g_Mouse.dx, g_Mouse.dy, g_Mouse.dz };
        for (u32 i = 0; i < 3; i++)
            ExpireStep(&g_BindMouseTime[i]);
        for (u32 i = 0; i < 3; i++) {
            if (fabsl((long double)moves[i]) > 30.0 && g_BindMouseTime[i] == 0) {
                g_BindMouseTime[i] = game_timeGetTime();
                axes |= 2u << i;
            }
        }
    }
    return axes;
}
RE_HOOK(0x004AF620, Bind_MovedMouseAxes);

// Any key but Shift; 0 = none.
u32 __cdecl Bind_NewKey(void)
{
    for (u32 i = 0; i < 256; i++) {
        const u8 now = g_KeyState.keys[i];
        const u8 pressed = !g_BindKeys.keys[i] && now;
        g_BindKeys.keys[i] = now;
        if (i != DIK_SHIFT_L && i != DIK_SHIFT_R && pressed)
            return i;
    }
    return 0;
}
RE_HOOK(0x004AF7B0, Bind_NewKey);

u8 __cdecl Bind_CancelPressed(void)
{
    if (g_KeyState.keys[DIK_ESC])
        return !g_BindCancelHeld;
    g_BindCancelHeld = 0;
    return 0;
}
RE_HOOK(0x004AF830, Bind_CancelPressed);

// Shift and Delete.
u8 __cdecl Bind_ClearPressed(void)
{
    return ClearKeysDown() && !g_BindClearHeld;
}
RE_HOOK(0x004AF860, Bind_ClearPressed);

u8 __cdecl Bind_ConfirmPressed(void)
{
    if (g_KeyState.keys[DIK_ENTER])
        return !g_BindConfirmHeld;
    g_BindConfirmHeld = 0;
    return 0;
}
RE_HOOK(0x004AF8A0, Bind_ConfirmPressed);

u32 __cdecl Bind_ReadJoyButton(void)
{
    Bind_CancelPressed();
    if (Bind_ClearPressed())
        return BIND_BUTTON_CLEAR;
    const u32 buttons = Bind_NewJoyButtons();
    return buttons != 0 ? Bind_FirstButton(buttons) - 1 : BIND_BUTTON_NONE;
}
RE_HOOK(0x004AF8D0, Bind_ReadJoyButton);

u32 __cdecl Bind_ReadJoyAxis(void)
{
    Bind_CancelPressed();
    if (Bind_ClearPressed())
        return BIND_AXIS_CLEAR;
    const u32 axes = Bind_MovedAxes();
    return axes != 0 ? Bind_LargestAxis(axes) - 1 : BIND_AXIS_NONE;
}
RE_HOOK(0x004AF910, Bind_ReadJoyAxis);

u32 __cdecl Bind_ReadMouseButton(void)
{
    Bind_CancelPressed();
    if (Bind_ClearPressed())
        return BIND_BUTTON_CLEAR;
    const u32 buttons = Bind_NewMouseButtons();
    return buttons != 0 ? Bind_FirstButton(buttons) - 1 : BIND_BUTTON_NONE;
}
RE_HOOK(0x004AF950, Bind_ReadMouseButton);

u32 __cdecl Bind_ReadMouseAxis(void)
{
    Bind_CancelPressed();
    if (Bind_ClearPressed())
        return BIND_AXIS_CLEAR;
    const u32 axes = Bind_MovedMouseAxes();
    return axes != 0 ? Bind_FirstMouseAxis(axes) - 1 : BIND_AXIS_NONE;
}
RE_HOOK(0x004AF990, Bind_ReadMouseAxis);

// A scan code. Shift counts when it is released, as with Delete it clears the key.
u32 __cdecl Bind_ReadKey(void)
{
    Bind_CancelPressed();
    if (Bind_ClearPressed())
        return BIND_KEY_CLEAR;
    const u8 left = g_BindKeys.keys[DIK_SHIFT_L];
    if ((left || g_BindKeys.keys[DIK_SHIFT_R]) && !g_KeyState.keys[DIK_SHIFT_L] && !g_KeyState.keys[DIK_SHIFT_R])
        return left ? DIK_SHIFT_L : DIK_SHIFT_R;
    const u32 key = Bind_NewKey();
    return key != 0 ? key : BIND_KEY_NONE;
}
RE_HOOK(0x004AF9D0, Bind_ReadKey);
