// The parts of the window mode (windowed.c) that only deal with the picture: where it goes in the window, the pace, and
// screenshots. Not original code.
#if defined RE_ENHANCEMENTS || defined RE_MODERN_RENDERER
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "re/hook.h"
#include "dx_glue/d3d.h"
#include "dx_glue/windowed.h"

// Where a picture goes in the window: as large as fits, in the middle. Full screen, 1280x1024 is 4:3 like on the monitors of
// the time.
void windowed_FitPicture(s32 clientW, s32 clientH, s32 srcW, s32 srcH, s32* x, s32* y, s32* w, s32* h)
{
    if (windowed_Fullscreen() && srcW * 3 < srcH * 4) {
        srcW = 4;
        srcH = 3;
    }
    *w = clientW;
    *h = clientH;
    if (clientW * srcH > clientH * srcW)
        *w = clientH * srcW / srcH;
    else
        *h = clientW * srcH / srcW;
    *x = (clientW - *w) / 2;
    *y = (clientH - *h) / 2;
}

// Full screen, Flip with DDFLIP_WAIT waits for the vertical blank (the game's frame limiter when vsync is on).
// An offscreen flip and a windowed Blt do not, so with vsync pace the presents to the display refresh rate.
void windowed_Pace(void)
{
    static LARGE_INTEGER freq;
    static LONGLONG period;
    static LARGE_INTEGER last;
    if (!period) {
        DEVMODEA dm;
        memset(&dm, 0, sizeof(dm));
        dm.dmSize = sizeof(dm);
        u32 hz = EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) ? dm.dmDisplayFrequency : 0;
        if (hz < 30 || hz > 240)
            hz = 60;
        QueryPerformanceFrequency(&freq);
        period = freq.QuadPart / hz;
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    LONGLONG due = last.QuadPart + period;
    if (last.QuadPart && now.QuadPart < due) {
        LONGLONG ms = (due - now.QuadPart) * 1000 / freq.QuadPart;
        if (ms > 2)
            Sleep((DWORD)(ms - 2));
        do {
            QueryPerformanceCounter(&now);
        } while (now.QuadPart < due);
        last.QuadPart = due;
    } else {
        last = now;
    }
}

// Demos: a frame may take no less than its recorded time.
void windowed_WaitFrame(f32 seconds)
{
    static LONGLONG due;
    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    LONGLONG length = (LONGLONG)((double)seconds * (double)freq.QuadPart);
    if (now.QuadPart < due && due - now.QuadPart <= freq.QuadPart) {
        LONGLONG ms = (due - now.QuadPart) * 1000 / freq.QuadPart;
        if (ms > 2)
            Sleep((DWORD)(ms - 2));
        do {
            QueryPerformanceCounter(&now);
        } while (now.QuadPart < due);
        due += length;
    } else {
        due = now.QuadPart + length;
    }
}

// Screenshots without a virtual desktop: env RE_SHOT = "SEC[,SEC...]" (seconds after process start) and
// RE_SHOT_PATH = file prefix. At the first present at or after each time the front buffer is written to
// "<prefix>.<SEC>s.bmp" (24-bit). tools/run_game.sh --shot sets both and converts the files to PNG.
static int s_shotTimes[16], s_shotCount = -1, s_shotNext;

static double SecondsSinceStart(void)
{
    FILETIME created, exited, kernel, user, now;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER a = {{created.dwLowDateTime, created.dwHighDateTime}};
    ULARGE_INTEGER b = {{now.dwLowDateTime, now.dwHighDateTime}};
    return (double)(b.QuadPart - a.QuadPart) / 1e7;
}

void windowed_WriteBmp(int sec, const u8* bgr, u32 w, u32 h)
{
    const u32 row = (w * 3 + 3) & ~3u;
    char path[MAX_PATH];
    wsprintfA(path, "%s.%ds.bmp", getenv("RE_SHOT_PATH"), sec);
    BITMAPFILEHEADER fh = {0x4d42, (DWORD)(sizeof fh + sizeof(BITMAPINFOHEADER) + row * h), 0, 0,
                           (DWORD)(sizeof fh + sizeof(BITMAPINFOHEADER))};
    BITMAPINFOHEADER ih = {sizeof ih, (LONG)w, (LONG)h, 1, 24, BI_RGB, row * h, 0, 0, 0, 0};
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD n;
        WriteFile(f, &fh, sizeof fh, &n, NULL);
        WriteFile(f, &ih, sizeof ih, &n, NULL);
        WriteFile(f, bgr, row * h, &n, NULL);
        CloseHandle(f);
        re_Log("windowed: screenshot %s\n", path);
    }
}

int windowed_ShotDue(void)
{
    if (s_shotCount < 0) {
        s_shotCount = 0;
        const char* list = getenv("RE_SHOT");
        while (list && *list && s_shotCount < 16) {
            s_shotTimes[s_shotCount++] = atoi(list);
            list = strchr(list, ',');
            list = list ? list + 1 : NULL;
        }
    }
    if (s_shotNext < s_shotCount && SecondsSinceStart() >= s_shotTimes[s_shotNext])
        return s_shotTimes[s_shotNext++];
    return -1;
}

void windowed_SaveShot(int sec, const u32* rgba, u32 width, u32 height)
{
    const u32 row = (width * 3 + 3) & ~3u;
    u8* out = getenv("RE_SHOT_PATH") ? malloc(row * height) : NULL;
    if (!out)
        return;
    for (u32 y = 0; y < height; y++) {
        u8* dst = out + (height - 1 - y) * row;
        for (u32 x = 0; x < width; x++, rgba++, dst += 3) {
            dst[0] = (u8)(*rgba >> 16);
            dst[1] = (u8)(*rgba >> 8);
            dst[2] = (u8)*rgba;
        }
    }
    windowed_WriteBmp(sec, out, width, height);
    free(out);
}
#endif
