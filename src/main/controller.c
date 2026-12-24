// The virtual controller.
//
// Every frame Ctrl_Update turns the three devices into three analog axes (y, x, z, each -1..1) and keeps, for each of 24
// actions per device, how long it has been held. An action is bound to joystick buttons (0-31, but 16 bits), mouse
// buttons, or three keys. Joystick and mouse input can be switched off with Ctrl+J and Ctrl+M.
#include "re/hook.h"
#include "craft/craft_vars.h"
#include "craft/players.h"
#include "main/controller.h"
#include "pc/pc_registry.h"
#include "pc/pad.h"
#include "main/game_flags.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <objbase.h>

typedef u16 CtrlBindRow[CTRL_ACTIONS];
typedef u16 CtrlAxisRow[CTRL_AXES];
typedef f32 CtrlTimeRow[CTRL_ACTIONS];
typedef f32 CtrlAnalogRow[CTRL_AXES];      // y, x, z
typedef f32 CtrlTimerRow[CTRL_TIMERS];

#define g_JoystickEnabled RE_GLOBAL(0x00533260, u8)
#define g_MouseEnabled    RE_GLOBAL(0x00533261, u8)
#define g_KeyboardEnabled RE_GLOBAL(0x00533262, u8)
#define g_MouseRange      RE_ARRAY(0x00533264, s32)      // [3] mouse travel for a full deflection, per axis
#define g_Keyboard        ((GsysKeyboardState*)RE_IMAGE_PTR(*RE_IMAGE(0x00533270, u32)))     // &g_KeyState
RE_VAR(0x00533404, const char* [CTRL_PAD_TYPES], g_PadNames);     // pads with their own default bindings
RE_VAR_DATA(0x00533404, 0xc, const char* [CTRL_PAD_TYPES], g_PadNames,
{
    "DirectPad Pro Controller", "WingMan RumblePad", "Interact Gaming Device",
});
#define g_PadBinds        RE_ARRAY(0x00533410, CtrlBindRow)
#define g_KeyState        RE_GLOBAL(0x00542A20, GsysKeyboardState)
#define g_Mouse           RE_GLOBAL(0x00542F58, GsysMouseState)
#define g_JoyStates       RE_ARRAY(0x005433A8, GsysJoystickState)
#define g_JoyInfo         RE_ARRAY(0x005424FC, GsysJoystickInfo)
#define g_LoopMode        RE_GLOBAL(0x00543858, u32)
#define g_Timers          RE_ARRAY(0x0055D840, CtrlTimerRow)
#define g_Analog          RE_ARRAY(0x0055D888, CtrlAnalogRow)
#define g_Unk_55d830      RE_ARRAY(0x0055D830, u32)
#define g_MousePrevButtons RE_GLOBAL(0x0055D83C, u8)
#define g_KeysPrev        RE_ARRAY(0x0055D8B1, u8)       // [256]
#define g_JoyLatch        RE_GLOBAL(0x0055DBB4, u32)     // buttons to ignore until released
#define g_VirtualButtons  RE_ARRAY(0x0055DBB8, u16)      // [CTRL_DEVICES], pressed by the game
#define g_KeyLatch        RE_ARRAY(0x0055DCE0, u32)      // [CTRL_ACTIONS]
#define g_AxisMaps        RE_ARRAY(0x0055DD40, CtrlAxisRow)    // 1 x, 2 y, 3 z, 4 rx, 5 ry, 6 rz, 7 pov
#define g_Binds           RE_ARRAY(0x0055DD54, CtrlBindRow)    // [CTRL_DEVICES]; the keyboard has 3 rows
#define g_KeyBinds        RE_ARRAY(0x0055DDB4, CtrlBindRow)    // [3] scan codes
#define g_VirtualKeys     RE_ARRAY(0x0055DE44, u16)      // [CTRL_ACTIONS]
#define g_HeldTime        RE_ARRAY(0x0055DE74, CtrlTimeRow)    // [CTRL_DEVICES]; the keyboard has 3 rows
#define g_KeyHeldTime     RE_ARRAY(0x0055DF34, CtrlTimeRow)    // [3]
#define g_MouseLatch      RE_GLOBAL(0x0055E054, u32)
#define g_JoyPrevButtons  RE_ARRAY(0x0055E058, u32)
#define g_AxisCopy        RE_ARRAY(0x0055E05C, s16)      // [6]
#define g_Joystick        RE_GLOBAL(0x0055E0C8, u8)      // the selected one
#define g_JoyInvert       RE_ARRAY(0x0055E0CC, u8)       // [3]
#define g_MouseInvert     RE_ARRAY(0x0055E0D0, u8)       // [3]
#define g_KeyAxisX        RE_GLOBAL(0x0055E0D4, f32)
#define g_KeyAxisY        RE_GLOBAL(0x0055E0D8, f32)
#define g_MouseAccum      RE_ARRAY(0x0055E0DC, f32)      // [3]
#define g_MouseDecay      RE_ARRAY(0x0055E0E8, f32)      // [3]
#define g_ToggleHeld      RE_GLOBAL(0x0055E0F4, u8)

