// MusyX's mix kernels (0x00500340-0x00501794), the bus set-up, the output conversion and the MMX delay effect.
//
// The original kernels are assembler: MMX instructions and hand-arranged x87 code (Q0..Q3), each unrolled to four
// output samples with the loop wrap out of line. This is the same arithmetic in C.
//
// What a kernel does (salMix builds the parameter block `p`):
//
//     for each group of 4 output samples (p->numSamples / 4 groups, numSamples is a multiple of 4):
//         for each of the 4 samples:
//             x = interpolate(p->sample, pos)          // 4-tap, 64 phases (MMX, Q0, Q1) or s[pos + 1] (Q2, Q3)
//             pos += step (16.16 in posInt:posFrac, step = stepInt:stepFrac)
//             if (pos >= p->wrapAt) pos -= p->wrapAt - p->wrapTo          // loop / end-of-sample fixup
//             bus_k[i] += x * gain_k                                      // k = L, R, surround, aux
//         gain_k += step_k                                                // ramp, once per group
//     p->posInt / p->posFrac = pos; p->lastOut = x * gain of the last sample, per bus
//
// Kernel   Interpolation   Buses                  Arithmetic
// MMX      4-tap, Q15      L, R, surround, aux    s16 buses, saturating
// Q0       4-tap float     L, R, surround, aux    f32 buses
// Q1       4-tap float     L, R                   f32 buses
// Q2       nearest         L, R, surround, aux    f32 buses
// Q3       nearest         L, R                   f32 buses
//
// Rounding: the x87 kernels keep the sample and the gains on the FPU stack for the whole call; only the buses and
// lastOut are f32. The locals are double for that reason (the game runs with 53 bit precision), and the order of the
// additions is the original's.
//
// Original quirks kept:
//  - The 4-tap kernels read s[pos .. pos + 3] without wrapping at wrapAt (streams carry 4 guard
//    samples), the nearest kernels read s[pos + 1].
//  - MMX kernel: the gain registers of a bus are the qwords at +0 and +4 of its 4 x s32 gain
//    group (the second one overlaps the first), so the four samples of a group use the gains
//    of lanes 0, 1, 1, 2 and lane 3 is never read; the step is added to the three loaded lanes.
//  - salOutFloat takes the sign of a saturated RIGHT sample from the LEFT bus.
//  - Q1 and Q3 do not write lastOut[2], lastOut[3] (salMix zeroes them).
//  - The loops test at the end: fewer than 4 samples run 2^32 groups (no caller does that).
#include "re/hook.h"
#include "musyx/lib.h"

#include <stdint.h>
#include <string.h>

#include <math.h>

RE_VAR(0x0061EE2C, void* P32, g_salBusLeft);
RE_VAR_DEF(0x0061EE2C, 4, void* P32, g_salBusLeft);
RE_VAR(0x0061EE30, void* P32, g_salBusRight);
RE_VAR_DEF(0x0061EE30, 4, void* P32, g_salBusRight);
RE_VAR(0x0061EE34, void* P32[2], g_salBusSurround);      // [2], double buffered
RE_VAR(0x0061EE3C, void* P32[512], g_salBusAux);      // [512] ring
#define g_salRate         RE_GLOBAL(0x0061EE20, u32)
#define g_salChunk        RE_GLOBAL(0x0061EE28, u32)
RE_VAR(0x0061F640, u8* P32, g_salReverbMem);
#define g_salReverbHistory RE_ARRAY(0x0061F644, s16)       // [4]
RE_VAR(0x0061F64C, const SAL_REVERB* P32, g_salReverb);
#define g_salSurroundToggle RE_GLOBAL(0x0061F650, u8)
#define g_salAuxIdx       RE_GLOBAL(0x0061F652, u16)
#define g_salReverbLength RE_GLOBAL(0x0061F658, u32)
#define g_salDeclick      RE_ARRAY(0x0061F670, s32)        // [4]; s32 in MMX mode
#define g_salClipBits     RE_GLOBAL(0x00534A7C, s32)       // 32767.0f, compared as an integer bit pattern
#define g_salInterpTabQ15 RE_ARRAY(0x00534678, s16)        // the 4 taps of each phase, Q15
#define g_salInterpTabF   RE_ARRAY(0x0061BEA0, f32)        // the same * 2^-15

