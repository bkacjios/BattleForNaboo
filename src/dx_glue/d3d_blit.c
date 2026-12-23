// Texture image converters used by d3dtex_ConvertImage (0x00412540..0x00418490). Each one writes a converted
// copy of a source image into a locked DirectDraw surface and returns the advanced destination pointer.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"

#define g_halBlitInvertAlpha RE_GLOBAL(0x0053A01C, u8)

void __fastcall hal_BlitSetInvertAlpha(u8 invert)
{
    g_halBlitInvertAlpha = invert;
}
RE_HOOK(0x00412520, hal_BlitSetInvertAlpha);

// 00412540 (fastcall, ecx plane, edx width, stack height, log2Scale, planeMode; ret 0xc): build a width x height
// A8 buffer from an alpha plane by nearest-neighbour upsampling by 1 << log2Scale. planeMode & 1 selects a 4 bpp
// plane (high nibble first, each nibble n expanded to n | n << 4). The caller frees the buffer. Like the original, the
// horizontal pass writes whole runs of `scale` bytes, so a width that is not a multiple of the scale overruns the row.
u8* __fastcall hal_BlitExpandAlphaPlane(const u8* plane, u16 width, u16 height, u8 log2Scale, u32 planeMode)
{
    u8* out = gsys_malloc((u32)width * height, 0);
    u32 scale = 1u << (log2Scale & 31);
    u8* d = out;
    const u8* s = plane;
    bool nibbles = (planeMode & 1) != 0;
    for (u32 y = 0; y < height; y += scale) {
        for (u32 x = 0; x < width; x += nibbles ? scale * 2 : scale) {
            if (nibbles) {
                u8 hi = *s >> 4, lo = *s & 0xf;
                s++;
                memset(d, hi | (hi << 4), scale);
                d += scale;
                memset(d, lo | (lo << 4), scale);
                d += scale;
            } else {
                memset(d, *s++, scale);
                d += scale;
            }
        }
        for (u32 r = 1; r < scale; r++) {
            memcpy(d, d - width, width);
            d += width;
        }
    }
    return out;
}
RE_HOOK(0x00412540, hal_BlitExpandAlphaPlane);


// An I4 nibble n expanded to a full byte.
static inline u8 nib8(u8 n) { return (u8)(n | (n << 4)); }

// 00412C60 (fastcall, ecx dst, edx dstW, stack dstH, src, srcW, srcH, planeMode, alphaInfo; ret 0x18): I4 colour plus a
// separate alpha plane (alphaInfo[0] = plane, alphaInfo[1] = log2 of its scale) to AI88 (byte 0 intensity, byte 1
// alpha). Quirk kept: the expanded alpha plane has srcW bytes per row but is read with a stride of srcW rounded up
// to even.
void* __fastcall hal_BlitI4AlphaPlaneToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode,
                                            const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    const u8* a = plane;
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                dst[0] = nib8(*src >> 4);
                dst[1] = a[0];
                dst[2] = nib8(*src & 0xf);
                dst[3] = a[1];
                src++;
                dst += 4;
                a += 2;
            }
        }
        dst += (s32)((dstW - pw) * 2);
    }
    gsys_free(plane);
    return dst;
}
RE_HOOK(0x00412C60, hal_BlitI4AlphaPlaneToAI88);

// 004127C0 (fastcall, ecx dst, edx dstW, stack dstH, src, srcW, srcH, keyIndex, flags; ret 0x18): I4 (two pixels per
// byte, high nibble first) to a byte per pixel (flag 8 clear) or AI88 (flag 8 set). Flag 4 makes alpha follow the
// intensity (inverted when g_halBlitInvertAlpha; with flag 8 clear only the low-nibble pixel is inverted and the
// result is a plain I byte pair, kept as in the original). A key index gives alpha 0 for pixels equal to *keyIndex >> 4.
// Returns the destination end.
// Flag 8 of hal_BlitI4ToAI88, "write two bytes per pixel", is new in 1.2. 1.0 damages 4-bit textures here.
#ifdef RE_V10
#define I4_TWO_BYTES 0
#else
#define I4_TWO_BYTES 8
#endif
void* __fastcall hal_BlitI4ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags)
{
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    bool ai = (flags & 8) != 0;
    bool inv = g_halBlitInvertAlpha != 0;
    u8 k = keyIndex ? (u8)(*keyIndex >> 4) : 0;
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                u8 hi = *src >> 4, lo = *src & 0xf;
                src++;
                if (!ai) {
                    if (keyIndex) {
                        dst[0] = (u8)((hi != k ? 0xf0 : 0) | hi);
                        dst[1] = (u8)((lo != k ? 0xf0 : 0) | lo);
                    } else if (flags & 4) {
                        dst[0] = nib8(hi);
                        dst[1] = inv ? (u8)~nib8(lo) : nib8(lo);
                    } else {
                        dst[0] = nib8(hi);
                        dst[1] = nib8(lo);
                    }
                    dst += 2;
                } else if (keyIndex) {
                    dst[0] = nib8(hi);
                    dst[1] = hi != k ? 0xff : 0;
                    dst[2] = nib8(lo);
                    dst[3] = lo != k ? 0xff : 0;
                    dst += 4;
                } else if (flags & 4) {
                    dst[0] = nib8(hi);
                    dst[1] = inv ? (u8)~nib8(hi) : nib8(hi);
                    dst[2] = nib8(lo);
                    dst[3] = inv ? (u8)~nib8(lo) : nib8(lo);
                    dst += 4;
                } else {
                    dst[0] = nib8(hi);
                    dst[1] = nib8(lo);
                    dst += 2;
                }
            }
        }
        // the no-alpha forms keep a byte per pixel row pitch (the AI88 no-key no-flag form does too)
        bool wide = ai && (keyIndex || (flags & 4));
        dst += wide ? (dstW - pw) * 2 : (dstW - pw);
    }
    return dst;
}
RE_HOOK(0x004127C0, hal_BlitI4ToAI88);