RE_FUNC(0x00505A37, int, __cdecl, crt_toupper, (int c));
RE_FUNC(0x0050596A, int, __cdecl, crt_atoi, (const char* s));
RE_FUNC(0x004B8F20, void, __fastcall, Options_GetActionBinds, (u32 device, CtrlSettings* out));
RE_FUNC(0x004B9070, void, __fastcall, Options_GetAxisMap, (u32 device, CtrlSettings* out));
RE_FUNC(0x004B91A0, void, __fastcall, Options_GetControlOptions, (u32 device, CtrlSettings* out));

void __cdecl Ctrl_ClearReservedKeys(void)
{
    g_KeyBinds[0][22] = 0;
    g_KeyBinds[0][23] = 0;
}
RE_HOOK(0x004F07D0, Ctrl_ClearReservedKeys);

// Keys that the options cannot change: Esc and F1-F3.
void __cdecl Ctrl_SetFixedKeys(void)
{
    g_KeyBinds[0][0] = 1;
    g_KeyBinds[0][4] = 0x3B;
    g_KeyBinds[0][5] = 0x3C;
    g_KeyBinds[0][6] = 0x3D;
}
RE_HOOK(0x004F07F0, Ctrl_SetFixedKeys);

void __cdecl Ctrl_SetDefaultBindings(void)
{
    g_Binds[0][12] = 1;
    g_Binds[0][13] = 2;
    g_Binds[0][9] = 4;
    g_Binds[0][16] = 0x100;
    g_Binds[0][17] = 0x10;
    g_Binds[0][0] = 0x20;
    g_Binds[0][14] = 0x200;
    g_Binds[0][1] = 8;
    for (int i = 0; i < CTRL_DEVICES; i++) {
        g_AxisMaps[i][0] = 2;
        g_AxisMaps[i][1] = 1;
        g_AxisMaps[i][2] = 3;
    }
    g_Binds[1][13] = 1;
    g_Binds[1][12] = 2;
    g_Binds[1][14] = 0;
    g_KeyBinds[0][18] = 0xCB;
    g_KeyBinds[0][19] = 0xCD;
    g_KeyBinds[0][20] = 0xC8;
    g_KeyBinds[0][21] = 0xD0;
    g_KeyBinds[0][13] = 0x39;
    g_KeyBinds[0][14] = 0x38;
    g_KeyBinds[0][12] = 0x1E;
    g_KeyBinds[0][9] = 0x2C;
    g_KeyBinds[0][17] = 0x9D;
    g_KeyBinds[0][0] = 1;
    g_KeyBinds[0][4] = 2;
    g_KeyBinds[0][5] = 3;
    g_KeyBinds[0][6] = 4;
}
RE_HOOK(0x004F0830, Ctrl_SetDefaultBindings);

// Forgets all input of a device.
void __fastcall Ctrl_ResetDevice(u32 device)
{
    switch (device) {
    case CTRL_JOYSTICK: {
        GsysJoystickState* joy = &g_JoyStates[g_Joystick];
        for (int i = 0; i < 6; i++)
            g_AxisCopy[i] = 0;
        joy->x = 0;
        joy->y = 0;
        joy->z = 0;
        joy->rx = 0;
        joy->ry = 0;
        joy->rz = 0;
        joy->buttons = 0;
        g_JoyPrevButtons[0] = g_VirtualButtons[CTRL_JOYSTICK];
        break;
    }
    case CTRL_MOUSE:
        g_Mouse.dx = 0;
        g_Mouse.dy = 0;
        g_Mouse.dz = 0;
        g_Mouse.buttons = 0;
        g_MousePrevButtons = (u8)g_VirtualButtons[CTRL_MOUSE];
        g_Unk_55d830[0] = 0;
        g_Unk_55d830[1] = 0;
        g_Unk_55d830[2] = 0;
        break;
    case CTRL_KEYBOARD:
        for (int i = 0; i < CTRL_ACTIONS; i++) {
            u16 key = g_KeyBinds[0][i];
            g_KeyState.keys[key] = 0;
            g_KeysPrev[key] = 0;
        }
        break;
    }
    for (int i = 0; i < CTRL_AXES; i++)
        g_Analog[device][i] = 0.0f;
    for (int i = 0; i < CTRL_TIMERS; i++)
        g_Timers[device][i] = 0.0f;
    memset(g_HeldTime[device], 0, sizeof(CtrlTimeRow));
}
RE_HOOK(0x004F0620, Ctrl_ResetDevice);

void __fastcall Ctrl_SetActionBinds(u32 device, const u16* binds)
{
    if (binds == NULL) {
        memset(g_Binds[device], 0, sizeof(CtrlBindRow));
        return;
    }
    for (int i = 0; i < CTRL_ACTIONS; i++)
        g_Binds[device][i] = binds[i];
}
RE_HOOK(0x004F0970, Ctrl_SetActionBinds);

