// The window of the RE_ENHANCEMENTS and RE_MODERN_RENDERER builds. Not original code; without both nothing of this is built, and
// with the environment variable RE_WINDOWED=0 the original's exclusive full screen is used.
//
// The original changes the resolution and makes a primary flip chain (d3d_SetMode). In a window the game keeps the same two
// surfaces, but the chain is an offscreen one:
//   g_d3d.primary    = its front, what the game "shows"
//   g_d3d.backBuffer = its back buffer, which Direct3D draws into
// d3d_Flip flips that chain as before; afterwards the front is copied to the desktop's primary surface through a clipper on the
// main window.
//
// A window procedure in front of gsys_MainWndProc (which stays the original) repaints from the front buffer, shows the arrow
// outside the client area, and has the new keys and the focus:
// RE_WINDOWED unset: starts borderless over the monitor; 1: starts in a window. Alt+Enter or F11 switches. The window's size is the
// player's, whatever the resolution; the picture is stretched to it. The game goes on without the focus: the deactivation is
// not passed on, the sound buffer is a global focus one (musyx/ds.c) and the input devices read as idle
// (gsys/gsys_input_di.c). The cursor is confined to the window only while a mission runs and is not paused
// (windowed_CaptureMouse).
//
// With RE_MODERN_RENDERER there is a third one: DISPLAY_FULLSCREEN also sets the monitor to the chosen resolution while the game
// has the focus, and minimizes the game without it. With Direct3D 11 and 12 that is exclusive full screen: the window thread
// says when (s_exclusiveSize), the render thread asks DXGI for it and says when it is over (s_exclusive), and only then the
// window changes again.
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "re/hook.h"
#include "dx_glue/d3d.h"
#include "dx_glue/windowed.h"
#ifdef RE_MODERN_RENDERER
#include "bgfx_glue/modern.h"
#endif

#define g_d3d    RE_GLOBAL(0x0059E6C0, D3DState)
#define g_ddraw  RE_GLOBAL(0x005906A0, DDrawState)

enum {
#ifdef RE_ENHANCEMENTS
    WIN_STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME,
#else
    WIN_STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
#endif
};

static int s_enabled = -1;
static HWND s_hwnd;
static WNDPROC s_origProc;
static IDirectDrawSurface7* s_primary;   // the real (desktop) primary surface
static IDirectDrawClipper* s_clipper;
static IDirectDrawSurface7* s_front;     // == g_d3d.primary while a mode is set; NULL otherwise
static u32 s_srcW, s_srcH;
static u32 s_winW, s_winH;               // size of the window, see windowed_SetPictureSize
static RECT s_lastDst;                   // where the picture was last shown
static int s_clipped;
#ifdef RE_ENHANCEMENTS
enum { WM_CAPTURE = WM_APP + 1, WM_DISPLAY, WM_PLACECURSOR };
static volatile int s_capture;           // a mission wants the mouse
static volatile int s_pointer;          // a menu page is used with it
#else
enum { s_capture = 1 };
#endif
static int s_positioned;
static int s_fullscreen;                 // over the whole monitor (RE_ENHANCEMENTS)
#ifdef RE_ENHANCEMENTS
static volatile int s_display;           // DISPLAY_..., what is wanted
static int s_altEnter = DISPLAY_BORDERLESS; // what Alt+Enter and F11 go to from a window
static volatile int s_canExclusive, s_exclusive, s_refused;
static volatile LPARAM s_exclusiveSize;  // the resolution while it should be exclusive, else 0
static char s_switched[CCHDEVICENAME];   // the monitor whose resolution is changed, or empty
static u32 s_ownW = 1280, s_ownH = 720;  // client area of the window when it is not maximized
static int s_startMaximized;
static volatile LPARAM s_client;         // newest client area of the window, as in WM_SIZE; not of the full screen
static volatile DWORD s_clientTime;
static volatile int s_sizing, s_maximized;
static volatile LONG s_keepX, s_keepY;   // the cursor's place in the client area (1/65536) while the display changes
static volatile DWORD s_keepTime;        // when that change began; 0: none
#endif
static CRITICAL_SECTION s_lock;          // s_front against the WM_PAINT repaint on the window thread

