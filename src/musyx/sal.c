// MusyX's software mixer: voice control, envelopes and the per-tick mix driver (0x004FF6D0-0x00500BF0). The mix
// kernels, the bus helpers and the delay effect are in sal_mix.c.
//
// Each of up to 64 voices reads PCM16 at a 16.16 pitch step, runs a linear ADSR envelope and adds into four buses
// (left, right, surround, aux). The surround bus of the last tick is folded back with opposite signs. The "declick"
// term (what a voice was putting out when it was stopped) is added to the buses and decays by 3% per tick.
#include "re/hook.h"
#include "musyx/lib.h"

#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>
#endif
#include <math.h>
#include <string.h>

#define g_salRate           RE_GLOBAL(0x0061EE20, u32)
#define g_salNumVoices      RE_GLOBAL(0x0061EE24, u32)
#define g_salChunk          RE_GLOBAL(0x0061EE28, u32)
RE_VAR(0x0061EE2C, u8*, g_salBusLeft);
RE_VAR(0x0061EE30, u8*, g_salBusRight);
RE_VAR(0x0061EE34, u8* [2], g_salBusSurround);     // [2], double buffered
RE_VAR_DEF(0x0061EE34, 0x8, u8* [2], g_salBusSurround);
RE_VAR(0x0061EE3C, u8* [512], g_salBusAux);     // [512] ring
RE_VAR_DEF(0x0061EE3C, 0x800, u8* [512], g_salBusAux);
RE_VAR(0x0061F63C, u8*, g_salBusMem);
RE_VAR_DEF(0x0061F63C, 4, u8*, g_salBusMem);
RE_VAR(0x0061F640, u8*, g_salReverbMem);
RE_VAR_DEF(0x0061F640, 4, u8*, g_salReverbMem);
#define g_salReverbHistory  RE_GLOBAL(0x0061F644, u64)
RE_VAR(0x0061F64C, const SAL_REVERB*, g_salReverb);
RE_VAR_DEF(0x0061F64C, 4, const SAL_REVERB*, g_salReverb);
#define g_salSurroundToggle RE_GLOBAL(0x0061F650, u8)
#define g_salAuxIdx         RE_GLOBAL(0x0061F652, u16)
#define g_salAuxCount       RE_GLOBAL(0x0061F654, u16)
#define g_salReverbLength   RE_GLOBAL(0x0061F658, u32)    // samples of the delay line
#define g_salUseFloat       RE_GLOBAL(0x0061F65C, u8)     // 0 = MMX path
#define g_salQuality        RE_GLOBAL(0x0061F65D, u8)
#define g_salEnvStep        RE_GLOBAL(0x0061F660, u32)    // ms per tick, 16.16
#define g_salDeclick        RE_ARRAY(0x0061F670, f32)     // [4]; s32 in MMX mode
#define g_salRate2          RE_GLOBAL(0x0061F680, u32)
#define g_salInterpTabF     RE_ARRAY(0x0061BEA0, f32) 
#define g_salInterpTabQ15   RE_ARRAY(0x00534678, s16)
#define g_salQualityMap     RE_ARRAY(0x00534A78, u8)
#define g_salDeclickDecayF  RE_GLOBAL(0x00534A80, f32)    // 0.97
#define g_salChunkInit      RE_GLOBAL(0x00621744, u32)
#define g_salReverbCopy     RE_GLOBAL(0x0057A66C, SAL_REVERB)

RE_VAR_DEF(0x0061C860, 0x1E00, SAL_VOICE [64], g_salVoices);

typedef s32 __attribute__((may_alias)) AliasS32;

// ---------------------------------------------------------------- CPU

// Toggles EFLAGS.ID. A CPU without cpuid has no MMX either.
u8 __cdecl salCpuHasCpuid(void)
{
#ifndef __i386__
    return 1;
#else
    u32 a, b;
    __asm__ volatile("pushfl\n\t"
                     "pushfl\n\t"
                     "popl %0\n\t"
                     "movl %0, %1\n\t"
                     "xorl $0x200000, %0\n\t"
                     "pushl %0\n\t"
                     "popfl\n\t"
                     "pushfl\n\t"
                     "popl %0\n\t"
                     "popfl"
                     : "=&r"(a), "=&r"(b) : : "cc");
    return a != b;
#endif
}
RE_HOOK(0x005017A0, salCpuHasCpuid);