void __fastcall Ctrl_SetAxisMap(u32 device, const u16* map)
{
    if (map == NULL) {
        memset(g_AxisMaps[device], 0, sizeof(CtrlAxisRow));
        return;
    }
    for (int i = 0; i < CTRL_AXES; i++)
        g_AxisMaps[device][i] = map[i];
}
RE_HOOK(0x004F09C0, Ctrl_SetAxisMap);

// Quirk: the second flag is stored inverted.
void __fastcall Ctrl_SetInvert(u32 device, u8 a, u8 b, u8 c)
{
    if (device == CTRL_JOYSTICK) {
        g_JoyInvert[0] = a;
        g_JoyInvert[1] = b == 0;
        g_JoyInvert[2] = c;
    } else if (device == CTRL_MOUSE) {
        g_MouseInvert[0] = a;
        g_MouseInvert[1] = b == 0;
        g_MouseInvert[2] = c;
    }
}
RE_HOOK(0x004F0A10, Ctrl_SetInvert);

// The mouse range for a sensitivity of 0-127: 300 down to 10.
s32 __fastcall Ctrl_MouseRangeFor(u8 sensitivity)
{
    s32 range = (s32)((1.0 - (s32)sensitivity * (double)0.007874016f) * 300.0);
    if (range < 10)
        range = 10;
    return range;
}
RE_HOOK(0x004F0A80, Ctrl_MouseRangeFor);

void __fastcall Ctrl_SetMouseRange(s32 range)
{
    g_MouseRange[0] = range;
    double part = range * (double)0.8f;
    g_MouseRange[1] = part > 0.0 ? (s32)(part + 0.5) : (s32)(part - 0.5);
    g_MouseRange[2] = range;
}
RE_HOOK(0x004F0AD0, Ctrl_SetMouseRange);

void __fastcall Ctrl_SetForceFeedback(u16 on)
{
    if (gsys_GetJoystickCount() == 0)
        return;
    if (g_JoyInfo[g_Joystick].forceFeedback != 0)
        gsys_FFSetDisabled(on == 0);
    else
        gsys_FFSetDisabled(1);
}
RE_HOOK(0x004F0B50, Ctrl_SetForceFeedback);

void __fastcall Ctrl_ApplyOptions(u32 device, const u8* options)
{
    if (options == NULL)
        return;
    if (device == CTRL_JOYSTICK) {
        Ctrl_SetInvert(CTRL_JOYSTICK, options[0], options[2], options[4]);
        Ctrl_SetForceFeedback(*(const u16*)(options + 6));
    } else if (device == CTRL_MOUSE) {
        Ctrl_SetInvert(CTRL_MOUSE, options[0], options[2], options[4]);
        Ctrl_SetMouseRange(Ctrl_MouseRangeFor(options[8]));
    }
}
RE_HOOK(0x004F0BA0, Ctrl_ApplyOptions);

#ifdef RE_ENHANCEMENTS
// Rogue Squadron's further keys for steering and firing: the number pad and IJKL. Here the original leaves their two rows
// empty. A key that the player uses for something else keeps that.
static void SetMoreKeys(void)
{
    static const struct { u8 action, keys[2]; } more[] = {
        {18, {0x4B, 0x24}}, {19, {0x4D, 0x26}},     // left and right: 4 and 6, J and L
        {20, {0x48, 0x17}}, {21, {0x50, 0x25}},     // as cursor up and down: 8 and 2, I and K
        {13, {0x52, 0x1D}}, {14, {0xB8, 0x9C}},     // fire: 0, left Ctrl; secondary weapon: right Alt, Enter
    };
    for (u32 i = 0; i < sizeof more / sizeof *more; i++)
        for (int row = 0; row < 2; row++) {
            const u16 key = more[i].keys[row];
            int used = 0;
            for (int a = 0; a < CTRL_ACTIONS; a++)
                used |= g_KeyBinds[0][a] == key;
            g_KeyBinds[1 + row][more[i].action] = used ? 0 : key;
        }
}
#endif

// Takes the bindings over from the game's options.
void __cdecl Ctrl_LoadSettings(void)
{
#ifdef RE_ENHANCEMENTS
    pad_UpdateUntouched();
#endif
    for (u32 i = 0; i < CTRL_DEVICES; i++) {
        g_VirtualButtons[i] = 0;
        Ctrl_ResetDevice(i);
    }
    memset(g_Binds[0], 0, sizeof(CtrlBindRow));
    Ctrl_SetDefaultBindings();
    Ctrl_SetPadDefaults(g_Joystick);
    for (u32 i = 0; i < CTRL_DEVICES; i++) {
        CtrlSettings s;
        Options_GetActionBinds(i, &s);
        Ctrl_SetActionBinds(i, s.binds);
        Options_GetAxisMap(i, &s);
        Ctrl_SetAxisMap(i, s.binds);
        Options_GetControlOptions(i, &s);
        Ctrl_ApplyOptions(i, s.bytes);
    }
#ifdef RE_ENHANCEMENTS
    pad_BindFixed(g_Binds[CTRL_JOYSTICK]);
#endif
    Ctrl_SetFixedKeys();
    if (g_GameConfig != NULL && (g_GameConfig->statusFlags & 8) == 8) {
        for (int i = 0; i < 3; i++)
            g_Binds[i][16] = 0;
    }
    Ctrl_ClearReservedKeys();
#ifdef RE_ENHANCEMENTS
    SetMoreKeys();
#endif
}
RE_HOOK(0x004F0C20, Ctrl_LoadSettings);

