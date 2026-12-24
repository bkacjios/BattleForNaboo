// Native Linux build: the game's window (SDL3), its messages, and what dx_glue/windowed.c does on Windows. The thread that
// runs main is the window thread: GetMessageA turns SDL's events into the messages that gsys_MainWndProc expects.
//
// RE_WINDOWED=1 starts in a window, otherwise the game starts borderless over the whole screen. Alt+Enter or F11 switches.
#include "linux.h"

#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdlib.h>
#include "bgfx_glue/modern.h"
#include "dx_glue/windowed.h"
#include "linux/native_window.h"
#include "linux/sdl_window.h"

static SDL_Window* s_window;
static WNDPROC s_proc;
static volatile int s_width = 640, s_height = 480;   // of the window, in pixels
static volatile int s_focus, s_minimized, s_fullscreen = -1;
static int s_wasDeactivated;
static struct { int w, h, hz; } s_modes[256], s_desktop = {640, 480, 60};
static int s_modeCount;

// ---- messages ----

typedef struct Sent { pthread_cond_t done; int finished; LRESULT result; } Sent;
typedef struct Message { MSG msg; Sent* sent; } Message;
static Message s_queue[512];
static u32 s_head, s_count;
static int s_quit, s_quitCode;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;

static int Push(UINT msg, WPARAM wParam, LPARAM lParam, Sent* sent)
{
    pthread_mutex_lock(&s_lock);
    const int ok = s_count < 512 && !(sent && s_quit);   // nobody would answer any more
    if (ok)
        s_queue[(s_head + s_count++) % 512] = (Message){{s_window, msg, wParam, lParam, GetTickCount(), {0, 0}}, sent};
    pthread_mutex_unlock(&s_lock);
    if (ok && !SDL_IsMainThread()) {
        SDL_Event wake = {.type = SDL_EVENT_USER};
        SDL_PushEvent(&wake);
    }
    return ok;
}

BOOL WINAPI PostMessageA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam)
{
    (void)w;
    return Push(msg, wParam, lParam, NULL);
}

static LRESULT WindowProc(UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT WINAPI SendMessageA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (w != (HWND)s_window || !w)
        return 0;
    if (SDL_IsMainThread())
        return WindowProc(msg, wParam, lParam);
    Sent sent = {PTHREAD_COND_INITIALIZER, 0, 0};
    if (!Push(msg, wParam, lParam, &sent))
        return 0;
    pthread_mutex_lock(&s_lock);
    while (!sent.finished)
        pthread_cond_wait(&sent.done, &s_lock);
    pthread_mutex_unlock(&s_lock);
    return sent.result;
}

void WINAPI PostQuitMessage(int code)
{
    pthread_mutex_lock(&s_lock);
    s_quitCode = code;
    s_quit = 1;
    for (u32 i = 0; i < s_count; i++) {      // like messages to a window that is gone
        Sent* sent = s_queue[(s_head + i) % 512].sent;
        if (sent) {
            sent->finished = 1;
            pthread_cond_signal(&sent->done);
        }
    }
    s_count = 0;
    pthread_mutex_unlock(&s_lock);
}

LRESULT WINAPI DefWindowProcA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam)
{
    (void)wParam, (void)lParam;
    if (msg == WM_CLOSE)
        DestroyWindow(w);
    return 0;
}

// The SDL window stays until the program ends: the render thread may still draw.
BOOL WINAPI DestroyWindow(HWND w)
{
    SendMessageA(w, WM_DESTROY, 0, 0);
    return TRUE;
}

BOOL WINAPI TranslateMessage(const MSG* msg) { (void)msg; return FALSE; }   // the game reads no WM_CHAR
LRESULT WINAPI DispatchMessageA(const MSG* msg) { return WindowProc(msg->message, msg->wParam, msg->lParam); }

static volatile int s_display = DISPLAY_BORDERLESS;
static int s_altEnter = DISPLAY_BORDERLESS;   // what Alt+Enter and F11 go to from a window
static u32 s_pictureW, s_pictureH;
static volatile int s_wantW = 1280, s_wantH = 720;   // pixels, of the window; the player's, not the resolution
static volatile u32 s_resized;                // when
static void SDLCALL SizeWindow(void* unused);