u8 __cdecl salCpuHasMMX(void)
{
    if (!(salCpuHasCpuid() & 1))
        return 0;
#if defined(__i386__) || defined(__x86_64__)
    unsigned a, b, c, d;
    __cpuid(1, a, b, c, d);
    return (d & 0x800000) != 0;
#else
    return 1;       // the MMX path is plain C here
#endif
}
RE_HOOK(0x005017B5, salCpuHasMMX);

void __fastcall salMemSet(void* dst, u8 value, u32 n)
{
    memset(dst, value, n);
}
RE_HOOK(0x004FF6D0, salMemSet);

// ---------------------------------------------------------------- init / exit

// Picks the numeric path and allocates the buses. auxEnable gives 512 aux ring slots, otherwise 1; quality & 3
// indexes {0,1,2,3}; quality 0 on a CPU with MMX is the integer path, everything else is float.
// Returns 0, or 3 when out of memory.
u8 __fastcall salInit(u32 numVoices, u32 rate, u32 auxEnable, u32 quality)
{
    u32 chunk = g_salChunkInit;
    g_salAuxCount = auxEnable ? 0x200 : 1;
    g_salRate = rate;
    g_salChunk = chunk;
    g_salQuality = g_salQualityMap[quality & 3];
    g_salUseFloat = g_salQuality ? 1 : !salCpuHasMMX();
    u32 width = g_salUseFloat ? 4 : 2;     // bytes per bus sample
    u32 busBytes = width * chunk;

    g_salBusMem = crt_malloc((g_salAuxCount + 4) * width * chunk);
    if (g_salBusMem == NULL)
        return 3;
    g_salRate2 = rate;
    g_salBusRight = g_salBusMem + busBytes;
    g_salBusSurround[0] = g_salBusMem + busBytes * 2;
    g_salBusLeft = g_salBusMem;
    g_salBusSurround[1] = g_salBusMem + busBytes * 3;
    for (u32 i = 0; i < g_salAuxCount; i++) {
        g_salBusAux[i] = g_salBusMem + (i + 4) * busBytes;
        salMemSet(g_salBusAux[i], 0, busBytes);
    }

    g_salReverbMem = crt_malloc((chunk + 4) * width);
    // Quirk: if this allocation fails the function reports success.
    if (g_salReverbMem == NULL)
        return 0;
    g_salNumVoices = numVoices;
    g_salReverbHistory = 0;
    g_salReverb = NULL;
    g_salAuxIdx = 0;
    g_salSurroundToggle = 0;
    salMemSet(g_salBusSurround[0], 0, busBytes);
    salMemSet(g_salBusSurround[1], 0, busBytes);
    for (u32 i = 0; i < numVoices; i++)
        g_salVoices[i].active = 0;
    for (s32 i = 0; i < 4; i++)
        ((AliasS32*)g_salDeclick)[i] = 0;
    if (g_salUseFloat)
        for (u32 i = 0; i < 0x200; i++)
            g_salInterpTabF[i] = (f32)((s32)g_salInterpTabQ15[i] * (double)(1.0f / 32768.0f));
    return 0;
}
RE_HOOK(0x004FF700, salInit);

void __cdecl salExit(void)
{
    crt_free(g_salReverbMem);
    crt_free(g_salBusMem);
}
RE_HOOK(0x004FF930, salExit);

// ---------------------------------------------------------------- reverb

// Takes a copy of the settings and clears the delay line, rounded up to whole chunks (at 44100 Hz).
void __fastcall salSetReverb(const SAL_REVERB* reverb)
{
    hwDisableIrq();
    g_salReverbCopy = *reverb;
    u32 samples = (u32)g_salReverbCopy.delayMs * 44100u / 1000u;
    u32 length = (samples + g_salChunk - 1) / g_salChunk * g_salChunk;
#ifdef RE_FIXES
    salMemSet(g_salBusAux[0], 0, (length < g_salAuxCount * g_salChunk ? length : g_salAuxCount * g_salChunk) * 2);
#else
    // Quirk: the value and the length of this call are swapped: nothing is cleared.
    salMemSet(g_salBusAux[0], (u8)(length * 2), 0);
#endif
    g_salReverbLength = length;
    g_salAuxIdx = 0;
    g_salReverb = &g_salReverbCopy;
    hwEnableIrq();
}
RE_HOOK(0x004FFC70, salSetReverb);

