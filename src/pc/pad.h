// Default controls for Xbox-style pads (RE_ENHANCEMENTS), pc/pad.c.
#pragma once
#include "gsys/gsys.h"

int pad_IsSelected(void);                   // the game's joystick is one
const u8* pad_DefaultKeys(void);            // the 14 keys of the joystick in the player's settings
void pad_UpdateUntouched(void);             // gives them to a player who never changed the joystick's keys
void pad_BindFixed(u16* binds);             // the actions that the options do not have: pause and the views
u32 pad_MenuButtons(void);                  // for the menus: the d-pad, and Start in the pause