// SDL minimizes the window and takes the resolution back when a full screen with its own resolution loses the focus.
static void SDLCALL ApplyDisplay(void* unused)
{
    (void)unused;
    if (!s_window)
        return;
    const int display = s_display;
    SDL_DisplayMode mode;
    const int own = display == DISPLAY_FULLSCREEN && s_pictureW &&
                    SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(s_window), (int)s_pictureW, (int)s_pictureH, 0,
                                                        true, &mode) &&
                    mode.w == (int)s_pictureW && mode.h == (int)s_pictureH;
    s_fullscreen = display != DISPLAY_WINDOW;
    SDL_SetWindowFullscreenMode(s_window, own ? &mode : NULL);
    SDL_SetWindowFullscreen(s_window, s_fullscreen);
    if (!s_fullscreen)
        SizeWindow(NULL);
    re_Log("window: %s", !s_fullscreen ? "window" : own ? "full screen" : "borderless");
}

int windowed_Display(void) { return s_display; }

// Game thread. New pictures for each step of a change would be slow: until it is over the old ones are stretched.
int windowed_ClientSize(u32* w, u32* h)
{
    static int nowW, nowH;
    const int cw = s_width, ch = s_height;
    if (s_display != DISPLAY_WINDOW || s_fullscreen || !s_window || cw <= 0 || ch <= 0)
        return 0;
    if (!nowW || ((cw != nowW || ch != nowH) && (u32)SDL_GetTicks() - s_resized > 150)) {
        const int first = !nowW;
        nowW = cw;
        nowH = ch;
        const int maximized = (SDL_GetWindowFlags(s_window) & SDL_WINDOW_MAXIMIZED) != 0;
        if (!first)
            modern_SaveWindow(maximized ? 0 : (u32)cw, (u32)ch, maximized);
        if (!first && !maximized) {
            s_wantW = cw;
            s_wantH = ch;
        }
    }
    *w = (u32)nowW;
    *h = (u32)nowH;
    return 1;
}
int windowed_CanSwitchMode(void) { return 1; }

void windowed_SetDisplay(int display)
{
    s_display = display;
    if (display != DISPLAY_WINDOW)
        s_altEnter = display;
    modern_SaveDisplay(display);
    SDL_RunOnMainThread(ApplyDisplay, NULL, false);
}

// In front of the game's own, like WindowedProc in dx_glue/windowed.c.
static LRESULT WindowProc(UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (wParam == VK_F11) {      // as Alt+Enter
            if (msg == WM_KEYDOWN && !(lParam & 0x40000000))
                windowed_SetDisplay(s_fullscreen ? DISPLAY_WINDOW : s_altEnter);
            return 0;
        }
        break;
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        if (wParam == VK_RETURN) {
            if (msg == WM_SYSKEYDOWN && !(lParam & 0x40000000))   // not on auto-repeat
                windowed_SetDisplay(s_fullscreen ? DISPLAY_WINDOW : s_altEnter);
            return 0;
        }
        if (wParam == VK_F4 && msg == WM_SYSKEYDOWN) {
            PostMessageA(s_window, WM_CLOSE, 0, 0);
            return 0;
        }
        break;
    case WM_ACTIVATEAPP:
        if (!wParam) {
#ifdef RE_ENHANCEMENTS
            return 0;                          // the game goes on
#endif
        }
        break;
    }
    return s_proc(s_window, msg, wParam, lParam);
}

// ---- keyboard and mouse ----