void __cdecl salDisableReverb(void)
{
    hwDisableIrq();
    g_salReverb = NULL;
    hwEnableIrq();
}
RE_HOOK(0x004FFD00, salDisableReverb);

// ---------------------------------------------------------------- envelope

static void EnvReset(SAL_VOICE* v)
{
    v->envState = SAL_ENV_ATTACK;
    v->envTime = 0;
    v->phaseMs = v->attackMs;
    v->levelFrom = 0.0f;
    v->level = 0.0f;
    v->levelTo = 1.0f;
}

void __fastcall salEnvReset(SAL_VOICE* v)
{
    EnvReset(v);
}
RE_HOOK(0x004FFD20, salEnvReset);

static void EnvRelease(SAL_VOICE* v)
{
    v->levelFrom = v->level;
    v->envState = SAL_ENV_RELEASE;
    v->levelTo = 0.0f;
    v->envTime = 0;
    v->phaseMs = v->releaseMs;
}

// Advances one voice's envelope by one tick. Returns 0 once the release has finished (the voice can be freed).
u8 __fastcall salEnvUpdate(u8 voice)
{
    SAL_VOICE* v = &g_salVoices[voice];

    if (!v->keyOn && v->envState != SAL_ENV_RELEASE) {
        EnvRelease(v);
    } else {
        if (v->envState == SAL_ENV_SUSTAIN)
            return 1;
        if ((u16)(v->envTime >> 16) >= v->phaseMs) {
            switch (v->envState) {
            case SAL_ENV_ATTACK:
                v->levelTo = v->sustain;
                v->envState = SAL_ENV_DECAY;
                v->levelFrom = 1.0f;
                v->envTime = 0;
                v->phaseMs = v->decayMs;
                break;
            case SAL_ENV_DECAY:
                v->envState = SAL_ENV_SUSTAIN;
                v->levelFrom = v->sustain;
                v->levelTo = v->sustain;
                v->level = v->sustain;
                return 1;
            case SAL_ENV_RELEASE:
                v->level = 0.0f;
                return 0;
            }
        }
    }

    double t = v->phaseMs != 0 ? (double)v->envTime / ((double)(s32)v->phaseMs * 65536.0f) : 1.0;
    double level = ((double)v->levelTo - v->levelFrom) * t;
    v->envTime += g_salEnvStep;
    v->level = (f32)(level + v->levelFrom);
    return 1;
}
RE_HOOK(0x004FFD80, salEnvUpdate);

// Releases from the current level.
void __fastcall salVoiceBreak(u8 voice)
{
    EnvRelease(&g_salVoices[voice]);
}
RE_HOOK(0x004FFD40, salVoiceBreak);

// ---------------------------------------------------------------- voice control

u8 __fastcall salIsActive(u8 voice)
{
    return g_salVoices[voice].active;
}
RE_HOOK(0x005008D0, salIsActive);

// resetADSR gives the default envelope: instant attack and decay, full sustain, 40 ms release.
void __fastcall salSetupSample(u8 voice, const SND_SAMPLE_INFO* info, u8 resetADSR)
{
    SAL_VOICE* v = &g_salVoices[voice];
    if (resetADSR) {
        v->attackMs = 0;
        v->decayMs = 0;
        v->sustain = 1.0f;
        v->releaseMs = 0x28;
    }
    v->base = info->addr;
    v->posInt = info->extraData;
    v->posFrac = 0;
    v->loopStart = info->loop;
    v->end = info->length;
    v->loopLength = info->loopLength;
}
RE_HOOK(0x005008F0, salSetupSample);

// pitch in 4.12 fixed point (4096 = original rate); stored 16.16, at most 4x.
void __fastcall salSetPitch(u8 voice, u16 pitch)
{
    g_salVoices[voice].pitch = pitch <= 0x4000 ? (u32)pitch << 4 : 0x40000;
}
RE_HOOK(0x00500980, salSetPitch);

