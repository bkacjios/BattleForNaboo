// GSM speech player. Each slot (there is one) has a GSM decoder that fills a MusyX stream buffer from the speech
// bank. A timer hook (SpeechPlayer_TimerTick) decodes ahead, starts the stream once the decoder has pre-filled the
// buffer and retires finished slots.
#include "re/hook.h"
#include "musyx/lib.h"

#include <windows.h>

RE_VAR(0x0053D490, u32*, g_speechBankEntries);
RE_VAR_DEF(0x0053D490, 4, u32*, g_speechBankEntries);
RE_VAR(0x0053D494, u8*, g_speechBankBase);
RE_VAR_DEF(0x0053D494, 4, u8*, g_speechBankBase);
RE_VAR(0x0053D498, u8*, g_speechBank);
RE_VAR_DEF(0x0053D498, 4, u8*, g_speechBank);
#define g_speechNextId      RE_GLOBAL(0x0053D49C, u32)
RE_VAR(0x0053D4A0, SPEECH_SLOT [SPEECH_NUM_SLOTS], g_speechSlots);
RE_VAR_DEF(0x0053D4A0, 0x41E8, SPEECH_SLOT [SPEECH_NUM_SLOTS], g_speechSlots);
RE_VAR(0x00541688, HANDLE, g_speechSem);
RE_VAR_DEF(0x00541688, 4, HANDLE, g_speechSem);
#define g_speechBankCount   RE_GLOBAL(0x0054168C, u32)
RE_VAR(0x00541690, s16* [SPEECH_NUM_SLOTS], g_speechBuffers);
RE_VAR_DEF(0x00541690, 4, s16* [SPEECH_NUM_SLOTS], g_speechBuffers);
#define g_speechFlags       RE_GLOBAL(0x00541694, u32)
#define g_speechActive      RE_GLOBAL(0x00541698, u8)
#define g_speechPumpBoost   RE_GLOBAL(0x00541699, u8)
#define g_speechOwnsBank    RE_GLOBAL(0x0054169A, u8)
#define g_speechLockDepth   RE_GLOBAL(0x0054169C, s32)

// Profiling of the timer hook, in performance counter ticks.
#define g_speechTickEnd     RE_GLOBAL(0x0057A8D0, LARGE_INTEGER)
#define g_speechTickStart   RE_GLOBAL(0x0057A8E8, LARGE_INTEGER)
#define g_speechTickCost    RE_GLOBAL(0x0057A8F0, u32)

RE_VAR(0x00628B38, void*, g_halTimerHook);

// Samples of the static stream buffers: the size SpeechPlayer_Play computes for 8000 Hz.
#ifdef RE_FIXES
#define SPEECH_STATIC_SAMPLES 0x1180    // 16000 Hz; the original has 0x10E0
#else
#define SPEECH_STATIC_SAMPLES 0x10E0
#endif

void __fastcall SpeechPlayer_ApplyPumpBoost(GSM_DEC* d)
{
    if (g_speechPumpBoost)
        d->framesPerPump <<= 1;
}
RE_HOOK(0x0042AB50, SpeechPlayer_ApplyPumpBoost);

// Big-endian u32 to host.
u32 __fastcall SpeechPlayer_Swap32(u32 v)
{
    return v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24;
}
RE_HOOK(0x0042AB10, SpeechPlayer_Swap32);

// Nesting lock around the slot table. The result is only handed back to Unlock.
u32 __cdecl SpeechPlayer_Lock(void)
{
    if (g_speechLockDepth == 0)
        WaitForSingleObject(g_speechSem, INFINITE);
    g_speechLockDepth++;
    return 0;
}
RE_HOOK(0x0042AB70, SpeechPlayer_Lock);

void __fastcall SpeechPlayer_Unlock(u32 token)
{
    (void)token;
    g_speechLockDepth--;
    if (g_speechLockDepth == 0)
        ReleaseSemaphore(g_speechSem, 1, NULL);
}
RE_HOOK(0x0042ABB0, SpeechPlayer_Unlock);