int windowed_Enabled(void)
{
    if (s_enabled < 0) {
        char v[8];
        DWORD n = GetEnvironmentVariableA("RE_WINDOWED", v, sizeof(v));
        s_enabled = n > 0 && n < sizeof(v) && v[0] != '0';
#ifdef RE_ENHANCEMENTS
        if (n == 0) {
            s_enabled = 1;
            s_display = DISPLAY_BORDERLESS;
#ifdef RE_MODERN_RENDERER
            s_display = modern_SavedDisplay(s_display);
#endif
            s_fullscreen = s_display != DISPLAY_WINDOW;
            if (s_fullscreen)
                s_altEnter = s_display;
        }
#endif
        if (s_enabled) {
            InitializeCriticalSection(&s_lock);
            re_Log("windowed: RE_WINDOWED set, running in a window (DDSCL_NORMAL)\n");
        }
    }
    return s_enabled;
}

int windowed_Fullscreen(void) { return s_fullscreen; }

#ifdef RE_ENHANCEMENTS
int windowed_Display(void) { return s_display; }

// Game thread. New pictures for each step of a change would be slow: until it is over the old ones are stretched.
int windowed_ClientSize(u32* w, u32* h)
{
    static LPARAM now;
    const LPARAM client = s_client;
    if (s_display != DISPLAY_WINDOW || !windowed_CanSwitchMode() || !client)
        return 0;
    if (!now) {
        now = client;
    } else if (client != now && !s_sizing && GetTickCount() - s_clientTime > 150) {
        now = client;
#ifdef RE_MODERN_RENDERER
        if (s_maximized)
            modern_SaveWindow(0, 0, 1);
        else
            modern_SaveWindow(LOWORD(now), HIWORD(now), 0);
#endif
    }
    *w = LOWORD(now);
    *h = HIWORD(now);
    return 1;
}

// A change of the resolution leaves the cursor at the same pixel of the desktop, somewhere else on the picture, and the
// shell's cursor would follow it there. KeepCursor notes where it is on the client area; until PlaceCursor puts it there
// again in the new one, windowed_CursorPos does not report it. The note lapses after 2 s, as when exclusive mode is refused.
static void KeepCursor(void)
{
    POINT p;
    RECT r;
    if (!s_hwnd || GetForegroundWindow() != s_hwnd || !GetCursorPos(&p) || !ScreenToClient(s_hwnd, &p) ||
        !GetClientRect(s_hwnd, &r) || !PtInRect(&r, p))
        return;
    s_keepX = MulDiv(2 * p.x + 1, 32768, r.right);   // the middle of the pixel
    s_keepY = MulDiv(2 * p.y + 1, 32768, r.bottom);
    s_keepTime = GetTickCount() | 1;
}

static int Keeping(void)
{
    const DWORD since = s_keepTime;
    return since && GetTickCount() - since < 2000;
}

static void PlaceCursor(void)
{
    RECT r;
    if (!Keeping()) {
        s_keepTime = 0;
        return;
    }
    if (GetClientRect(s_hwnd, &r) && !IsRectEmpty(&r)) {
        POINT p = {MulDiv(s_keepX, r.right, 65536), MulDiv(s_keepY, r.bottom, 65536)};
        if (ClientToScreen(s_hwnd, &p))
            SetCursorPos(p.x, p.y);
    }
    s_keepTime = 0;
}

// Any thread. The window thread does it.
void windowed_SetDisplay(int display)
{
    if (display != s_display)
        KeepCursor();
    s_display = display;
    if (display != DISPLAY_WINDOW)
        s_altEnter = display;
    s_refused = 0;
#ifdef RE_MODERN_RENDERER
    modern_SaveDisplay(display);
#endif
    if (s_hwnd)
        PostMessageA(s_hwnd, WM_DISPLAY, 0, 0);
}

// Direct3D 6 would lose its surfaces with a change of the resolution: there full screen is the borderless one.
int windowed_CanSwitchMode(void)
{
#ifdef RE_MODERN_RENDERER
    return s_enabled > 0 && RE_GLOBAL(0x005F5510, u8) == HAL_DRIVER_MODERN;   // g_halDriverType
#else
    return 0;
#endif
}
#endif

#ifdef RE_ENHANCEMENTS
void windowed_AllowExclusive(int can)
{
    s_canExclusive = can;
    if (!can)
        s_exclusiveSize = 0;
    else if (s_hwnd && s_display == DISPLAY_FULLSCREEN)
        PostMessageA(s_hwnd, WM_DISPLAY, 0, 0);
}

int windowed_Exclusive(u32* w, u32* h)
{
    const LPARAM size = s_exclusiveSize;
    if (!size)
        return 0;
    *w = LOWORD(size);
    *h = HIWORD(size);
    return 1;
}

void windowed_ExclusiveState(int state)
{
    if (state < 0) {
        s_refused = 1;
        s_exclusiveSize = 0;
        return;
    }
    s_exclusive = state;
    if (state)
        PostMessageA(s_hwnd, WM_PLACECURSOR, 0, 0);   // in the resolution of exclusive mode
    else {
        s_exclusiveSize = 0;                // ApplyDisplay starts it again if it should be
        PostMessageA(s_hwnd, WM_DISPLAY, 0, 0);
    }
}
#endif

