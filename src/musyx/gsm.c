// MusyX's GSM 06.10 speech decoder and its stream state (0x0050182D-0x00504339). The game's build differs from
// libgsm (no saturation in the lattice filter, de-emphasis kept in an int), so every shift and truncation is kept.
// The object is built without optimisation, unlike the rest of the library.
#include "re/hook.h"
#include "musyx/types.h"


#include <string.h>

void __fastcall Gsm_MemCpy(u8* dst, u8* src, u32 n)
{
    memcpy(dst, src, n);
}
RE_HOOK(0x005017E0, Gsm_MemCpy);

void __fastcall Gsm_MemSet(u8* dst, u8 val, u32 n)
{
    memset(dst, val, n);
}
RE_HOOK(0x0050182D, Gsm_MemSet);

// Clear the first 0x190 bytes (history and filter state), nrp = 40; state 1 (prefill) when a
// source stream is given
void __fastcall Gsm_Init(GSM_DEC* d, u8* src, s16* outRing, u32 outRingLen)
{
    Gsm_MemSet((u8*)d, 0, 0x190);
    d->nrp = 0x28;
    d->src = src;
    d->outRing = outRing;
    d->outRingLen = outRingLen;
    d->drainLeft = 0;
    d->state = src ? GSM_PREFILL : GSM_IDLE;
    d->unk_41bc = 0;
    d->headerRate = 0;
    d->srcDwordsLeft = 0;
    d->framesLeft = 0;
    d->bitPos = 0;
    d->bytesLoaded = 0;
    d->bytesConsumed = 0;
    d->writePos = 0;
    d->readPos = 0;
    d->framesPerPump = 2;
    d->chunkLoaded = 0;
}
RE_HOOK(0x00501869, Gsm_Init);

// Big-endian u32 to host
u32 __fastcall Gsm_Swap32(u32 v)
{
    return v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24;
}
RE_HOOK(0x00501D63, Gsm_Swap32);

u32 __fastcall Gsm_Swap32b(u32 v)
{
    return v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24;
}
RE_HOOK(0x005042EB, Gsm_Swap32b);

// Playback consumed n samples; returns how many the decoder had ready. Counts the tail down to
// state 4 (finished).
u32 __fastcall Gsm_Consume(GSM_DEC* d, u32 n)
{
    if (d->state != GSM_PLAYING) return 0;
    if (d->drainLeft > 0) {
        d->drainLeft -= (s32)n;
        if (d->drainLeft <= 0) {
            d->state = GSM_FINISHED;
            d->drainLeft = 0;
        }
    }
    u32 avail = d->writePos - d->readPos;
    u32 used = avail > n ? n : avail;
    d->readPos += used;
    return used;
}
RE_HOOK(0x00501DB1, Gsm_Consume);

void __fastcall Gsm_StartPlayback(GSM_DEC* d)
{
    if (d->state == GSM_READY) d->state = GSM_PLAYING;
}
RE_HOOK(0x00501E68, Gsm_StartPlayback);

void __fastcall Gsm_Finish(GSM_DEC* d) { d->state = GSM_FINISHED; }
RE_HOOK(0x00501E8C, Gsm_Finish);

void __fastcall Gsm_MemZero(u8* dst, u32 n)
{
    memset(dst, 0, n);
}
RE_HOOK(0x005042B3, Gsm_MemZero);

#define g_gsmQLB RE_ARRAY(0x00534A84, s16)

s32 __fastcall Gsm_DecodeMortFrame(GSM_DEC* d, s16* out);

