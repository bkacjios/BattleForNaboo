// MusyX library cross-file declarations for src/musyx/*.c. All library state lives in EXE globals.
// The library is __fastcall throughout.
#pragma once
#include "re/hook.h"
#include "musyx/types.h"

// Microsoft C runtime.
RE_FUNC(0x00504C03, void*, __cdecl, crt_malloc, (u32 size));
RE_FUNC(0x00504CB5, void, __cdecl, crt_free, (void* ptr));

// gsm.c
void __fastcall Gsm_Init(GSM_DEC* d, u8* src, s16* outRing, u32 outRingLen);
void __fastcall Gsm_Pump(GSM_DEC* d);
u32  __fastcall Gsm_Consume(GSM_DEC* d, u32 n);
void __fastcall Gsm_StartPlayback(GSM_DEC* d);
void __fastcall Gsm_Finish(GSM_DEC* d);

// stream.c. The callback gets the part of the ring buffer to refill, in up to two pieces.
typedef u8(__fastcall* SND_STREAM_CALLBACK)(s16* buf1, u32 len1, s16* buf2, u32 len2, u32 user);
s32  __fastcall sndStreamAlloc(u8 prio, s16* buffer, u32 numSamples, u32 freq, u8 vol, u8 pan, u8 span, u8 auxa,
                               u8 auxb, SND_STREAM_CALLBACK cb, u32 user);
u32  __fastcall sndStreamAllocLength(u32 numSamples);
void __fastcall sndStreamMixParameter(s32 stid, u8 vol, u8 pan, u8 span, u8 auxa);
void __fastcall sndStreamFree(s32 stid);

// sal.c: the software mixer's voices
#define g_salVoices      RE_ARRAY(0x0061C860, SAL_VOICE)

u8   __fastcall salInit(u32 numVoices, u32 rate, u32 auxEnable, u32 quality);
void __cdecl    salExit(void);
void __fastcall salMemSet(void* dst, u8 value, u32 n);
void __fastcall salMix(u32 numSamples, s16* out);
void __fastcall salSetReverb(const SAL_REVERB* reverb);
void __cdecl    salDisableReverb(void);
u8   __fastcall salIsActive(u8 v);
void __fastcall salSetupSample(u8 v, const SND_SAMPLE_INFO* info, u8 resetADSR);
void __fastcall salSetPitch(u8 v, u16 pitch);
void __fastcall salStart(u8 v);
void __fastcall salStop(u8 v);
void __fastcall salOff(u8 v);
void __fastcall salSetGains(u8 v, s16 left, s16 right, s16 surround, s16 aux);
void __fastcall salSetADSR(u8 v, const u16* adsr);
void __fastcall salSetRelease(u8 v, u16 releaseMs);
void __fastcall salKeyOff(u8 v);
void __fastcall salVoiceBreak(u8 v);
u32  __fastcall salGetPos(u8 v);

// sal_mix.c
void __cdecl salMixVoiceMMX(SalMixParams* p);
void __cdecl salMixVoiceQ0(SalMixParams* p);
void __cdecl salMixVoiceQ1(SalMixParams* p);
void __cdecl salMixVoiceQ2(SalMixParams* p);
void __cdecl salMixVoiceQ3(SalMixParams* p);
void __cdecl salBusInitMMX(u32 n);
void __cdecl salBusInitFloat(u32 n);
void __fastcall salOutMMX(s16* out, u32 n);
void __cdecl salOutFloat(s16* out, u32 n);
void __fastcall salReverbMMX(u32 n);

// Library globals used by more than one file.
#define g_sndActive        RE_GLOBAL(0x00569B44, u8)
#define g_synthNumVoices   RE_GLOBAL(0x006288E4, u8)
#define g_synthOutputRate  RE_GLOBAL(0x00628B0C, u32)
#define g_hwActive         RE_GLOBAL(0x00628B2C, u8)
#define g_salChunkInit     RE_GLOBAL(0x00621744, u32)          // samples per mix call, a multiple of 16
#define g_groupStack       RE_ARRAY(0x0055F860, GROUP_STACK_ENTRY)
#define g_groupStackDepth  RE_GLOBAL(0x0055FC60, s16)

