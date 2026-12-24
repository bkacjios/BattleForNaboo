// Spoken lines, over the speech player. There are 8 slots used in turn; a handle is the slot + 1, 0 = none. Up to 16 lines
// wait for their delay, and the music is turned down before a line starts.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "main/game_flags.h"

typedef struct SpeechEntry {
    f32 delay;              // +00 before it starts
    u16 id;                 // +04
    u16 flags;              // +06 SPEECH_
    u8  volume;             // +08
    u8  pad_09[3];
} SpeechEntry;              // 0xc

enum { SPEECH_SLOTS = 8, SPEECH_QUEUE = 16 };

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
RE_VAR(0x0052BD3C, const char* [1], g_SpeechPackages);
RE_VAR_DATA(0x0052BD3C, 4, const char* [1], g_SpeechPackages,
{ "speech" });
#define g_SpeechDisabled    RE_GLOBAL(0x00555558, u8)
#define g_SpeechHold        RE_GLOBAL(0x00555559, u8)
#define g_SpeechFree        RE_GLOBAL(0x0055555A, u8)               // entries of the queue, 16 = empty
#define g_MusicDucked       RE_GLOBAL(0x0055555B, u8)
#define g_SpeechGain        RE_GLOBAL(0x0055555C, f32)              // base gain * scale
#define g_SpeechIds         RE_ARRAY(0x00555560, s32)               // [SPEECH_SLOTS] -1 = none
#define g_SpeechGainScale   RE_GLOBAL(0x00555580, f32)
#define g_SpeechSlot        RE_GLOBAL(0x00555584, s16)              // the last one used
#define g_SpeechLocked      RE_GLOBAL(0x00555586, u8)
#define g_SpeechTail        RE_GLOBAL(0x00555587, u8)
#define g_SpeechHead        RE_GLOBAL(0x00555588, u8)
#define g_SpeechCurrent     RE_GLOBAL(0x00555589, u8)               // handle
#define g_SpeechVolumes     RE_ARRAY(0x0055558C, u8)                // [SPEECH_SLOTS]
#define g_SpeechCurrentId   RE_GLOBAL(0x00555598, u16)
#define g_SpeechBaseGain    RE_GLOBAL(0x0055559C, f32)
#define g_SpeechDelay       RE_GLOBAL(0x005555A0, f32)
#define g_SpeechFade        RE_GLOBAL(0x005555A4, f32)
#define g_SpeechQueue       RE_ARRAY(0x005555A8, SpeechEntry)
RE_VAR(0x00555668, u8*, g_SpeechBank);
RE_VAR_DEF(0x00555668, 4, u8*, g_SpeechBank);

void __fastcall SpeechPlayer_Init(u32 flags);
void __cdecl SpeechPlayer_Exit(void);
u8 __fastcall SpeechPlayer_SetBank(u8* bank);
s32 __fastcall SpeechPlayer_Play(u32 index, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 auxA, u8 auxB);
u8 __fastcall SpeechPlayer_Stop(s32 id);
u8 __fastcall SpeechPlayer_IsPlaying(s32 id);
u8 __fastcall SpeechPlayer_SetMix(s32 id, u8 vol, u8 pan, u8 span, u8 auxA);
f32 __fastcall SpeechPlayer_GetProgress(s32 id, f32* durationSec);
void __fastcall sndVolume2(u8 vol, u16 timeMs, u8 group);

u8 __cdecl Speech_LoadBank(void)
{
    if (g_SpeechBank == NULL)
        g_SpeechBank = Data_LoadResourceEx(g_SpeechPackages[0], 0x20);
    return SpeechPlayer_SetBank(g_SpeechBank);
}
RE_HOOK(0x004A9830, Speech_LoadBank);

u8 __cdecl Speech_BankChecksum(void)
{
    u32 length = gsys_GetResourceLength(g_LevelResGroup, g_SpeechPackages[0]);
    const u8* data = g_SpeechBank;
    u8 sum = 0;
    for (; length > 0; length--)
        sum += *data++;
    return sum;
}
RE_HOOK(0x004A9870, Speech_BankChecksum);