static const struct { u8 sdl, dik, vk; } s_keys[] = {   // dik: the PC's scan code, 0x80 for extended keys
    {SDL_SCANCODE_ESCAPE, 0x01, VK_ESCAPE}, {SDL_SCANCODE_1, 0x02, '1'}, {SDL_SCANCODE_2, 0x03, '2'},
    {SDL_SCANCODE_3, 0x04, '3'}, {SDL_SCANCODE_4, 0x05, '4'}, {SDL_SCANCODE_5, 0x06, '5'}, {SDL_SCANCODE_6, 0x07, '6'},
    {SDL_SCANCODE_7, 0x08, '7'}, {SDL_SCANCODE_8, 0x09, '8'}, {SDL_SCANCODE_9, 0x0a, '9'}, {SDL_SCANCODE_0, 0x0b, '0'},
    {SDL_SCANCODE_MINUS, 0x0c, 0xbd}, {SDL_SCANCODE_EQUALS, 0x0d, 0xbb}, {SDL_SCANCODE_BACKSPACE, 0x0e, VK_BACK},
    {SDL_SCANCODE_TAB, 0x0f, VK_TAB}, {SDL_SCANCODE_Q, 0x10, 'Q'}, {SDL_SCANCODE_W, 0x11, 'W'}, {SDL_SCANCODE_E, 0x12, 'E'},
    {SDL_SCANCODE_R, 0x13, 'R'}, {SDL_SCANCODE_T, 0x14, 'T'}, {SDL_SCANCODE_Y, 0x15, 'Y'}, {SDL_SCANCODE_U, 0x16, 'U'},
    {SDL_SCANCODE_I, 0x17, 'I'}, {SDL_SCANCODE_O, 0x18, 'O'}, {SDL_SCANCODE_P, 0x19, 'P'},
    {SDL_SCANCODE_LEFTBRACKET, 0x1a, 0xdb}, {SDL_SCANCODE_RIGHTBRACKET, 0x1b, 0xdd}, {SDL_SCANCODE_RETURN, 0x1c, VK_RETURN},
    {SDL_SCANCODE_LCTRL, 0x1d, VK_CONTROL}, {SDL_SCANCODE_A, 0x1e, 'A'}, {SDL_SCANCODE_S, 0x1f, 'S'},
    {SDL_SCANCODE_D, 0x20, 'D'}, {SDL_SCANCODE_F, 0x21, 'F'}, {SDL_SCANCODE_G, 0x22, 'G'}, {SDL_SCANCODE_H, 0x23, 'H'},
    {SDL_SCANCODE_J, 0x24, 'J'}, {SDL_SCANCODE_K, 0x25, 'K'}, {SDL_SCANCODE_L, 0x26, 'L'}, {SDL_SCANCODE_SEMICOLON, 0x27, 0xba},
    {SDL_SCANCODE_APOSTROPHE, 0x28, 0xde}, {SDL_SCANCODE_GRAVE, 0x29, 0xc0}, {SDL_SCANCODE_LSHIFT, 0x2a, VK_SHIFT},
    {SDL_SCANCODE_BACKSLASH, 0x2b, 0xdc}, {SDL_SCANCODE_Z, 0x2c, 'Z'}, {SDL_SCANCODE_X, 0x2d, 'X'}, {SDL_SCANCODE_C, 0x2e, 'C'},
    {SDL_SCANCODE_V, 0x2f, 'V'}, {SDL_SCANCODE_B, 0x30, 'B'}, {SDL_SCANCODE_N, 0x31, 'N'}, {SDL_SCANCODE_M, 0x32, 'M'},
    {SDL_SCANCODE_COMMA, 0x33, 0xbc}, {SDL_SCANCODE_PERIOD, 0x34, 0xbe}, {SDL_SCANCODE_SLASH, 0x35, 0xbf},
    {SDL_SCANCODE_RSHIFT, 0x36, VK_SHIFT}, {SDL_SCANCODE_KP_MULTIPLY, 0x37, VK_MULTIPLY}, {SDL_SCANCODE_LALT, 0x38, VK_MENU},
    {SDL_SCANCODE_SPACE, 0x39, VK_SPACE}, {SDL_SCANCODE_CAPSLOCK, 0x3a, VK_CAPITAL}, {SDL_SCANCODE_F1, 0x3b, VK_F1},
    {SDL_SCANCODE_F2, 0x3c, VK_F2}, {SDL_SCANCODE_F3, 0x3d, VK_F3}, {SDL_SCANCODE_F4, 0x3e, VK_F4}, {SDL_SCANCODE_F5, 0x3f, VK_F5},
    {SDL_SCANCODE_F6, 0x40, VK_F6}, {SDL_SCANCODE_F7, 0x41, VK_F7}, {SDL_SCANCODE_F8, 0x42, VK_F8}, {SDL_SCANCODE_F9, 0x43, VK_F9},
    {SDL_SCANCODE_F10, 0x44, VK_F10}, {SDL_SCANCODE_NUMLOCKCLEAR, 0x45, VK_NUMLOCK}, {SDL_SCANCODE_SCROLLLOCK, 0x46, VK_SCROLL},
    {SDL_SCANCODE_KP_7, 0x47, VK_HOME}, {SDL_SCANCODE_KP_8, 0x48, VK_UP}, {SDL_SCANCODE_KP_9, 0x49, VK_PRIOR},
    {SDL_SCANCODE_KP_MINUS, 0x4a, VK_SUBTRACT}, {SDL_SCANCODE_KP_4, 0x4b, VK_LEFT}, {SDL_SCANCODE_KP_5, 0x4c, 0x0c},
    {SDL_SCANCODE_KP_6, 0x4d, VK_RIGHT}, {SDL_SCANCODE_KP_PLUS, 0x4e, VK_ADD}, {SDL_SCANCODE_KP_1, 0x4f, VK_END},
    {SDL_SCANCODE_KP_2, 0x50, VK_DOWN}, {SDL_SCANCODE_KP_3, 0x51, VK_NEXT}, {SDL_SCANCODE_KP_0, 0x52, VK_INSERT},
    {SDL_SCANCODE_KP_PERIOD, 0x53, VK_DELETE}, {SDL_SCANCODE_NONUSBACKSLASH, 0x56, 0xe2}, {SDL_SCANCODE_F11, 0x57, VK_F11},
    {SDL_SCANCODE_F12, 0x58, VK_F12}, {SDL_SCANCODE_KP_ENTER, 0x9c, VK_RETURN}, {SDL_SCANCODE_RCTRL, 0x9d, VK_CONTROL},
    {SDL_SCANCODE_KP_DIVIDE, 0xb5, VK_DIVIDE}, {SDL_SCANCODE_PRINTSCREEN, 0xb7, VK_SNAPSHOT}, {SDL_SCANCODE_RALT, 0xb8, VK_MENU},
    {SDL_SCANCODE_PAUSE, 0xc5, VK_PAUSE}, {SDL_SCANCODE_HOME, 0xc7, VK_HOME}, {SDL_SCANCODE_UP, 0xc8, VK_UP},
    {SDL_SCANCODE_PAGEUP, 0xc9, VK_PRIOR}, {SDL_SCANCODE_LEFT, 0xcb, VK_LEFT}, {SDL_SCANCODE_RIGHT, 0xcd, VK_RIGHT},
    {SDL_SCANCODE_END, 0xcf, VK_END}, {SDL_SCANCODE_DOWN, 0xd0, VK_DOWN}, {SDL_SCANCODE_PAGEDOWN, 0xd1, VK_NEXT},
    {SDL_SCANCODE_INSERT, 0xd2, VK_INSERT}, {SDL_SCANCODE_DELETE, 0xd3, VK_DELETE}, {SDL_SCANCODE_LGUI, 0xdb, VK_LWIN},
    {SDL_SCANCODE_RGUI, 0xdc, VK_RWIN}, {SDL_SCANCODE_APPLICATION, 0xdd, VK_APPS},
};
enum { KEYS = sizeof s_keys / sizeof *s_keys };