// ---- generic 16 / 32 bpp targets -------------------------------------------------------------------------------------
// The format table gives a shift and a bit count per channel; a channel value v becomes (v >> (8 - bits)) << shift.
// The shift counts are masked to five bits like the x86 shifts of the original.

typedef struct ChFmt {
    u8 rS, rB, gS, gB, bS, bB, aS, aB;
} ChFmt;

static inline u32 ch_pack(const ChFmt* f, u32 r, u32 g, u32 b, u32 a)
{
    return ((a >> ((8 - f->aB) & 31)) << (f->aS & 31)) | ((b >> ((8 - f->bB) & 31)) << (f->bS & 31)) |
           ((g >> ((8 - f->gB) & 31)) << (f->gS & 31)) | ((r >> ((8 - f->rB) & 31)) << (f->rS & 31));
}

// Produces the next destination pixel of a row.
typedef u32 (*PixFn)(void* state, const ChFmt* f);

static inline void px_store(u8* p, int bpp, u32 v)
{
    if (bpp == 1)
        *p = (u8)v;
    else if (bpp == 2)
        *(u16*)p = (u16)v;
    else
        *(u32*)p = v;
}
static inline u32 px_load(const u8* p, int bpp) { return bpp == 1 ? *p : bpp == 2 ? *(const u16*)p : *(const u32*)p; }

// Shared row loop of the I4/I8/IA/P4/P8/RGB converters: `count` pixels per source row are produced, a row shorter than
// dstW is padded with its last pixel, and when the source has fewer rows than dstH the last row is repeated. `bpp` is 2
// 1, 2 or 4. Faithful to the original, including the read of the pixel before dst for an empty row.
static void* blit_rows(u8* dst, u16 dstW, u16 dstH, u16 srcH, u16 count, int bpp, PixFn fn, void* st, const ChFmt* f)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < count; x++) {
            px_store(dst, bpp, fn(st, f));
            dst += bpp;
        }
        u32 last = px_load(dst - bpp, bpp);
        for (u32 x = count; x < dstW; x++) {
            px_store(dst, bpp, last);
            dst += bpp;
        }
    }
    if (srcH < dstH) {
        const u8* lastRow = dst - (u32)dstW * bpp;
        for (u32 y = srcH; y < dstH; y++) {
            memcpy(dst, lastRow, (u32)dstW * bpp);
            dst += (u32)dstW * bpp;
        }
    }
    return dst;
}

// Grey source (I4 or I8): the intensity feeds r, g and b; alpha is the intensity (inverted when g_halBlitInvertAlpha)
// or, with a key colour, 0 where the pixel equals the key in all three channels and 255 elsewhere.
typedef struct GreySt {
    const u8* P32 src;
    u32 idx;          // pixel index within a row (I4 only)
    const u8* P32 key;
    bool nibbles;
} GreySt;

static u32 grey_pixel(void* p, const ChFmt* f)
{
    GreySt* s = p;
    u8 v;
    if (s->nibbles) {
        u8 n;
        if ((s->idx & 1) == 0) {
            n = *s->src >> 4;
        } else {
            n = *s->src & 0xf;
            s->src++;
        }
        s->idx++;
        v = nib8(n);
    } else {
        v = *s->src++;
    }
    u8 a;
    if (!s->key)
        a = g_halBlitInvertAlpha ? (u8)~v : v;
    else
        a = (v == s->key[0] && v == s->key[1] && v == s->key[2]) ? 0 : 0xff;
    return ch_pack(f, v, v, v, a);
}

#define BLIT_ARGS_COMMON u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH
#define BLIT_FMT_ARGS u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits
#define BLIT_FMT ((ChFmt){rShift, rBits, gShift, gBits, bShift, bBits, aShift, aBits})

// 00416500 / 00416A50 (I4) and 004167B0 / 00416D20 (I8): grey image to a generic 16 or 32 bpp format. All four are
// fastcall: ecx dst, edx dstW, then stack dstH, src, srcW, srcH, the eight channel parameters, keyRGB, flags (unused);
// ret 0x38.
void* __fastcall hal_BlitI4To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB, u32 flags)
{
    ChFmt f = BLIT_FMT;
    GreySt st = {src, 0, keyRGB, true};
    return blit_rows(dst, dstW, dstH, srcH, (u16)((srcW + 1) & 0xfffe), 2, grey_pixel, &st, &f);
}
RE_HOOK(0x00416500, hal_BlitI4To16);

void* __fastcall hal_BlitI4To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB, u32 flags)
{
    ChFmt f = BLIT_FMT;
    GreySt st = {src, 0, keyRGB, true};
    return blit_rows(dst, dstW, dstH, srcH, (u16)((srcW + 1) & 0xfffe), 4, grey_pixel, &st, &f);
}
RE_HOOK(0x00416A50, hal_BlitI4To32);

