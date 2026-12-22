// Native Linux build: the window as bgfx needs it. Returns 1 for Wayland, 0 for X11.
#pragma once
int linux_NativeWindow(void** display, void** window);