// One 10 ms tick of a speech slot. Pulls a 1 KB chunk of the MORT stream into the 4 KB ring, decodes up
// to framesPerPump frames into the output ring, pads silence after the last frame, flips prefill -> ready.
void __fastcall Gsm_Pump(GSM_DEC* d)
{
    s32 budget = d->framesPerPump;
    if (d->chunkLoaded) {
        d->chunkLoaded = 0;
        if (d->bytesLoaded == 0) {
            u32 w = Gsm_Swap32(d->inRing[1]);
            d->framesLeft = (u16)(w >> 16);
            w = Gsm_Swap32(d->inRing[1]);
            d->headerRate = (u16)w;
            d->srcDwordsLeft = Gsm_Swap32(d->inRing[2]) & 0xffffff;
            d->bitPos = 0x60;
        }
        d->bytesLoaded += 0x400;
        if (d->srcDwordsLeft < 0x101)
            d->srcDwordsLeft = 0;
        else
            d->srcDwordsLeft -= 0x100;
        d->unk_41bc = 0;
    }
    if ((d->state == GSM_PREFILL || d->state == GSM_READY || d->state == GSM_PLAYING) && d->bytesLoaded - d->bytesConsumed < 0xc01) {
        u32 n;
        if (d->bytesLoaded == 0)
            n = 0x400;
        else
            n = d->srcDwordsLeft < 0x101 ? d->srcDwordsLeft << 2 : 0x400;
        if ((s32)n > 0) {
            Gsm_MemCpy((u8*)d->inRing + (d->bytesLoaded % 0x1000 & 0xfffffffc), d->src + d->bytesLoaded, n);
            d->chunkLoaded = 1;
        }
    }
    for (; d->writePos - d->readPos < d->outRingLen - 0xa0 && (d->state == GSM_PREFILL || d->framesLeft != 0) &&
           ((d->bytesLoaded != 0 && d->srcDwordsLeft == 0) || 0x24 < d->bytesLoaded - d->bytesConsumed) && 0 < budget;
         budget--) {
        Gsm_DecodeMortFrame(d, d->outRing + (d->writePos % d->outRingLen & 0xfffffffe));
        d->bytesConsumed = (d->bitPos >> 3) & 0xfffffffc;
        d->writePos += 0xa0;
        d->framesLeft--;
        if (d->framesLeft == 0) d->drainLeft = (s32)d->outRingLen;
    }
    if ((d->state == GSM_PLAYING || d->state == GSM_FINISHED) && d->framesLeft == 0) {
        for (; d->writePos - d->readPos < d->outRingLen - 0xa0 && 0 < budget; budget--) {
            Gsm_MemSet((u8*)(d->outRing + (d->writePos % d->outRingLen & 0xfffffffe)), 0, 0x140);
            d->writePos += 0xa0;
        }
    }
    if (d->state == GSM_PREFILL && d->outRingLen - 0x140 <= d->writePos - d->readPos) d->state = GSM_READY;
}
RE_HOOK(0x00501967, Gsm_Pump);

// LARp (8 values, rewritten in place to reflection coefficients) and k samples through the 8-stage lattice
// synthesis filter. Plain int arithmetic: no saturation of the stage values (unlike libgsm).
void __fastcall Gsm_ShortTermFilter(GSM_DEC* d, s16* LARp, s32 k, s16* in, s16* out)
{
    s32* v = d->v;
    for (s32 i = 0; i < 8; i++) {
        s32 a = LARp[i] < 0 ? -(s32)LARp[i] : (s32)LARp[i];
        s32 t;
        if (a < 0x2b33)
            t = a << 1;
        else if (a < 0x4e66)
            t = a + 0x2b33;
        else
            t = (a >> 2) + 0x6600;
        s16 r = t < 0x8000 ? (s16)t : 0x7fff;
        LARp[i] = LARp[i] < 0 ? (s16)-r : r;
    }
    for (s32 n = 0; n < k; n++) {
        s32 sri = in[n];
        for (s32 i = 7; i >= 0; i--) {
            sri = (s32)((u32)sri - (u32)(((s32)((u32)LARp[i] * (u32)v[i] + 0x4000)) >> 15));
            d->v[i + 1] = (s32)((u32)v[i] + (u32)(((s32)((u32)LARp[i] * (u32)sri + 0x4000)) >> 15));
        }
        v[0] = sri;
        out[n] = (s16)sri;
    }
}
RE_HOOK(0x005021B3, Gsm_ShortTermFilter);