void __cdecl Speech_ResetQueue(void)
{
    g_SpeechFree = SPEECH_QUEUE;
    g_SpeechTail = 0;
    g_SpeechHead = 0;
    g_SpeechCurrent = 0;
    g_SpeechDelay = 0.0f;
    g_SpeechFade = 0.0f;
}
RE_HOOK(0x004A9950, Speech_ResetQueue);

u8 __fastcall Speech_Init(u8 package, u8 volume)
{
    (void)package;
    SpeechPlayer_Init(0);
    g_SpeechGainScale = 1.0f;
    g_SpeechGain = hal_Rounded((long double)volume * 0.007874016f);
    g_SpeechBaseGain = g_SpeechGain;
    Speech_ResetQueue();
    u8 ok = Speech_LoadBank();
    for (s32 i = 0; i < SPEECH_SLOTS; i++)
        g_SpeechIds[i] = -1;
    g_SpeechSlot = 0;
    g_MusicDucked = 0;
    g_SpeechLocked = 0;
    g_SpeechHold = 0;
    g_SpeechDisabled = 0;
    return ok;
}
RE_HOOK(0x004A98B0, Speech_Init);

// The bank stays in memory.
u8 __cdecl Speech_Shutdown(void)
{
    SpeechPlayer_Exit();
    return 1;
}
RE_HOOK(0x004A9990, Speech_Shutdown);

u8 __fastcall Speech_IsPlaying(u8 handle)
{
    if (handle == 0 || g_SpeechIds[handle - 1] == -1)
        return 0;
    return SpeechPlayer_IsPlaying(g_SpeechIds[handle - 1]);
}
RE_HOOK(0x004A9A30, Speech_IsPlaying);

void __fastcall Speech_SetHandleVolume(u8 handle, u8 volume)
{
    if (g_SpeechIds[handle - 1] != -1)
        SpeechPlayer_SetMix(g_SpeechIds[handle - 1], volume, 0x40, 0, 0);
}
RE_HOOK(0x004A9A60, Speech_SetHandleVolume);

void __stdcall Speech_SetGainScale(f32 scale)
{
    g_SpeechGainScale = scale;
    g_SpeechGain = hal_Rounded((long double)g_SpeechBaseGain * scale);
    for (u8 handle = 1; handle <= SPEECH_SLOTS; handle++)
        if (Speech_IsPlaying(handle) == 1)
            Speech_SetHandleVolume(handle, (s32)((long double)g_SpeechVolumes[handle - 1] * g_SpeechGain));
}
RE_HOOK(0x004A99B0, Speech_SetGainScale);

void __fastcall Speech_SetVolume(u8 volume)
{
    g_SpeechBaseGain = hal_Rounded((long double)volume * 0.007874016f);
    Speech_SetGainScale(g_SpeechGainScale);
}
RE_HOOK(0x004A9A90, Speech_SetVolume);

void __fastcall Speech_StopSlot(u8 slot)
{
    if (g_SpeechIds[slot] != -1) {
        if (SpeechPlayer_IsPlaying(g_SpeechIds[slot]))
            SpeechPlayer_Stop(g_SpeechIds[slot]);
        g_SpeechIds[slot] = -1;
    }
}
RE_HOOK(0x004A9C70, Speech_StopSlot);

void __fastcall Speech_StopHandle(u8 handle)
{
    if (handle >= 1 && handle <= SPEECH_SLOTS)
        Speech_StopSlot(handle - 1);
}
RE_HOOK(0x004A9C40, Speech_StopHandle);

static u8 IsAccepted(u32 flags)
{
    if (g_SpeechDisabled || (g_SpeechLocked && (flags & SPEECH_IGNORELOCK) == 0))
        return 0;
    if (g_SpeechFree != SPEECH_QUEUE && (flags & SPEECH_IF_EMPTY))
        return 0;
    return g_SpeechBaseGain > 0.0f;
}

