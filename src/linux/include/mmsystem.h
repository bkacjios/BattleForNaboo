// The part of WINMM that the game's source uses, for the native Linux build (kernel.c).
#pragma once
#include <windows.h>
typedef UINT MMRESULT;
typedef void(CALLBACK* LPTIMECALLBACK)(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b);
#define TIME_ONESHOT 0
#define TIME_PERIODIC 1
UINT WINAPI timeSetEvent(UINT delay, UINT resolution, void* fn, DWORD_PTR user, UINT flags);
UINT WINAPI timeKillEvent(UINT id);
UINT WINAPI timeBeginPeriod(UINT ms);
UINT WINAPI timeEndPeriod(UINT ms);
DWORD WINAPI timeGetTime(void);
#define WAVE_FORMAT_PCM 1
#pragma pack(push, 1)
typedef struct WAVEFORMATEX {
    WORD wFormatTag, nChannels;
    DWORD nSamplesPerSec, nAvgBytesPerSec;
    WORD nBlockAlign, wBitsPerSample, cbSize;
} WAVEFORMATEX;
#pragma pack(pop)
