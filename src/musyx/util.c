// MusyX small library helpers.
#include "musyx/lib.h"

void* __fastcall sndMalloc(u32 size)
{
    return crt_malloc(size);
}
RE_HOOK(0x004FF260, sndMalloc);

void __fastcall sndFree(void* ptr)
{
    crt_free(ptr);
}
RE_HOOK(0x004FF270, sndFree);

void* __fastcall sndBSearch(const void* key, const void* base, s32 num, u32 size, SND_COMPARE cmp)
{
    if (num != 0) {
        s32 lo = 1;
        do {
            s32 mid = (lo + num) >> 1;
            const u8* p = (const u8*)base + size * (mid - 1);
            s32 r = cmp(key, p);
            if (r == 0) return (void*)p;
            if (r < 0) num = mid - 1;
            else lo = mid + 1;
        } while (lo <= num);
    }
    return NULL;
}
RE_HOOK(0x004FF310, sndBSearch);

#define g_sndRandSeed  RE_GLOBAL(0x00533858, u32)
#define g_sndSinTab    RE_ARRAY(0x00533860, s16)     // [0x400] quarter wave
#define g_sndRatioUp   RE_ARRAY(0x00534060, f32)     // frequency ratio per semitone
#define g_sndRatioDown RE_ARRAY(0x00534260, f32)
#define g_sndVolCurve  RE_ARRAY(0x00534460, f32)     // [129]
#define g_sndPanCurve  RE_ARRAY(0x00534664, f32)     // [] step 1 << 22

u32 __cdecl sndRand(void)
{
    g_sndRandSeed *= 0xa8351d63;
    return g_sndRandSeed >> 6;
}
RE_HOOK(0x004FF280, sndRand);

// Sine of a 12 bit angle, 1.0 = 0x7fff.
s16 __fastcall sndSin(u16 angle)
{
    u32 a = angle & 0xfff;
    if (a < 0x400) return g_sndSinTab[a];
    if (a < 0x800) return g_sndSinTab[0x3ff - (a & 0x3ff)];
    if (a < 0xc00) return (s16)-g_sndSinTab[a & 0x3ff];
    return (s16)-g_sndSinTab[0x3ff - (a & 0x3ff)];
}
RE_HOOK(0x004FF2A0, sndSin);

// Milliseconds to voice time (1/256 ms) and back.
void __fastcall sndMsToTime(u32* t)
{
    *t <<= 8;
}
RE_HOOK(0x004FF390, sndMsToTime);

void __fastcall sndTicksToTime(u32* t, SYNTH_VOICE* sv)
{
    u32 q = (*t << 16) / synthGetTicksPerSecond(sv);
    *t = q * 1000 >> 5;
}
RE_HOOK(0x004FF3A0, sndTicksToTime);

u32 __fastcall sndTimeToMs(u32 t)
{
    return t >> 8;
}
RE_HOOK(0x004FF3D0, sndTimeToMs);

// Volume 0..0x7f0000 (16.16) to gain.
double __fastcall sndVolumeCurve(u32 vol)
{
    if (vol > 0x7f0000) vol = 0x7f0000;
    u32 i = vol >> 16;
    double frac = (double)(vol & 0xffff) * (double)1.52587890625e-05f;
    return (1.0 - frac) * g_sndVolCurve[i] + frac * g_sndVolCurve[i + 1];
}
RE_HOOK(0x004FF3E0, sndVolumeCurve);

static inline double PanCurve(u32 pos)
{
    u32 i = pos >> 22;
    double frac = (double)(pos & 0x3fffff) * (double)2.384185791015625e-07f;
    return (1.0 - frac) * g_sndPanCurve[i] + frac * g_sndPanCurve[i + 1];
}

static inline u32 PanMirror(u32 pos)
{
    u32 m = 0x800000 - pos;
    return m >= 0x800000 ? 0x7f0000 : m;
}

// Speaker gains (1.0 = 32767) from volume, pan, surround pan and reverb send; pan 0x800000 = Dolby surround.
// Not called: the software mixer uses salCalcVolume.
void __fastcall sndCalcGains(s16* left, s16* right, u32 vol, u32 pan, u32 span, s16* surround, u32 auxVol,
                             s16* aux)
{
    double g = sndVolumeCurve(vol);
    *surround = (s16)(s32)(PanCurve(span) * g * (double)0.7079f * (double)32767.0f);
    double x = PanCurve(PanMirror(span)) * g;
    if (pan == 0x800000) {
        double c = (double)0.7079f * x;
        *left = (s16)(s32)(c * (double)32767.0f);
        *right = (s16)(s32)((double)-0.7079f * x * (double)32767.0f);
    } else {
        *left = (s16)(s32)(PanCurve(pan) * x * (double)32767.0f);
        *right = (s16)(s32)(PanCurve(PanMirror(pan)) * x * (double)32767.0f);
    }
    *aux = (s16)(s32)((double)sndVolumeCurve(auxVol) * (double)0.7079f * (double)32767.0f);
}
RE_HOOK(0x004FF430, sndCalcGains);

// A pitch or frequency value raised by one semitone.
u32 __fastcall sndSemitoneUp(u16 v)
{
    return (u32)(s32)((double)(s32)v * (double)1.0594631f);
}
RE_HOOK(0x004FF5F0, sndSemitoneUp);

// Mixer pitch (4.12) of a key for a sample; -1 = a default sample description.
u32 __fastcall sndKeyToPitch(u8 key, u32 sampleInfo)
{
    if (sampleInfo == 0xffffffff) sampleInfo = 0x40005622;
    u8 base = (u8)(sampleInfo >> 24);
    u32 freq = sampleInfo & 0xffffff;
    double f;
    if (base == key)
        f = (double)freq;
    else if (base < key)
        f = (double)g_sndRatioUp[key - base] * (s32)freq;
    else
        f = (double)g_sndRatioDown[base - key] * (s32)freq;
    return (u32)(s64)(f * (double)4096.0f / (s32)g_synthOutputRate);    // __ftol: large values wrap
}
RE_HOOK(0x004FF610, sndKeyToPitch);

double __stdcall sndTruncate(double v)
{
    return (double)(u32)(s64)v;
}
RE_HOOK(0x004FF6B0, sndTruncate);