void __cdecl Ctrl_Init(void)
{
    g_Joystick = 0;
    g_JoystickEnabled = 0;
    Ctrl_SelectRegistryJoystick();
    g_KeyboardEnabled = 1;
    g_MouseEnabled = 1;
    for (u32 i = 0; i < CTRL_DEVICES; i++) {
        g_VirtualButtons[i] = 0;
        memset(g_Binds[i], 0, sizeof(CtrlBindRow));
        memset(g_AxisMaps[i], 0, sizeof(CtrlAxisRow));
        Ctrl_ResetDevice(i);
    }
}
RE_HOOK(0x004F0D30, Ctrl_Init);

static void RunDown(f32* timer, f32 dt)
{
    if (*timer > 0.0f)
        *timer -= dt;
}

// Moves a key axis towards target (-1, 0 or 1) at the given rate. On the way back it stops at 0.
static void RampKeyAxis(f32* axis, s32 target, f32 dt, double rate)
{
    f32 old = *axis;
    f32 want = (f32)target;
    s32 step = want == old ? 0 : 1;
    double dir = want > old ? 1.0 : -1.0;
    *axis = (f32)(dt * rate * step * dir + old);

    s32 newSign = *axis < 0.0f ? -1 : 1;
    s32 oldSign = old < 0.0f ? -1 : 1;
    s32 wantSign = want < 0.0f ? -1 : want > 0.0f ? 1 : oldSign;
    if (newSign != wantSign)
        *axis = 0.0f;
    else if (*axis < -1.0f)
        *axis = -1.0f;
    else if (*axis > 1.0f)
        *axis = 1.0f;
}

static bool AnyKey(int action)
{
    for (int row = 0; row < 3; row++) {
        if (g_KeyState.keys[g_KeyBinds[row][action]] != 0)
            return true;
    }
    return false;
}

static void ClampAxis(f32* v)
{
    if (*v < -1.0f)
        *v = -1.0f;
    else if (*v > 1.0f)
        *v = 1.0f;
    if (fabsf(*v) < 0.014999999664723873)
        *v = 0.0f;
}