// hw.c: locking, start-up and the voice interface of the synth layer
void __cdecl    hwInitCriticalSection(void);
void __cdecl    hwDeleteCriticalSection(void);
void __cdecl    hwDisableIrq(void);
void __cdecl    hwEnableIrq(void);
u8   __fastcall hwInit(void* hwnd, u32* rate, u32 voices, u32 unused, u32 auxEnable, u32 flags);
u8   __fastcall hwSetup(u32 rate, u8 stereo, u32 bits, u32 bufferFrames, u32 voices, u32 unused, u32 auxEnable,
                        u32 flags);
u8   __fastcall hwReinit(u32* rate, u16 voices, u32 auxEnable, u32 flags);
void __cdecl    hwExit(void);
void __cdecl    hwSuspendExit(void);
u8   __fastcall hwIsActive(u8 v);
void __fastcall hwInitSamplePlayback(u8 v, u32 unused, const SND_SAMPLE_INFO* info, u8 resetADSR);
void __fastcall hwFastRelease(u8 v, u8 keyOffNow);
void __fastcall hwBreak(u8 v);
void __fastcall hwSetADSR(u8 v, const u16* adsr);
void __fastcall hwStart(u8 v);
void __fastcall hwKeyOff(u8 v);
void __fastcall hwSetPitch(u8 v, u16 pitch);
void __fastcall hwSetVolume(u8 v, u32 vol, u32 pan, u32 span, u32 auxVol);
void __fastcall hwStopIfActive(u8 v);
void __fastcall hwOff(u8 v);
void __fastcall hwSetReverb(u32 unused, const SAL_REVERB* reverb);
void __cdecl    hwDisableReverb(void);
u32  __fastcall hwGetPos(u8 v);
void __fastcall hwFlushStream(s16* buf, u32 n);
void __fastcall hwCopyLoopGuard(s16* buf, u32 numSamples);
void __fastcall hwSetSuspended(u8 suspended);
u32  __cdecl    hwFreqToPitch(u32 freq);

// hwd.c: the driver layer between hw.c and the mixer
void __fastcall hwdMix(u32 numSamples, s16* out);
u8   __fastcall hwdIsActive(u8 v);
void __fastcall hwdSetADSR(u8 v, const u16* adsr);
void __fastcall hwdSetRelease(u8 v, u16 releaseMs);
void __fastcall hwdSetupSample(u8 v, const SND_SAMPLE_INFO* info, u8 resetADSR);
void __fastcall hwdSetPitch(u8 v, u16 pitch);
void __fastcall hwdStart(u8 v);
void __fastcall hwdStop(u8 v);
void __fastcall hwdKeyOff(u8 v);
void __fastcall hwdBreak(u8 v);
void __fastcall hwdSetVolume(u8 v, u32 vol, u32 pan, u32 span, u32 auxVol);
void __fastcall salCalcVolume(f32* left, f32* right, f32* surround, f32* aux, u32 vol, u32 pan, u32 span, u32 auxVol);
void __fastcall hwdOff(u8 v);
void __fastcall hwdSetReverb(const SAL_REVERB* reverb);
void __cdecl    hwdDisableReverb(void);
u32  __fastcall hwdGetPos(u8 v);
u8   __fastcall hwdInit(u32 voices, u32 rate, u32 format, u32 unused, u32 bufferFrames, u32 auxEnable, u32 flags);
void __cdecl    hwdExit(void);

// stream.c
void __cdecl streamInit(void);
void __cdecl streamHandle(void);
void __cdecl streamFixGuards(void);

// ds.c (the DirectSound output)
u8   __fastcall ds_InitDirectSound(void* hwnd, u32* rate, u8* stereo, u8* bits, u32* outBufferFrames,
                                   char* outDeviceName, u32 flags);