void* __fastcall hal_BlitI8To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB, u32 flags)
{
    ChFmt f = BLIT_FMT;
    GreySt st = {src, 0, keyRGB, false};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, grey_pixel, &st, &f);
}
RE_HOOK(0x004167B0, hal_BlitI8To16);

void* __fastcall hal_BlitI8To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB, u32 flags)
{
    ChFmt f = BLIT_FMT;
    GreySt st = {src, 0, keyRGB, false};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, grey_pixel, &st, &f);
}
RE_HOOK(0x00416D20, hal_BlitI8To32);

// 00412D50 / 00412FD0: I4 colour plus alpha plane to a generic 16 or 32 bpp format (ecx dst, edx dstW, stack dstH, src,
// srcW, srcH, eight channel parameters, planeMode, alphaInfo; ret 0x38). The alpha plane has srcW bytes per row but is read with
// a stride of srcW rounded up to even, as in hal_BlitI4AlphaPlaneToAI88.
void* __fastcall hal_BlitI4AlphaPlaneTo16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 planeMode, const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    ChFmt f = BLIT_FMT;
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    const u8* a = plane;
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                u8 hi = nib8(*src >> 4), lo = nib8(*src & 0xf);
                src++;
                ((u16*)dst)[0] = (u16)ch_pack(&f, hi, hi, hi, a[0]);
                ((u16*)dst)[1] = (u16)ch_pack(&f, lo, lo, lo, a[1]);
                dst += 4;
                a += 2;
            }
        }
        dst += (s32)((dstW - pw) * 2);
    }
    gsys_free(plane);
    return dst;
}
RE_HOOK(0x00412D50, hal_BlitI4AlphaPlaneTo16);

void* __fastcall hal_BlitI4AlphaPlaneTo32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 planeMode, const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    ChFmt f = BLIT_FMT;
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    const u8* a = plane;
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                u8 hi = nib8(*src >> 4), lo = nib8(*src & 0xf);
                src++;
                ((u32*)dst)[0] = ch_pack(&f, hi, hi, hi, a[0]);
                ((u32*)dst)[1] = ch_pack(&f, lo, lo, lo, a[1]);
                dst += 8;
                a += 2;
            }
        }
        dst += (s32)((dstW - pw) * 4);
    }
    gsys_free(plane);
    return dst;
}
RE_HOOK(0x00412FD0, hal_BlitI4AlphaPlaneTo32);

// ---- 8 bit and AI44 / AI88 targets ----------------------------------------------------------------------------------

// 00414A70 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, planeMode, alphaInfo; ret 0x18): I8 plus alpha plane to AI88.
void* __fastcall hal_BlitI8AlphaPlaneToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode,
                                            const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    const u8* a = plane;
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            dst[0] = *src++;
            dst[1] = *a++;
            dst += 2;
        }
        dst += (s32)(((u32)dstW - srcW) * 2);
    }
    gsys_free(plane);
    return dst;
}
RE_HOOK(0x00414A70, hal_BlitI8AlphaPlaneToAI88);

// 00414B30 (same arguments; ret 0x18): I8 plus alpha plane to AI44 (alpha in the high nibble, intensity in the low).
void* __fastcall hal_BlitI8AlphaPlaneToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode,
                                            const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    const u8* a = plane;
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            *dst++ = (u8)((*src++ >> 4) | (*a++ & 0xf0));
        }
        dst += (s32)((u32)dstW - srcW);
    }
    gsys_free(plane);
    return dst;
}
RE_HOOK(0x00414B30, hal_BlitI8AlphaPlaneToAI44);

// 00415170 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, unused; ret 0x14): u16 copy. With g_halBlitInvertAlpha the
// XOR 0xff hits the intensity byte (byte 0), not the alpha; kept from the original.
void* __fastcall hal_BlitIA88ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u16 v = *(const u16*)src;
            src += 2;
            *(u16*)dst = g_halBlitInvertAlpha ? (u16)(v ^ 0xff) : v;
            dst += 2;
        }
        dst += (s32)(((u32)dstW - srcW) * 2);
    }
    return dst;
}
RE_HOOK(0x00415170, hal_BlitIA88ToAI88);

// 00414770 (as above; ret 0x14): IA44 (intensity in the high nibble, alpha in the low) to AI88, alpha optionally inverted.
void* __fastcall hal_BlitIA44ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u8 b = *src++;
            u8 a = nib8(b & 0xf);
            dst[0] = nib8(b >> 4);
            dst[1] = g_halBlitInvertAlpha ? (u8)~a : a;
            dst += 2;
        }
        dst += (s32)(((u32)dstW - srcW) * 2);
    }
    return dst;
}
RE_HOOK(0x00414770, hal_BlitIA44ToAI88);

// 004146B0 (as above; ret 0x14): IA88 (byte 0 intensity, byte 1 alpha) to AI44, alpha optionally inverted.
void* __fastcall hal_BlitIA88ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u8 i = src[0];
            u8 a = g_halBlitInvertAlpha ? (u8)~src[1] : src[1];
            src += 2;
            *dst++ = (u8)((a & 0xf0) | (i >> 4));
        }
        dst += (s32)((u32)dstW - srcW);
    }
    return dst;
}
RE_HOOK(0x004146B0, hal_BlitIA88ToAI44);

// ---- padded byte / AI88 targets -------------------------------------------------------------------------------------

typedef struct NibSt {
    const u8* P32 src;
    u32 idx;
    bool invOdd;
} NibSt;