void __stdcall Ctrl_Update(f32 dt)
{
    Ctrl_CheckToggleKeys();
    Ctrl_UpdateLatches();

    if (g_JoystickEnabled != 0 && g_JoyStates[g_Joystick].valid == 1) {
        GsysJoystickState* joy = &g_JoyStates[g_Joystick];
        u16 raw = Ctrl_GetPovButtons() | (u16)joy->buttons;
        u32 ignore = (g_VirtualButtons[CTRL_JOYSTICK] | g_JoyLatch) & g_JoyPrevButtons[0];
        g_JoyPrevButtons[0] = raw;
        joy->buttons = ~ignore & 0xFFFF & raw;
        joy->x = (s16)(s32)(joy->x * (g_JoyInvert[0] ? -1.0 : 1.0));
        joy->y = (s16)(s32)(joy->y * (g_JoyInvert[1] ? -1.0 : 1.0));
        joy->z = (s16)(s32)(joy->z * (g_JoyInvert[2] ? -1.0 : 1.0));
#ifdef RE_FIXES
        g_AxisCopy[0] = joy->x;
        g_AxisCopy[1] = joy->y;
        g_AxisCopy[2] = joy->z;
        g_AxisCopy[3] = joy->rx;
        g_AxisCopy[4] = joy->ry;
        g_AxisCopy[5] = joy->rz;
#else
        // Quirk: from the first joystick, whichever is selected.
        g_AxisCopy[0] = g_JoyStates[0].x;
        g_AxisCopy[1] = g_JoyStates[0].y;
        g_AxisCopy[2] = g_JoyStates[0].z;
        g_AxisCopy[3] = g_JoyStates[0].rx;
        g_AxisCopy[4] = g_JoyStates[0].ry;
        g_AxisCopy[5] = g_JoyStates[0].rz;
#endif
        g_Analog[CTRL_JOYSTICK][1] = Ctrl_GetAxis(CTRL_JOYSTICK, 1) * 0.0009765625f;
        g_Analog[CTRL_JOYSTICK][0] = Ctrl_GetAxis(CTRL_JOYSTICK, 0) * 0.0009765625f;
        g_Analog[CTRL_JOYSTICK][2] = Ctrl_GetAxis(CTRL_JOYSTICK, 2) * 0.0009765625f;

        f32* timers = g_Timers[CTRL_JOYSTICK];
        RunDown(&timers[0], dt);
        RunDown(&timers[1], dt);
        u16 axes = g_JoyInfo[g_Joystick].axisMask;
        if (axes & 0x04)
            RunDown(&timers[2], dt);
        if (axes & 0x08)
            RunDown(&timers[3], dt);
        if (axes & 0x10)
            RunDown(&timers[4], dt);
        if (axes & 0x20)
            RunDown(&timers[5], dt);

        for (int i = 0; i < CTRL_ACTIONS; i++) {
            if (raw & (1u << i))
                g_HeldTime[CTRL_JOYSTICK][i] = dt + g_HeldTime[CTRL_JOYSTICK][i];
            else
                g_HeldTime[CTRL_JOYSTICK][i] = 0.0f;
        }
    } else {
        Ctrl_ResetDevice(CTRL_JOYSTICK);
    }

    if (g_MouseEnabled != 0 && g_Mouse.valid == 1) {
        u8 raw = g_Mouse.buttons;
        u8 ignore = (u8)((g_VirtualButtons[CTRL_MOUSE] | g_MouseLatch) & g_MousePrevButtons);
        g_Mouse.buttons = (u8)~ignore & raw;
        g_MousePrevButtons = raw;
        if (g_Mouse.dx != 0)
            g_MouseAccum[0] = (f32)(g_Mouse.dx + (double)g_MouseAccum[0]);
        if (g_Mouse.dy != 0)
            g_MouseAccum[1] = (f32)(g_Mouse.dy + (double)g_MouseAccum[1]);
        if (g_Mouse.dz != 0)
            g_MouseAccum[2] = (f32)(g_Mouse.dz + (double)g_MouseAccum[2]);

        f32 scaled[CTRL_AXES];
        for (int i = 0; i < CTRL_AXES; i++) {
            f32 v = g_MouseAccum[i];
            s32 range = g_MouseRange[i];
            double clamped = v < -range ? -range : v > range ? range : v;
            g_MouseAccum[i] = (f32)clamped;
            scaled[i] = (f32)(clamped * (g_MouseInvert[i] ? -1.0 : 1.0) / range);
        }
        s16 axis = (s16)(g_AxisMaps[CTRL_MOUSE][1] - 1);
        if (axis >= 0)
            g_Analog[CTRL_MOUSE][1] = scaled[axis];
        axis = (s16)(g_AxisMaps[CTRL_MOUSE][0] - 1);
        if (axis >= 0)
            g_Analog[CTRL_MOUSE][0] = scaled[axis];
        axis = (s16)(g_AxisMaps[CTRL_MOUSE][2] - 1);
        if (axis >= 0)
            g_Analog[CTRL_MOUSE][2] = scaled[axis];

        Ctrl_DecayMouseAxis((s16)g_Mouse.dx, &g_MouseAccum[0], dt, &g_MouseDecay[0]);
        Ctrl_DecayMouseAxis((s16)g_Mouse.dy, &g_MouseAccum[1], dt, &g_MouseDecay[1]);
        Ctrl_DecayMouseAxis((s16)g_Mouse.dz, &g_MouseAccum[2], dt, &g_MouseDecay[2]);

        RunDown(&g_Timers[CTRL_MOUSE][0], dt);
        RunDown(&g_Timers[CTRL_MOUSE][1], dt);
        RunDown(&g_Timers[CTRL_MOUSE][2], dt);
        for (int i = 0; i < CTRL_ACTIONS; i++) {
            if (raw & (1u << i))
                g_HeldTime[CTRL_MOUSE][i] = dt + g_HeldTime[CTRL_MOUSE][i];
            else
                g_HeldTime[CTRL_MOUSE][i] = 0.0f;
        }
    } else {
        Ctrl_ResetDevice(CTRL_MOUSE);
        g_MouseAccum[2] = 0.0f;
        g_MouseAccum[1] = 0.0f;
        g_MouseAccum[0] = 0.0f;
    }

    if (g_KeyboardEnabled != 0 && g_KeyState.valid == 1) {
        // A key that was latched, or pressed by the game, reads as up until it has been released.
        for (int i = 0; i < CTRL_ACTIONS; i++) {
            u16 key = g_KeyBinds[0][i];
            u8 ignore = (u8)g_VirtualKeys[i] | (u8)g_KeyLatch[i];
            u8 down = g_KeyState.keys[key];
            g_KeyState.keys[key] = (g_KeysPrev[key] & ignore) == 0 && down != 0;
            g_KeysPrev[key] = down;
        }
        RampKeyAxis(&g_KeyAxisX, (AnyKey(19) ? 1 : 0) - (AnyKey(18) ? 1 : 0), dt, 12.0);
        RampKeyAxis(&g_KeyAxisY, (AnyKey(21) ? 1 : 0) - (AnyKey(20) ? 1 : 0), dt, 10.0);
        g_Analog[CTRL_KEYBOARD][0] = g_KeyAxisY;
        g_Analog[CTRL_KEYBOARD][1] = g_KeyAxisX;
        for (int row = 0; row < 3; row++) {
            for (int i = 0; i < CTRL_ACTIONS; i++) {
                if (g_KeyState.keys[g_KeyBinds[row][i]] != 0)
                    g_KeyHeldTime[row][i] = dt + g_KeyHeldTime[row][i];
                else
                    g_KeyHeldTime[row][i] = 0.0f;
            }
        }
    } else {
        Ctrl_ResetDevice(CTRL_KEYBOARD);
        g_KeyAxisY = 0.0f;
        g_KeyAxisX = 0.0f;
    }

    // The sum of the three devices ends up in the joystick's slot.
    g_Analog[0][1] = (f32)((double)g_Analog[2][1] + g_Analog[1][1] + g_Analog[0][1]);
    g_Analog[0][0] = (f32)((double)g_Analog[2][0] + g_Analog[1][0] + g_Analog[0][0]);
    g_Analog[0][2] = (f32)((double)g_Analog[1][2] + g_Analog[0][2]);
    ClampAxis(&g_Analog[0][1]);
    ClampAxis(&g_Analog[0][0]);
    ClampAxis(&g_Analog[0][2]);
}
RE_HOOK(0x004F0DD0, Ctrl_Update);