volatile u8 linux_keys[256];
volatile u8 linux_mouseButtons[4];
static pthread_mutex_t s_mouseLock = PTHREAD_MUTEX_INITIALIZER;
static float s_mouseX, s_mouseY, s_wheel;
static float s_cursorX, s_cursorY;        // in the window, in its own units
static int s_cursorInside;
#ifdef RE_ENHANCEMENTS
static volatile int s_capture;            // a mission wants the mouse
#else
enum { s_capture = 1 };
#endif

void linux_TakeMouse(s32* x, s32* y, s32* wheel)
{
    pthread_mutex_lock(&s_mouseLock);
    *x = (s32)s_mouseX;          // fractions wait for the next time
    *y = (s32)s_mouseY;
    *wheel = (s32)s_wheel;
    s_mouseX -= (float)*x;
    s_mouseY -= (float)*y;
    s_wheel -= (float)*wheel;
    pthread_mutex_unlock(&s_mouseLock);
}

static u8 KeypadVk(u8 vk)        // with Num Lock on
{
    static const u8 off[] = {VK_INSERT, VK_END, VK_DOWN, VK_NEXT, VK_LEFT, 0x0c, VK_RIGHT, VK_HOME, VK_UP, VK_PRIOR};
    for (u8 i = 0; i < 10; i++)
        if (off[i] == vk)
            return (u8)(VK_NUMPAD0 + i);
    return vk == VK_DELETE ? VK_DECIMAL : vk;
}

