// Native Linux build: SDL's side of the window (window.c).
#pragma once
#include <SDL3/SDL.h>
int linux_InitWindows(void);   // before anything else of window.c; 0: no display
SDL_Window* linux_SdlWindow(void);
void linux_PressKey(int dik, int down);   // for tests, any thread
