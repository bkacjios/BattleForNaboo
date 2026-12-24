// What the menus read from the keyboard, the mouse and the joystick.
// ghidra: 96
#pragma once
#include "gsys/input.h"

/* Bits of Input_ReadDevices. */
enum {
    MENU_SPACE       = 0x000001,
    KEY_RIGHT        = 0x000100,    /* the direction keys as such; MENU_ is for those of all devices */
    KEY_LEFT         = 0x000200,
    KEY_DOWN         = 0x000400,
    KEY_UP           = 0x000800,
    MENU_START       = 0x001000,
    MENU_CANCEL      = 0x004000,    /* Escape, right mouse button */
    MENU_CONFIRM     = 0x008000,    /* Enter, left mouse button */
    MENU_DOWN        = 0x100000,
    MENU_UP          = 0x200000,
    MENU_RIGHT       = 0x400000,
    MENU_LEFT        = 0x800000
};

/* Results of the Bind_Read functions besides a button or an axis. */
enum {
    BIND_BUTTON_CLEAR = 0x10, BIND_BUTTON_NONE = 0x11,
    BIND_AXIS_CLEAR = 7, BIND_AXIS_NONE = 8,
    BIND_KEY_CLEAR = 0, BIND_KEY_NONE = 0xff
};

void __cdecl Input_ClearQueue(void);
u8 __fastcall Input_HasPad(u8 player);
void __cdecl Input_Poll(void);
u32 __fastcall Input_Buttons(u32 player);
u32 __fastcall Input_ReadDevices(u8 player);
void __fastcall Input_ClearButtons(u32 player, u32 buttons, u8 alsoHeld);
void __fastcall Input_WaitRelease(u8 player);
f32 __cdecl Input_JoystickX(void);
f32 __cdecl Input_JoystickY(void);

void __cdecl Bind_StartJoystick(void);
void __cdecl Bind_StartMouse(void);
void __cdecl Bind_StartKeyboard(void);
u32 __cdecl Bind_NewJoyButtons(void);
u32 __fastcall Bind_FirstButton(u32 buttons);
s16 __fastcall Joy_GetAxis(const GsysJoystickState* joy, u32 axis);
void __fastcall Joy_SetAxis(GsysJoystickState* joy, u32 axis, s16 value);
u32 __fastcall Bind_AxisMoved(u32 axis);
u32 __cdecl Bind_MovedAxes(void);
u32 __fastcall Bind_LargestAxis(u32 axes);
u32 __fastcall Bind_FirstMouseAxis(u32 axes);
u32 __cdecl Bind_NewMouseButtons(void);
u32 __cdecl Bind_MovedMouseAxes(void);
u32 __cdecl Bind_NewKey(void);
u8 __cdecl Bind_CancelPressed(void);
u8 __cdecl Bind_ClearPressed(void);
u8 __cdecl Bind_ConfirmPressed(void);
u32 __cdecl Bind_ReadJoyButton(void);
u32 __cdecl Bind_ReadJoyAxis(void);
u32 __cdecl Bind_ReadMouseButton(void);
u32 __cdecl Bind_ReadMouseAxis(void);
u32 __cdecl Bind_ReadKey(void);