// Next unique speech id; skips -1 and the ids held by other live slots.
u32 __fastcall SpeechPlayer_AssignId(u32 slot)
{
    for (;;) {
        u32 i;
        for (i = 0; i < SPEECH_NUM_SLOTS; i++)
            if (g_speechSlots[i].state != SPEECH_FREE && i != slot && g_speechSlots[i].id == g_speechNextId)
                break;
        if (i == SPEECH_NUM_SLOTS)
            break;
        g_speechNextId++;
        if (g_speechNextId == 0xffffffff)
            g_speechNextId = 0;
    }
    g_speechSlots[slot].id = g_speechNextId;
    g_speechNextId++;
    if (g_speechNextId == 0xffffffff)
        g_speechNextId = 0;
    return g_speechSlots[slot].id;
}
RE_HOOK(0x0042ABE0, SpeechPlayer_AssignId);

// Live slot of a speech id, or -1.
s32 __fastcall SpeechPlayer_FindSlot(s32 id)
{
    for (u32 i = 0; i < SPEECH_NUM_SLOTS; i++)
        if (g_speechSlots[i].state != SPEECH_FREE && g_speechSlots[i].id == (u32)id)
            return (s32)i;
    return -1;
}
RE_HOOK(0x0042ACB0, SpeechPlayer_FindSlot);

// SPEECH_PREFILL: free the buffer. SPEECH_PLAYING: finish the decoder and let the timer retire the slot
// after 4 ticks.
void __fastcall SpeechPlayer_StopSlot(u32 slot)
{
    SPEECH_SLOT* s = &g_speechSlots[slot];
    u8 st = s->state;
    if (st == SPEECH_PREFILL) {
        s->state = SPEECH_FREE;
        if (!(g_speechFlags & SPEECH_STATIC_BUFFERS))
            crt_free(s->buffer);
    } else if (st == SPEECH_PLAYING) {
        u32 lk = SpeechPlayer_Lock();
        Gsm_Finish(&s->dec);
        s->state = SPEECH_STOPPING;
        s->stopCountdown = 4;
        SpeechPlayer_Unlock(lk);
    }
}
RE_HOOK(0x0042ACF0, SpeechPlayer_StopSlot);

// Starts a line from the speech bank. rate 0 picks 8000 or 16000 Hz from the bank entry's top byte.
// Returns the speech id or -1.
s32 __fastcall SpeechPlayer_Play(u32 index, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 auxA, u8 auxB)
{
    if (!g_speechActive || index >= g_speechBankCount)
        return -1;
    s32 i;
    for (i = 0; i < SPEECH_NUM_SLOTS; i++)
        if (g_speechSlots[i].state == SPEECH_FREE)
            break;
    if (i == SPEECH_NUM_SLOTS)
        return -1;

    SPEECH_SLOT* s = &g_speechSlots[i];
    if (rate == 0) {
        u32 e = SpeechPlayer_Swap32(g_speechBankEntries[index]);
        rate = ((e >> 24 & 0xff) ? 8000 : 0) + 8000;
    }
    s->rate = rate;
    s->prio = prio;
    s->pan = pan;
    s->auxA = auxA;
    s->vol = vol;
    s->span = span;
    s->auxB = auxB;
    s->bufferSamples = (((rate << 3) / 30 + 159) / 160) * 160;
    // Quirk: a static buffer holds 0x10E0 samples, too few for a 16000 Hz line (0x10E0 is its size at 8000 Hz).
    if (g_speechFlags & SPEECH_STATIC_BUFFERS)
        s->buffer = g_speechBuffers[i];
    else
        s->buffer = (s16*)crt_malloc(sndStreamAllocLength(s->bufferSamples));
    if (s->buffer == NULL)
        return -1;

    u32 lk = SpeechPlayer_Lock();
    u32 off = SpeechPlayer_Swap32(g_speechBankEntries[index]);
    Gsm_Init(&s->dec, g_speechBank + (off & 0xffffff), s->buffer, s->bufferSamples);
    s->dec.framesPerPump = 4;
    SpeechPlayer_ApplyPumpBoost(&s->dec);
    s->streamId = -1;
    s->state = SPEECH_PREFILL;
    SpeechPlayer_Unlock(lk);
    return (s32)SpeechPlayer_AssignId((u32)i);
}
RE_HOOK(0x0042A910, SpeechPlayer_Play);

u8 __fastcall SpeechPlayer_Stop(s32 id)
{
    if (id == -1 || !g_speechActive)
        return 0;
    s32 slot = SpeechPlayer_FindSlot(id);
    if (slot == -1)
        return 0;
    SpeechPlayer_StopSlot((u32)slot);
    return 1;
}
RE_HOOK(0x0042AC70, SpeechPlayer_Stop);