// I4 -> AI44 pixel with alpha following the intensity (nibble expanded to a byte). Only the second nibble of a byte is
// inverted, a quirk of the original.
static u32 i4_ai44_pixel(void* p, const ChFmt* f)
{
    NibSt* s = p;
    u8 n;
    bool odd = (s->idx & 1) != 0;
    if (!odd) {
        n = *s->src >> 4;
    } else {
        n = *s->src & 0xf;
        s->src++;
    }
    s->idx++;
    u8 v = nib8(n);
    return (odd && g_halBlitInvertAlpha) ? (u8)~v : v;
}

// 004132A0 (fastcall, ecx dst, edx dstW, stack dstH, src, srcW, srcH, keyIndex, flags; ret 0x18): I4 to AI44. Without a
// key or flag 4 the source bytes are copied unchanged (no pitch skip). Flag 4 makes alpha follow the intensity and
// pads rows / rows to dstW x dstH with the last byte. A key gives alpha 0xf (0 where the nibble equals *key >> 4).
void* __fastcall hal_BlitI4ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags)
{
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    if (!keyIndex) {
        if (!(flags & 4)) {
            for (u32 y = 0; y < srcH; y++)
                for (u32 n = (u16)pw ? (pw + 1) >> 1 : 0; n; n--)
                    *dst++ = *src++;
            return dst;
        }
        NibSt st = {src, 0, true};
        return blit_rows(dst, dstW, dstH, srcH, (u16)pw, 1, i4_ai44_pixel, &st, NULL);
    }
    u8 k = *keyIndex >> 4;
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                u8 hi = *src >> 4, lo = *src & 0xf;
                src++;
                dst[0] = (u8)((hi != k ? 0xf0 : 0) | hi);
                dst[1] = (u8)((lo != k ? 0xf0 : 0) | lo);
                dst += 2;
            }
        }
        dst += (s32)(dstW - pw);
    }
    return dst;
}
RE_HOOK(0x004132A0, hal_BlitI4ToAI44);

// 00414410 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, unused; ret 0x14): IA44 to AI44, which swaps the nibbles
// (alpha inverted when g_halBlitInvertAlpha), padded to dstW x dstH with the last byte.
static u32 ia44_swap_pixel(void* p, const ChFmt* f)
{
    const u8* P32* s = p;
    u8 b = *(*s)++;
    return g_halBlitInvertAlpha ? (u8)((b >> 4) | ((b ^ 0xf) << 4)) : (u8)((b >> 4) | (b << 4));
}
void* __fastcall hal_BlitIA44ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* P32 src, u16 srcW, u16 srcH, u32 unused)
{
    return blit_rows(dst, dstW, dstH, srcH, srcW, 1, ia44_swap_pixel, &src, NULL);
}
RE_HOOK(0x00414410, hal_BlitIA44ToAI44);

// 00414860 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, keyIndex, flags; ret 0x18): I8 to I8 copy (no key, flag 4
// clear), AI88 with alpha = intensity padded to dstW x dstH (flag 4) or AI88 with alpha 0 where the pixel equals
// *keyIndex (key).
static u32 i8_ai88_pixel(void* p, const ChFmt* f)
{
    const u8* P32* s = p;
    u8 v = *(*s)++;
    return (u32)v | ((u32)v << 8);
}
void* __fastcall hal_BlitI8ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* P32 src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags)
{
    if (!keyIndex) {
        if (flags & 4)
            return blit_rows(dst, dstW, dstH, srcH, srcW, 2, i8_ai88_pixel, &src, NULL);
        for (u32 y = 0; y < srcH; y++) {
            for (u32 x = 0; x < srcW; x++)
                *dst++ = *src++;
            dst += (s32)((u32)dstW - srcW);
        }
        return dst;
    }
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u8 v = *src++;
            dst[0] = v;
            dst[1] = v != *keyIndex ? 0xff : 0;
            dst += 2;
        }
        dst += (s32)(((u32)dstW - srcW) * 2);
    }
    return dst;
}
RE_HOOK(0x00414860, hal_BlitI8ToAI88);

// 00413560 (same arguments; ret 0x18): I8 to AI44. Two source pixels are consumed per step. Without a key or flag 4 the
// high nibbles are packed two per byte; flag 4 gives AI44 with alpha following the intensity (the original's odd pixel
// of a pair ends up with a low nibble of 0xf when inverting); a key gives alpha 0xf except where the high nibble
// equals the key's.
void* __fastcall hal_BlitI8ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags)
{
    u32 steps = ((u32)srcW + 1) >> 1;
    for (u32 y = 0; y < srcH; y++) {
        if (!keyIndex && !(flags & 4)) {
            for (u32 n = srcW ? steps : 0; n; n--) {
                *dst++ = (u8)((src[0] >> 4) | (src[1] & 0xf0));
                src += 2;
            }
            dst += (s32)((u32)dstW - srcW) >> 1;
        } else if (!keyIndex) {
            for (u32 n = srcW ? steps : 0; n; n--) {
                u8 a = src[0] >> 4, b = src[1] >> 4;
                dst[0] = nib8(a);
                u8 hi = g_halBlitInvertAlpha ? (u8)~(b << 4) : (u8)(b << 4);
                dst[1] = (u8)(hi | b);
                src += 2;
                dst += 2;
            }
            dst += (s32)((u32)dstW - srcW);
        } else {
            u8 k = *keyIndex >> 4;
            for (u32 n = srcW ? steps : 0; n; n--) {
                u8 a = src[0] >> 4, b = src[1] >> 4;
                dst[0] = (u8)((a != k ? 0xf0 : 0) | a);
                dst[1] = (u8)((b != k ? 0xf0 : 0) | b);
                src += 2;
                dst += 2;
            }
            dst += (s32)((u32)dstW - srcW);
        }
    }
    return dst;
}
RE_HOOK(0x00413560, hal_BlitI8ToAI44);