// Decode the 8 LARc into this frame's LARpp (toggling j), interpolate against the previous frame in four
// segments (13, 14, 13, 120 samples) and run the lattice filter.
void __fastcall Gsm_ShortTermSynthesis(GSM_DEC* d, s16* LARc, s16* erp, s16* out)
{
    s16* cur = d->LARpp[d->j];
    s16* prev = d->LARpp[d->j ^ 1];
    s16 t[8];
    cur[0] = (s16)(((((LARc[0] - 0x20) * 1024) * 0x3333 + 0x4000) >> 15) << 1);
    cur[1] = (s16)(((((LARc[1] - 0x20) * 1024) * 0x3333 + 0x4000) >> 15) << 1);
    cur[2] = (s16)(((((LARc[2] - 0x10) * 1024 - 0x1000) * 0x3333 + 0x4000) >> 15) << 1);
    cur[3] = (s16)(((((LARc[3] - 0x10) * 1024 + 0x1400) * 0x3333 + 0x4000) >> 15) << 1);
    cur[4] = (s16)(((((LARc[4] - 8) * 1024 - 0xbc) * 0x4b17 + 0x4000) >> 15) << 1);
    cur[5] = (s16)(((((LARc[5] - 8) * 1024 + 0xe00) * 0x4444 + 0x4000) >> 15) << 1);
    cur[6] = (s16)(((((LARc[6] - 4) * 1024 + 0x2aa) * 0x7ade + 0x4000) >> 15) << 1);
    cur[7] = (s16)(((((LARc[7] - 4) * 1024 + 0x8f0) * 0x740c + 0x4000) >> 15) << 1);
    for (s32 i = 0; i < 8; i++) t[i] = (s16)((prev[i] >> 2) + (cur[i] >> 2) + (prev[i] >> 1));
    Gsm_ShortTermFilter(d, t, 13, erp, out);
    for (s32 i = 0; i < 8; i++) t[i] = (s16)((prev[i] >> 1) + (cur[i] >> 1));
    Gsm_ShortTermFilter(d, t, 14, erp + 13, out + 13);
    for (s32 i = 0; i < 8; i++) t[i] = (s16)((prev[i] >> 2) + (cur[i] >> 2) + (cur[i] >> 1));
    Gsm_ShortTermFilter(d, t, 13, erp + 27, out + 27);
    for (s32 i = 0; i < 8; i++) t[i] = cur[i];
    Gsm_ShortTermFilter(d, t, 120, erp + 40, out + 40);
    d->j ^= 1;
}
RE_HOOK(0x00501EB0, Gsm_ShortTermSynthesis);

// APCM inverse quantisation of the 13 xMc (rewritten in place) and placement on the RPE grid Mc.
void __fastcall Gsm_RpeDecoding(s16 xmaxc, s16 Mc, s16* xMc, s16* erp)
{
    static const s8 expTab[8] = {-4, -3, -2, -2, -1, -1, -1, -1};
    static const u8 mantTab[8] = {7, 7, 3, 7, 1, 3, 5, 7};
    s8 exp;
    u16 mant;
    if (xmaxc >= 0 && xmaxc <= 7) {
        exp = expTab[xmaxc];
        mant = mantTab[xmaxc];
    } else {
        exp = (s8)((xmaxc - 8) >> 3);
        mant = (u16)(xmaxc & 7);
    }
    for (s32 i = 0; i < 13; i++) {
        s32 temp = (s32)((u32)(xMc[i] * 0x2000 - 0x7000) * (u32)((s16)mant * 0x800 + 0x47ff) + 0x4000) >> 15;
        s16 round = (s16)(1 << ((5U - exp) & 31));
        xMc[i] = (s16)((temp + round) >> ((6U - exp) & 31));
    }
    for (s32 i = 0; i < 40; i++) erp[i] = 0;
    for (s32 i = 0; i < 13; i++) erp[Mc + i * 3] = xMc[i];
}
RE_HOOK(0x00502595, Gsm_RpeDecoding);

