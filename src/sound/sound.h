// ghidra: 125
// The game's side of the sound library: the listener, the positional effects and the music (0x454D90-0x456D30).
#ifndef SOUND_SOUND_H
#define SOUND_SOUND_H

#include "musyx/lib.h"
#include "weapons/explosions.h"   // LoopSound, the table at 0x5220B4

// seq.c, not in lib.h
u8 __fastcall sndSeqCheck(u32 seqId);
void __fastcall sndSeqStop(u32 seqId);
void __fastcall sndSeqCrossFade(SND_CROSSFADE* cf, u32* newSeqId);
u8 __fastcall sndSeqCrossFadeDone(const u32* seqId);
// fx.c, not in lib.h
u32 __fastcall sndFXReverb(u32 vid, u8 reverb);
u32 __fastcall sndFXKeyOff(u32 vid);
u32 __fastcall sndFXPitchBend(u32 vid, u16 pitchBend);

// One record of the table of moving effect sounds at 0x522774, by sound number.
typedef struct MoveSound {
    u16 fxId;
    u8 maxVol, minVol;
    f32 maxDistance;            // +04 a factor on Sfx_GetDistanceUnit
    f32 comp;
    f32 speedBase;              // +0c the speed that gives no bend
    f32 speedRange;             // +10
    u16 bend;                   // +14 the pitch bend at speedBase + speedRange
    u16 group;                  // +16 voices are shared inside a group; 0 is none
} MoveSound;                    // 0x18

// One of the three music channels at 0x54931C.
typedef struct MusicChannel {
    u32 flags;                  // +00
    u16 song;                   // +04
    u16 nextSong;               // +06
    u32 seqId;                  // +08
    u32 fadeSeqId;              // +0c the song being crossfaded to
    u32 unk_10;
    f32 fadeOut;                // +14 seconds
    f32 fadeIn;                 // +18
    u8 crossfade;               // +1c
    u8 volume;                  // +1d
    u8 nextVolume;              // +1e
    u8 unk_1f;
} MusicChannel;                 // 0x20

void __cdecl Sound_Init(void);
void __cdecl Sound_Checksum(void);
void __cdecl Audio_UpdateListener(void);
void __cdecl Sound_RemoveListener(void);
void __cdecl Sound_Shutdown(void);
void __fastcall Sound_LoadSongGroup(u16 song);
u16 __fastcall Sound_SongGroup(u16 song);
u32 __fastcall Sound_SongPlay(u16 song, SND_PLAYPARA* para);
u32 __fastcall Audio_LoadSong(u32 song);
void __fastcall Sound_FreeSong(u32 song);
void* __fastcall Sound_SongData(u32 song);
void __stdcall Sound_UpdateListener(f32 dt);
void __cdecl Sound_SnapListener(void);
void __fastcall Sound_SetReverb(u8 reverb);
u8 __cdecl Sound_GetReverb(void);
x87_ret __cdecl Sfx_GetDistanceUnit(void);
void __stdcall Sound_UpdateReverb(f32 dt);
void __fastcall Sound_ReverbOnCraft(u32 player);
void __fastcall Sound_Add3d(const HalVec3* pos, const LoopSound* sound);
u32 __fastcall Sound_Add3dReverb(const HalVec3* pos, const LoopSound* sound);
void __fastcall Sfx_PlayAt(const HalVec3* pos, u32 sound);
u32 __fastcall Sound_PlayPan(u8 pan, u32 sound);
u32 __fastcall Sound_Play(u8 pan, const LoopSound* sound);
u32 __fastcall Sound_PlayMoveSound(u8 pan, u32 sound);
void __fastcall Sfx_AddEmitter(SND_EMITTER* em, const HalVec3* pos, const HalVec3* dir, u32 sound);
void __fastcall Sfx_MoveEmitter(SND_EMITTER* em, const HalVec3* pos, const HalVec3* dir, u32 sound);
u32 __fastcall Sfx_BendBySpeed(SND_EMITTER* em, u32 sound);
u32 __fastcall Sfx_UpdateBySpeed(SND_EMITTER* em, u32 sound, u8 lowVol, u8 highVol, f32* current, f32 dt);
u32 __fastcall Sfx_Bend(SND_EMITTER* em, u16 bend);
void __cdecl Sound_AllowAmbient(void);
void __fastcall Sound_StartAmbient(u32 sound);
void __cdecl Sound_PlayAmbient(void);
void __cdecl Sound_KeepAmbient(void);
void __cdecl Sound_StopAmbient(void);

void __cdecl Music_StartLevel(void);
void __cdecl Music_Nop(void);
void __stdcall Music_Update(f32 dt);
void __cdecl Music_StartQueued(void);
void __cdecl Music_StartPending(void);
void __cdecl Music_ResumeMain(void);
void __cdecl Music_StartJingle(void);
void __fastcall Music_Switch(MusicChannel* from, MusicChannel* to, u8 pause);
void __fastcall Music_Stop(u32 channel);
void __fastcall Music_Resume(MusicChannel* channel);
void __fastcall Song_FadeTo(u16 song, u8 crossfade, f32 seconds);
void __fastcall Song_Queue(u16 song, u8 crossfade, u32 unk, f32 seconds);
void __fastcall Song_FadeOut(u8 crossfade, f32 seconds);
void __fastcall Song_Play(u16 song, u8 pause, u8 volume);
void __cdecl Song_EndJingle(void);

#endif