enum { BUS_L_, BUS_R_, BUS_S, BUS_A };

static inline int16_t Sat16(int32_t v) { return v > 0x7fff ? 0x7fff : v < -0x8000 ? -0x8000 : (int16_t)v; }

typedef struct SamplePos SamplePos;
struct SamplePos { uint32_t i, frac; };     // sample index, 32-bit fraction

// Advances the position by one output sample; past wrapAt it goes on at wrapTo.
static inline void StepPos(SamplePos* pos, const SalMixParams* p)
{
    uint32_t frac = pos->frac + p->stepFrac;
    uint32_t carry = frac < pos->frac;
    uint32_t i = pos->i + p->stepInt + carry;
    uint32_t past = i - p->wrapAt;
    pos->i = (int32_t)past >= 0 ? past + p->wrapTo : i;
    pos->frac = frac;
}

// ---------------------------------------------------------------- MMX kernel

// One 4-tap sample. The two pairs of taps are scaled and saturated apart, then added.
static inline int32_t Tap4Q15(SamplePos* pos, const SalMixParams* p)
{
    const int16_t* s = p->sample + pos->i;
    const int16_t* t = g_salInterpTabQ15 + (pos->frac >> 26) * 4;
    int32_t a = (int32_t)((uint32_t)(s[0] * t[0]) + (uint32_t)(s[1] * t[1]));
    int32_t b = (int32_t)((uint32_t)(s[2] * t[2]) + (uint32_t)(s[3] * t[3]));
    StepPos(pos, p);
    return Sat16(a >> 15) + Sat16(b >> 15);
}

// Scales 4 samples by the gains of one bus, ramps the gains, keeps the result in lastOut and adds it to the bus.
static inline void MixBusQ15(SalMixParams* p, int bus, void* P32* busPtr, const int16_t x[4])
{
    int32_t* gain = p->i.gain[bus];
    const int32_t* step = p->i.step[bus];
    int32_t g[4] = {gain[0] >> 16, gain[1] >> 16, gain[1] >> 16, gain[2] >> 16};
    for (int k = 0; k < 3; ++k) gain[k] = (int32_t)((uint32_t)gain[k] + (uint32_t)step[k]);

    int16_t* out = (int16_t*)*busPtr;
    for (int k = 0; k < 4; ++k) {
        int16_t v = Sat16((x[k] * g[k]) >> 15);
        p->lastOutI[bus][k] = v;
        out[k] = Sat16(out[k] + v);
    }
    *busPtr = out + 4;
}

// The quality-0 kernel on a CPU with MMX. Four s16 buses.
void __cdecl salMixVoiceMMX(SalMixParams* p)
{
    SamplePos pos = {p->posInt, p->posFrac};
    uint32_t groups = p->numSamples >> 2;
    do {
        int16_t x[4];
        for (int k = 0; k < 4; ++k) x[k] = Sat16(Tap4Q15(&pos, p));
        MixBusQ15(p, BUS_L_, &p->busLeft, x);
        MixBusQ15(p, BUS_R_, &p->busRight, x);
        MixBusQ15(p, BUS_S, &p->busSurround, x);
        MixBusQ15(p, BUS_A, &p->busAux, x);
    } while (--groups);
    p->posFrac = pos.frac;
    p->posInt = pos.i;
}
RE_HOOK(0x00500340, salMixVoiceMMX);

// ---------------------------------------------------------------- float kernels

static inline double Tap4F(SamplePos* pos, const SalMixParams* p)
{
    const int16_t* s = p->sample + pos->i;
    const float* t = g_salInterpTabF + (pos->frac >> 26) * 4;
    double x = ((double)s[3] * t[3] + (double)s[2] * t[2] + (double)s[0] * t[0]) + (double)s[1] * t[1];
    StepPos(pos, p);
    return x;
}

static inline double NearestF(SamplePos* pos, const SalMixParams* p)
{
    double x = p->sample[pos->i + 1];
    StepPos(pos, p);
    return x;
}

static inline void MixBusF(void* P32* busPtr, double out)
{
    float* bus = (float*)*busPtr;
    *bus = (float)(out + *bus);
    *busPtr = bus + 1;
}