// Long-term synthesis of one subframe: Nc outside 40..120 reuses the previous lag; the 120-sample
// history slides down by 40 and the new 40 samples are erp + gain * history[lag back].
void __fastcall Gsm_LongTermSynthesis(GSM_DEC* d, s16 Nc, s16 bc, s16* erp)
{
    if (Nc < 40 || Nc > 120) Nc = d->nrp;
    s32 lag = Nc;
    d->nrp = Nc;
    s16 gain = g_gsmQLB[bc];
    for (s32 i = 0; i < 120; i++) d->dp0[i] = d->dp0[i + 40];
    for (s32 i = 0; i < 40; i++)
        d->dp0[i + 120] = (s16)(erp[i] + (s16)(((s32)gain * d->dp0[120 - lag + i] + 0x4000) >> 15));
}
RE_HOOK(0x005024A8, Gsm_LongTermSynthesis);

// Decode a frame (4 subframes of RPE + LTP, then short-term synthesis), then de-emphasis
// (msr = s + 28180/32768 * msr, kept as int), upscale x2, saturate and clear the low 3 bits.
void __fastcall Gsm_DecodeFrame(GSM_DEC* d, s16* LARc, s16* Nc, s16* bc, s16* Mc, s16* xmaxc, s16* xMc, s16* out)
{
    s16 erp[40];
    for (s32 i = 0; i < 4; i++) {
        Gsm_RpeDecoding(*xmaxc, *Mc, xMc, erp);
        Gsm_LongTermSynthesis(d, *Nc, *bc, erp);
        xmaxc++;
        bc++;
        Nc++;
        Mc++;
        xMc += 13;
    }
    Gsm_ShortTermSynthesis(d, LARc, d->dp0, out);
    s32 msr = d->msr;
    for (s32 i = 0; i < 160; i++) {
        msr = (s32)((u32)out[i] + (u32)((s32)((u32)msr * 0x6e14 + 0x4000) >> 15));
        s32 x2 = (s32)((u32)msr * 2);
        u16 r;
        if (x2 < -0x8000)
            r = 0x8000;
        else if (x2 < 0x8000)
            r = (u16)x2 & 0xfff8;
        else
            r = 0x7fff;
        out[i] = (s16)r;
    }
    d->msr = (s16)msr;
}
RE_HOOK(0x00502362, Gsm_DecodeFrame);

// Standard libgsm 33-byte frame (0xD signature ignored). Dead code (no callers).
s32 __fastcall Gsm_DecodeLibgsm33(GSM_DEC* d, u8* f, s16* out)
{
    u16 LARc[8], Nc[4], bc[4], Mc[4], xmaxc[4], xMc[52];
    LARc[0] = (u16)(((f[0] & 0xf) << 2) | (f[1] >> 6));
    LARc[1] = f[1] & 0x3f;
    LARc[2] = (u16)(f[2] >> 3);
    LARc[3] = (u16)(((f[2] & 7) << 2) | (f[3] >> 6));
    LARc[4] = (u16)((f[3] >> 2) & 0xf);
    LARc[5] = (u16)(((f[3] & 3) << 2) | (f[4] >> 6));
    LARc[6] = (u16)((f[4] >> 3) & 7);
    LARc[7] = f[4] & 7;
    for (s32 i = 0; i < 4; i++) {
        const u8* s = f + i * 7;
        Nc[i] = (u16)(s[5] >> 1);
        bc[i] = (u16)(((s[5] & 1) << 1) | (s[6] >> 7));
        Mc[i] = (u16)((s[6] >> 5) & 3);
        xmaxc[i] = (u16)(((s[6] & 0x1f) << 1) | (s[7] >> 7));
        u16* x = xMc + i * 13;
        x[0] = (u16)((s[7] >> 4) & 7);
        x[1] = (u16)((s[7] >> 1) & 7);
        x[2] = (u16)(((s[7] & 1) << 2) | (s[8] >> 6));
        x[3] = (u16)((s[8] >> 3) & 7);
        x[4] = s[8] & 7;
        x[5] = (u16)((s[9] >> 5) & 7);
        x[6] = (u16)((s[9] >> 2) & 7);
        x[7] = (u16)(((s[9] & 3) << 1) | (s[10] >> 7));
        x[8] = (u16)((s[10] >> 4) & 7);
        x[9] = (u16)((s[10] >> 1) & 7);
        x[10] = (u16)(((s[10] & 1) << 2) | (s[11] >> 6));
        x[11] = (u16)((s[11] >> 3) & 7);
        x[12] = s[11] & 7;
    }
    Gsm_DecodeFrame(d, (s16*)LARc, (s16*)Nc, (s16*)bc, (s16*)Mc, (s16*)xmaxc, (s16*)xMc, out);
    return 0;
}
RE_HOOK(0x0050275B, Gsm_DecodeLibgsm33);