u8   __fastcall ds_CreateBuffers(u32* rate, u8* stereo, u8* bits, u32* outBufferFrames, char* outDeviceName,
                                 u32 flags);
u8   __cdecl    ds_ReleaseBuffers(void);
u8   __cdecl    ds_Shutdown(void);

// hw.c
void __cdecl sndTick(void);

// seq.c
void __cdecl seqHandle(void);
void __cdecl seqInit(void);
u32  __fastcall seqStartPlay(MUSYX_PAGE_ENTRY* normPage, MUSYX_PAGE_ENTRY* drumPage, MUSYX_MIDISETUP* setup,
                             SNG_HEADER* song, SND_PLAYPARA* para, u8 studio);
u32  __fastcall sndSeqPlayEx(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 irqCall, u8 studio);
u32  __fastcall sndSeqPlay(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 studio);
void __fastcall seqStop(u32 seqId);
void __fastcall seqPause(u32 seqId);
void __fastcall seqContinue(u32 seqId);
void __fastcall seqSpeed(u32 seqId, u16 speed);
void __fastcall seqMute(u32 seqId, u32 mask0, u32 mask1);
void __fastcall seqVolume(u8 vol, u16 timeMs, u32 seqId, u8 endAction);
void __fastcall sndSeqVolume(u8 vol, u16 timeMs, u32 seqId, u8 endAction);
void __fastcall sndSeqMute(u32 seqId, u32 mask0, u32 mask1);
void __fastcall sndSeqContinue(u32 seqId);
void __fastcall sndSeqSpeed(u32 seqId, u16 speed);

// fx.c: sound effects
u32  __fastcall sndFXCheck(u32 vid);
u32  __fastcall synthFXStart(u16 fxId, u8 vol, u8 pan, u8 studio);
u32  __fastcall synthFXKeyOff(u32 vid);
u32  __fastcall synthFXSetVolume(u32 vid, u8 vol);
u32  __fastcall synthFXSetPanning(u32 vid, u8 pan);
u32  __fastcall synthFXSetSurPanning(u32 vid, u8 span);
u32  __fastcall synthFXSetDoppler(u32 vid, u16 doppler);
u32  __fastcall synthFXSetPitchBend(u32 vid, u16 pitchBend);

// Not ported yet (synth, 3D sound).
#define g_synthTrackVolume RE_ARRAY(0x00621760, u8)             // [64]
#define g_synthDeltaTime   RE_GLOBAL(0x006288E0, u32)            // voice time per frame
#define g_synthMono        RE_GLOBAL(0x006217A0, u8)
#define g_synthGlobalVars  RE_ARRAY(0x006217C0, s16)            // [16] macro variables 16..31
#define g_synthVoice       RE_ARRAY(0x006217E0, SYNTH_VOICE)    // [64]

// hw.c: sample memory hooks, empty on PC
void __fastcall hwSaveSample(void** header, void** addr);
void __fastcall hwRemoveSample(void* header, void* addr);
void __cdecl    hwSyncSampleMemory(void);
void __cdecl    hwFrameDone(void);

// group.c
void __cdecl sndGroupStackReset(void);

// data.c
u8      __fastcall dataInsertKeymap(u16 id, void* keymap);
u8      __fastcall dataRemoveKeymap(u16 id);
u8      __fastcall dataInsertLayer(u16 id, void* layer, u16 count);
u8      __fastcall dataRemoveLayer(u16 id);
u8      __fastcall dataInsertCurve(u16 id, void* curve);
u8      __fastcall dataRemoveCurve(u16 id);
u8      __fastcall dataInsertSDir(SDIR_ENTRY* sdir, void* samples);
u8      __fastcall dataRemoveSDir(SDIR_ENTRY* sdir);
u8      __fastcall dataAddSampleReference(u16 id, SDIR_ENTRY* sdir);
u8      __fastcall dataRemoveSampleReference(u16 id);
u8      __fastcall dataInsertFXGroup(u16 id, FX_TAB* table, u16 count);
u8      __fastcall dataRemoveFXGroup(u16 id);
u8      __fastcall dataInsertMacro(u16 id, void* macro);
u8      __fastcall dataRemoveMacro(u16 id);
void*   __fastcall dataGetMacro(u16 id);
s32     __fastcall dataGetSample(u16 id, SND_SAMPLE_INFO* out);
void*   __fastcall dataGetCurve(u16 id);
void*   __fastcall dataGetKeymap(u16 id);
void*   __fastcall dataGetLayer(u16 id, u16* count);
FX_TAB* __fastcall dataGetFX(u16 fxId);
void    __cdecl    dataInit(void);