// A moved mouse axis is held for 1.5 s; near the end of that the accumulated travel fades out.
void __fastcall Ctrl_DecayMouseAxis(s16 delta, f32* accum, f32 dt, f32* timer)
{
    f32 t = *timer;
    if (delta != 0) {
        *timer = 1.5f;
    } else if (g_LoopMode == LOOPMODE_PAUSED) {
        t = 0.0f;
        *timer = 0.0f;
    } else if (t > 0.0) {
        *timer -= dt;
    }
    if (t >= 0.6000000000000001 && t <= 0.8999999999999999)
        *accum = (f32)(*accum * 0.75);
    else if (t >= 0.30000000000000004 && t <= 0.6000000000000001)
        *accum = (f32)(*accum * 0.5);
    else if (t >= 0.0 && t <= 0.30000000000000004)
        *accum = (f32)(*accum * 0.25);
    else if (t <= 0.0f)
        *accum = 0.0f;
}
RE_HOOK(0x004F1AD0, Ctrl_DecayMouseAxis);

// The bit number of a button mask: the lowest set bit of the low byte, else the highest bit of the upper one.
s32 __fastcall Ctrl_ButtonBitIndex(u32 mask)
{
    s32 bit;
    if ((u8)mask != 0) {
        for (bit = 0; (mask & 1) == 0; bit++)
            mask >>= 1;
    } else {
        for (bit = 15; (mask & 0x8000) == 0; bit--)
            mask <<= 1;
    }
    return bit;
}
RE_HOOK(0x004F1BF0, Ctrl_ButtonBitIndex);

// device: 0 and up = all devices, -1 = mouse and keyboard, -2 = keyboard.
u32 __fastcall Ctrl_IsActionPressed(s32 device, u32 action)
{
    if (device >= 0 && g_JoystickEnabled != 0 && Ctrl_IsJoyButtonPressed(device, g_Binds[0][action]))
        return 1;
    if ((device >= 0 || device == -1) && g_MouseEnabled != 0 && (g_Mouse.buttons & (u8)g_Binds[1][action]) != 0)
        return 1;
    if ((device >= 0 || device == -2) && g_KeyboardEnabled != 0 && AnyKey(action))
        return 1;
    return 0;
}
RE_HOOK(0x004F1C40, Ctrl_IsActionPressed);

// The longest time any device has held the action.
// Quirk: the keyboard is not asked about action 0.
f32 __fastcall Ctrl_GetHeldTime(u32 unused, u32 action)
{
    f32 joy = 0.0f;
    f32 mouse = 0.0f;
    f32 key = 0.0f;
    if (g_JoystickEnabled != 0 && g_Binds[0][action] != 0)
        joy = g_HeldTime[0][Ctrl_ButtonBitIndex(g_Binds[0][action])];
    if (g_MouseEnabled != 0 && g_Binds[1][action] != 0)
        mouse = g_HeldTime[1][Ctrl_ButtonBitIndex(g_Binds[1][action])];
    if (g_KeyboardEnabled != 0 && action != 0) {
        for (int row = 0; row < 3; row++) {
            if (g_KeyHeldTime[row][action] > key)
                key = g_KeyHeldTime[row][action];
        }
    }
    f32 best = joy <= mouse ? mouse : joy;
    if (best <= key)
        return key;
    return joy <= mouse ? mouse : joy;
}
RE_HOOK(0x004F1D10, Ctrl_GetHeldTime);

void __fastcall Ctrl_SetHeldTime(u32 unused, u32 action, s32 value)
{
    if (g_JoystickEnabled != 0 && g_Binds[0][action] != 0)
        g_HeldTime[0][Ctrl_ButtonBitIndex(g_Binds[0][action])] = (f32)value;
    if (g_MouseEnabled != 0 && g_Binds[1][action] != 0)
        g_HeldTime[1][Ctrl_ButtonBitIndex(g_Binds[1][action])] = (f32)value;
    if (g_KeyboardEnabled != 0 && action != 0) {
        for (int row = 0; row < 3; row++)
            g_KeyHeldTime[row][action] = (f32)value;
    }
}
RE_HOOK(0x004F1E40, Ctrl_SetHeldTime);