u8 __fastcall SpeechPlayer_IsPlaying(s32 id)
{
    if (!g_speechActive)
        return 0;
    s32 slot = SpeechPlayer_FindSlot(id);
    if (slot == -1)
        return 0;
    return g_speechSlots[slot].state != SPEECH_FREE;
}
RE_HOOK(0x0042AD80, SpeechPlayer_IsPlaying);

// Live volume change.
u8 __fastcall SpeechPlayer_SetMix(s32 id, u8 vol, u8 pan, u8 span, u8 auxA)
{
    if (!g_speechActive)
        return 0;
    s32 slot = SpeechPlayer_FindSlot(id);
    if (slot == -1)
        return 0;
    u32 lk = SpeechPlayer_Lock();
    SPEECH_SLOT* s = &g_speechSlots[slot];
    if (s->streamId != -1)
        sndStreamMixParameter(s->streamId, vol, pan, span, auxA);
    s->pan = pan;
    s->span = span;
    s->vol = vol;
    SpeechPlayer_Unlock(lk);
    return 1;
}
RE_HOOK(0x0042ADD0, SpeechPlayer_SetMix);

// Stream refill callback. Only advances the decoder, which writes into the stream buffer itself.
u8 __fastcall SpeechPlayer_StreamCallback(s16* buf1, u32 len1, s16* buf2, u32 len2, u32 slot)
{
    (void)buf1;
    (void)buf2;
    if (g_speechActive) {
        Gsm_Consume(&g_speechSlots[slot].dec, len1 + len2);
        g_speechSlots[slot].samplesPlayed += len1 + len2;
    }
    return 0;
}
RE_HOOK(0x0042B0B0, SpeechPlayer_StreamCallback);

void __cdecl SpeechPlayer_LockRaw(void)
{
    WaitForSingleObject(g_speechSem, INFINITE);
}
RE_HOOK(0x0042B130, SpeechPlayer_LockRaw);

void __cdecl SpeechPlayer_UnlockRaw(void)
{
    ReleaseSemaphore(g_speechSem, 1, NULL);
}
RE_HOOK(0x0042B150, SpeechPlayer_UnlockRaw);

void __cdecl SpeechPlayer_TimerTick(void)
{
    if (!g_speechActive)
        return;
    SpeechPlayer_LockRaw();
    QueryPerformanceCounter(&g_speechTickStart);
    for (s32 i = 0; i < SPEECH_NUM_SLOTS; i++) {
        SPEECH_SLOT* s = &g_speechSlots[i];
        if (s->state == SPEECH_FREE)
            continue;
        Gsm_Pump(&s->dec);
        switch (s->state) {
        case SPEECH_PREFILL:
            if (s->dec.state == GSM_READY) {
                s->samplesPlayed = 0;
                s->durationSec = (f32)((double)s->dec.framesLeft * 160.0f / (s32)s->rate);
                s->state = SPEECH_PLAYING;
                Gsm_StartPlayback(&s->dec);
                s->streamId = sndStreamAlloc(s->prio, s->buffer, s->bufferSamples, s->rate, s->vol, s->pan, s->span,
                                             s->auxA, s->auxB, SpeechPlayer_StreamCallback, (u32)i);
                if (s->streamId == -1) {
                    Gsm_Finish(&s->dec);
                    if (!(g_speechFlags & SPEECH_STATIC_BUFFERS))
                        crt_free(s->buffer);
                    s->state = SPEECH_FREE;
                }
            }
            break;
        case SPEECH_PLAYING:
            if (s->dec.state == GSM_FINISHED) {
                s->state = SPEECH_STOPPING;
                s->stopCountdown = 4;
            }
            break;
        case SPEECH_STOPPING:
            if (s->stopCountdown == 0) {
                if (!(g_speechFlags & SPEECH_STATIC_BUFFERS))
                    crt_free(s->buffer);
                s->state = SPEECH_FREE;
            } else {
                if (s->stopCountdown == 2) {
                    sndStreamFree(s->streamId);
                    s->streamId = -1;
                }
                s->stopCountdown--;
            }
            break;
        }
    }
    QueryPerformanceCounter(&g_speechTickEnd);
    g_speechTickCost = g_speechTickEnd.LowPart - g_speechTickStart.LowPart;
    SpeechPlayer_UnlockRaw();
}
RE_HOOK(0x0042AE90, SpeechPlayer_TimerTick);