// util.c
typedef s32(__cdecl* SND_COMPARE)(const void* a, const void* b);
void* __fastcall sndMalloc(u32 size);
void  __fastcall sndFree(void* ptr);
void* __fastcall sndBSearch(const void* key, const void* base, s32 num, u32 size, SND_COMPARE cmp);

// voice.c
void      __cdecl    vidInit(void);
u32       __cdecl    vidGetNext(void);
VID_LIST* __fastcall vidFind(u32 vid);
u32       __fastcall vidGetInternalId(u32 vid);
void      __fastcall vidRemoveVoiceReferences(SYNTH_VOICE* sv);
u32       __fastcall vidMakeRoot(SYNTH_VOICE* sv);
u8        __fastcall voiceIsLastStarted(SYNTH_VOICE* sv);
void      __fastcall voiceSetLastStarted(SYNTH_VOICE* sv);
void      __fastcall voiceResetLastStarted(SYNTH_VOICE* sv);
void      __cdecl    voiceInitLastStarted(void);
void      __fastcall voiceSetPriority(SYNTH_VOICE* sv, u8 prio);
void      __fastcall voiceRemovePriority(SYNTH_VOICE* sv);
u32       __fastcall voiceAllocate(u8 prio, u8 maxVoices, u16 allocId, u8 isFX);
void      __fastcall voiceFree(SYNTH_VOICE* sv);
void      __cdecl    voiceInitPriorities(void);
void      __cdecl    voiceInitFreeList(void);
void      __cdecl    voiceInit(void);
u32       __fastcall voiceBlock(u8 prio);
void      __fastcall voiceUnblock(u32 v);
void      __fastcall voiceKill(SYNTH_VOICE* sv);
u32       __fastcall synthKillVoicesByVid(u32 vid);
void      __fastcall synthKillAllVoices(u8 musicOnly);
u32       __fastcall synthLegatoRetune(u8 key, u8 midi, u8 midiSet);
u32       __fastcall synthTryLegato(u8 key, u8 midi, u8 midiSet);

// start.c
u32 __fastcall macStart(u32 idPrioMax, u16 allocId, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet, u16 step,
                        u8 trackId, u8 newVid, u8 vGroup, u8 studio);
u32 __fastcall synthStartLayer(u32 idPrioMax, u16 allocId, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet,
                               u16 step, u8 trackId, u8 vGroup, u8 studio);
u32 __fastcall synthStartSound(u32 idPrioMax, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet, u16 step, u16 trackId,
                               u8 vGroup, s16 prioOffset, u8 studio);

// util.c
u32  __cdecl    sndRand(void);
s16  __fastcall sndSin(u16 angle);
void __fastcall sndMsToTime(u32* t);
void __fastcall sndTicksToTime(u32* t, SYNTH_VOICE* sv);
u32  __fastcall sndTimeToMs(u32 t);
double __fastcall sndVolumeCurve(u32 vol);
void __fastcall sndCalcGains(s16* left, s16* right, u32 vol, u32 pan, u32 span, s16* surround, u32 auxVol,
                             s16* aux);
u32  __fastcall sndSemitoneUp(u16 v);
u32  __fastcall sndKeyToPitch(u8 key, u32 sampleInfo);