static void Key(const SDL_KeyboardEvent* e)
{
    for (int i = 0; i < KEYS; i++) {
        if (s_keys[i].sdl != e->scancode)
            continue;
        const u8 dik = s_keys[i].dik;
        u8 vk = s_keys[i].vk;
        if (vk >= 'A' && vk <= 'Z') {          // letters are where the keyboard layout has them
            const SDL_Keycode k = SDL_GetKeyFromScancode(e->scancode, SDL_KMOD_NONE, false);
            if (k >= 'a' && k <= 'z')
                vk = (u8)(k - 0x20);
        }
        if (dik >= 0x47 && dik <= 0x53 && (e->mod & SDL_KMOD_NUM))
            vk = KeypadVk(vk);
        linux_keys[dik] = e->down ? 0x80 : 0;
        const int alt = (e->mod & SDL_KMOD_ALT) != 0 && !(e->mod & SDL_KMOD_CTRL);
        const u32 bits = 1u | (u32)(dik & 0x7f) << 16 | (dik & 0x80 ? 1u << 24 : 0) | (alt ? 1u << 29 : 0) |
                         (!e->down ? 3u << 30 : e->repeat ? 1u << 30 : 0);
        const int sys = alt || vk == VK_MENU || vk == VK_F10;
        const UINT msg = e->down ? (sys ? WM_SYSKEYDOWN : WM_KEYDOWN) : (sys ? WM_SYSKEYUP : WM_KEYUP);
        (void)msg;
        Push(e->down ? (sys ? WM_SYSKEYDOWN : WM_KEYDOWN) : (sys ? WM_SYSKEYUP : WM_KEYUP), vk, (LPARAM)bits, NULL);
        return;
    }
}

void linux_PressKey(int dik, int down)
{
    for (int i = 0; i < KEYS; i++)
        if (s_keys[i].dik == dik) {
            const SDL_KeyboardEvent e = {.scancode = s_keys[i].sdl, .down = down != 0};
            Key(&e);
        }
}

// The character of a key with or without Shift, in Latin-1; 0: none.
int WINAPI ToAscii(UINT vk, UINT scan, const BYTE* state, WORD* out, UINT flags)
{
    (void)flags;
    static const char keypad[] = "0123456789*+\0-./";
    SDL_Keycode k = 0;
    if (vk >= VK_NUMPAD0 && vk <= VK_DIVIDE) {
        k = (u8)keypad[vk - VK_NUMPAD0];
    } else if (vk != VK_DELETE) {
        const u8 dik = (u8)((scan & 0x7f) | (scan & 0x100 ? 0x80 : 0));
        for (int i = 0; i < KEYS; i++)
            if (s_keys[i].dik == dik)
                k = SDL_GetKeyFromScancode((SDL_Scancode)s_keys[i].sdl, state[VK_SHIFT] ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, false);
        if (vk == VK_RETURN)
            k = '\r';
    }
    if (k == 0 || k > 0xff)
        return 0;
    *out = (WORD)k;
    return 1;
}

// ---- events ----

static void UpdateSize(void)
{
    int w, h;
    if (SDL_GetWindowSizeInPixels(s_window, &w, &h) && w > 0 && h > 0) {
        s_width = w;
        s_height = h;
    }
}

// Borderless over the only screen the mouse cannot be anywhere else. Without a mouse, as on a Steam Deck, SDL may never report
// that it entered the window.
static volatile int s_oneDisplay;
static void CountDisplays(void)
{
    int n = 0;
    SDL_free(SDL_GetDisplays(&n));
    s_oneDisplay = n == 1;
}

static volatile int s_pointer;               // a menu page is used with it
static void SDLCALL ApplyCapture(void* unused)
{
    (void)unused;
    SDL_SetWindowRelativeMouseMode(s_window, s_focus && s_capture);
    if (s_pointer && !s_capture)
        SDL_ShowCursor();
    else
        SDL_HideCursor();
}

#ifdef RE_ENHANCEMENTS
int windowed_MouseCaptured(void) { return s_capture; }

void windowed_CaptureMouse(int on)
{
    if (!s_window || s_capture == on)
        return;
    s_capture = on;
    if (on)
        s_pointer = 0;
    SDL_RunOnMainThread(ApplyCapture, NULL, false);
}

void windowed_ShowPointer(int on)
{
    if (!s_window || s_pointer == on)
        return;
    s_pointer = on;
    SDL_RunOnMainThread(ApplyCapture, NULL, false);
}

int windowed_CursorPos(s32* x, s32* y, s32* w, s32* h, int* inside)
{
    if (!s_window || !s_focus || s_width <= 0 || s_height <= 0)
        return 0;
    float density = SDL_GetWindowPixelDensity(s_window);
    if (density <= 0)
        density = 1;
    pthread_mutex_lock(&s_mouseLock);
    *x = (s32)(s_cursorX * density);
    *y = (s32)(s_cursorY * density);
    *inside = s_capture || s_cursorInside || (s_fullscreen > 0 && s_oneDisplay);
    pthread_mutex_unlock(&s_mouseLock);
    *w = s_width;
    *h = s_height;
    return 1;
}