// The common body of Q0..Q3 (four separate, unrolled functions in the original).
static inline __attribute__((always_inline)) void MixVoiceF(SalMixParams* p, int tap4, int numBuses)
{
    double gain[4] = {0};
    for (int b = 0; b < numBuses; ++b) gain[b] = p->f.gain[b];

    SamplePos pos = {p->posInt, p->posFrac};
    uint32_t groups = p->numSamples >> 2;
    do {
        for (int k = 0; k < 4; ++k) {
            double x = tap4 ? Tap4F(&pos, p) : NearestF(&pos, p);
            for (int b = 0; b < numBuses; ++b) {
                double out = x * gain[b];
                if (k == 3) p->lastOutF[b] = (float)out;
                MixBusF(b == BUS_L_ ? &p->busLeft : b == BUS_R_ ? &p->busRight : b == BUS_S ? &p->busSurround : &p->busAux, out);
            }
        }
        for (int b = 0; b < numBuses; ++b) gain[b] += p->f.step[b];
    } while (--groups);
    p->posFrac = pos.frac;
    p->posInt = pos.i;
}

// 4-tap interpolation, four buses.
void __cdecl salMixVoiceQ0(SalMixParams* p) { MixVoiceF(p, 1, 4); }
RE_HOOK(0x00500C10, salMixVoiceQ0);

// 4-tap interpolation, R and L only.
void __cdecl salMixVoiceQ1(SalMixParams* p) { MixVoiceF(p, 1, 2); }
RE_HOOK(0x005014C0, salMixVoiceQ1);

// No interpolation (s[pos + 1]), four buses.
void __cdecl salMixVoiceQ2(SalMixParams* p) { MixVoiceF(p, 0, 4); }
RE_HOOK(0x00500FE0, salMixVoiceQ2);

// No interpolation, R and L only.
void __cdecl salMixVoiceQ3(SalMixParams* p) { MixVoiceF(p, 0, 2); }
RE_HOOK(0x005012D0, salMixVoiceQ3);

// ---------------------------------------------------------------- buses

// Start of a tick in MMX mode. The four declick accumulators (s32) are clamped to s16 and start the buses; the
// surround bus of the previous tick is folded in, - on the left and + on the right.
void __cdecl salBusInitMMX(u32 n)
{
    s16* aux = (s16*)g_salBusAux[g_salAuxIdx];
    s16* surround = (s16*)g_salBusSurround[g_salSurroundToggle];
    const s16* surroundPrev = (const s16*)g_salBusSurround[g_salSurroundToggle ^ 1];
    s16* left = (s16*)g_salBusLeft;
    s16* right = (s16*)g_salBusRight;

    s16 dc[4];
    for (s32 b = 0; b < 4; b++)
        dc[b] = Sat16(g_salDeclick[b]);

    u32 groups = n >> 2;
    do {
        for (s32 k = 0; k < 4; k++) {
            s16 s = *surroundPrev++;
            *left++ = Sat16(dc[0] - s);
            *right++ = Sat16(dc[1] + s);
            *surround++ = dc[2];
            *aux++ = dc[3];
        }
    } while (--groups);
}
RE_HOOK(0x00500620, salBusInitMMX);

// The same for the float buses.
void __cdecl salBusInitFloat(u32 n)
{
    const f32* dc = (const f32*)g_salDeclick;
    f32 dc0 = dc[0], dc1 = dc[1], dc2 = dc[2], dc3 = dc[3];
    f32* left = (f32*)g_salBusLeft;
    f32* right = (f32*)g_salBusRight;
    f32* aux = (f32*)g_salBusAux[g_salAuxIdx];
    f32* surround = (f32*)g_salBusSurround[g_salSurroundToggle];
    const f32* surroundPrev = (const f32*)g_salBusSurround[g_salSurroundToggle ^ 1];
    for (u32 i = 0; i < n; i++) {
        f32 s = surroundPrev[i];
        left[i] = dc0 - s;
        right[i] = dc1 + s;
        surround[i] = dc2;
        aux[i] = dc3;
    }
}
RE_HOOK(0x00500780, salBusInitFloat);

// The MMX buses already hold s16 samples: interleave left and right.
void __fastcall salOutMMX(s16* out, u32 n)
{
    const s16* left = (const s16*)g_salBusLeft;
    const s16* right = (const s16*)g_salBusRight;
    for (; n != 0; n--) {
        *out++ = *left++;
        *out++ = *right++;
    }
}
RE_HOOK(0x004FF950, salOutMMX);