// inp.c
void __fastcall inpSetMidiCtrl(u8 ctrl, u8 channel, u8 set, u8 value);
void __fastcall inpSetMidiCtrl14(u8 ctrl, u8 channel, u8 set, u32 value);
void __fastcall inpResetMidiCtrl(u8 channel, u8 set);
u16  __fastcall inpGetMidiCtrl(u8 ctrl, u8 channel, u8 set);
void __fastcall inpCopyFXCtrl(u8 ctrl, SYNTH_VOICE* dst, SYNTH_VOICE* src);
void __fastcall inpCopyFXCtrls(SYNTH_VOICE* dst, SYNTH_VOICE* src);
void __fastcall inpSetMidiLastNote(u8 channel, u8 set, u8 note);
u8   __fastcall inpGetMidiLastNote(u8 channel, u8 set);
void __fastcall inpSetMidiPortaFlag(u8 channel, u8 set, u8 flag);
u8   __fastcall inpGetMidiPortaFlag(u8 channel, u8 set);
void __fastcall inpInit(SYNTH_VOICE* sv);
u16  __fastcall inpGetExCtrlValue(SYNTH_VOICE* sv, const CTRL_DEST* dest);
u16  __fastcall inpGetVolume(SYNTH_VOICE* sv);
u16  __fastcall inpGetPanning(SYNTH_VOICE* sv);
u16  __fastcall inpGetSurPanning(SYNTH_VOICE* sv);
u16  __fastcall inpGetPitchBend(SYNTH_VOICE* sv);
u16  __fastcall inpGetDoppler(SYNTH_VOICE* sv);
u16  __fastcall inpGetModulation(SYNTH_VOICE* sv);
u16  __fastcall inpGetPedal(SYNTH_VOICE* sv);
u16  __fastcall inpGetPortamento(SYNTH_VOICE* sv);
u16  __fastcall inpGetReverb(SYNTH_VOICE* sv);
u8   __fastcall macTranslateCtrl(u8 ctrl);
u32  __fastcall macGetCtrlValue(SYNTH_VOICE* sv, u8 ctrl);
void __fastcall macSetCtrl(SYNTH_VOICE* sv, u8 ctrl, s16 value);

// synth.c
void __fastcall synthSetBpm(u32 bpm, u8 set);
u32  __fastcall synthGetTicksPerSecond(SYNTH_VOICE* sv);
void __fastcall synthStartPortamento(SYNTH_VOICE* sv);
u32  __fastcall synthPortamentoPitch(SYNTH_VOICE* sv, u32 pitch);
u32  __fastcall synthNoteToPitch(SYNTH_VOICE* sv, u32 note);
void __cdecl    synthHandleVoices(void);
void __fastcall synthVolume(u8 vol, u16 timeMs, u8 group, u8 endAction, u32 seqId);
u8   __fastcall synthIsFadeOutActive(u8 group);
void __fastcall synthVolume2(u8 vol, u16 timeMs, u8 group);
void __fastcall synthSetVolGroupType(u8 group, u8 type);
void __fastcall synthInit(u32 rate);

// mac.c
void __fastcall macHandle(SYNTH_VOICE* sv);
s32  __fastcall synthKeyOffVoice(u32 vid);

// hw.c: studios
u8    __cdecl    hwIsBusy(void);
void  __fastcall hwActivateStudio(u8 studio, u8 isMaster);
void  __fastcall hwSetStudioVolume(u8 studio, u8 vol);
void  __fastcall hwDeactivateStudio(u8 studio);
void  __fastcall hwSetVoiceStudio(u8 v, u8 studio);
u8    __fastcall hwAddStudioInput(u8 studio, SND_STUDIO_INPUT* input);
u8    __fastcall hwRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input);
void* __fastcall hwTransAddr(void* samples);

// seq.c
void __cdecl    seqStopAll(void);
#define g_voiceAllocDisabled  RE_GLOBAL(0x00628B08, u8)

// fx.c
u32  __fastcall sndFXStart(u16 fxId, u8 vol, u8 pan, u8 studio);