static void SetEntry(u32 index, u32 id, u32 volume, f32 delay, u32 flags)
{
    SpeechEntry* e = &g_SpeechQueue[index];
    e->id = id;
    e->flags = flags;
    e->volume = volume;
    e->delay = delay;
}

// Adds a line behind the others.
void __fastcall Speech_Play(u32 id, u32 volume, f32 delay, u32 flags)
{
    if (!IsAccepted(flags))
        return;
    if (flags & SPEECH_INTERRUPT) {
        Speech_StopHandle(g_SpeechCurrent);
        Speech_ResetQueue();
    }
    if (g_SpeechFree != 0) {
        if (g_SpeechFree == SPEECH_QUEUE) {
            if (delay < 0.5f && !g_MusicDucked && (flags & SPEECH_DUCK))
                delay = 0.5f;
            g_SpeechDelay = delay;
        }
        SetEntry(g_SpeechTail, id, volume, delay, flags);
        g_SpeechTail = (g_SpeechTail + 1) % SPEECH_QUEUE;
        g_SpeechFree--;
    }
    if (flags & SPEECH_LOCK)
        g_SpeechLocked = 1;
}
RE_HOOK(0x004A9AD0, Speech_Play);

// Adds a line before the others.
void __fastcall Speech_PlayNext(u32 id, u32 volume, f32 delay, u32 flags)
{
    if (!IsAccepted(flags))
        return;
    if (flags & SPEECH_INTERRUPT) {
        Speech_StopHandle(g_SpeechCurrent);
        Speech_ResetQueue();
    }
    if (g_SpeechFree != 0) {
        u32 head = (g_SpeechHead + SPEECH_QUEUE - 1) % SPEECH_QUEUE;
        if (delay < 0.5f && !g_MusicDucked && (flags & SPEECH_DUCK))
            delay = 0.5f;
        g_SpeechDelay = delay;
        g_SpeechHead = head;
        SetEntry(head, id, volume, delay, flags);
        g_SpeechFree--;
    }
    if (flags & SPEECH_LOCK)
        g_SpeechLocked = 1;
}
RE_HOOK(0x004A9CC0, Speech_PlayNext);

// Returns the handle, 0 = failed.
u8 __fastcall Speech_PlaySample(s32 id, u8 volume)
{
    if (id < 0)
        return 0;
    g_SpeechSlot = (g_SpeechSlot + 1) % SPEECH_SLOTS;
    Speech_StopSlot(g_SpeechSlot);
    s32 speech = SpeechPlayer_Play(id, 0, 0xff, (s32)((long double)volume * g_SpeechGain), 0x40, 0, 0, 0);
    if (speech == -1)
        return 0;
    g_SpeechIds[g_SpeechSlot] = speech;
    g_SpeechVolumes[g_SpeechSlot] = volume;
    return g_SpeechSlot + 1;
}
RE_HOOK(0x004AA190, Speech_PlaySample);

static void StartNext(void)
{
    const SpeechEntry* e = &g_SpeechQueue[g_SpeechHead];
    g_SpeechCurrent = Speech_PlaySample(e->id, e->volume);
    g_SpeechCurrentId = e->id;
    if (e->flags & SPEECH_SUBTITLE)
        Subtitles_Show(e->id, g_SpeechIds[g_SpeechCurrent - 1]);
    g_SpeechHead = (g_SpeechHead + 1) % SPEECH_QUEUE;
    g_SpeechFree++;
    g_SpeechDelay = g_SpeechTail == g_SpeechHead ? 0.0f : g_SpeechQueue[g_SpeechHead].delay;
}