// Float buses to interleaved s16. A sample whose magnitude bits compare above 32767.0f as integers (also inf and
// NaN) is clamped to 32767 / -32768.
// Quirk: when the RIGHT sample is clamped, the sign is taken from the LEFT sample.
// n == 0 runs 2^32 frames (do-while).
void __cdecl salOutFloat(s16* out, u32 n)
{
    const f32* l = (const f32*)g_salBusLeft;
    const f32* r = (const f32*)g_salBusRight;
    do {
        s32 lbits = *(const s32*)l, rbits = *(const s32*)r;
        if ((lbits & 0x7fffffff) > g_salClipBits)
            *out++ = lbits < 0 ? (s16)0x8000 : (s16)0x7fff;
        else
            *out++ = (s16)lrintf(*l);
        if ((rbits & 0x7fffffff) > g_salClipBits)
#ifdef RE_FIXES
            *out++ = rbits < 0 ? (s16)0x8000 : (s16)0x7fff;
#else
            *out++ = lbits < 0 ? (s16)0x8000 : (s16)0x7fff;
#endif
        else
            *out++ = (s16)lrintf(*r);
        l++;
        r++;
    } while (--n);
}
RE_HOOK(0x004FF980, salOutFloat);

// ---------------------------------------------------------------- delay effect (MMX path only)

static inline s32 MulQ15Pair(s16 a0, s16 b0, s16 a1, s16 b1)   // pmaddwd, psrad 15
{
    return (s32)((u32)(a0 * b0) + (u32)(a1 * b1)) >> 15;
}

// The aux ring is the delay line, one chunk per tick. The taps are summed behind the four last samples of the
// previous tick; a 4-tap FIR of that sum feeds back into the current aux chunk, and the sum itself is added to
// left and right.
void __fastcall salReverbMMX(u32 n)
{
    const SAL_REVERB* rv = g_salReverb;
    if (rv == NULL)
        return;

    u32 quads = n >> 2;
    s16* lineStart = (s16*)g_salBusAux[0];
    s16* lineEnd = lineStart + g_salReverbLength;
    s16* sum = (s16*)g_salReverbMem;
    salMemSet(sum + 4, 0, n * 2);

    for (u8 t = 0; t < rv->numTaps; t++) {
        s32 delay = (s32)((u32)rv->tapMs[t] * g_salRate / 1000);
        s32 pos = (s32)(g_salAuxIdx * g_salChunk) - delay;
        if (pos < 0)
            pos += g_salReverbLength;
        const s16* src = lineStart + (pos & ~3);
        s16 gain = (s16)(rv->tapGain[t] << 8);

        memcpy(sum, g_salReverbHistory, 8);
        s16* dst = sum + 4;
        u32 left = quads;
        do {
            for (s32 k = 0; k < 4; k++)
                dst[k] = Sat16(dst[k] + Sat16((src[k] * gain) >> 15));
            src += 4;
            dst += 4;
            if (src >= lineEnd)
                src = lineStart;
        } while (--left);
    }

    s16 gain = (s16)(rv->feedback << 8);
    s16 taps[4] = {0, 0, 0x7fff, 0};
    if (rv->filterOn == 1)
        memcpy(taps, rv->filter, sizeof taps);

    s16* cur = (s16*)g_salBusAux[g_salAuxIdx];
    memcpy(g_salReverbHistory, sum + quads * 4, 8);
    const s16* in = sum + 1;
    u32 left = quads;
    do {
        for (s32 k = 0; k < 4; k++) {
            s16 a = Sat16(MulQ15Pair(in[k], taps[0], in[k + 1], taps[1]));
            s16 b = Sat16(MulQ15Pair(in[k + 2], taps[2], in[k + 3], taps[3]));
            cur[k] = Sat16(cur[k] + Sat16(MulQ15Pair(a, gain, b, gain)));
        }
        in += 4;
        cur += 4;
    } while (--left);

    s16* outL = (s16*)g_salBusLeft;
    s16* outR = (s16*)g_salBusRight;
    const s16* wet = sum + 4;
    for (u32 i = 0; i < quads * 4; i++) {
        outL[i] = Sat16(outL[i] + wet[i]);
        outR[i] = Sat16(outR[i] + wet[i]);
    }
}
RE_HOOK(0x004FFA20, salReverbMMX);