// ---- padded generic targets from I8 + alpha plane and IA sources --------------------------------------------------------

typedef struct PlaneSt {
    const u8* P32 src;
    const u8* P32 plane;
} PlaneSt;

static u32 i8plane_pixel(void* p, const ChFmt* f)
{
    PlaneSt* s = p;
    u8 v = *s->src++;
    u8 a = *s->plane++;
    return ch_pack(f, v, v, v, a);
}

// 00414C00 / 00414EB0 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, eight channel parameters, planeMode, alphaInfo; ret
// 0x38): I8 plus alpha plane to a generic 16 / 32 bpp format, padded to dstW x dstH.
void* __fastcall hal_BlitI8AlphaPlaneTo16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 planeMode, const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    ChFmt f = BLIT_FMT;
    PlaneSt st = {src, plane};
    void* r = blit_rows(dst, dstW, dstH, srcH, srcW, 2, i8plane_pixel, &st, &f);
    gsys_free(plane);
    return r;
}
RE_HOOK(0x00414C00, hal_BlitI8AlphaPlaneTo16);

void* __fastcall hal_BlitI8AlphaPlaneTo32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 planeMode, const u32* alphaInfo)
{
    u8* plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    ChFmt f = BLIT_FMT;
    PlaneSt st = {src, plane};
    void* r = blit_rows(dst, dstW, dstH, srcH, srcW, 4, i8plane_pixel, &st, &f);
    gsys_free(plane);
    return r;
}
RE_HOOK(0x00414EB0, hal_BlitI8AlphaPlaneTo32);

typedef struct IaSt {
    const u8* P32 src;
    const u8* P32 key;
} IaSt;

// IA44: intensity in the high nibble, alpha in the low one.
static u32 ia44_pixel(void* p, const ChFmt* f)
{
    IaSt* s = p;
    u8 b = *s->src++;
    u8 i = nib8(b >> 4), a;
    if (!s->key)
        a = g_halBlitInvertAlpha ? (u8)~nib8(b & 0xf) : nib8(b & 0xf);
    else
        a = (i == s->key[0] && i == s->key[1] && i == s->key[2]) ? 0 : 0xff;
    return ch_pack(f, i, i, i, a);
}

// IA88: byte 0 intensity, byte 1 alpha (inverted when g_halBlitInvertAlpha; a key replaces it).
static u32 ia88_pixel(void* p, const ChFmt* f)
{
    IaSt* s = p;
    u8 i = s->src[0];
    u8 a = g_halBlitInvertAlpha ? (u8)~s->src[1] : s->src[1];
    s->src += 2;
    if (s->key)
        a = (i == s->key[0] && i == s->key[1] && i == s->key[2]) ? 0 : 0xff;
    return ch_pack(f, i, i, i, a);
}

// 00416FD0 / 00417560 (IA44) and 004172C0 / 00417850 (IA88), to generic 16 / 32 bpp padded to dstW x dstH (ecx dst, edx dstW,
// stack dstH, src, srcW, srcH, eight channel parameters, keyRGB; ret 0x34).
void* __fastcall hal_BlitIA44To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    IaSt st = {src, keyRGB};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, ia44_pixel, &st, &f);
}
RE_HOOK(0x00416FD0, hal_BlitIA44To16);

void* __fastcall hal_BlitIA44To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    IaSt st = {src, keyRGB};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, ia44_pixel, &st, &f);
}
RE_HOOK(0x00417560, hal_BlitIA44To32);

void* __fastcall hal_BlitIA88To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    IaSt st = {src, keyRGB};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, ia88_pixel, &st, &f);
}
RE_HOOK(0x004172C0, hal_BlitIA88To16);

void* __fastcall hal_BlitIA88To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    IaSt st = {src, keyRGB};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, ia88_pixel, &st, &f);
}
RE_HOOK(0x00417850, hal_BlitIA88To32);

// ---- RGB source formats ---------------------------------------------------------------------------------------------

typedef struct RgbSt {
    const u8* P32 src;      // RGB24 / RGBA32 bytes
    const u16* P32 src16;   // ARGB1555
    const u8* P32 key;
    const u8* P32 plane;    // expanded alpha plane for 1555, or NULL
    u32 stride;
} RgbSt;

// RGB24: alpha is 0xff (0 when inverting) or, with a key, 0 where all three channels equal the key.
static u32 rgb24_pixel(void* p, const ChFmt* f)
{
    RgbSt* s = p;
    u8 r = s->src[0], g = s->src[1], b = s->src[2];
    s->src += 3;
    u8 a;
    if (!s->key)
        a = g_halBlitInvertAlpha ? 0 : 0xff;
    else
        a = (r == s->key[0] && g == s->key[1] && b == s->key[2]) ? 0 : 0xff;
    return ch_pack(f, r, g, b, a);
}

