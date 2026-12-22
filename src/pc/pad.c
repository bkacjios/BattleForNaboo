// Default controls for Xbox-style pads (RE_ENHANCEMENTS, not original code). The original's defaults are for a flight stick:
// no pause and no views, the thrust on X. These are the ones of our Rogue Squadron, after the Nintendo 64 pad: its A
// (thrust) on the pad's A, its B (fire) on X beside it. The triggers are the analog brake and thrust, on the z axis.
#include "re/hook.h"
#include "gsys/input.h"
#include "frontend/queue.h"
#include "pc/pad.h"

#include <string.h>

#ifdef RE_ENHANCEMENTS
#define g_JoyInfo           RE_ARRAY(0x005424FC, GsysJoystickInfo)
#define g_Joysticks         RE_ARRAY(0x005433A8, GsysJoystickState)
#define g_Joystick          RE_GLOBAL(0x0055E0C8, u8)
#define g_Keys              RE_ARRAY(0x00543049, u8)            // [3][14]: keyboard, mouse, joystick
#define g_LoopMode          RE_GLOBAL(0x00543858, u32)
#define g_DefaultKeys       RE_ARRAY(0x0052FC70, u8)

enum { LOOPMODE_PAUSED = 5 };
enum { KEYS = 14, JOYSTICK_KEYS = 2 * KEYS, NO_BUTTON = 16 };
enum { KEY_THROTTLE = 9, KEY_FORCE_FEEDBACK = 13 };     // their defaults depend on the stick (control_tables.c)

// In the order of g_ControlRows: 7 actions as button numbers, 3 axes, 3 times inverted or not, force feedback.
static const u8 s_keys[KEYS] = {
    3,      // change the view: Y
    NO_BUTTON,      // brake: the left trigger, on the axis
    0,      // thrust: A (and the right trigger, on the axis)
    2,      // fire: X
    1,      // secondary weapon: B
    5,      // roll: right shoulder button
    4,      // sharp turn: left shoulder button
    1, 0, 2, 0, 1, 1, 1,
};

int pad_IsSelected(void)
{
    const GsysJoystickInfo* joy = &g_JoyInfo[g_Joystick];
    return joy->present && joy->subType == 2 && (joy->axisMask & 0x3f) == 0x1f && joy->buttons >= 10 && joy->povs != 0;
}

const u8* pad_DefaultKeys(void)
{
    static u8 keys[KEYS];
    memcpy(keys, s_keys, KEYS);
    keys[KEY_FORCE_FEEDBACK] = g_JoyInfo[g_Joystick].forceFeedback != 0;
    return keys;
}

// The file changes only when the game saves it.
void pad_UpdateUntouched(void)
{
    if (!pad_IsSelected())
        return;
    u8* keys = &g_Keys[JOYSTICK_KEYS];
    for (int i = 0; i < KEYS; i++)
        if (i != KEY_THROTTLE && i != KEY_FORCE_FEEDBACK && keys[i] != g_DefaultKeys[JOYSTICK_KEYS + i])
            return;
    memcpy(keys, pad_DefaultKeys(), KEYS);
}

void pad_BindFixed(u16* binds)
{
    if (!pad_IsSelected())
        return;
    binds[0] = PAD_START;
    // The d-pad, unless the player has something else on it. As in our Rogue Squadron: right is the cockpit
    // (action 4), left the close view (5), up the one from behind (6).
    static const u16 views[3] = {PAD_RIGHT, PAD_LEFT, PAD_UP};
    for (int v = 0; v < 3; v++) {
        int used = 0;
        for (int i = 0; i < 24; i++)
            used |= (i < 4 || i > 6) && (binds[i] & views[v]);
        if (!used)
            binds[4 + v] = views[v];
    }
}

u32 pad_MenuButtons(void)
{
    const GsysJoystickState* joy = &g_Joysticks[g_Joystick];
    if (joy->valid != 1 || !pad_IsSelected())
        return 0;
    u32 buttons = 0;
    // Start also ends the pause, once it was let go after starting it.
    static int held;
    const int start = (joy->buttons & PAD_START) != 0, paused = g_LoopMode == LOOPMODE_PAUSED;
    if (start && paused && !held)
        buttons |= MENU_CANCEL;
    held = start && (held || !paused);

    const s32 angle = (u16)joy->pov[0];         // tenths of a degree, clockwise from up
    if (angle == 0xffff)
        return buttons;
    if (angle <= 450 || angle >= 3150)
        buttons |= MENU_UP;
    if (angle >= 450 && angle <= 1350)
        buttons |= MENU_RIGHT;
    if (angle >= 1350 && angle <= 2250)
        buttons |= MENU_DOWN;
    if (angle >= 2250 && angle <= 3150)
        buttons |= MENU_LEFT;
    return buttons;
}
#endif
