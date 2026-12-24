// The virtual controller: joystick, mouse and keyboard merged into 3 analog axes and 24 actions.
// ghidra: 81
#pragma once
#include "gsys/input.h"

// Actions of the controls (Ctrl_IsActionPressed)
enum { ACT_BRAKE = 9, ACT_BOOST = 0xc, ACT_FIRE = 0xd, ACT_SECONDARY = 0xe, ACT_VIEW = 0x10, ACT_SPECIAL = 0x11 };

// Input device types: the first index of the binding, axis and timer tables.
typedef enum CtrlDevice {
    CTRL_JOYSTICK                = 0,
    CTRL_MOUSE                   = 1,
    CTRL_KEYBOARD                = 2
} CtrlDevice;

typedef enum CtrlLimits {
    CTRL_DEVICES                 = 3,
    CTRL_ACTIONS                 = 24,
    CTRL_AXES                    = 3,
    CTRL_TIMERS                  = 6,
    CTRL_PAD_TYPES               = 3
} CtrlLimits;

// The other actions; the index in the bindings. The menu calls ACT_BOOST "thrust", ACT_VIEW "roll" and ACT_SPECIAL
// "tight turn". It names those that it lets the player bind; the others
// are named as in Rogue Squadron and have no key here.
enum CraftAction {
    ACT_PAUSE          = 0,
    ACT_NEXT_VIEW      = 1,     // "switch view"
    ACT_REAR_VIEW      = 2,
    ACT_LOOK           = 3,
    ACT_VIEW_SLOT_A    = 4,     // 4 to 6: one of the views at once
    ACT_VIEW_SLOT_B    = 5,
    ACT_VIEW_SLOT_C    = 6,
    ACT_MENU_UP        = 7,
    ACT_MENU_DOWN      = 8,
    ACT_FIRE_MODE      = 0xf,
    ACT_LEFT           = 0x12,  // the stick on the keyboard
    ACT_RIGHT          = 0x13,
    ACT_DOWN           = 0x14,  // "craft down"
    ACT_UP             = 0x15   // "craft up"
};

// The settings of one device type, as the options store them.
typedef union CtrlSettings {
    u16 binds[24];          // actions, or the axis map (3)
    u8  bytes[48];          // options: [0] [2] [4] invert, [6] force feedback (u16), [8] mouse sensitivity
} CtrlSettings;

void __cdecl Ctrl_ClearReservedKeys(void);
void __cdecl Ctrl_SetFixedKeys(void);
void __cdecl Ctrl_SetDefaultBindings(void);
void __fastcall Ctrl_ResetDevice(u32 device);
void __fastcall Ctrl_SetActionBinds(u32 device, const u16* binds);
void __fastcall Ctrl_SetAxisMap(u32 device, const u16* map);
void __fastcall Ctrl_SetInvert(u32 device, u8 a, u8 b, u8 c);
s32 __fastcall Ctrl_MouseRangeFor(u8 sensitivity);
void __fastcall Ctrl_SetMouseRange(s32 range);
void __fastcall Ctrl_SetForceFeedback(u16 on);
void __fastcall Ctrl_ApplyOptions(u32 device, const u8* options);
void __cdecl Ctrl_LoadSettings(void);
void __cdecl Ctrl_Init(void);
void __stdcall Ctrl_Update(f32 dt);
void __fastcall Ctrl_DecayMouseAxis(s16 delta, f32* accum, f32 dt, f32* timer);
s32 __fastcall Ctrl_ButtonBitIndex(u32 mask);
u32 __fastcall Ctrl_IsActionPressed(s32 device, u32 action);
f32 __fastcall Ctrl_GetHeldTime(u32 unused, u32 action);
void __fastcall Ctrl_SetHeldTime(u32 unused, u32 action, s32 value);
void __fastcall Ctrl_PressAction(u32 unused, u32 action);
u8 __fastcall Ctrl_ReleaseAction(u32 unused, u32 action);
void* __fastcall Ctrl_GetAxisPtr(u32 device, u32 axis);
s16 __fastcall Ctrl_GetAxis(u32 device, u32 axis);
u8 __fastcall Ctrl_IsAxisActive(u32 device, u32 axis);
s32 __fastcall Ctrl_IsJoyButtonPressed(u32 device, u32 mask);
u16 __cdecl Ctrl_GetPovButtons(void);
void __cdecl Ctrl_DetectPovs(void);
void __cdecl Ctrl_CheckToggleKeys(void);
void __cdecl Ctrl_SelectRegistryJoystick(void);
s32 __fastcall Ctrl_FindPadType(const char* name);
void __fastcall Ctrl_SetPadDefaults(u32 joystick);
void __cdecl Ctrl_Nop(void);
void __cdecl Ctrl_LatchInputs(void);
void __cdecl Ctrl_UpdateLatches(void);
