// The window of the RE_ENHANCEMENTS and RE_MODERN_RENDERER builds (not original code), see windowed.c. Every call in the
// decompiled code is guarded by windowed_Enabled(). In the other builds that is 0.
#pragma once
#include "gsys/base.h"

struct IDirectDraw7;
struct IDirectDrawSurface7;

#if !defined RE_ENHANCEMENTS && !defined RE_MODERN_RENDERER
static inline int windowed_Enabled(void) { return 0; }
#else
int windowed_Enabled(void);                     // env RE_WINDOWED (read once)
int windowed_Fullscreen(void);                  // over the whole screen, borderless or not
enum { DISPLAY_WINDOW, DISPLAY_BORDERLESS, DISPLAY_FULLSCREEN, DISPLAYS };   // RE_ENHANCEMENTS
#if defined RE_ENHANCEMENTS || defined __linux__
int windowed_Display(void);                     // one of these
int windowed_ClientSize(u32* w, u32* h);        // what the pictures are to fill, once the player is done with a change; 0: not in a window
void windowed_SetDisplay(int display);          // change and save it
int windowed_CanSwitchMode(void);               // DISPLAY_FULLSCREEN is more than DISPLAY_BORDERLESS
// Exclusive full screen, which the renderer does (render thread); without it DISPLAY_FULLSCREEN changes the resolution itself.
void windowed_AllowExclusive(int can);
int windowed_Exclusive(u32* w, u32* h);         // whether it should be now, and the resolution
void windowed_ExclusiveState(int state);        // 1: being entered, 0: left, -1: refused
int windowed_MouseCaptured(void);
void windowed_CaptureMouse(int on);             // keep the system cursor in the window (missions)
int windowed_CursorPos(s32* x, s32* y, s32* w, s32* h, int* inside); // system cursor in the client area of w x h; 0: no focus
void windowed_MoveCursor(s32 x, s32 y);         // put it there, in the same units
void windowed_ShowPointer(int on);              // the system cursor over the picture, until the mouse is captured
#else
static inline int windowed_ClientSize(u32* w, u32* h) { (void)w, (void)h; return 0; }
static inline int windowed_Display(void) { return DISPLAY_WINDOW; }
static inline void windowed_SetDisplay(int display) { (void)display; }
static inline int windowed_CanSwitchMode(void) { return 0; }
#endif
u32 windowed_Setup(void* hwnd);                 // restyle and subclass the main window; returns the cooperative level
long windowed_CreateSurfaces(struct IDirectDraw7* dd, u32 width, u32 height, u32 bpp, struct IDirectDrawSurface7* P32* front);
void windowed_SetPictureSize(u32 width, u32 height); // the full screen's resolution, if not that of the surfaces
void windowed_ReleaseDevice(void);              // before d3d_ReleaseDevice frees the flip chain
void windowed_PresentFlip(u32 vsync);           // after the (offscreen) Flip: pace, then show the front buffer
void windowed_Present(void);                    // after a CPU write to the front buffer
void windowed_Resize(u32 width, u32 height);    // the window, to a picture of this size
void windowed_FitPicture(s32 clientW, s32 clientH, s32 srcW, s32 srcH, s32* x, s32* y, s32* w, s32* h);
void windowed_Pace(void);                       // wait for the next refresh
void windowed_WaitFrame(f32 seconds);           // wait until this long after the last call's frame
int  windowed_ShotDue(void);                    // RE_SHOT: the second that is due, or -1
void windowed_SaveShot(int sec, const u32* rgba, u32 width, u32 height);
void windowed_WriteBmp(int sec, const u8* bgr, u32 w, u32 h);   // 24 bit, bottom row first
void windowed_Shutdown(void);                   // before ddraw_Shutdown releases IDirectDraw7
#endif
