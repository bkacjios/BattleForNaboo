// The part of DirectSound that musyx/ds.c uses, for the native Linux build. sdl/sound.c implements it, so the tables only have
// the functions that are called.
#pragma once
#include <mmsystem.h>
#include <objbase.h>

typedef LONG HRESULT;
typedef struct IUnknown IUnknown;
typedef struct IDirectSound IDirectSound;
typedef struct IDirectSoundBuffer IDirectSoundBuffer;
typedef BOOL(CALLBACK* LPDSENUMCALLBACKA)(GUID* guid, const char* description, const char* module, void* context);

#define DS_OK 0
#define DSERR_INVALIDPARAM ((HRESULT)0x80070057)
#define DSERR_OUTOFMEMORY ((HRESULT)0x8007000e)
#define DSSCL_EXCLUSIVE 3
#define DSSCL_WRITEPRIMARY 4
#define DSCAPS_PRIMARYSTEREO 2
#define DSCAPS_PRIMARY16BIT 8
#define DSBCAPS_PRIMARYBUFFER 1
#define DSBCAPS_CTRLVOLUME 0x80
#define DSBCAPS_STICKYFOCUS 0x4000
#define DSBCAPS_GLOBALFOCUS 0x8000
#define DSBCAPS_GETCURRENTPOSITION2 0x10000
#define DSBSTATUS_PLAYING 1
#define DSBSTATUS_BUFFERLOST 2
#define DSBPLAY_LOOPING 1

typedef struct DSCAPS { DWORD dwSize, dwFlags, unused[22]; } DSCAPS;
typedef struct DSBCAPS { DWORD dwSize, dwFlags, dwBufferBytes, dwUnlockTransferRate, dwPlayCpuOverhead; } DSBCAPS;
typedef struct DSBUFFERDESC1 { DWORD dwSize, dwFlags, dwBufferBytes, dwReserved; WAVEFORMATEX* P32 lpwfxFormat; } DSBUFFERDESC1;
typedef struct DSBUFFERDESC {
    DWORD dwSize, dwFlags, dwBufferBytes, dwReserved;
    WAVEFORMATEX* P32 lpwfxFormat;
    GUID guid3DAlgorithm;
} DSBUFFERDESC;
_Static_assert(sizeof(DSBCAPS) == 0x14 && sizeof(DSCAPS) == 0x60 && sizeof(WAVEFORMATEX) == 18, "as in the SDK");

typedef struct IDirectSoundVtbl {
    ULONG(WINAPI* P32 Release)(IDirectSound*);
    HRESULT(WINAPI* P32 CreateSoundBuffer)(IDirectSound*, const DSBUFFERDESC*, IDirectSoundBuffer* P32*, IUnknown*);
    HRESULT(WINAPI* P32 GetCaps)(IDirectSound*, DSCAPS*);
    HRESULT(WINAPI* P32 SetCooperativeLevel)(IDirectSound*, HWND, DWORD);
} IDirectSoundVtbl;
struct IDirectSound { IDirectSoundVtbl* P32 lpVtbl; };

typedef struct IDirectSoundBufferVtbl {
    ULONG(WINAPI* P32 Release)(IDirectSoundBuffer*);
    HRESULT(WINAPI* P32 GetCaps)(IDirectSoundBuffer*, DSBCAPS*);
    HRESULT(WINAPI* P32 GetCurrentPosition)(IDirectSoundBuffer*, DWORD*, DWORD*);
    HRESULT(WINAPI* P32 GetStatus)(IDirectSoundBuffer*, DWORD*);
    HRESULT(WINAPI* P32 Lock)(IDirectSoundBuffer*, DWORD, DWORD, void* P32*, DWORD*, void* P32*, DWORD*, DWORD);
    HRESULT(WINAPI* P32 Play)(IDirectSoundBuffer*, DWORD, DWORD, DWORD);
    HRESULT(WINAPI* P32 SetFormat)(IDirectSoundBuffer*, const WAVEFORMATEX*);
    HRESULT(WINAPI* P32 SetVolume)(IDirectSoundBuffer*, LONG);
    HRESULT(WINAPI* P32 Stop)(IDirectSoundBuffer*);
    HRESULT(WINAPI* P32 Unlock)(IDirectSoundBuffer*, void*, DWORD, void*, DWORD);
    HRESULT(WINAPI* P32 Restore)(IDirectSoundBuffer*);
} IDirectSoundBufferVtbl;
struct IDirectSoundBuffer { IDirectSoundBufferVtbl* P32 lpVtbl; };

#define IDirectSound_Release(p) (p)->lpVtbl->Release(p)
#define IDirectSound_CreateSoundBuffer(p, a, b, c) (p)->lpVtbl->CreateSoundBuffer(p, a, b, c)
#define IDirectSound_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectSound_SetCooperativeLevel(p, a, b) (p)->lpVtbl->SetCooperativeLevel(p, a, b)
#define IDirectSoundBuffer_Release(p) (p)->lpVtbl->Release(p)
#define IDirectSoundBuffer_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectSoundBuffer_GetCurrentPosition(p, a, b) (p)->lpVtbl->GetCurrentPosition(p, a, b)
#define IDirectSoundBuffer_GetStatus(p, a) (p)->lpVtbl->GetStatus(p, a)
#define IDirectSoundBuffer_Lock(p, a, b, c, d, e, f, g) (p)->lpVtbl->Lock(p, a, b, c, d, e, f, g)
#define IDirectSoundBuffer_Play(p, a, b, c) (p)->lpVtbl->Play(p, a, b, c)
#define IDirectSoundBuffer_SetFormat(p, a) (p)->lpVtbl->SetFormat(p, a)
#define IDirectSoundBuffer_SetVolume(p, a) (p)->lpVtbl->SetVolume(p, a)
#define IDirectSoundBuffer_Stop(p) (p)->lpVtbl->Stop(p)
#define IDirectSoundBuffer_Unlock(p, a, b, c, d) (p)->lpVtbl->Unlock(p, a, b, c, d)
#define IDirectSoundBuffer_Restore(p) (p)->lpVtbl->Restore(p)
