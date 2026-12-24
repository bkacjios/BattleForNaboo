// gsys log window: opened when the environment variable <APP>_ENABLE_LOG is set.
//
// Up to 8 windows with a grid of characters each, 256 rows of 128 at most.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>
#include <string.h>

typedef struct LogWindow {
    u8 text[256][128];          // +0x0000 character grid, rows of 128
    u16 curCol;                 // +0x8000 write position
    u16 curRow;                 // +0x8002
    u16 clientW;                // +0x8004 client size in pixels (WM_SIZE)
    u16 clientH;                // +0x8006
    u16 scrollCol;              // +0x8008 first visible column
    u16 scrollRow;              // +0x800a first visible row
    TEXTMETRICA tm;             // +0x800c
    u16 cols;                   // +0x8044 used columns
    u16 rows;                   // +0x8046 used rows
    u8 autoScroll;              // +0x8048
    u8 unk_8049[3];
    HWND hwnd;                  // +0x804c
} LogWindow;                    // 0x8050
RE_LAYOUT32(LogWindow, 0x8050);

RE_VAR(0x0059E880, LogWindow[9], g_LogWindows);
RE_VAR_DEF(0x0059E880, 0x482D0, LogWindow[9], g_LogWindows);
#define g_CurLogWindow RE_GLOBAL(0x0053A018, u16)

void __fastcall LogWin_Clear(HDC hdc)
{
    SelectObject(hdc, GetStockObject(SYSTEM_FIXED_FONT));
    LogWindow* w = &g_LogWindows[g_CurLogWindow];
    GetTextMetricsA(hdc, &w->tm);
    memset(w->text, 0x20, sizeof(w->text));
    w->curRow = 0;
    w->curCol = 0;
    w->scrollCol = 0;
    w->scrollRow = 0;
}
RE_HOOK(0x00411560, LogWin_Clear);

// Visible extent: ceil(client / cell), cut so that scroll + visible stays inside the used area.
static u16 Visible(u16 client, s32 cell, u16 scroll, u16 used)
{
    u16 v = (u16)(((s32)client + cell - 1) / cell);
    if ((s32)scroll + (s32)v > (s32)used)
        v = (u16)(used - scroll);
    return v;
}

u16 __fastcall LogWin_VisibleCols(u32 win)
{
    LogWindow* w = &g_LogWindows[win & 0xffff];
    return Visible(w->clientW, w->tm.tmMaxCharWidth, w->scrollCol, w->cols);
}
RE_HOOK(0x00411620, LogWin_VisibleCols);

u16 __fastcall LogWin_VisibleRows(u32 win)
{
    LogWindow* w = &g_LogWindows[win & 0xffff];
    return Visible(w->clientH, w->tm.tmHeight, w->scrollRow, w->rows);
}
RE_HOOK(0x004116A0, LogWin_VisibleRows);

void __fastcall LogWin_Invalidate(u32 win)
{
    SendMessageA(g_LogWindows[win & 0xffff].hwnd, 0x400, 0, 0);
}
RE_HOOK(0x00411720, LogWin_Invalidate);

void __fastcall LogWin_Paint(HDC hdc, u32 win)
{
    SelectObject(hdc, GetStockObject(SYSTEM_FIXED_FONT));
    u32 cols = LogWin_VisibleCols(win);
    s32 rows = LogWin_VisibleRows(win);
    if (cols == 0)
        return;
    LogWindow* w = &g_LogWindows[win & 0xffff];
    for (s32 i = 0; i < rows; i++)
        TextOutA(hdc, 0, w->tm.tmHeight * i, (const char*)&w->text[w->scrollRow + i][w->scrollCol], cols);
}
RE_HOOK(0x00411760, LogWin_Paint);

