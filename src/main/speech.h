// Spoken lines: the queue, the playback, the subtitles; and the files with the texts.
// ghidra: 60
#pragma once
#include "hal/hal.h"

enum {
    SPEECH_SUBTITLE   = 0x01,
    SPEECH_DUCK       = 0x06,   // either bit: the music is turned down
    SPEECH_IF_EMPTY   = 0x08,   // only if nothing is waiting
    SPEECH_INTERRUPT  = 0x10,   // stop the current line and forget those waiting
    SPEECH_LOCK       = 0x20,   // no more lines after this one
    SPEECH_IGNORELOCK = 0x40,
    SPEECH_IN_PAUSE   = 0x80    // starts during Speech_BeginHold too
};

u8 __cdecl Speech_LoadBank(void);
u8 __cdecl Speech_BankChecksum(void);
u8 __fastcall Speech_Init(u8 package, u8 volume);
void __cdecl Speech_ResetQueue(void);
u8 __cdecl Speech_Shutdown(void);
void __stdcall Speech_SetGainScale(f32 scale);
u8 __fastcall Speech_IsPlaying(u8 handle);
void __fastcall Speech_SetHandleVolume(u8 handle, u8 volume);
void __fastcall Speech_SetVolume(u8 volume);
void __fastcall Speech_Play(u32 id, u32 volume, f32 delay, u32 flags);
void __fastcall Speech_StopHandle(u8 handle);
void __fastcall Speech_StopSlot(u8 slot);
void __fastcall Speech_PlayNext(u32 id, u32 volume, f32 delay, u32 flags);
void __stdcall Speech_Update(f32 dt);
u8 __fastcall Speech_PlaySample(s32 id, u8 volume);
s32 __cdecl Speech_IsIdle(void);
void __cdecl Speech_Disable(void);
void __cdecl Speech_FadeOut(void);
void __cdecl Speech_Enable(void);
void __cdecl Speech_BeginHold(void);
void __cdecl Speech_EndHold(void);
s32 __fastcall Speech_GetCurrent(f32* timeLeft);

// file: 0 = texts of the game, 1 = of the spoken lines
void __fastcall TextFile_Load(const char* name, u8 file);
char* __fastcall Text_Get(s32 id, u8 file);
void __cdecl TextFile_FreeAll(void);

void __cdecl Subtitles_Init(void);
void __fastcall Subtitles_Show(u16 line, s32 speech);
u8 __fastcall Subtitles_IsSpace(s32 c);
u8 __fastcall Subtitles_IsSentenceEnd(s32 c);
void __cdecl Subtitles_Clear(void);
void __cdecl Subtitles_Shutdown(void);
void __fastcall Subtitles_Draw(HalView* view);
void __stdcall Subtitles_Update(f32 dt);