// group.c
u8   __fastcall sndPushGroup(u8* project, u16 groupId, void* samples, SDIR_ENTRY* sdir, const void* pool);
u8   __cdecl    sndPopGroup(void);

// api.c
u16  __fastcall sndGetGlobalVar(u32 num);
u16  __fastcall sndSetGlobalVar(u8 num, u16 value);
void __cdecl    sndSilence(void);
u8   __cdecl    sndIsIdle(void);
void __fastcall sndVolume2(u8 vol, u16 timeMs, u8 group);
void __fastcall sndVolume(u8 vol, u16 timeMs, u8 group);
void __fastcall sndMasterVolume(u8 vol, u16 timeMs, u8 music, u8 fx);
void __fastcall sndOutputMode(u8 mono);
void __fastcall synthSetReverb(u32 unused, const SAL_REVERB* reverb);
void __fastcall sndSetReverb(u32 unused, const SAL_REVERB* reverb);
void __cdecl    synthDisableReverb(void);
void __fastcall sndDisableReverb(u8 studio);
void __fastcall synthActivateStudio(u8 studio, u8 isMaster);
void __fastcall sndActivateStudio(u8 studio, u8 isMaster);
void __fastcall synthDeactivateStudio(u8 studio);
void __fastcall sndDeactivateStudio(u8 studio);
void __fastcall synthSetStudioVolume(u8 studio, u8 vol);
void __fastcall sndSetStudioVolume(u8 studio, u8 vol);
u8   __fastcall synthAddStudioInput(u8 studio, SND_STUDIO_INPUT* input);
u8   __fastcall sndAddStudioInput(u8 studio, SND_STUDIO_INPUT* input);
u8   __fastcall synthRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input);
u8   __fastcall sndRemoveStudioInput(u8 studio, SND_STUDIO_INPUT* input);

// snd3d.c
void __cdecl    s3dInit(void);
void __cdecl    s3dExit(void);
void __cdecl    s3dHandle(void);
void __cdecl    s3dRemoveAllEmitters(void);
u8 __fastcall sndAddRoom(SND_ROOM* room, const SAL_REVERB* reverb, u8 inputStudio, SND_STUDIO_INPUT* input);
u8 __fastcall sndRemoveRoom(SND_ROOM* room);
u32 __fastcall sndRoomIsActive(const SND_ROOM* room);
u32 __fastcall sndRoomIsFading(const SND_ROOM* room);
void __fastcall sndDoorToStudioInput(SND_STUDIO_INPUT* out, const SND_DOOR* door);
u32 __fastcall sndAddEmitter(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, f32 maxDis,
                             f32 comp, u32 flags, u16 fxId, u8 maxVol, u8 minVol, SND_ROOM* room);
u32 __fastcall sndAddEmitterEx(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, f32 maxDis,
                               f32 comp, u32 flags, u16 fxId, u16 groupId, u8 maxVol, u8 minVol,
                               SND_ROOM* room);
u8 __fastcall sndUpdateEmitter(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, u8 maxVol,
                               SND_ROOM* room);
u8 __fastcall sndEmitterIsPlaying(const SND_EMITTER* em);
u8 __fastcall sndRemoveEmitter(SND_EMITTER* em);
u32 __fastcall sndCheckEmitter(const SND_EMITTER* em);
u8 __fastcall sndUpdateListener(SND_LISTENER* li, const SND_FVECTOR* pos, const SND_FVECTOR* dir,
                                const SND_FVECTOR* heading, const SND_FVECTOR* up, u8 vol);
u8 __fastcall sndAddListener(SND_LISTENER* li, const SND_FVECTOR* pos, const SND_FVECTOR* dir,
                             const SND_FVECTOR* heading, const SND_FVECTOR* up, f32 frontSurDis, f32 backSurDis,
                             f32 soundSpeed, u32 flags, u8 vol);
u8 __fastcall sndRemoveListener(SND_LISTENER* li);
void __fastcall s3dSetStudios(u8 first, u8 num);
