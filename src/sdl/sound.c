// RE_SDL: the part of DirectSound that musyx/ds.c uses, over SDL. The game mixes everything itself into one looping buffer;
// SDL's audio thread plays that. Without a sound card the play position goes by the clock.
#include "re/hook.h"
#include "gsys/base.h"

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "sdl/sound.h"

typedef struct Buffer {
    const IDirectSoundBufferVtbl* P32 vtbl;
    WAVEFORMATEX format;
    u8* P32 data;                       // NULL: the primary buffer, which only has a format
    u32 size, play;
    int playing;
    u64 started;                    // ms
    SDL_AudioStream* P32 stream;
    SDL_Mutex* P32 lock;
} Buffer;
#define SELF Buffer* b = (Buffer*)self

static void SDLCALL Feed(void* user, SDL_AudioStream* stream, int need, int total)
{
    (void)total;
    Buffer* b = user;
    SDL_LockMutex(b->lock);
    need += (b->format.nBlockAlign - need % b->format.nBlockAlign) % b->format.nBlockAlign;
    while (b->playing && need > 0) {
        const u32 left = b->size - b->play, n = left < (u32)need ? left : (u32)need;
        SDL_PutAudioStreamData(stream, b->data + b->play, (int)n);
        b->play = (b->play + n) % b->size;
        need -= (int)n;
    }
    SDL_UnlockMutex(b->lock);
}

static ULONG WINAPI Release(IDirectSoundBuffer* self)
{
    SELF;
    if (b->stream)
        SDL_DestroyAudioStream(b->stream);
    SDL_DestroyMutex(b->lock);
    free(b->data);
    free(b);
    return 0;
}

static HRESULT WINAPI GetCaps(IDirectSoundBuffer* self, DSBCAPS* caps)
{
    SELF;
    caps->dwFlags = 0;
    caps->dwBufferBytes = b->size;
    return DS_OK;
}

static HRESULT WINAPI GetCurrentPosition(IDirectSoundBuffer* self, DWORD* play, DWORD* write)
{
    SELF;
    SDL_LockMutex(b->lock);
    if (!b->stream && b->playing)
        b->play = (u32)((SDL_GetTicks() - b->started) * b->format.nSamplesPerSec / 1000 % (b->size / b->format.nBlockAlign)) *
                  b->format.nBlockAlign;
    *play = *write = b->play;
    SDL_UnlockMutex(b->lock);
    return DS_OK;
}

static HRESULT WINAPI GetStatus(IDirectSoundBuffer* self, DWORD* status)
{
    SELF;
    *status = b->playing ? DSBSTATUS_PLAYING : 0;
    return DS_OK;
}

static HRESULT WINAPI Lock(IDirectSoundBuffer* self, DWORD at, DWORD bytes, void* P32* p1, DWORD* n1, void* P32* p2, DWORD* n2,
                           DWORD flags)
{
    SELF;
    (void)flags;
    if (!b->data || at >= b->size || bytes > b->size)
        return DSERR_INVALIDPARAM;
    *p1 = b->data + at;
    *n1 = bytes < b->size - at ? bytes : b->size - at;
    *n2 = bytes - *n1;
    *p2 = *n2 ? b->data : NULL;
    return DS_OK;
}

static HRESULT WINAPI Unlock(IDirectSoundBuffer* self, void* p1, DWORD n1, void* p2, DWORD n2)
{
    (void)self, (void)p1, (void)n1, (void)p2, (void)n2;
    return DS_OK;
}

// From the start each time: ds_GetWritableBytes begins to write there.
static HRESULT WINAPI Play(IDirectSoundBuffer* self, DWORD reserved, DWORD priority, DWORD flags)
{
    SELF;
    (void)reserved, (void)priority, (void)flags;
    SDL_LockMutex(b->lock);
    if (!b->playing) {
        b->started = SDL_GetTicks();
        b->play = 0;
    }
    b->playing = 1;
    SDL_UnlockMutex(b->lock);
    if (b->stream)
        SDL_ResumeAudioStreamDevice(b->stream);
    return DS_OK;
}