void __fastcall salStart(u8 voice)
{
    SAL_VOICE* v = &g_salVoices[voice];
    v->keyOn = 1;
    EnvReset(v);
    v->active = 1;
    v->snapGains = 1;
    salMemSet(v->lastOut, 0, sizeof v->lastOut);
}
RE_HOOK(0x005009C0, salStart);

// Saturating add to an accumulator of the MMX declick.
void __fastcall salSatAdd32(AliasS32* acc, s16 value)
{
    s64 sum = (s64)*acc + value;
    *acc = sum > 0x7FFFFFFF ? 0x7FFFFFFF : sum < -0x7FFFFFFFLL - 1 ? (s32)0x80000000 : (s32)sum;
}
RE_HOOK(0x00500AC0, salSatAdd32);

// Stops a voice and keeps its last output as a decaying DC offset (anti-click).
// MMX: the last s16 of each bus (lastOut +6, +0xe, +0x16, +0x1e) into s32 accumulators; float: the f32 outputs.
void __fastcall salStop(u8 voice)
{
    SAL_VOICE* v = &g_salVoices[voice];
    if (!g_salUseFloat) {
        const u8* last = (const u8*)v->lastOut;
        for (s32 i = 0; i < 4; i++)
            salSatAdd32((AliasS32*)&g_salDeclick[i], *(const s16*)(last + 6 + 8 * i));
        v->active = 0;
    } else {
        const f32* last = (const f32*)v->lastOut;
        v->active = 0;
        for (s32 i = 0; i < 4; i++)
            g_salDeclick[i] += last[i];
    }
}
RE_HOOK(0x00500A00, salStop);

// Stops without declick.
void __fastcall salOff(u8 voice)
{
    g_salVoices[voice].active = 0;
}
RE_HOOK(0x00500B00, salOff);

void __fastcall salSetGains(u8 voice, s16 left, s16 right, s16 surround, s16 aux)
{
    SAL_VOICE* v = &g_salVoices[voice];
    v->gain[0] = left;
    v->gain[1] = right;
    v->gain[2] = surround;
    v->gain[3] = aux;
}
RE_HOOK(0x00500B20, salSetGains);

// adsr = {attack ms, decay ms, sustain (12 bit), release ms}.
void __fastcall salSetADSR(u8 voice, const u16* adsr)
{
    SAL_VOICE* v = &g_salVoices[voice];
    v->attackMs = adsr[0];
    v->decayMs = adsr[1];
    v->sustain = (f32)((s32)adsr[2] * (double)(1.0f / 4096.0f));
    v->releaseMs = adsr[3];
}
RE_HOOK(0x00500B60, salSetADSR);

void __fastcall salSetRelease(u8 voice, u16 releaseMs)
{
    g_salVoices[voice].releaseMs = releaseMs;
}
RE_HOOK(0x00500BB0, salSetRelease);

void __fastcall salKeyOff(u8 voice)
{
    g_salVoices[voice].keyOn = 0;
}
RE_HOOK(0x00500BD0, salKeyOff);

// Playback position in samples.
u32 __fastcall salGetPos(u8 voice)
{
    return g_salVoices[voice].posInt;
}
RE_HOOK(0x00500BF0, salGetPos);

// ---------------------------------------------------------------- declick

// dc = rint(dc * 0.97), kept as a float.
void __cdecl salDeclickDecayFloat(void)
{
    for (s32 i = 3; i >= 0; i--)
        g_salDeclick[i] = (f32)rint((double)g_salDeclick[i] * g_salDeclickDecayF);
}
RE_HOOK(0x00500880, salDeclickDecayFloat);

// The accumulators are s32: dc = (dc * 0xF850) >> 16.
void __cdecl salDeclickDecayMMX(void)
{
    AliasS32* dc = (AliasS32*)g_salDeclick;
    for (s32 i = 0; i < 4; i++)
        dc[i] = (s32)(((s64)dc[i] * 0xF850) >> 16);
}
RE_HOOK(0x00500830, salDeclickDecayMMX);

// ---------------------------------------------------------------- per-tick driver