static void WarpCursor(void* unused)
{
    (void)unused;
    pthread_mutex_lock(&s_mouseLock);
    const float x = s_cursorX, y = s_cursorY;
    pthread_mutex_unlock(&s_mouseLock);
    SDL_WarpMouseInWindow(s_window, x, y);
}

void windowed_MoveCursor(s32 x, s32 y)
{
    float density = s_window ? SDL_GetWindowPixelDensity(s_window) : 0;
    if (!s_window)
        return;
    if (density <= 0)
        density = 1;
    pthread_mutex_lock(&s_mouseLock);
    s_cursorX = (float)x / density;
    s_cursorY = (float)y / density;
    pthread_mutex_unlock(&s_mouseLock);
    SDL_RunOnMainThread(WarpCursor, NULL, false);
}
#endif

static void Focus(int on)
{
    s_focus = on;
    ApplyCapture(NULL);
    if (on) {
        if (s_wasDeactivated)
            Push(WM_ACTIVATEAPP, TRUE, 0, NULL);
        return;
    }
    for (int i = 0; i < 256; i++)
        linux_keys[i] = 0;
    for (int i = 0; i < 4; i++)
        linux_mouseButtons[i] = 0;
    s_wasDeactivated = 1;
    Push(WM_ACTIVATEAPP, FALSE, 0, NULL);
}

static void Event(const SDL_Event* e)
{
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        Key(&e->key);
        break;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_WHEEL:
        pthread_mutex_lock(&s_mouseLock);
        if (e->type == SDL_EVENT_MOUSE_WHEEL) {
            s_wheel += e->wheel.y * 120;
        } else {
            s_cursorX = e->motion.x;
            s_cursorY = e->motion.y;
            if (s_focus) {
                s_mouseX += e->motion.xrel;
                s_mouseY += e->motion.yrel;
            }
        }
        pthread_mutex_unlock(&s_mouseLock);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        static const s8 button[] = {-1, 0, 2, 1, 3};   // SDL: left, middle, right, X1
        if (e->button.button < 5 && button[e->button.button] >= 0)
            linux_mouseButtons[button[e->button.button]] = e->button.down ? 0x80 : 0;
        break;
    }
    case SDL_EVENT_WINDOW_MOUSE_ENTER: s_cursorInside = 1; break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: s_cursorInside = 0; break;
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED: CountDisplays(); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: Focus(1); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: Focus(0); break;
    case SDL_EVENT_WINDOW_MINIMIZED: s_minimized = 1; break;
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_MAXIMIZED: s_minimized = 0; break;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: s_fullscreen = 1; break;   // also by the desktop's own shortcut
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: s_fullscreen = 0; break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        s_resized = (u32)SDL_GetTicks();
        UpdateSize();
        modern_Repaint();
        break;
    case SDL_EVENT_WINDOW_EXPOSED: modern_Repaint(); break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: Push(WM_CLOSE, 0, 0, NULL); break;
    case SDL_EVENT_QUIT:                     // a signal such as Ctrl+C in the terminal, or the window's closing once more
        if (!s_quit)
            Push(WM_CLOSE, 0, 0, NULL);
        break;
    }
}

int WINAPI GetMessageA(MSG* msg, HWND w, UINT first, UINT last)
{
    (void)w, (void)first, (void)last;
    for (;;) {
        Message m = {0};
        pthread_mutex_lock(&s_lock);
        const int have = s_count > 0;
        if (have) {
            m = s_queue[s_head];
            s_head = (s_head + 1) % 512;
            s_count--;
        }
        pthread_mutex_unlock(&s_lock);
        if (have && m.sent) {
            const LRESULT r = WindowProc(m.msg.message, m.msg.wParam, m.msg.lParam);
            pthread_mutex_lock(&s_lock);
            m.sent->result = r;
            m.sent->finished = 1;
            pthread_cond_signal(&m.sent->done);
            pthread_mutex_unlock(&s_lock);
            continue;
        }
        if (have) {
            *msg = m.msg;
            return 1;
        }
        if (s_quit) {
            *msg = (MSG){.message = WM_QUIT, .wParam = (WPARAM)s_quitCode};
            return 0;
        }
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 100))
            do
                Event(&e);
            while (SDL_PollEvent(&e));
    }
}