void __fastcall Ctrl_PressAction(u32 unused, u32 action)
{
    if (g_JoystickEnabled != 0)
        g_VirtualButtons[0] |= g_Binds[0][action];
    if (g_MouseEnabled != 0)
        g_VirtualButtons[1] |= g_Binds[1][action];
    if (g_KeyboardEnabled != 0)
        g_VirtualKeys[action] = 1;
}
RE_HOOK(0x004F1F00, Ctrl_PressAction);

u8 __fastcall Ctrl_ReleaseAction(u32 unused, u32 action)
{
    if (g_JoystickEnabled != 0)
        g_VirtualButtons[0] &= ~g_Binds[0][action];
    if (g_MouseEnabled != 0)
        g_VirtualButtons[1] &= ~g_Binds[1][action];
    if (g_KeyboardEnabled != 0)
        g_VirtualKeys[action] = 0;
    return 1;
}
RE_HOOK(0x004F1F70, Ctrl_ReleaseAction);

// Where the raw value of an analog axis (0-2) of a device lives; NULL for none.
void* __fastcall Ctrl_GetAxisPtr(u32 device, u32 axis)
{
    if (g_JoystickEnabled != 0 && device == CTRL_JOYSTICK) {
        switch (((const u16*)g_AxisMaps)[axis]) {
        case 1: return &g_JoyStates[g_Joystick].x;
        case 2: return &g_JoyStates[g_Joystick].y;
        case 3: return &g_JoyStates[g_Joystick].z;
        case 4: return &g_JoyStates[g_Joystick].rx;
        case 5: return &g_JoyStates[g_Joystick].ry;
        case 6: return &g_JoyStates[g_Joystick].rz;
        case 7: return &g_JoyStates[g_Joystick].pov[0];
        }
    }
    if (g_MouseEnabled != 0 && device == CTRL_MOUSE) {
        switch (((const u16*)g_AxisMaps[1])[axis]) {
        case 1: return &g_Mouse.dx;
        case 2: return &g_Mouse.dy;
        case 3: return &g_Mouse.dz;
        }
    }
    return NULL;
}
RE_HOOK(0x004F1FE0, Ctrl_GetAxisPtr);

s16 __fastcall Ctrl_GetAxis(u32 device, u32 axis)
{
    const s16* value = Ctrl_GetAxisPtr(device, axis);
    if (value != NULL && (device == CTRL_JOYSTICK || device == CTRL_MOUSE))
        return *value;
    return 0;
}
RE_HOOK(0x004F2170, Ctrl_GetAxis);

u8 __fastcall Ctrl_IsAxisActive(u32 device, u32 axis)
{
    s16 v = (s16)abs(Ctrl_GetAxis(device, axis));
    if (device == CTRL_JOYSTICK)
        return v > 20;
    if (device == CTRL_MOUSE)
        return v > 5;
    return 0;
}
RE_HOOK(0x004F21B0, Ctrl_IsAxisActive);

// Quirk: the previous buttons are looked up by device type, with the joysticks' stride.
s32 __fastcall Ctrl_IsJoyButtonPressed(u32 device, u32 mask)
{
    if (g_JoyStates[g_Joystick].buttons & mask)
        return 1;
#ifdef RE_FIXES
    (void)device;
    return (mask & Ctrl_GetPovButtons() & ~g_JoyPrevButtons[0]) != 0;
#else
    return (mask & Ctrl_GetPovButtons() & ~g_JoyPrevButtons[device * 7]) != 0;
#endif
}
RE_HOOK(0x004F2200, Ctrl_IsJoyButtonPressed);

// The point of view hat as buttons 12-15 (up, right, down, left).
// Quirks: it is the first joystick that has to be there; an angle above 360.0 comes back as it is.
u16 __cdecl Ctrl_GetPovButtons(void)
{
#ifdef RE_FIXES
    if (g_JoystickEnabled == 0 || g_JoyStates[g_Joystick].valid != 1)
#else
    if (g_JoystickEnabled == 0 || g_JoyStates[0].valid != 1)
#endif
        return 0;
    u16 angle = (u16)g_JoyStates[g_Joystick].pov[0];
    if (angle == 0xFFFF)
        return 0;
    if (angle < 450 || (angle >= 3150 && angle < 3601))
        return 0x1000;
    if (angle >= 450 && angle < 1350)
        return 0x2000;
    if (angle >= 1350 && angle < 2250)
        return 0x4000;
    if (angle >= 2250 && angle < 3150)
        return 0x8000;
#ifdef RE_FIXES
    return 0;
#else
    return angle;
#endif
}
RE_HOOK(0x004F2280, Ctrl_GetPovButtons);

// Marks joysticks with a hat in the axis mask.
void __cdecl Ctrl_DetectPovs(void)
{
    for (u8 i = 0; i < gsys_GetJoystickCount(); i++) {
        if (g_JoyInfo[i].povs != 0)
            g_JoyInfo[i].axisMask |= 0x40;
    }
}
RE_HOOK(0x004F2360, Ctrl_DetectPovs);

