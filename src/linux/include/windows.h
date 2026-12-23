// The part of the Windows API that the game's source uses, for the native Linux build: the declarations. The functions are in
// src/linux/*.c. Only what is used is here, with the values and structure layouts of the Windows SDK.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include "re/prelude.h"   // __stdcall and the others

#define WINAPI __stdcall
#define CALLBACK __stdcall

typedef int BOOL;
typedef unsigned char BYTE;
typedef uint16_t WORD, USHORT;
#ifdef RE_64
typedef unsigned int DWORD, ULONG;
typedef int LONG, LSTATUS;
#else
typedef unsigned long DWORD, ULONG;   // 32 bits: this is a 32-bit build
typedef long LONG, LSTATUS;
#endif
typedef unsigned int UINT;
typedef long long LONGLONG;
typedef unsigned long long ULONGLONG;
typedef uintptr_t WPARAM, DWORD_PTR, ULONG_PTR;
typedef intptr_t LPARAM, LRESULT, LONG_PTR;
typedef void *HANDLE, *HGLOBAL, *HMODULE, *HINSTANCE, *HWND, *HDC, *HICON, *HCURSOR, *HBRUSH, *HGDIOBJ, *HMENU, *HKEY, *LPVOID;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef DWORD* LPDWORD;
typedef WORD* LPWORD;
typedef int(WINAPI* FARPROC)(void);
typedef DWORD(WINAPI* LPTHREAD_START_ROUTINE)(LPVOID);
typedef LRESULT(CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
_Static_assert(sizeof(DWORD) == 4, "the game's are 32-bit");

#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define INFINITE 0xffffffffu
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define LOWORD(v) ((WORD)(v))
#define HIWORD(v) ((WORD)((DWORD)(v) >> 16))
#define MAKELPARAM(lo, hi) ((LPARAM)((WORD)(lo) | (DWORD)(WORD)(hi) << 16))
#define MAKEINTRESOURCEA(id) ((const char*)(uintptr_t)(id))

// ---- structures ----
typedef struct POINT { LONG x, y; } POINT;
typedef struct RECT { LONG left, top, right, bottom; } RECT;
typedef struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef union LARGE_INTEGER { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER;
typedef union ULARGE_INTEGER { struct { DWORD LowPart, HighPart; }; ULONGLONG QuadPart; } ULARGE_INTEGER;
typedef struct CRITICAL_SECTION { uint32_t mutex[6]; } CRITICAL_SECTION;   // the game's data has 24 bytes for each
typedef struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME;
typedef struct MSG { HWND P32 hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef struct WNDCLASSA {
    UINT style;
    WNDPROC P32 lpfnWndProc;
    int cbClsExtra, cbWndExtra;
    HINSTANCE P32 hInstance;
    HICON P32 hIcon;
    HCURSOR P32 hCursor;
    HBRUSH P32 hbrBackground;
    const char * P32 lpszMenuName, * P32 lpszClassName;
} WNDCLASSA;
typedef struct PAINTSTRUCT { HDC P32 hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; BYTE rgbReserved[32]; } PAINTSTRUCT;
typedef struct TEXTMETRICA {
    LONG tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth, tmWeight,
        tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
    BYTE tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar, tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
} TEXTMETRICA;
typedef struct SCROLLINFO { UINT cbSize, fMask; int nMin, nMax; UINT nPage; int nPos, nTrackPos; } SCROLLINFO;
typedef struct DEVMODEA {
    BYTE dmDeviceName[32];
    WORD dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra;
    DWORD dmFields;
    BYTE unused[16 + 10 + 32];
    WORD dmLogPixels;
    DWORD dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency;
    DWORD unused2[8];
} DEVMODEA;
typedef struct OSVERSIONINFOA {
    DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
    char szCSDVersion[128];
} OSVERSIONINFOA;
typedef struct SYSTEM_INFO {
    DWORD dwOemId, dwPageSize;
    void * P32 lpMinimumApplicationAddress, * P32 lpMaximumApplicationAddress;
    DWORD_PTR dwActiveProcessorMask;
    DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity;
    WORD wProcessorLevel, wProcessorRevision;
} SYSTEM_INFO;
typedef struct MEMORYSTATUS {
    DWORD dwLength, dwMemoryLoad;
    size_t dwTotalPhys, dwAvailPhys, dwTotalPageFile, dwAvailPageFile, dwTotalVirtual, dwAvailVirtual;
} MEMORYSTATUS;
typedef struct WIN32_FIND_DATAA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    char cFileName[MAX_PATH], cAlternateFileName[14];
} WIN32_FIND_DATAA;
#pragma pack(push, 2)
typedef struct BITMAPFILEHEADER { WORD bfType; DWORD bfSize; WORD bfReserved1, bfReserved2; DWORD bfOffBits; } BITMAPFILEHEADER;
#pragma pack(pop)
typedef struct BITMAPINFOHEADER {
    DWORD biSize;
    LONG biWidth, biHeight;
    WORD biPlanes, biBitCount;
    DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter;
    DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER;
#define BI_RGB 0

// ---- threads and synchronisation (kernel.c) ----
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u
#define WAIT_FAILED 0xffffffffu
#define CREATE_SUSPENDED 4
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x10000
enum { THREAD_PRIORITY_NORMAL = 0, THREAD_PRIORITY_ABOVE_NORMAL = 1, THREAD_PRIORITY_HIGHEST = 2,
       THREAD_PRIORITY_TIME_CRITICAL = 15, THREAD_PRIORITY_IDLE = -15, THREAD_PRIORITY_LOWEST = -2,
       THREAD_PRIORITY_BELOW_NORMAL = -1 };
void WINAPI InitializeCriticalSection(CRITICAL_SECTION* cs);
void WINAPI EnterCriticalSection(CRITICAL_SECTION* cs);
void WINAPI LeaveCriticalSection(CRITICAL_SECTION* cs);
void WINAPI DeleteCriticalSection(CRITICAL_SECTION* cs);
HANDLE WINAPI CreateEventA(void* security, BOOL manualReset, BOOL initial, const char* name);
HANDLE WINAPI CreateSemaphoreA(void* security, LONG initial, LONG maximum, const char* name);
HANDLE WINAPI CreateMutexA(void* security, BOOL owned, const char* name);
BOOL WINAPI SetEvent(HANDLE h);
BOOL WINAPI ResetEvent(HANDLE h);
BOOL WINAPI ReleaseSemaphore(HANDLE h, LONG count, LONG* previous);
BOOL WINAPI ReleaseMutex(HANDLE h);
DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms);
DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE P32* handles, BOOL all, DWORD ms);
BOOL WINAPI CloseHandle(HANDLE h);
HANDLE WINAPI CreateThread(void* security, size_t stack, LPTHREAD_START_ROUTINE fn, void* param, DWORD flags, DWORD* id);
DWORD WINAPI ResumeThread(HANDLE h);
DWORD WINAPI SuspendThread(HANDLE h);
BOOL WINAPI TerminateThread(HANDLE h, DWORD code);
BOOL WINAPI SetThreadPriority(HANDLE h, int priority);
HANDLE WINAPI GetCurrentThread(void);
DWORD WINAPI GetCurrentThreadId(void);
void WINAPI Sleep(DWORD ms);
static inline LONG InterlockedIncrement(volatile LONG* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedDecrement(volatile LONG* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchange(volatile LONG* p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchangeAdd(volatile LONG* p, LONG v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }

// ---- time ----
DWORD WINAPI GetTickCount(void);
BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* t);
BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* f);
void WINAPI GetLocalTime(SYSTEMTIME* t);
void WINAPI GetSystemTimeAsFileTime(FILETIME* t);
BOOL WINAPI GetProcessTimes(HANDLE process, FILETIME* created, FILETIME* exited, FILETIME* kernel, FILETIME* user);
int WINAPI GetTimeFormatA(DWORD locale, DWORD flags, const SYSTEMTIME* t, const char* format, char* out, int size);
int WINAPI GetDateFormatA(DWORD locale, DWORD flags, const SYSTEMTIME* t, const char* format, char* out, int size);

// ---- memory, system ----
#define GMEM_FIXED 0
#define GMEM_MOVEABLE 2
#define GMEM_NOCOMPACT 0x10
#define GMEM_NODISCARD 0x20
#define GMEM_ZEROINIT 0x40
#define GPTR 0x40
HGLOBAL WINAPI GlobalAlloc(UINT flags, size_t size);
void* WINAPI GlobalLock(HGLOBAL h);
BOOL WINAPI GlobalUnlock(HGLOBAL h);
HGLOBAL WINAPI GlobalFree(HGLOBAL h);
void WINAPI GlobalMemoryStatus(MEMORYSTATUS* ms);
void WINAPI GetSystemInfo(SYSTEM_INFO* si);
BOOL WINAPI GetVersionExA(OSVERSIONINFOA* vi);
HANDLE WINAPI GetCurrentProcess(void);
DWORD WINAPI GetCurrentProcessId(void);
const char* WINAPI GetCommandLineA(void);
DWORD WINAPI GetEnvironmentVariableA(const char* name, char* buf, DWORD size);
BOOL WINAPI IsBadReadPtr(const void* p, uintptr_t size);
void WINAPI OutputDebugStringA(const char* text);
void WINAPI ExitProcess(UINT code) __attribute__((noreturn));
USHORT WINAPI RtlCaptureStackBackTrace(ULONG skip, ULONG count, void* P32* frames, ULONG* hash);
HMODULE WINAPI LoadLibraryA(const char* name);
HMODULE WINAPI GetModuleHandleA(const char* name);
FARPROC WINAPI GetProcAddress(HMODULE module, const char* name);
BOOL WINAPI FreeLibrary(HMODULE module);
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _strdup strdup
int wsprintfA(char* out, const char* format, ...);
int WINAPI lstrcmpiA(const char* a, const char* b);
int WINAPI MulDiv(int a, int b, int c);

// ---- files (files.c) ----
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
enum { CREATE_NEW = 1, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING };
#define FILE_ATTRIBUTE_READONLY 1
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define INVALID_FILE_ATTRIBUTES 0xffffffffu
#define INVALID_SET_FILE_POINTER 0xffffffffu
enum { FILE_BEGIN, FILE_CURRENT, FILE_END };
enum { DRIVE_UNKNOWN, DRIVE_NO_ROOT_DIR, DRIVE_REMOVABLE, DRIVE_FIXED, DRIVE_REMOTE, DRIVE_CDROM };
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NO_MORE_FILES 18
DWORD WINAPI GetLastError(void);
void WINAPI SetLastError(DWORD error);
HANDLE WINAPI CreateFileA(const char* path, DWORD access, DWORD share, void* security, DWORD disposition, DWORD flags, HANDLE t);
BOOL WINAPI ReadFile(HANDLE h, void* buf, DWORD size, DWORD* got, void* overlapped);
BOOL WINAPI WriteFile(HANDLE h, const void* buf, DWORD size, DWORD* put, void* overlapped);
DWORD WINAPI SetFilePointer(HANDLE h, LONG distance, LONG* high, DWORD whence);
DWORD WINAPI GetFileSize(HANDLE h, DWORD* high);
BOOL WINAPI GetFileTime(HANDLE h, FILETIME* created, FILETIME* accessed, FILETIME* written);
BOOL WINAPI FileTimeToDosDateTime(const FILETIME* t, WORD* date, WORD* time);
HANDLE WINAPI FindFirstFileA(const char* pattern, WIN32_FIND_DATAA* fd);
BOOL WINAPI FindNextFileA(HANDLE h, WIN32_FIND_DATAA* fd);
BOOL WINAPI FindClose(HANDLE h);
UINT WINAPI GetDriveTypeA(const char* root);
BOOL WINAPI GetVolumeInformationA(const char* root, char* label, DWORD labelSize, DWORD* serial, DWORD* maxName, DWORD* flags,
                                  char* fs, DWORD fsSize);
DWORD WINAPI GetFileAttributesA(const char* path);
BOOL WINAPI CreateDirectoryA(const char* path, void* security);
DWORD WINAPI GetFullPathNameA(const char* path, DWORD size, char* buf, char* P32* part);
DWORD WINAPI SearchPathA(const char* path, const char* file, const char* ext, DWORD size, char* buf, char* P32* part);

// ---- registry (the functions: sdl/registry.h) ----
#define HKEY_CURRENT_USER ((HKEY)0x80000001u)
#define HKEY_LOCAL_MACHINE ((HKEY)0x80000002u)
#define KEY_QUERY_VALUE 1
#define KEY_SET_VALUE 2
#define KEY_READ 0x20019
#define KEY_ALL_ACCESS 0xf003f
#define REG_SZ 1
#define REG_BINARY 3
#define REG_DWORD 4

// ---- window and messages (window.c) ----
enum {
    WM_CREATE = 1, WM_DESTROY = 2, WM_MOVE = 3, WM_SIZE = 5, WM_PAINT = 0xf, WM_CLOSE = 0x10, WM_QUIT = 0x12,
    WM_ACTIVATEAPP = 0x1c, WM_SETCURSOR = 0x20, WM_KEYDOWN = 0x100, WM_KEYUP, WM_CHAR, WM_SYSKEYDOWN = 0x104, WM_SYSKEYUP,
    WM_SYSCHAR, WM_SYSCOMMAND = 0x112, WM_HSCROLL = 0x114, WM_VSCROLL = 0x115, WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN, WM_LBUTTONUP,
    WM_RBUTTONDOWN = 0x204, WM_RBUTTONUP, WM_MBUTTONDOWN = 0x207, WM_MBUTTONUP, WM_MOUSEWHEEL = 0x20a, WM_MOUSEHWHEEL = 0x20e,
    WM_MOUSELEAVE = 0x2a3, WM_SETFOCUS = 7, WM_KILLFOCUS = 8, WM_USER = 0x400
};
enum {
    VK_BACK = 8, VK_TAB, VK_RETURN = 13, VK_SHIFT = 16, VK_CONTROL, VK_MENU, VK_PAUSE, VK_CAPITAL, VK_ESCAPE = 27, VK_SPACE = 32,
    VK_PRIOR, VK_NEXT, VK_END, VK_HOME, VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_SNAPSHOT = 0x2c, VK_INSERT, VK_DELETE,
    VK_LWIN = 0x5b, VK_RWIN, VK_APPS, VK_NUMPAD0 = 0x60, VK_MULTIPLY = 0x6a, VK_ADD, VK_SUBTRACT = 0x6d, VK_DECIMAL, VK_DIVIDE,
    VK_F1 = 0x70, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12, VK_NUMLOCK = 0x90, VK_SCROLL
};
#define MK_LBUTTON 1
#define MK_RBUTTON 2
#define WS_OVERLAPPED 0u
#define WS_POPUP 0x80000000u
#define WS_VISIBLE 0x10000000u
#define WS_CAPTION 0x00c00000u
#define WS_SYSMENU 0x00080000u
#define WS_THICKFRAME 0x00040000u
#define WS_MINIMIZEBOX 0x00020000u
#define WS_MAXIMIZEBOX 0x00010000u
#define WS_OVERLAPPEDWINDOW 0x00cf0000u
#define WS_VSCROLL 0x00200000u
#define WS_EX_APPWINDOW 0x40000
#define WS_HSCROLL 0x00100000u
#define CW_USEDEFAULT ((int)0x80000000)
enum { SW_HIDE = 0, SW_SHOWNORMAL = 1, SW_SHOW = 5, SW_MINIMIZE = 6 };
enum { SM_CXSCREEN = 0, SM_CYSCREEN = 1, SM_CXVSCROLL = 2, SM_CYHSCROLL = 3, SM_CYCAPTION = 4, SM_CXBORDER = 5, SM_CYBORDER = 6, SM_CXFRAME = 32, SM_CYFRAME = 33 };
#define ENUM_CURRENT_SETTINGS 0xffffffffu
#define PM_NOREMOVE 0
#define PM_REMOVE 1
#define QS_SENDMESSAGE 0x40
#define PM_QS_SENDMESSAGE (QS_SENDMESSAGE << 16)
WORD WINAPI RegisterClassA(const WNDCLASSA* wc);
HWND WINAPI CreateWindowExA(DWORD exStyle, const char* cls, const char* title, DWORD style, int x, int y, int w, int h,
                            HWND parent, HMENU menu, HINSTANCE inst, void* param);
BOOL WINAPI DestroyWindow(HWND w);
BOOL WINAPI ShowWindow(HWND w, int how);
BOOL WINAPI UpdateWindow(HWND w);
BOOL WINAPI GetClientRect(HWND w, RECT* r);
BOOL WINAPI AdjustWindowRectEx(RECT* r, DWORD style, BOOL menu, DWORD exStyle);
HWND WINAPI GetForegroundWindow(void);
BOOL WINAPI IsIconic(HWND w);
int WINAPI GetMessageA(MSG* msg, HWND w, UINT first, UINT last);
BOOL WINAPI PeekMessageA(MSG* msg, HWND w, UINT first, UINT last, UINT how);
BOOL WINAPI TranslateMessage(const MSG* msg);
LRESULT WINAPI DispatchMessageA(const MSG* msg);
BOOL WINAPI PostMessageA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI SendMessageA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI DefWindowProcA(HWND w, UINT msg, WPARAM wParam, LPARAM lParam);
void WINAPI PostQuitMessage(int code);
DWORD WINAPI MsgWaitForMultipleObjects(DWORD count, const HANDLE P32* handles, BOOL all, DWORD ms, DWORD mask);
int WINAPI GetSystemMetrics(int index);
BOOL WINAPI EnumDisplaySettingsA(const char* device, DWORD index, DEVMODEA* dm);
int WINAPI MessageBoxA(HWND owner, const char* text, const char* title, UINT type);
int WINAPI ToAscii(UINT vk, UINT scan, const BYTE* state, WORD* out, UINT flags);
static inline HICON LoadIconA(HINSTANCE i, const char* n) { (void)i; (void)n; return NULL; }
static inline HCURSOR LoadCursorA(HINSTANCE i, const char* n) { (void)i; (void)n; return NULL; }
static inline HCURSOR SetCursor(HCURSOR c) { return c; }      // window.c hides it
static inline HGDIOBJ GetStockObject(int i) { (void)i; return NULL; }

// ---- drawing, for the debug log window (gsys/logwin.c): its window class cannot be registered, so nothing calls these ----
#define IDI_APPLICATION MAKEINTRESOURCEA(0x7f00)
#define IDC_ARROW MAKEINTRESOURCEA(0x7f00)
enum { WHITE_BRUSH = 0, SYSTEM_FIXED_FONT = 16, SB_HORZ = 0, SB_VERT = 1, SIF_RANGE = 1, SIF_PAGE = 2, SIF_POS = 4, SIF_ALL = 23,
       SB_LINEUP = 0, SB_LINELEFT = 0, SB_LINEDOWN = 1, SB_LINERIGHT = 1, SB_PAGEUP = 2, SB_PAGELEFT = 2, SB_PAGEDOWN = 3,
       SB_PAGERIGHT = 3, SB_THUMBPOSITION = 4, SB_THUMBTRACK = 5 };
static inline HDC GetDC(HWND w) { (void)w; return NULL; }
static inline int ReleaseDC(HWND w, HDC d) { (void)w; (void)d; return 0; }
static inline HDC BeginPaint(HWND w, PAINTSTRUCT* p) { (void)w; memset(p, 0, sizeof *p); return NULL; }
static inline BOOL EndPaint(HWND w, const PAINTSTRUCT* p) { (void)w; (void)p; return FALSE; }
static inline HGDIOBJ SelectObject(HDC d, HGDIOBJ o) { (void)d; return o; }
static inline BOOL GetTextMetricsA(HDC d, TEXTMETRICA* t) { (void)d; memset(t, 0, sizeof *t); return FALSE; }
static inline BOOL TextOutA(HDC d, int x, int y, const char* s, int n) { (void)d; (void)x; (void)y; (void)s; (void)n; return FALSE; }
static inline BOOL InvalidateRect(HWND w, const RECT* r, BOOL e) { (void)w; (void)r; (void)e; return FALSE; }
static inline int SetScrollPos(HWND w, int b, int p, BOOL r) { (void)w; (void)b; (void)p; (void)r; return 0; }
static inline int SetScrollInfo(HWND w, int b, const SCROLLINFO* i, BOOL r) { (void)w; (void)b; (void)i; (void)r; return 0; }
static inline BOOL GetScrollInfo(HWND w, int b, SCROLLINFO* i) { (void)w; (void)b; (void)i; return FALSE; }
static inline BOOL SetScrollRange(HWND w, int b, int lo, int hi, BOOL r) { (void)w; (void)b; (void)lo; (void)hi; (void)r; return FALSE; }
static inline WORD SetWindowWord(HWND w, int i, WORD v) { (void)w; (void)i; (void)v; return 0; }
static inline WORD GetWindowWord(HWND w, int i) { (void)w; (void)i; return 0; }
static inline LRESULT DefMDIChildProcA(HWND w, UINT m, WPARAM a, LPARAM b) { (void)w; (void)m; (void)a; (void)b; return 0; }
static inline BOOL ShowScrollBar(HWND w, int b, BOOL on) { (void)w; (void)b; (void)on; return FALSE; }
static inline BOOL SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT f)
{
    (void)w, (void)after, (void)x, (void)y, (void)cx, (void)cy, (void)f;
    return FALSE;
}

// ---- slim locks: critical sections here, whose zeros are an open one ----
typedef CRITICAL_SECTION SRWLOCK;
#define SRWLOCK_INIT {{0}}
#define AcquireSRWLockExclusive EnterCriticalSection
#define ReleaseSRWLockExclusive LeaveCriticalSection
typedef struct SECURITY_ATTRIBUTES SECURITY_ATTRIBUTES;
enum { SC_MINIMIZE = 0xf020, SC_NEXTWINDOW = 0xf040, SC_PREVWINDOW = 0xf050, SC_TASKLIST = 0xf130 };
enum { VER_PLATFORM_WIN32s, VER_PLATFORM_WIN32_WINDOWS, VER_PLATFORM_WIN32_NT };

// ---- memory by the page and by the heap (kernel.c) ----
#define MEM_COMMIT 0x1000
#define MEM_RELEASE 0x8000
#define PAGE_READWRITE 4
#define HEAP_ZERO_MEMORY 8
static inline HANDLE GetProcessHeap(void) { return (HANDLE)1; }
void* WINAPI HeapAlloc(HANDLE heap, DWORD flags, size_t size);
BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, void* p);
void* WINAPI VirtualAlloc(void* at, size_t size, DWORD type, DWORD protect);
BOOL WINAPI VirtualFree(void* p, size_t size, DWORD type);