static void UpdateClip(int want)
{
    if (want && s_capture) {
        RECT r;
        POINT p = {0, 0};
        if (!GetClientRect(s_hwnd, &r) || !ClientToScreen(s_hwnd, &p))
            return;
        OffsetRect(&r, p.x, p.y);
        ClipCursor(&r);
        s_clipped = 1;
    } else if (s_clipped) {
        ClipCursor(NULL);
        s_clipped = 0;
    }
}

// Blt to the desktop. DirectDraw refuses the whole Blt (DDERR_INVALIDRECT) when dst reaches past the desktop's edge, as for a
// window partly off screen: only the part on the desktop is drawn. src NULL: black.
static HRESULT BltToDesktop(const RECT* dst, IDirectDrawSurface7* src, const RECT* srcRect, u32 flags)
{
    RECT desktop = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)}, d;
    if (!IntersectRect(&d, dst, &desktop))
        return 0;
    if (!src) {
        u32 fx[25] = {sizeof fx};   // DDBLTFX, dwFillColor 0
        return s_primary->lpVtbl->Blt(s_primary, (RECT*)&d, NULL, NULL, DDBLT_COLORFILL | flags, (void*)fx);
    }
    LONG dw = dst->right - dst->left, dh = dst->bottom - dst->top;
    LONG sw = srcRect->right - srcRect->left, sh = srcRect->bottom - srcRect->top;
    RECT s = {srcRect->left + MulDiv(d.left - dst->left, sw, dw), srcRect->top + MulDiv(d.top - dst->top, sh, dh),
              srcRect->left + MulDiv(d.right - dst->left, sw, dw), srcRect->top + MulDiv(d.bottom - dst->top, sh, dh)};
    if (IsRectEmpty(&s))
        return 0;
    return s_primary->lpVtbl->Blt(s_primary, (RECT*)&d, src, (RECT*)&s, flags, NULL);
}

// Blit the whole front buffer to the window's client area. `flags` DDBLT_WAIT from the game thread; 0 from
// WM_PAINT (a front buffer locked by the game thread then just fails with SURFACEBUSY).
static void PresentLocked(u32 flags)
{
    if (!s_front || !s_primary || !IsWindow(s_hwnd) || IsIconic(s_hwnd))
        return;
    RECT client;
    POINT p = {0, 0};
    if (!GetClientRect(s_hwnd, &client) || client.right <= 0 || client.bottom <= 0 || !ClientToScreen(s_hwnd, &p))
        return;
    RECT dst = {p.x, p.y, p.x + client.right, p.y + client.bottom};
    s32 x, y, w, h;
    windowed_FitPicture(client.right, client.bottom, (s32)s_srcW, (s32)s_srcH, &x, &y, &w, &h);
    dst = (RECT){p.x + x, p.y + y, p.x + x + w, p.y + y + h};
    if (!EqualRect(&dst, &s_lastDst) || flags == 0) {   // moved, or WM_PAINT: the bars around it are black
        RECT whole = {p.x, p.y, p.x + client.right, p.y + client.bottom};
        RECT bars[4] = {{whole.left, whole.top, dst.left, whole.bottom}, {dst.right, whole.top, whole.right, whole.bottom},
                        {dst.left, whole.top, dst.right, dst.top}, {dst.left, dst.bottom, dst.right, whole.bottom}};
        int ok = 1;
        for (int i = 0; i < 4; i++)
            if (bars[i].right > bars[i].left && bars[i].bottom > bars[i].top)
                ok &= BltToDesktop(&bars[i], NULL, NULL, flags) == 0;
        if (ok)
            s_lastDst = dst;
    }
    RECT src = {0, 0, (LONG)s_srcW, (LONG)s_srcH};
    HRESULT hr = BltToDesktop(&dst, s_front, &src, flags);
    static HRESULT lastError;
    if (hr && flags && hr != lastError)   // not from WM_PAINT, where a busy surface is normal
        re_Log("windowed: present failed %08x\n", (u32)hr);
    if (flags)
        lastError = hr;
    if (hr == DDERR_SURFACELOST)
        g_ddraw.dd->lpVtbl->RestoreAllSurfaces(g_ddraw.dd);
}

static void SizeWindow(u32 w, u32 h);

#ifdef RE_ENHANCEMENTS
static void RestoreMode(void)
{
    if (!s_switched[0])
        return;
    ChangeDisplaySettingsExA(s_switched, NULL, NULL, 0, NULL);
    s_switched[0] = 0;
    re_Log("windowed: resolution of the desktop\n");
}

