// MusyX hwd layer (0x004FC2C0-0x004FC630): the driver interface between hw.c and the software mixer (sal.c), and
// the volume law. Most functions only pass on.
#include "re/hook.h"
#include "musyx/lib.h"

#define g_volTab     RE_ARRAY(0x00533628, f32)
#define g_panTab     RE_ARRAY(0x0053382C, f32)
#define g_gainScale  RE_GLOBAL(0x00533838, f32)     // 32767.0

void __fastcall hwdMix(u32 numSamples, s16* out)
{
    salMix(numSamples, out);
}
RE_HOOK(0x004FC2C0, hwdMix);

u8 __fastcall hwdIsActive(u8 v)
{
    return salIsActive(v);
}
RE_HOOK(0x004FC2D0, hwdIsActive);

void __fastcall hwdSetADSR(u8 v, const u16* adsr)
{
    salSetADSR(v, adsr);
}
RE_HOOK(0x004FC2E0, hwdSetADSR);

void __fastcall hwdSetRelease(u8 v, u16 releaseMs)
{
    salSetRelease(v, releaseMs);
}
RE_HOOK(0x004FC2F0, hwdSetRelease);

void __fastcall hwdSetupSample(u8 v, const SND_SAMPLE_INFO* info, u8 resetADSR)
{
    salSetupSample(v, info, resetADSR);
}
RE_HOOK(0x004FC300, hwdSetupSample);

void __fastcall hwdSetPitch(u8 v, u16 pitch)
{
    salSetPitch(v, pitch);
}
RE_HOOK(0x004FC310, hwdSetPitch);

void __fastcall hwdStart(u8 v)
{
    salStart(v);
}
RE_HOOK(0x004FC320, hwdStart);

void __fastcall hwdStop(u8 v)
{
    salStop(v);
}
RE_HOOK(0x004FC330, hwdStop);

void __fastcall hwdKeyOff(u8 v)
{
    salKeyOff(v);
}
RE_HOOK(0x004FC340, hwdKeyOff);

void __fastcall hwdBreak(u8 v)
{
    salVoiceBreak(v);
}
RE_HOOK(0x004FC350, hwdBreak);

// ---------------------------------------------------------------- volume

void __fastcall hwdSetVolume(u8 v, u32 vol, u32 pan, u32 span, u32 auxVol)
{
    f32 left, right, surround, aux;
    salCalcVolume(&left, &right, &surround, &aux, vol, pan, span, auxVol);
    salSetGains(v, (s16)__builtin_lrintf(left * g_gainScale), (s16)__builtin_lrintf(right * g_gainScale),
                (s16)__builtin_lrintf(surround * g_gainScale), (s16)__builtin_lrintf(aux * g_gainScale));
}
RE_HOOK(0x004FC360, hwdSetVolume);

// vol: 16.16, table index in the high word.
static double VolLaw(s32 vol)
{
    s32 i = vol >> 16;
    double f = (double)(vol & 0xffff) * 1.52587890625e-05f;
    return (1.0f - f) * g_volTab[i] + f * g_volTab[i + 1];
}

// x: 0..0x7f0000, table index in the bits above 22.
static double PanLaw(s32 x)
{
    s32 i = x >> 22;
    double f = (double)(x & 0x3fffff) * 2.384185791015625e-07f;
    return (1.0f - f) * g_panTab[i] + f * g_panTab[i + 1];
}

static s32 Mirror(s32 x)
{
    s32 m = (s32)(0x800000u - (u32)x);
    return m >= 0x800000 ? 0x7f0000 : m;
}

// The four output gains (0..1) from volume, pan, surround pan and aux volume, all 0..0x7f0000.
// pan 0x800000 (one past the range) is "surround": left and right in opposite phase.
void __fastcall salCalcVolume(f32* left, f32* right, f32* surround, f32* aux, u32 vol, u32 pan, u32 span, u32 auxVol)
{
    s32 vl = (s32)vol > 0x7f0000 ? 0x7f0000 : (s32)vol;
    double v = VolLaw(vl);
    *surround = (f32)(PanLaw((s32)span) * v * 0.7079f);
    double front = PanLaw(Mirror((s32)span)) * v;
    if (pan == 0x800000) {
        *right = (f32)(front * 0.7079f);
        *left = (f32)(front * -0.7079f);
    } else {
        *right = (f32)(PanLaw((s32)pan) * front);
        *left = (f32)(PanLaw(Mirror((s32)pan)) * front);
    }
    s32 av = (s32)auxVol > 0x7f0000 ? 0x7f0000 : (s32)auxVol;
    *aux = (f32)(VolLaw(av) * 0.7079f);
}
RE_HOOK(0x004FC3F0, salCalcVolume);

// ---------------------------------------------------------------- the rest of the pass-throughs

void __fastcall hwdOff(u8 v)
{
    salOff(v);
}
RE_HOOK(0x004FC5C0, hwdOff);

void __fastcall hwdSetReverb(const SAL_REVERB* reverb)
{
    salSetReverb(reverb);
}
RE_HOOK(0x004FC5D0, hwdSetReverb);

void __cdecl hwdDisableReverb(void)
{
    salDisableReverb();
}
RE_HOOK(0x004FC5E0, hwdDisableReverb);

u32 __fastcall hwdGetPos(u8 v)
{
    return salGetPos(v);
}
RE_HOOK(0x004FC5F0, hwdGetPos);

// Of the hw layer's settings the mixer only takes these four.
u8 __fastcall hwdInit(u32 voices, u32 rate, u32 format, u32 unused, u32 bufferFrames, u32 auxEnable, u32 flags)
{
    (void)format;
    (void)unused;
    (void)bufferFrames;
    return salInit(voices, rate, auxEnable, flags);
}
RE_HOOK(0x004FC600, hwdInit);

void __cdecl hwdExit(void)
{
    salExit();
}
RE_HOOK(0x004FC620, hwdExit);