void __stdcall Speech_Update(f32 dt)
{
    if (g_SpeechTail == g_SpeechHead && g_SpeechFree == SPEECH_QUEUE) {
        if (g_MusicDucked && !Speech_IsPlaying(g_SpeechCurrent)) {
            const long double time = (long double)g_SpeechDelay + dt;
            g_SpeechDelay = hal_Rounded(time);
            if (!(time < 0.25f)) {
                sndVolume2(0x7f, 300, 0xff);
                g_MusicDucked = 0;
            }
        }
    } else if (!Speech_IsPlaying(g_SpeechCurrent)
               && (!g_SpeechHold || (!(g_SpeechFade > 0.0f) && (g_SpeechQueue[g_SpeechHead].flags & SPEECH_IN_PAUSE)))) {
        if (!(g_SpeechDelay > 0.0f)) {
            StartNext();
        } else if (!g_MusicDucked && (g_SpeechQueue[g_SpeechHead].flags & SPEECH_DUCK)) {
            const long double left = (long double)g_SpeechDelay - dt;
            g_SpeechDelay = hal_Rounded(left);
            if (left < 0.5f) {
                sndVolume2(0x46, 600, 0xfd);
                if ((g_LoopFlags & LOOP_HANGAR) == 0)
                    sndVolume2(0x5a, 600, 0xfe);
                g_MusicDucked = 1;
            }
        } else {
            const long double left = (long double)g_SpeechDelay - dt;
            g_SpeechDelay = hal_Rounded(left);
            if (left < 0.0f)
                g_SpeechDelay = 0.0f;
        }
    }

    if (g_SpeechFade > 0.0f) {
        const long double fade = g_SpeechFade - ((long double)dt + dt);
        g_SpeechFade = hal_Rounded(fade);
        if (fade < 0.0f) {
            g_SpeechFade = 0.0f;
            Speech_StopHandle(g_SpeechCurrent);
            Subtitles_Clear();
        }
        if (Speech_IsPlaying(g_SpeechCurrent))
            Speech_SetHandleVolume(g_SpeechCurrent, (s32)((long double)g_SpeechVolumes[g_SpeechCurrent - 1] * g_SpeechGain
                                                          * g_SpeechFade));
    }
}
RE_HOOK(0x004A9E00, Speech_Update);

s32 __cdecl Speech_IsIdle(void)
{
    return g_SpeechTail == g_SpeechHead && !Speech_IsPlaying(g_SpeechCurrent);
}
RE_HOOK(0x004AA250, Speech_IsIdle);

void __cdecl Speech_Disable(void)
{
    Speech_StopHandle(g_SpeechCurrent);
    Speech_ResetQueue();
    g_SpeechDisabled = 1;
}
RE_HOOK(0x004AA290, Speech_Disable);

// Forgets the lines waiting, fades the current one out and takes no more.
void __cdecl Speech_FadeOut(void)
{
    u8 current = g_SpeechCurrent;
    Speech_ResetQueue();
    g_SpeechCurrent = current;
    g_SpeechFade = 1.0f;
    g_SpeechLocked = 1;
}
RE_HOOK(0x004AA2C0, Speech_FadeOut);

void __cdecl Speech_Enable(void)
{
    g_SpeechLocked = 0;
    g_SpeechDisabled = 0;
}
RE_HOOK(0x004AA300, Speech_Enable);

// Fades the current line out; until Speech_EndHold only lines with SPEECH_IN_PAUSE start.
void __cdecl Speech_BeginHold(void)
{
    g_SpeechHold = 1;
    g_SpeechFade = 1.0f;
}
RE_HOOK(0x004AA320, Speech_BeginHold);

void __cdecl Speech_EndHold(void)
{
    g_SpeechHold = 0;
}
RE_HOOK(0x004AA350, Speech_EndHold);

// The line that is spoken, -1 = none.
s32 __fastcall Speech_GetCurrent(f32* timeLeft)
{
    if (!Speech_IsPlaying(g_SpeechCurrent))
        return -1;
    if (timeLeft != NULL) {
        f32 duration;
        long double progress = SpeechPlayer_GetProgress(g_SpeechIds[g_SpeechCurrent - 1], &duration);
        *timeLeft = duration - progress;
    }
    return g_SpeechCurrentId;
}
RE_HOOK(0x004AA370, Speech_GetCurrent);