// Bit reader of Gsm_DecodeMortFrame: `cur` holds the not yet used bits of the current big-endian word (already
// shifted down), `rem` their count, `pos` the bit position of the word start. A field of w bits that does not fit
// in rem (the original tests rem < w+1) takes the rest of this word and the low bits of the next.
#define MORT_BITS(dst, w)                                                                    \
    do {                                                                                     \
        if (rem < (w) + 1) {                                                                 \
            (dst) = (u16)(cur & ((1u << rem) - 1));                                          \
            pos += 0x20;                                                                     \
            cur = Gsm_Swap32b(ring[(s32)pos >> 5 & 0x3ff]);                                  \
            if (rem != (w)) (dst) |= (u16)((cur & ((1u << ((w) - rem)) - 1)) << rem);        \
            cur >>= ((w) - rem) & 31;                                                        \
            rem += 32 - (w);                                                                 \
        } else {                                                                             \
            (dst) = (u16)(cur & ((1u << (w)) - 1));                                          \
            cur >>= (w);                                                                     \
            rem -= (w);                                                                      \
        }                                                                                    \
    } while (0)

// One frame of the MORT stream: a flag bit + run length (voiced: 7 bits +1 frames, silent: 4 bits +1
// frames) when no run is active, then either a silent frame (160 zero samples) or a 260-bit GSM frame (fields
// LARc, then per subframe Nc, bc, Mc, xmaxc, xMc[13]) decoded to 160 samples.
s32 __fastcall Gsm_DecodeMortFrame(GSM_DEC* d, s16* out)
{
    u16 LARc[8], Nc[4], bc[4], Mc[4], xmaxc[4], xMc[52];
    const u32* ring = d->inRing;
    u32 pos = d->bitPos;
    u32 cur = Gsm_Swap32b(ring[(s32)pos >> 5 & 0x3ff]) >> (pos & 0x1f);
    s32 rem = 0x20 - (s32)(pos & 0x1f);
    if (d->voicedRun == 0 && d->silentRun == 0) {
        u16 flag;
        MORT_BITS(flag, 1);
        if (flag == 0) {
            MORT_BITS(d->voicedRun, 7);
            d->voicedRun++;
        } else {
            MORT_BITS(d->silentRun, 4);
            d->silentRun++;
        }
    }
    if (d->silentRun == 0) {
        MORT_BITS(LARc[0], 6);
        MORT_BITS(LARc[1], 6);
        MORT_BITS(LARc[2], 5);
        MORT_BITS(LARc[3], 5);
        MORT_BITS(LARc[4], 4);
        MORT_BITS(LARc[5], 4);
        MORT_BITS(LARc[6], 3);
        MORT_BITS(LARc[7], 3);
        for (s32 i = 0; i < 4; i++) {
            MORT_BITS(Nc[i], 7);
            MORT_BITS(bc[i], 2);
            MORT_BITS(Mc[i], 2);
            MORT_BITS(xmaxc[i], 6);
            for (s32 k = 0; k < 13; k++) MORT_BITS(xMc[i * 13 + k], 3);
        }
        d->voicedRun--;
        Gsm_DecodeFrame(d, (s16*)LARc, (s16*)Nc, (s16*)bc, (s16*)Mc, (s16*)xmaxc, (s16*)xMc, out);
    } else {
        Gsm_MemZero((u8*)out, 0x140);
        d->silentRun--;
    }
    d->bitPos = (pos & 0xffffffe0) + (0x20 - rem);
    return 0;
}
RE_HOOK(0x00502B73, Gsm_DecodeMortFrame);
