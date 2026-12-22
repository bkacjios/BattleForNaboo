// RE_SDL: joysticks and pads over SDL, as DirectInput shows them (sdl/input.c).
#pragma once

// An IDirectInput with EnumDevices and CreateDevice for joysticks and pads, as many times as asked for.
void* sdl_JoystickInput(void);
int sdl_JoysticksChanged(void);   // a joystick or pad plugged in or out since the game enumerated them

// Rumble on every pad and joystick the game opened: each motor 0..65535, for ms (sdl/input.c).
void sdl_RumbleAll(unsigned short low, unsigned short high, unsigned ms);

// The game's force feedback effects (main/rumble.c) as rumble (sdl/rumble.c). Update sends what plays: each time the game
// polls its sticks.
void sdl_FFPlay(unsigned effect);
int sdl_FFPlaying(void);          // the effect, or -1
void sdl_FFStopAll(void);
void sdl_FFUpdate(void);

void sdl_InitTestPad(void);       // RE_PAD (sdl/testpad.c)
void sdl_UpdateTestPad(void);