// Ctrl+J and Ctrl+M switch joystick and mouse input off and on.
void __cdecl Ctrl_CheckToggleKeys(void)
{
    GsysKeyboardState* kb = g_Keyboard;
    if (kb->valid == 1 && (kb->keys[0x1D] != 0 || kb->keys[0x9D] != 0)) {
        u8 key = 0;
        u8* enabled = NULL;
        if (kb->keys[0x24] != 0) {
            key = 0x24;
            enabled = &g_JoystickEnabled;
        } else if (kb->keys[0x32] != 0) {
            key = 0x32;
            enabled = &g_MouseEnabled;
        }
        if (enabled != NULL) {
            if (g_ToggleHeld == 0) {
                kb->keys[key] = 0;
                kb->keys[0x9D] = 0;
                kb->keys[0x1D] = 0;
                g_ToggleHeld = 1;
                *enabled = *enabled == 0;
            }
            return;
        }
    }
    g_ToggleHeld = 0;
}
RE_HOOK(0x004F23D0, Ctrl_CheckToggleKeys);

// The joystick the launcher chose, by GUID, else by number ("JoystickID" counts from 1).
void __cdecl Ctrl_SelectRegistryJoystick(void)
{
    g_JoystickEnabled = gsys_GetJoystickCount();
    if (g_JoystickEnabled == 0) {
        g_Joystick = 0;
        return;
    }
    g_JoystickEnabled = 1;

    char wanted[256];
    char guid[256];
    OLECHAR wide[128];
    if (PcRegistry_ReadValue(wanted, "JoystickGUID", 0x100) == 1) {
        g_Joystick = 0;
#ifndef RE_ENHANCEMENTS                     // else without the launcher the first one, and pads come first with RE_SDL
        g_JoystickEnabled = 0;
#endif
        return;
    }
    for (u32 i = 0; i < 256 && wanted[i] != 0; i++) {
        if (wanted[i] >= 'a' && wanted[i] <= 'z')
            wanted[i] = (char)crt_toupper(wanted[i]);
    }

    for (u8 joy = 0; joy < gsys_GetJoystickCount(); joy++) {
        StringFromGUID2((const GUID*)((const GsysDiInstance*)gsys_GetJoystickInstance(joy))->guid, wide, 0x100);
        // Takes the non-zero bytes of the wide string up to the closing brace.
        const char* p = (const char*)wide;
        u32 n = 0;
        char c;
        do {
            if (*p != 0)
                guid[n++] = *p;
            c = *p++;
        } while (c != '}');
        guid[n] = 0;
        if (strncmp(wanted, guid, n) == 0) {
            g_Joystick = joy;
            return;
        }
    }

    if (PcRegistry_ReadValue(wanted, "JoystickID", 0x100) == 0) {
        s32 id = crt_atoi(wanted) - 1;
        if (id >= 0) {
            s32 count = gsys_GetJoystickCount();
            g_Joystick = (u8)id;
            if (id < count)
                return;
        }
    }
    g_Joystick = 0;
}
RE_HOOK(0x004F26A0, Ctrl_SelectRegistryJoystick);

s32 __fastcall Ctrl_FindPadType(const char* name)
{
    for (s32 i = 0; i < CTRL_PAD_TYPES; i++) {
        if (strcmp(name, g_PadNames[i]) == 0)
            return i;
    }
    return 0;
}
RE_HOOK(0x004F2870, Ctrl_FindPadType);

void __fastcall Ctrl_SetPadDefaults(u32 joystick)
{
    if (joystick < gsys_GetJoystickCount())
        Ctrl_SetActionBinds(CTRL_JOYSTICK, g_PadBinds[Ctrl_FindPadType(g_JoyInfo[joystick].name)]);
}
RE_HOOK(0x004F28F0, Ctrl_SetPadDefaults);

void __cdecl Ctrl_Nop(void)
{
}
RE_HOOK(0x004F2940, Ctrl_Nop);

// Ignores what is held now until it is released.
void __cdecl Ctrl_LatchInputs(void)
{
    g_JoyLatch = Ctrl_GetPovButtons() | g_JoyStates[g_Joystick].buttons;
    g_MouseLatch = g_Mouse.buttons;
    for (int i = 0; i < CTRL_ACTIONS; i++)
        g_KeyLatch[i] = g_KeyState.keys[g_KeyBinds[0][i]];
}
RE_HOOK(0x004F2960, Ctrl_LatchInputs);

void __cdecl Ctrl_UpdateLatches(void)
{
    g_JoyLatch &= Ctrl_GetPovButtons() | g_JoyStates[g_Joystick].buttons;
    g_MouseLatch &= g_Mouse.buttons;
    for (int i = 0; i < CTRL_ACTIONS; i++) {
        if (g_KeyState.keys[g_KeyBinds[0][i]] == 0)
            g_KeyLatch[i] = 0;
    }
}
RE_HOOK(0x004F29F0, Ctrl_UpdateLatches);