// The monitor's mode of w x h with the highest refresh rate up to that of the desktop; 0 if it has none.
static int FindMode(const char* monitor, u32 w, u32 h, DEVMODEA* found, DEVMODEA* itsDesktop)
{
    DEVMODEA desktop = {.dmSize = sizeof desktop}, dm = {.dmSize = sizeof dm}, best = {0};
    if (!EnumDisplaySettingsA(monitor, ENUM_REGISTRY_SETTINGS, &desktop))
        return 0;
    const DWORD most = desktop.dmDisplayFrequency;
    for (DWORD i = 0; EnumDisplaySettingsA(monitor, i, &dm); i++) {
        if (dm.dmPelsWidth != w || dm.dmPelsHeight != h || dm.dmBitsPerPel != 32)
            continue;
        const DWORD hz = dm.dmDisplayFrequency, had = best.dmDisplayFrequency;
        if (!best.dmSize || (hz <= most ? hz > had || had > most : hz < had))
            best = dm;
    }
    *found = best;
    *itsDesktop = desktop;
    return best.dmSize != 0;
}

// The resolution w x h for the monitor; Windows takes it back itself if the game ends without RestoreMode. A size that the
// monitor does not have leaves the desktop's.
static void SwitchMode(const char* monitor, u32 w, u32 h)
{
    static u32 nowW, nowH;
    if (s_switched[0] && strcmp(s_switched, monitor) == 0 && nowW == w && nowH == h)
        return;
    DEVMODEA desktop, best;
    if (!FindMode(monitor, w, h, &best, &desktop) || (w == desktop.dmPelsWidth && h == desktop.dmPelsHeight)) {
        RestoreMode();
        return;
    }
    if (strcmp(s_switched, monitor) != 0)
        RestoreMode();
    best.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
    const LONG r = ChangeDisplaySettingsExA(monitor, &best, NULL, CDS_FULLSCREEN, NULL);
    re_Log("windowed: resolution %ux%u at %lu Hz: %ld\n", w, h, best.dmDisplayFrequency, r);
    if (r != DISP_CHANGE_SUCCESSFUL)
        return;
    lstrcpynA(s_switched, monitor, sizeof s_switched);
    nowW = w;
    nowH = h;
}

// Window thread: make the window what s_display says. Full screen: no caption, over the monitor the window is on. Window: the
// caption and the old place.
static void ApplyDisplay(void)
{
    static WINDOWPLACEMENT place;
    static int covers;
    if (IsIconic(s_hwnd) && !s_switched[0])
        return;                             // again when it is restored (WM_ACTIVATEAPP)
    const int display = s_display;
    const int full = display == DISPLAY_FULLSCREEN && windowed_CanSwitchMode() && s_winW != 0;
    MONITORINFOEXA mi;
    mi.cbSize = sizeof mi;
    const HMONITOR monitor = MonitorFromWindow(s_hwnd, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoA(monitor, (MONITORINFO*)&mi))
        return;
    const int active = GetForegroundWindow() == s_hwnd;
    LPARAM exclusive = 0;
    if (full && active && s_canExclusive && !s_refused) {
        DEVMODEA desktop = {0}, best;
        const int has = FindMode(mi.szDevice, s_winW, s_winH, &best, &desktop);
        exclusive = has ? MAKELPARAM(s_winW, s_winH) : MAKELPARAM(desktop.dmPelsWidth, desktop.dmPelsHeight);
    }
    if (s_exclusive) {                      // the window is DXGI's; once the render thread has left, this comes again
        if (!exclusive || s_exclusiveSize)
            s_exclusiveSize = exclusive;
        if (full && !active)
            ShowWindow(s_hwnd, SW_MINIMIZE);
        return;
    }
    s_exclusiveSize = 0;
    if (exclusive) {
        RestoreMode();
    } else if (full && active) {
        SwitchMode(mi.szDevice, s_winW, s_winH);
    } else if (s_switched[0]) {
        RestoreMode();
        if (full) {
            ShowWindow(s_hwnd, SW_MINIMIZE);
            return;
        }
    }
    GetMonitorInfoA(monitor, (MONITORINFO*)&mi);   // its size may be another now
    if (display != DISPLAY_WINDOW) {
        if (!covers && s_positioned) {
            place.length = sizeof place;
            GetWindowPlacement(s_hwnd, &place);
        }
        covers = s_fullscreen = 1;
        SetWindowLongA(s_hwnd, GWL_STYLE, (GetWindowLongA(s_hwnd, GWL_STYLE) & WS_VISIBLE) | (LONG)WS_POPUP);
        SetWindowPos(s_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        covers = s_fullscreen = 0;
        const int maximize = s_startMaximized;
        s_startMaximized = 0;
        SetWindowLongA(s_hwnd, GWL_STYLE, (GetWindowLongA(s_hwnd, GWL_STYLE) & WS_VISIBLE) | WIN_STYLE);
        if (place.length) {
            SetWindowPlacement(s_hwnd, &place);
            SetWindowPos(s_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        } else {
            SizeWindow(s_ownW, s_ownH);
            if (maximize)
                ShowWindow(s_hwnd, SW_MAXIMIZE);
        }
    }
    SetRectEmpty(&s_lastDst);   // paint the bars again
    InvalidateRect(s_hwnd, NULL, TRUE);
    if (!exclusive)                         // else once the render thread is in exclusive mode
        PlaceCursor();
    s_exclusiveSize = exclusive;            // last: the render thread may start at once
    re_Log("windowed: %s\n", display == DISPLAY_WINDOW ? "window" : exclusive ? "exclusive full screen" :
                             s_switched[0] ? "full screen" : "borderless");
}
#endif

static LRESULT CALLBACK WindowedProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
#ifdef RE_ENHANCEMENTS
    case WM_CAPTURE:
        UpdateClip(GetForegroundWindow() == hwnd);
        return 0;
    case WM_DISPLAY:
        ApplyDisplay();
        return 0;
    case WM_PLACECURSOR:
        PlaceCursor();
        return 0;
#endif
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        EnterCriticalSection(&s_lock);
        PresentLocked(0);
        LeaveCriticalSection(&s_lock);
#ifdef RE_MODERN_RENDERER
        modern_Repaint();
#endif
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) != HTCLIENT)
            return DefWindowProcA(hwnd, msg, wParam, lParam);   // arrow on the caption and borders
        if (!s_clipped && GetForegroundWindow() == hwnd)
            UpdateClip(1);
