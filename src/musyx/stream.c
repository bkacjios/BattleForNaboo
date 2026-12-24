// MusyX streaming voices (0x004F4170-0x004F4494). A stream is a looping sample that covers a game buffer; every
// mix tick streamHandle compares the voice's play position with the last one and tells the game's callback which
// part of the buffer was consumed, so that it can refill it. The callback is __fastcall: ECX = first range, EDX =
// its length in samples, stack = second range, its length, user. A non-zero result flushes the written range.
#include "re/hook.h"
#include "musyx/lib.h"

RE_VAR(0x00628B40, SND_STREAM [64], g_sndStreams);     // one per voice
RE_VAR_DEF(0x00628B40, 0x600, SND_STREAM [64], g_sndStreams);

void __cdecl streamInit(void)
{
    for (s32 i = 0; i < g_synthNumVoices; i++)
        g_sndStreams[i].active = 0;
}
RE_HOOK(0x004F4170, streamInit);

// When the play position wrapped, the consumed range is split in two.
void __cdecl streamHandle(void)
{
    for (s32 i = 0; i < g_synthNumVoices; i++) {
        SND_STREAM* s = &g_sndStreams[i];
        if (s->active != 1)
            continue;
        u32 pos = hwGetPos((u8)i);
        u32 last = s->lastPos;
        if (last == pos)
            continue;
        if (last < pos) {
            if (s->callback(s->buffer + last, pos - last, NULL, 0, s->user))
                hwFlushStream(s->buffer + s->lastPos, pos - s->lastPos);
        } else {
            if (s->callback(s->buffer + last, s->numSamples - last, s->buffer, pos, s->user)) {
                hwFlushStream(s->buffer + s->lastPos, s->numSamples - s->lastPos);
                hwFlushStream(s->buffer, pos);
            }
        }
        s->lastPos = pos;
    }
}
RE_HOOK(0x004F4190, streamHandle);

// Copies the first samples past the buffer end for the interpolator.
void __cdecl streamFixGuards(void)
{
    for (s32 i = 0; i < g_synthNumVoices; i++)
        if (g_sndStreams[i].active == 1)
            hwCopyLoopGuard(g_sndStreams[i].buffer, g_sndStreams[i].numSamples);
}
RE_HOOK(0x004F4240, streamFixGuards);

// Reserves a voice and plays buffer on it as a looping sample at freq Hz. Returns the voice (stream id) or -1.
// Volume, pan, span and auxa are 0..127.
s32 __fastcall sndStreamAlloc(u8 prio, s16* buffer, u32 numSamples, u32 freq, u8 vol, u8 pan, u8 span, u8 auxa,
                              u8 auxb, SND_STREAM_CALLBACK cb, u32 user)
{
    if (!g_sndActive)
        return -1;
    hwDisableIrq();
    s32 v = voiceBlock(prio);
    if (v != -1) {
        SND_STREAM* s = &g_sndStreams[v];
        s->callback = cb;
        s->buffer = buffer;
        s->numSamples = numSamples;
        s->active = 1;
        s->lastPos = 0;
        s->user = user;

        SND_SAMPLE_INFO info;
        info.info = freq | 0x400000;
        info.addr = buffer;
        info.extraData = 0;
        info.length = numSamples;
        info.loop = 0;
        info.loopLength = numSamples;
        info.compType = 0;
        hwInitSamplePlayback((u8)v, auxb, &info, 1);
        hwSetPitch((u8)v, (u16)(s64)((double)freq / (s32)g_synthOutputRate * 4096.0f));
        hwSetVolume((u8)v, (u32)vol << 16, (u32)pan << 16, (u32)span << 16, (u32)auxa << 16);
        hwStart((u8)v);
    }
    hwEnableIrq();
    return v;
}
RE_HOOK(0x004F4280, sndStreamAlloc);

// Bytes of the buffer for numSamples samples, with the 4 guard samples.
u32 __fastcall sndStreamAllocLength(u32 numSamples)
{
    return numSamples * 2 + 8;
}
RE_HOOK(0x004F43F0, sndStreamAllocLength);

void __fastcall sndStreamMixParameter(s32 stid, u8 vol, u8 pan, u8 span, u8 auxa)
{
    if (!g_sndActive || stid == -1)
        return;
    hwDisableIrq();
    hwSetVolume((u8)stid, (u32)vol << 16, (u32)pan << 16, (u32)span << 16, (u32)auxa << 16);
    hwEnableIrq();
}
RE_HOOK(0x004F4400, sndStreamMixParameter);

// Quirk: stid is not checked against -1.
void __fastcall sndStreamFree(s32 stid)
{
#ifdef RE_FIXES
    if (!g_sndActive || stid == -1)
        return;
    hwDisableIrq();
    if (g_sndStreams[stid].active == 1) {
        g_sndStreams[stid].active = 0;
#else
    if (!g_sndActive)
        return;
    hwDisableIrq();
    if (g_sndStreams[stid].active == 1) {
        g_sndStreams[stid].active = 0;
#endif
        voiceUnblock(stid);
    }
    hwEnableIrq();
}
RE_HOOK(0x004F4460, sndStreamFree);