// ARGB1555: channels expanded to 8 bits by bit replication; alpha is bit 15, the expanded plane (planeMode & 3) or the
// key test (RGB8 comparison, no inversion); the invert flag applies to bit 15 and plane alpha only.
static u32 argb1555_pixel(void* p, const ChFmt* f)
{
    RgbSt* s = p;
    u16 v = *s->src16++;
    u8 r5 = (v >> 10) & 0x1f, g5 = (v >> 5) & 0x1f, b5 = v & 0x1f;
    u8 r = (u8)((r5 << 3) | (r5 >> 2)), g = (u8)((g5 << 3) | (g5 >> 2)), b = (u8)((b5 << 3) | (b5 >> 2));
    u8 a;
    if (!s->key) {
        a = s->plane ? *s->plane++ : (u8)((v & 0x8000) ? 0xff : 0);
        if (g_halBlitInvertAlpha)
            a = (u8)~a;
    } else {
        a = (r == s->key[0] && g == s->key[1] && b == s->key[2]) ? 0 : 0xff;
    }
    return ch_pack(f, r, g, b, a);
}

// 00415990 (16, padded to dstW x dstH) / 00415D10 (32): RGB888 to generic 16 / 32 bpp (ecx dst, edx dstW, stack dstH, src,
// srcW, srcH, eight channel parameters, keyRGB; ret 0x34).
void* __fastcall hal_BlitRGB24To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    RgbSt st = {src, NULL, keyRGB, NULL, 0};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, rgb24_pixel, &st, &f);
}
RE_HOOK(0x00415990, hal_BlitRGB24To16);

void* __fastcall hal_BlitRGB24To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* keyRGB)
{
    ChFmt f = BLIT_FMT;
    RgbSt st = {src, NULL, keyRGB, NULL, 0};
    u8* d = blit_rows(dst, dstW, srcH, srcH, srcW, 4, rgb24_pixel, &st, &f);
    // Quirk: the rows below the image get only the first half of the last row
    if (srcH < dstH) {
        const u8* lastRow = d - (u32)dstW * 4;
        for (u32 y = srcH; y < dstH; y++) {
#ifdef RE_FIXES
            memcpy(d, lastRow, (u32)dstW * 4);
#else
            memcpy(d, lastRow, (u32)dstW * 2);
#endif
            d += (u32)dstW * 4;
        }
    }
    return d;
}
RE_HOOK(0x00415D10, hal_BlitRGB24To32);

// 00415260 (16) / 004155D0 (32): ARGB1555 to generic 16 / 32 bpp, padded to dstW x dstH (stack dstH, src, srcW, srcH,
// eight channel parameters, keyRGB, planeMode, alphaInfo; ret 0x3c). planeMode & 3 selects an alpha plane taken from
// alphaInfo as in the I4/I8 plane converters.
void* __fastcall hal_Blit1555To16(u8* dst, u16 dstW, u16 dstH, const u16* src, u16 srcW, u16 srcH, BLIT_FMT_ARGS,
                                  const u8* keyRGB, u32 planeMode, const u32* alphaInfo)
{
    ChFmt f = BLIT_FMT;
    u8* plane = NULL;
    if (planeMode & 3)
        plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    RgbSt st = {NULL, src, keyRGB, plane, 0};
    void* r = blit_rows(dst, dstW, dstH, srcH, srcW, 2, argb1555_pixel, &st, &f);
    if (planeMode & 3)
        gsys_free(plane);
    return r;
}
RE_HOOK(0x00415260, hal_Blit1555To16);

void* __fastcall hal_Blit1555To32(u8* dst, u16 dstW, u16 dstH, const u16* src, u16 srcW, u16 srcH, BLIT_FMT_ARGS,
                                  const u8* keyRGB, u32 planeMode, const u32* alphaInfo)
{
    ChFmt f = BLIT_FMT;
    u8* plane = NULL;
    if (planeMode & 3)
        plane = hal_BlitExpandAlphaPlane((const u8*)alphaInfo[0], srcW, srcH, (u8)alphaInfo[1], planeMode);
    RgbSt st = {NULL, src, keyRGB, plane, 0};
    void* r = blit_rows(dst, dstW, dstH, srcH, srcW, 4, argb1555_pixel, &st, &f);
    if (planeMode & 3)
        gsys_free(plane);
    return r;
}
RE_HOOK(0x004155D0, hal_Blit1555To32);

// 00415C30 (ecx dst, edx dstW, stack dstH, src, srcW, srcH; ret 0x10): RGB888 to 16 bit with byte 0 an RGB332 value and
// byte 1 a constant 0x80 (Glide ARGB8332). The arithmetic is done on bytes like the original, which makes the
// green field wrap in the 0x18 mask.
void* __fastcall hal_BlitRGB24ToARGB8332(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u8 r = src[0], g = src[1], b = src[2];
            src += 3;
            u8 gg = (u8)((u8)((g >> 3) & 0xf8) - (u8)(g << 3)) & 0x18;
            u8 rr = (u8)((u8)(r & 0xe0) - (u8)(r << 5));
            u8 bb = (u8)((u8)(b >> 5) - b) & 7;
            dst[0] = gg | rr | bb;
            dst[1] = 0x80;
            dst += 2;
        }
        dst += (s32)(((u32)dstW - srcW) * 2);
    }
    return dst;
}
RE_HOOK(0x00415C30, hal_BlitRGB24ToARGB8332);