// ---- more of the above ----
#define DUPLICATE_SAME_ACCESS 2
BOOL WINAPI DuplicateHandle(HANDLE fromProcess, HANDLE h, HANDLE toProcess, HANDLE P32* out, DWORD access, BOOL inherit, DWORD options);
enum { PROCESSOR_INTEL_386 = 386, PROCESSOR_INTEL_486 = 486, PROCESSOR_INTEL_PENTIUM = 586 };
#define FILE_ATTRIBUTE_ARCHIVE 0x20
#define MOVEFILE_REPLACE_EXISTING 1
#define KEY_WRITE 0x20006
enum { ERROR_PATH_NOT_FOUND = 3, ERROR_TOO_MANY_OPEN_FILES = 4, ERROR_INVALID_DRIVE = 15, ERROR_WRITE_PROTECT = 19,
       ERROR_SECTOR_NOT_FOUND = 27, ERROR_WRITE_FAULT = 29, ERROR_READ_FAULT = 30, ERROR_HANDLE_EOF = 38,
       ERROR_DISK_FULL = 112, ERROR_FILE_INVALID = 1006, ERROR_DISK_CORRUPT = 1393 };
BOOL WINAPI DeleteFileA(const char* path);
BOOL WINAPI MoveFileA(const char* from, const char* to);
BOOL WINAPI MoveFileExA(const char* from, const char* to, DWORD flags);
BOOL WINAPI FlushFileBuffers(HANDLE h);
void _splitpath(const char* path, char* drive, char* dir, char* name, char* ext);
char* _strupr(char* s);
char* WINAPI lstrcpynA(char* out, const char* in, int size);
#define BLACK_BRUSH 4
#define MB_ICONHAND 0x10
#define MB_SYSTEMMODAL 0x1000
static inline BOOL GetWindowRect(HWND w, RECT* r) { return GetClientRect(w, r); }
