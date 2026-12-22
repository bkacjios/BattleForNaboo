// The keys, buttons and axes that the options store (g_Keys), sorted into what the controls of each device want.
#include "re/hook.h"
#include "gsys/input.h"
#include "main/controller.h"
#include "pc/pad.h"

#include <string.h>

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

// What the 14 keys of a device stand for, in the order they are stored.
typedef struct ControlRow {
    u16 id;                         /* +0x00 which action, axis or option */
    u16 unk_02[3];
} ControlRow;                       /* 8 */

enum { ROW_KEYS = 14, NUM_ACTION_IDS = 24, NUM_AXIS_IDS = 3, NUM_OPTION_IDS = 5, KEYS_PER_PLAYER = 42 };
enum { DEVICE_KEYBOARD = 2, KEY_NO_BUTTON = 0x10, KEY_NO_AXIS = 7 };

#define g_Keys              RE_ARRAY(0x00543049, u8)            // [3][ROW_KEYS]: rows in the order of devices 2, 1, 0
#define g_DefaultKeys       RE_ARRAY(0x0052FC70, u8)            // [KEYS_PER_PLAYER]
#define g_ControlRows       RE_ARRAY(0x0052FCA4, ControlRow)    // [3][ROW_KEYS]
#define g_ActionIds         RE_ARRAY(0x0052FE50, u32)           // [NUM_ACTION_IDS]
#define g_AxisIds           RE_ARRAY(0x0052FEB0, u32)           // [NUM_AXIS_IDS]
#define g_OptionIds         RE_ARRAY(0x0052FEBC, u32)           // [NUM_OPTION_IDS]
#define g_Joystick          RE_GLOBAL(0x0055E0C8, u8)
#define g_JoyInfo           RE_ARRAY(0x005424FC, GsysJoystickInfo)

void __fastcall Options_GetActionBinds(u32 device, CtrlSettings* out);
s32 __fastcall Options_FindAction(u16 id);
void __fastcall Options_GetAxisMap(u32 device, CtrlSettings* out);
s32 __fastcall Options_FindAxis(u16 id);
void __fastcall Options_GetControlOptions(u32 device, CtrlSettings* out);
s32 __fastcall Options_FindOption(u16 id);
void __fastcall Keys_SetDefaults(u8* player);
u8 __cdecl Keys_DefaultForceFeedback(void);
u8 __cdecl Keys_DefaultThrottle(void);

static u32 Row(u32 device)
{
    return device == 0 ? 2 : device == 1 ? 1 : 0;
}

static s32 FindId(const u32* ids, u32 count, u16 id)
{
    for (u32 i = 0; i < count; i++)
        if (ids[i] == id)
            return i;
    return -1;
}

// For each action the button's bit, or for the keyboard the scan code.
void __fastcall Options_GetActionBinds(u32 device, CtrlSettings* out)
{
    if (out == NULL)
        return;
    memset(out, 0, NUM_ACTION_IDS * sizeof(u16));
    const u32 first = Row(device) * ROW_KEYS;
    for (u32 i = first; i < first + ROW_KEYS; i++) {
        const s32 action = Options_FindAction(g_ControlRows[i].id);
        if (action == -1)
            continue;
        const u8 key = g_Keys[i];
        u16 value;
        if (device == DEVICE_KEYBOARD)
            value = key;
        else
            value = key == KEY_NO_BUTTON ? 0 : (u16)(1u << (key & 31));
        out->binds[action] = value;
    }
}
RE_HOOK(0x004B8F20, Options_GetActionBinds);

s32 __fastcall Options_FindAction(u16 id)
{
    return FindId(g_ActionIds, NUM_ACTION_IDS, id);
}
RE_HOOK(0x004B9030, Options_FindAction);

// The device's axis for each of the game's three, counted from 1; for the keyboard the key.
void __fastcall Options_GetAxisMap(u32 device, CtrlSettings* out)
{
    if (out == NULL)
        return;
    memset(out, 0, NUM_AXIS_IDS * sizeof(u16));
    const u32 first = Row(device) * ROW_KEYS;
    for (u32 i = first; i < first + ROW_KEYS; i++) {
        const s32 axis = Options_FindAxis(g_ControlRows[i].id);
        if (axis == -1)
            continue;
        u32 value = g_Keys[i];
        if (device != DEVICE_KEYBOARD)
            value = value == KEY_NO_AXIS ? 0 : value + 1;
        out->binds[axis] = (u16)value;
    }
}
RE_HOOK(0x004B9070, Options_GetAxisMap);

s32 __fastcall Options_FindAxis(u16 id)
{
    return FindId(g_AxisIds, NUM_AXIS_IDS, id);
}
RE_HOOK(0x004B9160, Options_FindAxis);

void __fastcall Options_GetControlOptions(u32 device, CtrlSettings* out)
{
    if (out == NULL)
        return;
    memset(out, 0, NUM_OPTION_IDS * sizeof(u16));
    const u32 first = Row(device) * ROW_KEYS;
    for (u32 i = first; i < first + ROW_KEYS; i++) {
        const s32 option = Options_FindOption(g_ControlRows[i].id);
        if (option != -1)
            out->binds[option] = g_Keys[i];
    }
}
RE_HOOK(0x004B91A0, Options_GetControlOptions);

s32 __fastcall Options_FindOption(u16 id)
{
    return FindId(g_OptionIds, NUM_OPTION_IDS, id);
}
RE_HOOK(0x004B9270, Options_FindOption);

// The keys of a new player.
void __fastcall Keys_SetDefaults(u8* player)
{
    hal_MemCopy(player + 1, g_DefaultKeys, KEYS_PER_PLAYER);
    player[0x2a] = Keys_DefaultForceFeedback();
    player[0x26] = Keys_DefaultThrottle();
#ifdef RE_ENHANCEMENTS
    if (pad_IsSelected())
        memcpy(player + 1 + 2 * ROW_KEYS, pad_DefaultKeys(), ROW_KEYS);
#endif
}
RE_HOOK(0x004B92B0, Keys_SetDefaults);

u8 __cdecl Keys_DefaultForceFeedback(void)
{
    const GsysJoystickInfo* joy = &g_JoyInfo[g_Joystick];
    return joy->present != 0 && joy->forceFeedback != 0;
}
RE_HOOK(0x004B92F0, Keys_DefaultForceFeedback);

// The axis that the throttle starts on: the third where the stick has one.
u8 __cdecl Keys_DefaultThrottle(void)
{
    const GsysJoystickInfo* joy = &g_JoyInfo[g_Joystick];
    if (joy->present == 0)
        return 0;
    return joy->axisMask & 4 ? 2 : KEY_NO_AXIS;
}
RE_HOOK(0x004B9330, Keys_DefaultThrottle);