// Only the modern renderer asks, for messages of Windows' graphics drivers.
BOOL WINAPI PeekMessageA(MSG* msg, HWND w, UINT first, UINT last, UINT how)
{
    (void)msg, (void)w, (void)first, (void)last, (void)how;
    return FALSE;
}

DWORD WINAPI MsgWaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL all, DWORD ms, DWORD mask)
{
    (void)mask;
    return WaitForMultipleObjects(count, handles, all, ms);
}

// ---- window ----

int linux_InitWindows(void)
{
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR, "1");
    SDL_SetAppMetadata("Star Wars: Battle for Naboo", NULL, "bfn_re");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "no display: %s\n", SDL_GetError());
        return 0;
    }
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* d = SDL_GetDesktopDisplayMode(display);
    if (d) {
        s_desktop.w = (int)((float)d->w * d->pixel_density + 0.5f);
        s_desktop.h = (int)((float)d->h * d->pixel_density + 0.5f);
        s_desktop.hz = (int)(d->refresh_rate + 0.5f);
    }
    int n = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &n);
    for (int i = 0; i < n && s_modeCount < 256; i++) {
        const int w = (int)((float)modes[i]->w * modes[i]->pixel_density + 0.5f);
        const int h = (int)((float)modes[i]->h * modes[i]->pixel_density + 0.5f);
        s_modes[s_modeCount].w = w;
        s_modes[s_modeCount].h = h;
        s_modes[s_modeCount++].hz = (int)(modes[i]->refresh_rate + 0.5f);
    }
    SDL_free(modes);
    if (s_modeCount == 0)
        s_modes[s_modeCount++] = s_desktop;
    re_Log("window: %s, screen %dx%d at %d Hz", SDL_GetCurrentVideoDriver(), s_desktop.w, s_desktop.h, s_desktop.hz);
    return 1;
}

SDL_Window* linux_SdlWindow(void) { return s_window; }

int linux_NativeWindow(void** display, void** window)
{
    const SDL_PropertiesID p = SDL_GetWindowProperties(s_window);
    *display = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
    if (*display) {
        *window = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
        return 1;
    }
    *display = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
    const uintptr_t number = (uintptr_t)SDL_GetNumberProperty(p, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    memcpy(window, &number, sizeof number);   // not an address: tools/ptr32 leaves it alone this way
    return 0;
}

WORD WINAPI RegisterClassA(const WNDCLASSA* wc)
{
    if (strcmp(wc->lpszClassName, "HALClass") != 0)
        return 0;             // the debug log window
    s_proc = wc->lpfnWndProc;
    return 1;
}

HWND WINAPI CreateWindowExA(DWORD exStyle, const char* cls, const char* title, DWORD style, int x, int y, int w, int h,
                            HWND parent, HMENU menu, HINSTANCE inst, void* param)
{
    (void)exStyle, (void)cls, (void)title, (void)style, (void)x, (void)y, (void)w, (void)h, (void)parent, (void)menu, (void)inst,
        (void)param;
    windowed_Enabled();
    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Star Wars: Battle for Naboo");
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 640);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 480);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, s_fullscreen);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);   // bgfx draws
    s_window = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    if (!s_window) {
        re_Log("window: %s", SDL_GetError());
    } else {
        CountDisplays();
        u32 w = (u32)s_wantW, h = (u32)s_wantH;
        int maximized = 0;
        modern_SavedWindow(&w, &h, &maximized);
        s_wantW = (int)w;
        s_wantH = (int)h;
        SDL_SetWindowMinimumSize(s_window, 640, 480);
        extern u8 re_icon[] __attribute__((weak));          // tools/make_icon.py
        SDL_Surface* icon = re_icon ? SDL_CreateSurfaceFrom(32, 32, SDL_PIXELFORMAT_RGBA32, re_icon, 32 * 4) : NULL;
        if (icon) {
            if (!SDL_SetWindowIcon(s_window, icon))
                re_Log("window: no icon: %s", SDL_GetError());
            SDL_DestroySurface(icon);
        }
        SizeWindow(NULL);
        if (maximized && !s_fullscreen)
            SDL_MaximizeWindow(s_window);
        UpdateSize();
    }
    return s_window;
}