// pads the line with blanks, advances, scrolls the grid up one row when full.
void __fastcall LogWin_NewLine(u32 win)
{
    LogWindow* w = &g_LogWindows[win & 0xffff];
    while (w->curCol < w->cols) {
        w->text[w->curRow][w->curCol] = 0x20;
        w->curCol++;
    }
    w->curCol = 0;
    w->curRow++;
    if (w->curRow == w->rows) {
        for (u32 i = 1; i < w->rows; i++)
            memcpy(w->text[(s32)(i - 1)], w->text[i], 0x80);
        w->curRow = w->rows - 1;
        memset(w->text[w->rows - 1], 0x20, 0x80);
    }
}
RE_HOOK(0x00411830, LogWin_NewLine);

void __fastcall LogWin_PutString(u32 win, const char* text)
{
    LogWindow* w = &g_LogWindows[win & 0xffff];
    for (; *text; text++) {
        if (*text != '\n') {
            w->text[w->curRow][w->curCol] = (u8)*text;
            w->curCol++;
            if (w->curCol != w->cols)
                continue;
        }
        LogWin_NewLine(win);
    }
}
RE_HOOK(0x00411960, LogWin_PutString);

// scrolls so the newest row is visible (WM_USER+1 to the window); true if it did.
u8 __fastcall LogWin_AutoScroll(u32 win)
{
    LogWindow* w = &g_LogWindows[win & 0xffff];
    if (!w->autoScroll)
        return 0;
    u32 visible = LogWin_VisibleRows(win);
    if ((s32)((s32)w->curRow - (s32)w->scrollRow) < (s32)visible)
        return 0;
    u32 top = (u32)((s32)w->curRow - (s32)(LogWin_VisibleRows(win) & 0xffff) + 1);
    SendMessageA(w->hwnd, 0x401, 0, (LPARAM)(top << 16));
    return 1;
}
RE_HOOK(0x00411A00, LogWin_AutoScroll);

void __fastcall LogWin_Print(u32 win, const char* text)
{
    if (g_LogWindows[win & 0xffff].hwnd == 0)
        return;
    LogWin_PutString(win, text);
    if (!LogWin_AutoScroll(win))
        LogWin_Invalidate(win);
}
RE_HOOK(0x00411AA0, LogWin_Print);

// ---------------------------------------------------------------- window class, window procedure, creation

RE_VAR(0x005FB840, HINSTANCE, g_hInstance);
RE_VAR(0x005F5260, WNDCLASSA, g_LogWndClass);
RE_VAR_DEF(0x005F5260, 0x28, WNDCLASSA, g_LogWndClass);
#define LOGWIN_COUNT  9                                  // window 0 is the placeholder for "no window", 1..8 are real
#define LOGWIN_CLASS  "ShellClass"

LRESULT __stdcall LogWin_WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

// clears the window table and registers the class (cbWndExtra 2: the window's slot index).
u8 __cdecl LogWin_RegisterClass(void)
{
    for (s32 i = 0; i < LOGWIN_COUNT; i++)
        g_LogWindows[i].hwnd = 0;
    g_LogWindows[0].tm.tmMaxCharWidth = 1;
    g_LogWindows[0].tm.tmHeight = 1;
    g_LogWndClass.style = 0;
    g_LogWndClass.lpfnWndProc = LogWin_WndProc;
    g_LogWndClass.cbClsExtra = 0;
    g_LogWndClass.cbWndExtra = 2;
    g_LogWndClass.hInstance = g_hInstance;
    g_LogWndClass.hIcon = LoadIconA(0, (LPCSTR)IDI_APPLICATION);
    g_LogWndClass.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    g_LogWndClass.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    g_LogWndClass.lpszMenuName = 0;
    g_LogWndClass.lpszClassName = LOGWIN_CLASS;
    return RegisterClassA(&g_LogWndClass) != 0;
}
RE_HOOK(0x00412360, LogWin_RegisterClass);

