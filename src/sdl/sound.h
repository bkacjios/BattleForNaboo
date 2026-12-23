// RE_SDL: the part of DirectSound that musyx/ds.c uses, over SDL (sdl/sound.c).
#pragma once
HRESULT WINAPI sdl_DirectSoundCreate(GUID* guid, IDirectSound* P32* out, void* outer);
HRESULT WINAPI sdl_DirectSoundEnumerateA(LPDSENUMCALLBACKA found, void* context);