BOOL WINAPI ShowWindow(HWND w, int how)
{
    (void)w;
    if (!SDL_IsMainThread())
        return FALSE;
    if (how == SW_MINIMIZE)
        SDL_MinimizeWindow(s_window);
    else
        SDL_ShowWindow(s_window);
    UpdateSize();
    return TRUE;
}

BOOL WINAPI UpdateWindow(HWND w)
{
    (void)w;
    if (SDL_IsMainThread())
        SDL_SyncWindow(s_window);
    UpdateSize();
    return TRUE;
}

BOOL WINAPI GetClientRect(HWND w, RECT* r)
{
    *r = (RECT){0, 0, s_width, s_height};
    return w != NULL;
}

BOOL WINAPI AdjustWindowRectEx(RECT* r, DWORD style, BOOL menu, DWORD exStyle)
{
    (void)r, (void)style, (void)menu, (void)exStyle;
    return TRUE;
}

HWND WINAPI GetForegroundWindow(void) { return s_focus ? (HWND)s_window : NULL; }
BOOL WINAPI IsIconic(HWND w) { (void)w; return s_minimized; }

int WINAPI GetSystemMetrics(int index) { return index == SM_CXSCREEN ? s_desktop.w : index == SM_CYSCREEN ? s_desktop.h : 0; }

BOOL WINAPI EnumDisplaySettingsA(const char* device, DWORD index, DEVMODEA* dm)
{
    (void)device;
    if (index != ENUM_CURRENT_SETTINGS && index >= (DWORD)s_modeCount)
        return FALSE;
    const int current = index == ENUM_CURRENT_SETTINGS;
    dm->dmBitsPerPel = 32;
    dm->dmPelsWidth = (DWORD)(current ? s_desktop.w : s_modes[index].w);
    dm->dmPelsHeight = (DWORD)(current ? s_desktop.h : s_modes[index].h);
    dm->dmDisplayFrequency = (DWORD)(current ? s_desktop.hz : s_modes[index].hz);
    return TRUE;
}

int WINAPI MessageBoxA(HWND owner, const char* text, const char* title, UINT type)
{
    (void)owner, (void)type;
    fprintf(stderr, "%s: %s\n", title, text);
    re_Log("%s: %s", title, text);
    if (SDL_IsMainThread())
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, NULL);
    return 1;
}

// ---- dx_glue/windowed.h ----
// There is no exclusive full screen here: always "windowed".

int windowed_Enabled(void)
{
    if (s_fullscreen < 0) {
        const char* v = getenv("RE_WINDOWED");
        s_display = !v || !*v ? modern_SavedDisplay(DISPLAY_BORDERLESS) : *v == '0' ? DISPLAY_BORDERLESS : DISPLAY_WINDOW;
        s_fullscreen = s_display != DISPLAY_WINDOW;
        if (s_fullscreen)
            s_altEnter = s_display;
    }
    return 1;
}

int windowed_Fullscreen(void) { return s_fullscreen; }

static void SDLCALL SizeWindow(void* unused)
{
    (void)unused;
    if (!s_window || s_fullscreen || s_wantW <= 0 || s_wantH <= 0)
        return;
    float w = (float)s_wantW, h = (float)s_wantH, density = SDL_GetWindowPixelDensity(s_window);
    SDL_Rect room;
    if (density <= 0)
        density = 1;
    w /= density;
    h /= density;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(s_window), &room) && room.w > 0 && room.h > 0) {
        float s = 1;
        if (w > (float)room.w)
            s = (float)room.w / w;
        if (h * s > (float)room.h)
            s = (float)room.h / h;
        w *= s;
        h *= s;
    }
    SDL_SetWindowSize(s_window, (int)(w + 0.5f), (int)(h + 0.5f));
}

void windowed_Resize(u32 width, u32 height)
{
    (void)width, (void)height;
    if (s_display == DISPLAY_FULLSCREEN)
        SDL_RunOnMainThread(ApplyDisplay, NULL, false);   // not waited for: the window thread may wait for this one
}

void windowed_SetPictureSize(u32 width, u32 height)
{
    s_pictureW = width;
    s_pictureH = height;
}

u32 windowed_Setup(void* hwnd)
{
    (void)hwnd;
    windowed_Resize(640, 480);
    return 8;                                // DDSCL_NORMAL
}

void windowed_ReleaseDevice(void) {}
void windowed_PresentFlip(u32 vsync) { (void)vsync; }
void windowed_Present(void) {}
void windowed_Shutdown(void) {}