static u32 rgba32_pixel(void* p, const ChFmt* f)
{
    const u8* P32* src = p;
    const u8* e = *src;
    *src += 4;
    u8 a = g_halBlitInvertAlpha ? (u8)~e[3] : e[3];
    return ch_pack(f, e[0], e[1], e[2], a);
}

// RGBA32 (bytes R, G, B, A; alpha inverted when g_halBlitInvertAlpha) to generic 16 / 32 bpp. Rows are not padded; the
// destination skips dstW - srcW pixels per row. 00415FE0 (16) / 00416260 (32), ecx dst, edx dstW, stack dstH, src, srcW,
// srcH, eight channel parameters, unused; ret 0x34.
void* __fastcall hal_BlitRGBA32To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 unused)
{
    ChFmt f = BLIT_FMT;
    const u8* P32 st = src;
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, rgba32_pixel, &st, &f);
}
RE_HOOK(0x00415FE0, hal_BlitRGBA32To16);

void* __fastcall hal_BlitRGBA32To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, u32 unused)
{
    ChFmt f = BLIT_FMT;
    const u8* P32 st = src;
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, rgba32_pixel, &st, &f);
}
RE_HOOK(0x00416260, hal_BlitRGBA32To32);

// ---- paletted sources ------------------------------------------------------------------------------------------------

typedef struct PalSt {
    const u8* P32 src;
    u32 idx;            // pixel index within the row (P4)
    const u8* P32 palette;
    const u8* P32 key;
    bool nibbles;
    bool hasAlpha;      // 4 byte RGBA entries instead of 3 byte RGB
    u32 rowLen;   // pixels per source row (4 bpp only)
} PalSt;

static u32 pal_index(PalSt* s)
{
    if (!s->nibbles)
        return *s->src++;
    u8 n;
    if ((s->idx & 1) == 0) {
        n = *s->src >> 4;
    } else {
        n = *s->src & 0xf;
        s->src++;
    }
    s->idx++;
    if (s->idx == s->rowLen) {
        // an odd row leaves the low nibble of its last byte unused
        if (s->idx & 1)
            s->src++;
        s->idx = 0;
    }
    return n;
}

// Palette lookup: RGB (alpha 0xff, or 0 when inverting) or RGBA (alpha inverted when requested); a key replaces alpha by
// 0 for entries equal to it and 0xff otherwise.
static u32 pal_pixel(void* p, const ChFmt* f)
{
    PalSt* s = p;
    u32 i = pal_index(s);
    u8 r, g, b, a;
    if (!s->hasAlpha) {
        const u8* e = s->palette + i * 3;
        r = e[0];
        g = e[1];
        b = e[2];
        a = g_halBlitInvertAlpha ? 0 : 0xff;
    } else {
        const u8* e = s->palette + i * 4;
        r = e[0];
        g = e[1];
        b = e[2];
        a = g_halBlitInvertAlpha ? (u8)~e[3] : e[3];
    }
    if (s->key)
        a = (r == s->key[0] && g == s->key[1] && b == s->key[2]) ? 0 : 0xff;
    return ch_pack(f, r, g, b, a);
}

// 00417B00 / 00417E10 (P4) and 00418170 / 00418490 (P8) to generic 16 / 32 bpp, padded to dstW x dstH (ecx dst, edx dstW,
// stack dstH, src, srcW, srcH, eight channel parameters, palette, keyRGB, paletteHasAlpha (a byte); ret 0x3c).
void* __fastcall hal_BlitP4To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha)
{
    ChFmt f = BLIT_FMT;
    PalSt st = {src, 0, palette, keyRGB, true, paletteHasAlpha != 0, srcW};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, pal_pixel, &st, &f);
}
RE_HOOK(0x00417B00, hal_BlitP4To16);

void* __fastcall hal_BlitP4To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha)
{
    ChFmt f = BLIT_FMT;
    PalSt st = {src, 0, palette, keyRGB, true, paletteHasAlpha != 0, srcW};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, pal_pixel, &st, &f);
}
RE_HOOK(0x00417E10, hal_BlitP4To32);

void* __fastcall hal_BlitP8To16(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha)
{
    ChFmt f = BLIT_FMT;
    PalSt st = {src, 0, palette, keyRGB, false, paletteHasAlpha != 0};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, pal_pixel, &st, &f);
}
RE_HOOK(0x00418170, hal_BlitP8To16);

void* __fastcall hal_BlitP8To32(BLIT_ARGS_COMMON, BLIT_FMT_ARGS, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha)
{
    ChFmt f = BLIT_FMT;
    PalSt st = {src, 0, palette, keyRGB, false, paletteHasAlpha != 0};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 4, pal_pixel, &st, &f);
}
RE_HOOK(0x00418490, hal_BlitP8To32);

// AP88 pixel (index in byte 0, alpha in byte 1) taken from the alpha of a 4 byte palette entry.
static u32 ap88_palalpha_pixel(void* p, const ChFmt* f)
{
    PalSt* s = p;
    u32 i = pal_index(s);
    u8 a = s->palette[i * 4 + 3];
    if (g_halBlitInvertAlpha)
        a = (u8)~a;
    return i | ((u32)a << 8);
}