static HRESULT WINAPI Stop(IDirectSoundBuffer* self)
{
    SELF;
    SDL_LockMutex(b->lock);
    b->playing = 0;
    SDL_UnlockMutex(b->lock);
    if (b->stream) {
        SDL_PauseAudioStreamDevice(b->stream);
        SDL_ClearAudioStream(b->stream);
    }
    return DS_OK;
}

static HRESULT WINAPI SetFormat(IDirectSoundBuffer* self, const WAVEFORMATEX* f)
{
    SELF;
    b->format = *f;
    return DS_OK;
}

static HRESULT WINAPI SetVolume(IDirectSoundBuffer* self, LONG volume)      // always 0, the loudest
{
    (void)self, (void)volume;
    return DS_OK;
}

static HRESULT WINAPI Restore(IDirectSoundBuffer* self)
{
    (void)self;
    return DS_OK;
}

static SDL_AudioDeviceID s_device = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;      // DirectSoundCreate's

static HRESULT WINAPI CreateSoundBuffer(IDirectSound* ds, const DSBUFFERDESC* desc, IDirectSoundBuffer* P32* out, IUnknown* outer)
{
    (void)ds, (void)outer;
    static const IDirectSoundBufferVtbl vtbl = {
        .Release = Release, .GetCaps = GetCaps, .GetCurrentPosition = GetCurrentPosition, .GetStatus = GetStatus, .Lock = Lock,
        .Play = Play, .SetFormat = SetFormat, .SetVolume = SetVolume, .Stop = Stop, .Unlock = Unlock, .Restore = Restore,
    };
    Buffer* b = calloc(1, sizeof *b);
    if (!b)
        return DSERR_OUTOFMEMORY;
    b->vtbl = &vtbl;
    b->lock = SDL_CreateMutex();
    *out = (IDirectSoundBuffer*)b;
    if (desc->dwFlags & DSBCAPS_PRIMARYBUFFER)
        return DS_OK;
    b->format = *desc->lpwfxFormat;
    b->size = desc->dwBufferBytes;
    b->data = calloc(1, b->size);
    const SDL_AudioSpec spec = {b->format.wBitsPerSample == 8 ? SDL_AUDIO_U8 : SDL_AUDIO_S16LE, b->format.nChannels,
                                (int)b->format.nSamplesPerSec};
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");                // about 10 ms; the default is twice that
    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        b->stream = SDL_OpenAudioDeviceStream(s_device, &spec, Feed, b);
    if (b->stream)
        re_Log("sound: SDL %s, %d Hz", SDL_GetCurrentAudioDriver(), spec.freq);
    else
        re_Log("sound: none: %s", SDL_GetError());
    return DS_OK;
}

static HRESULT WINAPI GetDeviceCaps_(IDirectSound* ds, DSCAPS* caps)
{
    (void)ds;
    caps->dwFlags = DSCAPS_PRIMARYSTEREO | DSCAPS_PRIMARY16BIT;
    return DS_OK;
}

static HRESULT WINAPI SetCooperativeLevel(IDirectSound* ds, HWND hwnd, DWORD level)
{
    (void)ds, (void)hwnd, (void)level;
    return DS_OK;
}

static ULONG WINAPI ReleaseDevice(IDirectSound* ds)      // ds_Shutdown takes 0 for a failure
{
    (void)ds;
    return 1;
}

HRESULT WINAPI sdl_DirectSoundCreate(GUID* guid, IDirectSound* P32* out, void* outer)
{
    (void)outer;
    static const IDirectSoundVtbl vtbl = {.Release = ReleaseDevice, .CreateSoundBuffer = CreateSoundBuffer,
                                          .GetCaps = GetDeviceCaps_, .SetCooperativeLevel = SetCooperativeLevel};
    static IDirectSound device = {(IDirectSoundVtbl*)&vtbl};
    s_device = guid ? guid->Data1 : SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    *out = &device;
    return DS_OK;
}

// Only the default device: SDL moves to the new one when the user picks another in the system's settings.
HRESULT WINAPI sdl_DirectSoundEnumerateA(LPDSENUMCALLBACKA found, void* context)
{
    found(NULL, "Primary Sound Driver", "", context);
    return DS_OK;
}