// sends WM_DESTROY (message 2, not WM_CLOSE) to every open window. LogWin_WndProc does not handle it, so
// DefMDIChildProc gets it.
void __cdecl LogWin_DestroyAll(void)
{
    for (s32 i = 0; i < LOGWIN_COUNT; i++) {
        if (g_LogWindows[i].hwnd != 0)
            SendMessageA(g_LogWindows[i].hwnd, WM_DESTROY, 0, 0);
    }
}
RE_HOOK(0x00412440, LogWin_DestroyAll);

// opens the first free window slot (1..8), returns its index or 0 when none is free or the window could
// not be created. x/y are the screen position, w/h the client size in characters / rows; cols/rows the size of the
// text grid. g_CurLogWindow is set before CreateWindowEx so that WM_CREATE clears the right grid. The WM_SIZE sent
// during CreateWindowEx still sees slot 0 (SetWindowWord comes after): kept.
u16 __fastcall LogWin_Create(const char* title, s16 x, s16 y, s16 w, s16 h, u16 cols, u16 rows, u8 autoScroll)
{
    u16 idx = 1;
    for (;;) {
        if (g_LogWindows[idx].hwnd == 0)
            break;
        idx++;
        if (idx >= LOGWIN_COUNT)
            return 0;
    }
    g_CurLogWindow = idx;
    LogWindow* win = &g_LogWindows[idx];
    win->cols = cols;
    win->rows = rows;
    win->autoScroll = autoScroll;
    win->hwnd = CreateWindowExA(WS_EX_APPWINDOW, LOGWIN_CLASS, title, 0x02C40000, CW_USEDEFAULT, CW_USEDEFAULT,
                                CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, g_hInstance, 0);
    if (win->hwnd == 0)
        return 0;
    SetWindowWord(win->hwnd, 0, idx);
    // outer size: frame + caption + scroll bar + w characters / h rows of the system fixed font
    s32 outerH = GetSystemMetrics(SM_CYCAPTION) + GetSystemMetrics(SM_CYFRAME) * 2 + GetSystemMetrics(SM_CYHSCROLL) +
                 win->tm.tmHeight * h;
    s32 outerW = GetSystemMetrics(SM_CXBORDER) + GetSystemMetrics(SM_CXFRAME) * 2 + GetSystemMetrics(SM_CXVSCROLL) +
                 win->tm.tmMaxCharWidth * w;
    SetWindowPos(win->hwnd, 0, x, y, outerW, outerH, 0);
    ShowWindow(win->hwnd, SW_SHOWNORMAL);
    UpdateWindow(win->hwnd);
    return idx;
}
RE_HOOK(0x004121A0, LogWin_Create);

// Moves one scroll position by a scroll bar message code (SB_LINEUP .. SB_THUMBPOSITION); `total` is the used extent,
// `visible()` the visible extent. Returns the new position.
static u16 ScrollBy(u32 win, u16 pos, u16 total, u16 (__fastcall *visible)(u32), WPARAM wParam)
{
    switch ((s16)wParam) {
    case SB_LINEUP:
        if (pos != 0)
            pos--;
        break;
    case SB_LINEDOWN:
        if ((s32)pos < (s32)total - (s32)visible(win))
            pos++;
        break;
    case SB_PAGEUP:
        if (pos > visible(win))
            pos -= visible(win);
        else
            pos = 0;
        break;
    case SB_PAGEDOWN:
        if ((s32)pos + (s32)visible(win) * 2 > (s32)total)
            pos = (u16)(total - visible(win));
        else
            pos += visible(win);
        break;
    case SB_THUMBPOSITION:
    case SB_THUMBTRACK:
        pos = (u16)(wParam >> 16);
        break;
    }
    return pos;
}