// Renders numSamples (a multiple of 4) stereo frames into out.
void __fastcall salMix(u32 numSamples, s16* out)
{
    g_salEnvStep = ((numSamples << 16) / g_salRate2) * 1000;
    if (!g_salUseFloat)
        salBusInitMMX(numSamples);
    else
        salBusInitFloat(numSamples);

    for (u32 vi = 0; vi < g_salNumVoices; vi++) {
        SAL_VOICE* v = &g_salVoices[vi];
        if (!v->active)
            continue;

        SalMixParams p;
        p.busLeft = g_salBusLeft;
        p.busRight = g_salBusRight;
        p.numSamples = numSamples;
        p.busSurround = g_salBusSurround[g_salSurroundToggle];
        p.busAux = g_salBusAux[g_salAuxIdx];

        u8 alive = salEnvUpdate((u8)vi);

        // Gains for the end of this tick: Q15 gain * 16.16 envelope level (unity = 2^31).
        s32 level = (s32)(v->level * 65536.0f);
        s32 target[4];
        for (s32 b = 0; b < 4; b++)
            target[b] = (s32)((u32)(s32)v->gain[b] * (u32)level);
        if (v->snapGains)
            for (s32 b = 0; b < 4; b++)
                v->curGain[b] = target[b];

        if (!g_salUseFloat) {
            // Integer ramp: a step per sample, staggered over lanes 0..3 so that the kernel can do 4 at a time.
            for (s32 b = 0; b < 4; b++) {
                s32 cur = v->curGain[b];
                s32 step = (s32)((u32)target[b] - (u32)cur) / (s32)numSamples;
                for (s32 k = 0; k < 4; k++) {
                    p.i.gain[b][k] = cur;
                    p.i.step[b][k] = step << 2;
                    cur = (s32)((u32)cur + (u32)step);
                }
            }
        } else {
            double scale = 4.0f / ((double)numSamples * 2147483648.0f);   // step per 4 samples / 2^31
            for (s32 b = 0; b < 4; b++) {
                p.f.step[b] = (f32)((double)(s32)((u32)target[b] - (u32)v->curGain[b]) * scale);
                p.f.gain[b] = (f32)((double)v->curGain[b] * 4.656612873077393e-10f);   // 2^-31
            }
        }
        for (s32 b = 0; b < 4; b++)
            v->curGain[b] = target[b];

        // Wrap at the loop end while the key is held (or the loop lies inside the sample).
        if (v->loopLength != 0 && (v->keyOn || v->end <= v->loopStart + v->loopLength)) {
            p.wrapTo = v->loopStart;
            p.wrapAt = v->loopStart + v->loopLength;
        } else {
            p.wrapTo = v->end;
            p.wrapAt = v->end + 8;
            if (v->end <= v->posInt + numSamples)
                alive = 0;                          // runs off the end this tick
        }
        p.sample = v->base;
        p.posInt = v->posInt;
        p.stepInt = v->pitch >> 16;
        p.stepFrac = v->pitch << 16;
        p.posFrac = v->posFrac;

        if (!g_salUseFloat) {
            salMixVoiceMMX(&p);
            memcpy(v->lastOut, p.lastOut, sizeof v->lastOut);
        } else {
            switch (g_salQuality) {
            case 0: salMixVoiceQ0(&p); break;
            case 1: salMixVoiceQ1(&p); p.lastOut[3] = 0; p.lastOut[2] = 0; break;
            case 2: salMixVoiceQ2(&p); break;
            case 3: salMixVoiceQ3(&p); p.lastOut[3] = 0; p.lastOut[2] = 0; break;
            }
            for (s32 b = 0; b < 4; b++)
                v->lastOut[b] = p.lastOut[b];
        }
        v->posInt = p.posInt;
        v->posFrac = p.posFrac;
        v->snapGains = 0;
        v->active = alive;
    }

    if (!g_salUseFloat) {
        salDeclickDecayMMX();
        salReverbMMX(numSamples);
        salOutMMX(out, numSamples);
    } else {
        salDeclickDecayFloat();
        salOutFloat(out, numSamples);
    }
    g_salSurroundToggle ^= 1;
    if (g_salReverb != NULL)
        g_salAuxIdx = (u16)((g_salAuxIdx + 1u) % (g_salReverbLength / g_salChunk));
}
RE_HOOK(0x004FFE90, salMix);