// Seconds played so far (while playing) and the line length.
f32 __fastcall SpeechPlayer_GetProgress(s32 id, f32* durationSec)
{
    if (id != -1 && g_speechActive) {
        s32 slot = SpeechPlayer_FindSlot(id);
        if (slot != -1) {
            u32 lk = SpeechPlayer_Lock();
            SPEECH_SLOT* s = &g_speechSlots[slot];
            f32 t = 0.0f;
            if (s->state == SPEECH_PLAYING)
                t = (f32)((double)(unsigned long long)s->samplesPlayed / (s32)s->rate);
            *durationSec = s->durationSec;
            SpeechPlayer_Unlock(lk);
            return t;
        }
    }
    return 0.0f;
}
RE_HOOK(0x0042B180, SpeechPlayer_GetProgress);

// bank = the 'speech' file: big-endian count, then count big-endian entries.
u8 __fastcall SpeechPlayer_SetBank(u8* bank)
{
    if (!g_speechActive)
        return 0;
    g_speechBankBase = bank;
    g_speechBank = bank;
    g_speechBankEntries = (u32*)(bank + 4);
    g_speechBankCount = SpeechPlayer_Swap32(*(u32*)bank);
    return 1;
}
RE_HOOK(0x0042B260, SpeechPlayer_SetBank);

void __cdecl SpeechPlayer_CreateLock(void)
{
    g_speechSem = CreateSemaphoreA(NULL, 1, 1, NULL);
}
RE_HOOK(0x0042B340, SpeechPlayer_CreateLock);

void __cdecl SpeechPlayer_DestroyLock(void)
{
    CloseHandle(g_speechSem);
}
RE_HOOK(0x0042B420, SpeechPlayer_DestroyLock);

void __fastcall SpeechPlayer_Init(u32 flags)
{
    g_speechFlags = flags;
    g_speechBankEntries = NULL;
    for (s32 i = 0; i < SPEECH_NUM_SLOTS; i++) {
        Gsm_Init(&g_speechSlots[i].dec, NULL, NULL, 0);
        SpeechPlayer_ApplyPumpBoost(&g_speechSlots[i].dec);
        g_speechSlots[i].state = SPEECH_FREE;
    }
    SpeechPlayer_CreateLock();
    if (g_speechFlags & SPEECH_STATIC_BUFFERS)
        for (s32 i = 0; i < SPEECH_NUM_SLOTS; i++)
            g_speechBuffers[i] = (s16*)crt_malloc(sndStreamAllocLength(SPEECH_STATIC_SAMPLES));
    g_halTimerHook = (void*)RE_CODE(0x00401852);   // SpeechPlayer_TimerTick
    g_speechActive = 1;
    g_speechNextId = 0;
}
RE_HOOK(0x0042B2A0, SpeechPlayer_Init);

// Spins until every slot is free.
void __cdecl SpeechPlayer_WaitAllIdle(void)
{
    s32 i;
    do {
        for (i = 0; i < SPEECH_NUM_SLOTS && ((volatile SPEECH_SLOT*)&g_speechSlots[i])->state == SPEECH_FREE; i++) {}
    } while (i != SPEECH_NUM_SLOTS);
}
RE_HOOK(0x0042B370, SpeechPlayer_WaitAllIdle);

void __cdecl SpeechPlayer_Exit(void)
{
    for (s32 i = 0; i < SPEECH_NUM_SLOTS; i++)
        SpeechPlayer_StopSlot((u32)i);
    SpeechPlayer_WaitAllIdle();
    g_speechActive = 0;
    SpeechPlayer_Unlock(SpeechPlayer_Lock());
#ifdef RE_FIXES
    if (g_speechBankEntries != NULL && g_speechOwnsBank)
        crt_free(g_speechBank);
#else
    // Quirk: this is the entry table, 4 bytes into the bank.
    if (g_speechBankEntries != NULL && g_speechOwnsBank)
        crt_free(g_speechBankEntries);
#endif
    if (g_speechFlags & SPEECH_STATIC_BUFFERS)
        for (s32 i = 0; i < SPEECH_NUM_SLOTS; i++)
            crt_free(g_speechBuffers[i]);
    SpeechPlayer_DestroyLock();
}
RE_HOOK(0x0042B3A0, SpeechPlayer_Exit);