// 00413DE0 (P4) / 00413FE0 (P8) (ecx dst, edx dstW, stack dstH, src, srcW, srcH, paletteRGBA, unused; ret 0x18): paletted to AP88
// (index byte, alpha byte) with the alpha from the palette entry, padded to dstW x dstH.
void* __fastcall hal_BlitP4ToAP88PalAlpha(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGBA,
                                          u32 unused)
{
    PalSt st = {src, 0, paletteRGBA, NULL, true, true};
    return blit_rows(dst, dstW, dstH, srcH, (u16)((srcW + 1) & 0xfffe), 2, ap88_palalpha_pixel, &st, NULL);
}
RE_HOOK(0x00413DE0, hal_BlitP4ToAP88PalAlpha);

void* __fastcall hal_BlitP8ToAP88PalAlpha(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGBA,
                                          u32 unused)
{
    PalSt st = {src, 0, paletteRGBA, NULL, false, true};
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, ap88_palalpha_pixel, &st, NULL);
}
RE_HOOK(0x00413FE0, hal_BlitP8ToAP88PalAlpha);

// AP88 pixel with alpha 0 where the palette colour equals the key.
static u32 ap88_key_pixel(void* p, const ChFmt* f)
{
    PalSt* s = p;
    u32 i = pal_index(s);
    const u8* e = s->palette + i * 3;
    u8 a = (e[0] == s->key[0] && e[1] == s->key[1] && e[2] == s->key[2]) ? 0 : 0xff;
    return i | ((u32)a << 8);
}

static u32 p8_plain_pixel(void* p, const ChFmt* f) { return pal_index(p); }

// 00414150 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, paletteRGB, keyRGB; ret 0x18): P8 copy padded to dstW x dstH;
// with a key the output is AP88 (index, alpha 0 on the key colour, else 0xff).
void* __fastcall hal_BlitP8ToP8Keyed(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGB,
                                     const u8* keyRGB)
{
    PalSt st = {src, 0, paletteRGB, keyRGB, false, false};
    if (!keyRGB)
        return blit_rows(dst, dstW, dstH, srcH, srcW, 1, p8_plain_pixel, &st, NULL);
    return blit_rows(dst, dstW, dstH, srcH, srcW, 2, ap88_key_pixel, &st, NULL);
}
RE_HOOK(0x00414150, hal_BlitP8ToP8Keyed);

// 00413790 (same arguments; ret 0x18): P4 unpacked to one index byte per pixel, or with a key to AP88 pairs; rows are not
// padded, the destination skips dstW - pw pixels.
void* __fastcall hal_BlitP4ToP8Keyed(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGB,
                                     const u8* keyRGB)
{
    for (u32 y = 0; y < srcH; y++) {
        for (u32 x = 0; x < srcW; x++) {
            u8 n = (x & 1) ? (u8)(*src++ & 0xf) : (u8)(*src >> 4);
            *dst++ = n;
            if (keyRGB) {
                const u8* e = paletteRGB + n * 3;
                *dst++ = (e[0] == keyRGB[0] && e[1] == keyRGB[1] && e[2] == keyRGB[2]) ? 0 : 0xff;
            }
        }
        if (srcW & 1)
            src++;
        // Quirk: the row is padded with dstW - srcW copies of the last byte, also in the two byte keyed form
        u8 last = dst[-1];
        for (u32 x = srcW; x < dstW; x++)
            *dst++ = last;
    }
    // Quirk: the rows below the image are dstW bytes long in both forms
    if (srcH < dstH) {
        const u8* lastRow = dst - dstW;
        for (u32 y = srcH; y < dstH; y++) {
            memcpy(dst, lastRow, dstW);
            dst += dstW;
        }
    }
    return dst;
}
RE_HOOK(0x00413790, hal_BlitP4ToP8Keyed);

// 00413AA0 (ecx dst, edx dstW, stack dstH, src, srcW, srcH, unused, swapNibbles (a byte); ret 0x18): P4 byte copy, with
// swapNibbles the two pixels of each byte exchange places (low nibble first for Direct3D).
void* __fastcall hal_BlitP4Copy(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused, u8 swapNibbles)
{
    u32 pw = ((u32)srcW + 1) & 0xfffe;
    u8 pad = swapNibbles;   // what the original leaves in al: the last source byte only in the swapping loop
    for (u32 y = 0; y < srcH; y++) {
        if ((u16)pw) {
            for (u32 n = (pw + 1) >> 1; n; n--) {
                u8 b = *src++;
                if (swapNibbles) {
                    pad = b;
                    *dst++ = (u8)((b >> 4) | (b << 4));
                } else {
                    *dst++ = b;
                }
            }
        }
        // Quirk: an odd width overwrites the last byte with one nibble of `pad` doubled, the nibble being the other
        // one from what the same test picks for even widths. Without swapping `pad` is 0.
        if (srcW & 1) {
            pad = swapNibbles ? (u8)((pad & 0xf0) | (pad >> 4)) : (u8)((pad & 0xf) | (pad << 4));
            dst[-1] = pad;
        } else {
            pad = swapNibbles ? (u8)((pad << 4) | (pad & 0xf)) : (u8)((pad & 0xf0) | (pad >> 4));
        }
        if ((u16)pw < dstW)
            for (u32 n = ((u32)dstW - (u16)pw + 1) >> 1; n; n--)
                *dst++ = pad;
    }
    if (srcH < dstH) {
        u32 rowBytes = dstW >> 1;
        const u8* lastRow = dst - rowBytes;
        for (u32 y = srcH; y < dstH; y++) {
            memmove(dst, lastRow, rowBytes);
            dst += rowBytes;
        }
    }
    return dst;
}
RE_HOOK(0x00413AA0, hal_BlitP4Copy);