#ifdef RE_ENHANCEMENTS
        if (!s_capture && (s_display == DISPLAY_WINDOW || s_pointer))
            return DefWindowProcA(hwnd, msg, wParam, lParam);   // the menus have no cursor of their own
#endif
        break;                                                  // original: SetCursor(NULL)
#ifdef RE_ENHANCEMENTS
    case WM_GETMINMAXINFO: {                // the menus need 640x480
        RECT r = {0, 0, 640, 480};
        DefWindowProcA(hwnd, msg, wParam, lParam);
        AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(hwnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(hwnd, GWL_EXSTYLE));
        ((MINMAXINFO*)lParam)->ptMinTrackSize = (POINT){r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        s_sizing = 1;
        break;
    case WM_EXITSIZEMOVE:
        s_clientTime = GetTickCount();
        s_sizing = 0;
        break;
#endif
    case WM_MOVE:
    case WM_SIZE:
#ifdef RE_ENHANCEMENTS
        if (msg == WM_SIZE) {
            static int minimized;
            if (minimized && wParam != SIZE_MINIMIZED && s_display == DISPLAY_FULLSCREEN)
                PostMessageA(hwnd, WM_DISPLAY, 0, 0);   // it may have been activated before
            minimized = wParam == SIZE_MINIMIZED;
        }
        if (msg == WM_SIZE && !s_fullscreen && wParam != SIZE_MINIMIZED && LOWORD(lParam) && HIWORD(lParam)) {
            s_clientTime = GetTickCount();
            s_maximized = wParam == SIZE_MAXIMIZED;
            s_client = lParam;
        }
        if (msg == WM_SIZE && !s_sizing) {
#else
        if (msg == WM_SIZE) {
#endif
            RECT wr;
            GetWindowRect(hwnd, &wr);
            re_Log("windowed: WM_SIZE client %ux%u window %ldx%ld at %ld,%ld\n", (u32)LOWORD(lParam), (u32)HIWORD(lParam),
                   wr.right - wr.left, wr.bottom - wr.top, wr.left, wr.top);
        }
        if (s_clipped)
            UpdateClip(1);
        break;
#ifdef RE_ENHANCEMENTS
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (wParam == VK_F11) {      // as Alt+Enter
            if (msg == WM_KEYDOWN && !(lParam & 0x40000000))
                windowed_SetDisplay(s_display == DISPLAY_WINDOW ? s_altEnter : DISPLAY_WINDOW);
            return 0;
        }
        break;
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_SYSCHAR:
        if (wParam == VK_RETURN) {   // Alt+Enter; not on auto-repeat
            if (msg == WM_SYSKEYDOWN && !(lParam & 0x40000000))
                windowed_SetDisplay(s_display == DISPLAY_WINDOW ? s_altEnter : DISPLAY_WINDOW);
            return 0;
        }
        if (wParam == VK_F4 && msg == WM_SYSKEYDOWN) {   // Alt+F4: the original takes it for a key of the game
            PostMessageA(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
        break;
#endif
#ifdef RE_ENHANCEMENTS
    case WM_SYSCOMMAND:
        switch (wParam & 0xfff0) {
        case SC_SCREENSAVE:
        case SC_MONITORPOWER:
            if (GetForegroundWindow() == hwnd)
                return 0;                   // a gamepad does not count as activity
            break;
        case SC_MINIMIZE:                   // the original drops these
        case SC_NEXTWINDOW:
        case SC_PREVWINDOW:
        case SC_TASKLIST:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
        }
        break;
#endif
    case WM_ACTIVATEAPP:
        if (!wParam)
            UpdateClip(0);
#ifdef RE_ENHANCEMENTS
        if (!wParam)
            s_exclusiveSize = 0;
        else
            s_refused = 0;
        if (s_display == DISPLAY_FULLSCREEN)
            PostMessageA(hwnd, WM_DISPLAY, 0, 0);   // once the change of the focus is done
        if (!wParam)
            return 0;   // the game does not learn about it and goes on
        // So there is nothing to resume. It would wait for the render lock, whose holder may be waiting for the render thread,
        // and that one, in a change to or from exclusive full screen, for this thread.
        if (RE_GLOBAL(0x005FB870, u8))      // g_AppActive
            return 0;
#endif
        break;
    case WM_DESTROY:
        UpdateClip(0);
#ifdef RE_ENHANCEMENTS
        s_exclusiveSize = 0;
        RestoreMode();
#endif
        break;
    }
    return CallWindowProcA(s_origProc, hwnd, msg, wParam, lParam);
}

// Size the window so the client area is w x h. Centered the first time. From another thread (hal_SetMode on
// the game thread) asynchronously: the window thread may be waiting for the render lock that thread holds.
static void SizeWindow(u32 w, u32 h)
{
    if (s_fullscreen)
        return;
    MONITORINFO mi = {.cbSize = sizeof mi};
    GetMonitorInfoA(MonitorFromWindow(s_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT work = mi.rcWork;
    RECT frame = {0, 0, 0, 0};
    AdjustWindowRectEx(&frame, (DWORD)GetWindowLongA(s_hwnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(s_hwnd, GWL_EXSTYLE));
    LONG maxW = work.right - work.left - (frame.right - frame.left), maxH = work.bottom - work.top - (frame.bottom - frame.top);
    if ((LONG)w > maxW && maxW > 0) {   // larger than the desktop: the picture is shown smaller
        h = (u32)MulDiv((int)h, maxW, (int)w);
        w = (u32)maxW;
    }
    if ((LONG)h > maxH && maxH > 0) {
        w = (u32)MulDiv((int)w, maxH, (int)h);
        h = (u32)maxH;
    }
    RECT r = {0, 0, (LONG)w, (LONG)h};
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(s_hwnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(s_hwnd, GWL_EXSTYLE));
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED;
    int x = 0, y = 0;
    if (s_positioned) {
        RECT now;   // where it is, but all of it on the desktop
        GetWindowRect(s_hwnd, &now);
        x = now.left;
        y = now.top;
        if (x > work.right - (r.right - r.left)) x = work.right - (r.right - r.left);
        if (y > work.bottom - (r.bottom - r.top)) y = work.bottom - (r.bottom - r.top);
        if (x < work.left) x = work.left;
        if (y < work.top) y = work.top;
    } else {
        x = work.left + ((work.right - work.left) - (r.right - r.left)) / 2;
        y = work.top + ((work.bottom - work.top) - (r.bottom - r.top)) / 2;
        if (x < work.left) x = work.left;
        if (y < work.top) y = work.top;
        s_positioned = 1;
    }
    if (GetWindowThreadProcessId(s_hwnd, NULL) != GetCurrentThreadId())
        flags |= SWP_ASYNCWINDOWPOS;
    SetWindowPos(s_hwnd, NULL, x, y, r.right - r.left, r.bottom - r.top, flags);
}

// From ddraw_Init (WinMain thread = window thread), in place of the exclusive cooperative level.
u32 windowed_Setup(void* hwnd)
{
    s_hwnd = (HWND)hwnd;
    LONG style = GetWindowLongA(s_hwnd, GWL_STYLE);
    SetWindowLongA(s_hwnd, GWL_STYLE, (style & WS_VISIBLE) | WIN_STYLE);
    if (!s_origProc)
        s_origProc = (WNDPROC)SetWindowLongA(s_hwnd, GWL_WNDPROC, (LONG)(LONG_PTR)WindowedProc);
#ifdef RE_ENHANCEMENTS
    // As large as the pictures, but clearly smaller than the desktop.
    s_ownW = RE_GLOBAL(0x00542D2C, u16);    // g_ScreenWidth
    s_ownH = RE_GLOBAL(0x00542D2E, u16);
    if (s_ownW >= (u32)GetSystemMetrics(SM_CXSCREEN) || s_ownH >= (u32)GetSystemMetrics(SM_CYSCREEN)) {
        s_ownW = s_ownW * 2 / 3;
        s_ownH = s_ownH * 2 / 3;
    }
#ifdef RE_MODERN_RENDERER
    modern_SavedWindow(&s_ownW, &s_ownH, &s_startMaximized);
#endif
    SizeWindow(s_ownW, s_ownH);
    if (s_fullscreen)
        ApplyDisplay();
    else if (s_startMaximized)
        PostMessageA(s_hwnd, WM_DISPLAY, 0, 0);   // once the game has shown the window
#else
    SizeWindow(640, 480);   // until d3d_SetMode knows the mode
#endif
    return DDSCL_NORMAL | DDSCL_MULTITHREADED | DDSCL_FPUSETUP;
}

static void PixelFormatFor(DDPIXELFORMAT* pf, u32 bpp)
{
    memset(pf, 0, sizeof(*pf));
    pf->dwSize = sizeof(*pf);
    pf->dwFlags = DDPF_RGB;
    pf->dwRGBBitCount = bpp;
    if (bpp == 15) {
        pf->dwRGBBitCount = 16;
        pf->dwRBitMask = 0x7c00, pf->dwGBitMask = 0x03e0, pf->dwBBitMask = 0x001f;
    } else if (bpp == 16) {
        pf->dwRBitMask = 0xf800, pf->dwGBitMask = 0x07e0, pf->dwBBitMask = 0x001f;
    } else {   // 24 / 32
        pf->dwRBitMask = 0xff0000, pf->dwGBitMask = 0x00ff00, pf->dwBBitMask = 0x0000ff;
    }
}

// From d3d_SetMode in place of the primary flip chain: create (once) the desktop primary with a clipper on the
// main window, size the window, and create the offscreen flip chain the game uses as primary + back buffer.
HRESULT windowed_CreateSurfaces(IDirectDraw7* dd, u32 width, u32 height, u32 bpp, IDirectDrawSurface7** front)
{
    DDSURFACEDESC2 desc;
    HRESULT hr;
    if (!s_primary) {
        memset(&desc, 0, sizeof(desc));
        desc.dwSize = sizeof(desc);
        desc.dwFlags = DDSD_CAPS;
        desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
        hr = dd->lpVtbl->CreateSurface(dd, &desc, &s_primary, NULL);
        if (hr) {
            re_Log("windowed: CreateSurface(primary) failed %08x\n", (u32)hr);
            s_primary = NULL;
            return hr;
        }
        hr = dd->lpVtbl->CreateClipper(dd, 0, &s_clipper, NULL);
        if (hr == 0) {
            s_clipper->lpVtbl->SetHWnd(s_clipper, 0, s_hwnd);
            s_primary->lpVtbl->SetClipper(s_primary, s_clipper);
        } else {
            re_Log("windowed: CreateClipper failed %08x\n", (u32)hr);
            s_clipper = NULL;
        }
    }
#ifndef RE_ENHANCEMENTS
    SizeWindow(s_winW ? s_winW : width, s_winH ? s_winH : height);
#endif

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE |
                          DDSCAPS_VIDEOMEMORY;
    desc.dwBackBufferCount = 1;
    desc.dwWidth = width;
    desc.dwHeight = height;
    PixelFormatFor(&desc.ddpfPixelFormat, bpp);
    hr = dd->lpVtbl->CreateSurface(dd, &desc, front, NULL);
    if (hr) {
        re_Log("windowed: CreateSurface(%ux%u %u bpp offscreen flip chain) failed %08x\n", width, height, bpp, (u32)hr);
        return hr;
    }
    EnterCriticalSection(&s_lock);
    s_front = *front;
    s_srcW = width;
    s_srcH = height;
    LeaveCriticalSection(&s_lock);
    re_Log("windowed: %ux%u %u bpp\n", width, height, bpp);
    return 0;
}

void windowed_Resize(u32 width, u32 height)
{
#ifndef RE_ENHANCEMENTS
    if (s_hwnd)
        SizeWindow(s_winW ? s_winW : width, s_winH ? s_winH : height);
#else
    (void)width, (void)height;
    if (s_hwnd && s_display == DISPLAY_FULLSCREEN)
        PostMessageA(s_hwnd, WM_DISPLAY, 0, 0);
#endif
}

#ifdef RE_ENHANCEMENTS
// Game thread. The window thread does the clipping.
void windowed_CaptureMouse(int on)
{
    if (!s_hwnd || s_capture == on)
        return;
    s_capture = on;
    PostMessageA(s_hwnd, WM_CAPTURE, 0, 0);
}

int windowed_MouseCaptured(void) { return s_capture; }

void windowed_ShowPointer(int on) { s_pointer = on; }          // Windows asks for the cursor whenever the mouse moves

int windowed_CursorPos(s32* x, s32* y, s32* w, s32* h, int* inside)
{
    POINT p;
    RECT r;
    if (!s_hwnd || Keeping() || GetForegroundWindow() != s_hwnd || !GetCursorPos(&p) || !ScreenToClient(s_hwnd, &p) ||
        !GetClientRect(s_hwnd, &r) || IsRectEmpty(&r))
        return 0;
    *x = p.x;
    *y = p.y;
    *w = r.right;
    *h = r.bottom;
    *inside = s_capture || PtInRect(&r, p);
    return 1;
}

void windowed_MoveCursor(s32 x, s32 y)
{
    POINT p = {x, y};
    if (s_hwnd && ClientToScreen(s_hwnd, &p))
        SetCursorPos(p.x, p.y);
}
#endif

void windowed_SetPictureSize(u32 width, u32 height)
{
    s_winW = width;
    s_winH = height;
}

void windowed_ReleaseDevice(void)
{
    EnterCriticalSection(&s_lock);
    s_front = NULL;
    LeaveCriticalSection(&s_lock);
}

void windowed_PresentFlip(u32 vsync)
{
    if (vsync)
        windowed_Pace();
    windowed_Present();
}

static u32 Channel(u32 px, u32 mask)   // the masked channel scaled to 0..255
{
    if (!mask)
        return 0;
    u32 shift = 0;
    while (!((mask >> shift) & 1))
        shift++;
    u32 max = mask >> shift;
    return ((px & mask) >> shift) * 255 / max;
}

static void SaveShot(int sec)   // s_lock held
{
    const char* prefix = getenv("RE_SHOT_PATH");
    DDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (!prefix || !s_front || s_front->lpVtbl->Lock(s_front, NULL, &d, DDLOCK_WAIT, NULL) != 0)
        return;
    u32 w = d.dwWidth, h = d.dwHeight, bpp = d.ddpfPixelFormat.dwRGBBitCount / 8, row = (w * 3 + 3) & ~3u;
    u8* out = malloc(row * h);
    if (out) {
        for (u32 y = 0; y < h; y++) {
            const u8* src = (const u8*)d.lpSurface + (size_t)y * d.lPitch;
            u8* dst = out + (size_t)(h - 1 - y) * row;   // bottom-up
            for (u32 x = 0; x < w; x++) {
                u32 px = 0;
                memcpy(&px, src + x * bpp, bpp);
                dst[x * 3 + 0] = (u8)Channel(px, d.ddpfPixelFormat.dwBBitMask);
                dst[x * 3 + 1] = (u8)Channel(px, d.ddpfPixelFormat.dwGBitMask);
                dst[x * 3 + 2] = (u8)Channel(px, d.ddpfPixelFormat.dwRBitMask);
            }
        }
    }
    s_front->lpVtbl->Unlock(s_front, NULL);
    if (!out)
        return;
    windowed_WriteBmp(sec, out, w, h);
    free(out);
}

static void MaybeShot(void)   // s_lock held
{
    for (int sec; (sec = windowed_ShotDue()) >= 0;)
        SaveShot(sec);
}

void windowed_Present(void)
{
    EnterCriticalSection(&s_lock);
    PresentLocked(DDBLT_WAIT);
    MaybeShot();
    LeaveCriticalSection(&s_lock);
}

void windowed_Shutdown(void)
{
    EnterCriticalSection(&s_lock);
    s_front = NULL;
    if (s_primary) {
        s_primary->lpVtbl->Release(s_primary);
        s_primary = NULL;
    }
    if (s_clipper) {
        s_clipper->lpVtbl->Release(s_clipper);
        s_clipper = NULL;
    }
    LeaveCriticalSection(&s_lock);
    UpdateClip(0);
#ifdef RE_ENHANCEMENTS
    RestoreMode();
#endif
}
#endif