// WM_CREATE clears the grid, WM_SIZE sets the scroll bars, WM_PAINT paints, WM_HSCROLL / WM_VSCROLL move the
// view, WM_USER (0x400) repaints, WM_USER+1 (0x401) sets the view from lParam (hi = row, lo = column). WM_CLOSE is
// swallowed (does nothing); every other message goes to DefMDIChildProc (not DefWindowProc).
LRESULT __stdcall LogWin_WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    u32 idx = GetWindowWord(hwnd, 0);
    LogWindow* w = &g_LogWindows[idx];
    switch (msg) {
    case WM_CREATE: {
        HDC dc = GetDC(hwnd);
        LogWin_Clear(dc);
        ReleaseDC(hwnd, dc);
        return 0;
    }
    case WM_SIZE: {
        SCROLLINFO si;
        w->clientW = (u16)lParam;
        w->clientH = (u16)((u32)lParam >> 16);
        u16 visRows = LogWin_VisibleRows(idx);
        if (visRows < w->rows) {
            si.cbSize = sizeof si;
            si.fMask = SIF_RANGE | SIF_PAGE;
            si.nMin = 0;
            si.nMax = w->rows - 1;
            si.nPage = visRows;
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            ShowScrollBar(hwnd, SB_VERT, TRUE);
        } else {
            ShowScrollBar(hwnd, SB_VERT, FALSE);
        }
        u16 visCols = LogWin_VisibleCols(idx);
        if (visCols < w->cols) {
            si.cbSize = sizeof si;
            si.fMask = SIF_RANGE | SIF_PAGE;
            si.nMin = 0;
            si.nMax = w->cols - 1;
            si.nPage = visCols;
            SetScrollInfo(hwnd, SB_HORZ, &si, TRUE);
            ShowScrollBar(hwnd, SB_HORZ, TRUE);
        } else {
            ShowScrollBar(hwnd, SB_HORZ, FALSE);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        LogWin_Paint(ps.hdc, idx);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        return 0;
    case WM_HSCROLL: {
        u16 old = w->scrollCol;
        w->scrollCol = ScrollBy(idx, old, w->cols, LogWin_VisibleCols, wParam);
        SetScrollPos(hwnd, SB_HORZ, w->scrollCol, TRUE);
        if (old != w->scrollCol)
            LogWin_Invalidate(idx);
        return 0;
    }
    case WM_VSCROLL: {
        u16 old = w->scrollRow;
        w->scrollRow = ScrollBy(idx, old, w->rows, LogWin_VisibleRows, wParam);
        SetScrollPos(hwnd, SB_VERT, w->scrollRow, TRUE);
        if (old != w->scrollRow)
            LogWin_Invalidate(idx);
        return 0;
    }
    case 0x400: {
        HDC dc = GetDC(hwnd);
        LogWin_Paint(dc, idx);
        ReleaseDC(hwnd, dc);
        return 0;
    }
    case 0x401: {
        u16 oldCol = w->scrollCol;
        u16 oldRow = w->scrollRow;
        w->scrollRow = (u16)((u32)lParam >> 16);
        w->scrollCol = (u16)lParam;
        SetScrollPos(hwnd, SB_VERT, w->scrollRow, TRUE);
        SetScrollPos(hwnd, SB_HORZ, w->scrollCol, TRUE);
        if (oldRow != w->scrollRow || oldCol != w->scrollCol)
            LogWin_Invalidate(idx);
        return 0;
    }
    default:
        return DefMDIChildProcA(hwnd, msg, wParam, lParam);
    }
}
RE_HOOK(0x00411AF0, LogWin_WndProc);

// Size of the window on the screen.
s32 __fastcall LogWin_GetWidth(u32 win)
{
    RECT rc;
    GetWindowRect(g_LogWindows[win & 0xffff].hwnd, &rc);
    return rc.right - rc.left;
}
RE_HOOK(0x00412480, LogWin_GetWidth);

s32 __fastcall LogWin_GetHeight(u32 win)
{
    RECT rc;
    GetWindowRect(g_LogWindows[win & 0xffff].hwnd, &rc);
    return rc.bottom - rc.top;
}
RE_HOOK(0x004124D0, LogWin_GetHeight);
