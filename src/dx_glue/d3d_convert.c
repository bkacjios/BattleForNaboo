// Direct3D 7 back end: converting a source image to the format of a texture.
#include "re/hook.h"
#include "dx_glue/d3d.h"

#define g_d3dTexFormats     RE_ARRAY(0x0059E3E0, D3DTexFormat)      // [D3D_MAX_TEXFORMATS]
#define g_d3dTexFormatIndex RE_ARRAY(0x0053AEE0, u32)               // [D3D_FMT_COUNT]

// A DDSURFACEDESC2, without ddraw.h.
typedef struct SurfaceDesc {
    u8 unk_00[0x24];
    u8* surface;            // +0x24
    u8 unk_28[0x54];
} SurfaceDesc;
RE_LAYOUT32(SurfaceDesc, 0x7c);

#define FMT(e) (e)->rShift, (e)->rBits, (e)->gShift, (e)->gBits, (e)->bShift, (e)->bBits, (e)->aShift, (e)->aBits
// The 16 bit routine for a format of kind RGB16, else the 32 bit one.
#define BY_DEPTH(e, name) (((e)->flags & 7) == D3D_TEXKIND_RGB16 ? name##16 : name##32)
#define IS_GREY(e) (((e)->flags & 7) == D3D_TEXKIND_LUMINANCE)

static inline const D3DTexFormat* Format(u32 use)
{
    return &g_d3dTexFormats[g_d3dTexFormatIndex[use]];
}

// Convert every mip level of the source into the locked surfaces `levels` (DDSURFACEDESC2 array). The source kind and
// its transparency come from the texture's flags (HALTEX_*, HALTEXF_*).
// Returns 0 when a 4 or 8 bit paletted source was converted to another format.
// Quirk: the sizes are halved at each level without a lower bound.
// Quirk: a pixel buffer passed as `levels` (hal_TexAnimConvertFrame) is read as surface descriptions.
u8 __fastcall d3dtex_ConvertImage(const void* levels, u16 texture, u8** mip, const u8* palette, u32 alphaShift,
                                  const u8* colourKey)
{
    D3DTexRecord* t = g_d3dTextures[texture];
    hal_BlitSetInvertAlpha(g_d3d.invertAlpha);
    u16 srcW = t->srcW, srcH = t->srcH;
    u16 w = t->width, h = t->height;
    u8 ok = 1;
    for (s32 i = 0; i < t->mipCount; i++) {
        u8* dst = ((const SurfaceDesc*)levels)[i].surface;
        u32 flags = t->flags;
        const D3DTexFormat* e;
        switch (flags & HALTEXF_KIND_MASK) {
        case HALTEX_CI4:    // P4
            if (flags & HALTEXF_ALPHA) {
                e = Format(D3D_FMT_P8_ALPHA);
                BY_DEPTH(e, hal_BlitP4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, colourKey, 1);
                ok = 0;
            } else if (colourKey) {
                e = Format(D3D_FMT_P8_ALPHA);
                BY_DEPTH(e, hal_BlitP4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, colourKey, 0);
                ok = 0;
            } else {
                e = Format(D3D_FMT_P4);
                if ((e->flags & 7) == D3D_TEXKIND_P4) {
                    hal_BlitP4Copy(dst, w, h, mip[i], srcW, srcH, 0 /* the palette: not used */, 1);
                } else if ((e->flags & 7) == D3D_TEXKIND_P8) {
                    hal_BlitP4ToP8Keyed(dst, w, h, mip[i], srcW, srcH, palette, NULL);
                } else {
                    BY_DEPTH(e, hal_BlitP4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, NULL, 0);
                    ok = 0;
                }
            }
            break;
        case HALTEX_CI8:    // P8
            if (flags & HALTEXF_ALPHA) {
                e = Format(D3D_FMT_P8_KEYED);
                BY_DEPTH(e, hal_BlitP8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, colourKey, 1);
                ok = 0;
            } else if (colourKey) {
                e = Format(D3D_FMT_P8_KEYED);
                BY_DEPTH(e, hal_BlitP8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, colourKey, 0);
                ok = 0;
            } else {
                e = Format(D3D_FMT_P8);
                if ((e->flags & 7) == D3D_TEXKIND_P8) {
                    hal_BlitP8ToP8Keyed(dst, w, h, mip[i], srcW, srcH, palette, NULL);
                } else {
                    BY_DEPTH(e, hal_BlitP8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), palette, NULL, 0);
                    ok = 0;
                }
            }
            break;
        case HALTEX_RGBA16: // 1555
            if (flags & HALTEXF_ALPHAPLANE) {
                const BlitAlpha plane = { mip[i + 1], (u8)alphaShift };
                e = Format(D3D_FMT_RGB1555_ALPHA);
                BY_DEPTH(e, hal_Blit1555To)(dst, w, h, (const u16*)mip[i], srcW, srcH, FMT(e), NULL,
                                            (flags & HALTEXF_ALPHAPLANE4) ? 1 : 2, &plane);
            } else {
                e = Format(D3D_FMT_RGB1555);
                BY_DEPTH(e, hal_Blit1555To)(dst, w, h, (const u16*)mip[i], srcW, srcH, FMT(e), colourKey, 0, NULL);
            }
            break;
        case HALTEX_RGBA32: // RGB24 / RGBA32
            if (flags & HALTEXF_ALPHA) {
                e = Format(D3D_FMT_RGBA32);
                BY_DEPTH(e, hal_BlitRGBA32To)(dst, w, h, mip[i], srcW, srcH, FMT(e), 0);
            } else {
                e = Format(D3D_FMT_RGB24);
                BY_DEPTH(e, hal_BlitRGB24To)(dst, w, h, mip[i], srcW, srcH, FMT(e), colourKey);
            }
            break;
        case HALTEX_I4:     // I4 / IA44
            if (flags & HALTEXF_ALPHA) {
                e = Format(D3D_FMT_I4_ALPHA);
                if (IS_GREY(e))
                    (e->gBits == 4 ? hal_BlitIA44ToAI44 : hal_BlitIA44ToAI88)(dst, w, h, mip[i], srcW, srcH, 0);
                else
                    BY_DEPTH(e, hal_BlitIA44To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL);
            } else if (flags & HALTEXF_INTENSITY_A) {
                e = Format(D3D_FMT_I4_ALPHA);
                if (!IS_GREY(e))
                    BY_DEPTH(e, hal_BlitI4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL, 4);
                else if (e->gBits == 4)
                    hal_BlitI4ToAI44(dst, w, h, mip[i], srcW, srcH, NULL, 4);
                else
                    hal_BlitI4ToAI88(dst, w, h, mip[i], srcW, srcH, NULL, 0xc);
            } else if (flags & HALTEXF_ALPHAPLANE) {
                u32 mode = (flags & HALTEXF_ALPHAPLANE4) ? 1 : 2;
                const BlitAlpha plane = { mip[i + 1], (u8)alphaShift };
                e = Format(D3D_FMT_I4_ALPHA);
                if (!IS_GREY(e))
                    BY_DEPTH(e, hal_BlitI4AlphaPlaneTo)(dst, w, h, mip[i], srcW, srcH, FMT(e), mode, &plane);
                else if (e->gBits != 4)         // Quirk: nothing for an AI44 format
                    hal_BlitI4AlphaPlaneToAI88(dst, w, h, mip[i], srcW, srcH, mode, &plane);
            } else if (flags & HALTEXF_COLOURKEY) {
                e = Format(D3D_FMT_I4_ALPHA);
                if (!IS_GREY(e))
                    BY_DEPTH(e, hal_BlitI4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), colourKey, 0);
                else if (e->gBits == 4)
                    hal_BlitI4ToAI44(dst, w, h, mip[i], srcW, srcH, colourKey, 0);
                else
                    hal_BlitI4ToAI88(dst, w, h, mip[i], srcW, srcH, colourKey, 8);
            } else {
                e = Format(D3D_FMT_I4);
                if (!IS_GREY(e))
                    BY_DEPTH(e, hal_BlitI4To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL, 0);
                else if (e->gBits == 4)
                    hal_BlitI4ToAI44(dst, w, h, mip[i], srcW, srcH, NULL, e->aBits ? 4 : 0);
                else
                    hal_BlitI4ToAI88(dst, w, h, mip[i], srcW, srcH, NULL, e->aBits ? 0xc : 8);
            }
            break;
        case HALTEX_I8:     // I8 / IA88
            if (flags & HALTEXF_ALPHA) {
                e = Format(D3D_FMT_I8_ALPHA);
                if (IS_GREY(e))
                    (e->gBits == 4 ? hal_BlitIA88ToAI44 : hal_BlitIA88ToAI88)(dst, w, h, mip[i], srcW, srcH, 0);
                else
                    BY_DEPTH(e, hal_BlitIA88To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL);
            } else if (flags & HALTEXF_INTENSITY_A) {
                e = Format(D3D_FMT_I8_ALPHA);
                if (IS_GREY(e))
                    (e->gBits == 4 ? hal_BlitI8ToAI44 : hal_BlitI8ToAI88)(dst, w, h, mip[i], srcW, srcH, NULL, 4);
                else
                    BY_DEPTH(e, hal_BlitI8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL, 4);
            } else if (flags & HALTEXF_ALPHAPLANE) {
                u32 mode = (flags & HALTEXF_ALPHAPLANE4) ? 1 : 2;
                const BlitAlpha plane = { mip[i + 1], (u8)alphaShift };
                e = Format(D3D_FMT_I8_ALPHA);
                if (IS_GREY(e))
                    (e->gBits == 4 ? hal_BlitI8AlphaPlaneToAI44 : hal_BlitI8AlphaPlaneToAI88)(dst, w, h, mip[i], srcW,
                                                                                               srcH, mode, &plane);
                else
                    BY_DEPTH(e, hal_BlitI8AlphaPlaneTo)(dst, w, h, mip[i], srcW, srcH, FMT(e), mode, &plane);
            } else if (flags & HALTEXF_COLOURKEY) {
                e = Format(D3D_FMT_I8_ALPHA);
                if (IS_GREY(e))
                    (e->gBits == 4 ? hal_BlitI8ToAI44 : hal_BlitI8ToAI88)(dst, w, h, mip[i], srcW, srcH, colourKey, 0);
                else
                    BY_DEPTH(e, hal_BlitI8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), colourKey, 0);
            } else {
                e = Format(D3D_FMT_I8);
                if (!IS_GREY(e))
                    BY_DEPTH(e, hal_BlitI8To)(dst, w, h, mip[i], srcW, srcH, FMT(e), NULL, 0);
                else if (e->gBits == 4)
                    hal_BlitI8ToAI44(dst, w, h, mip[i], srcW, srcH, NULL, 0);
                else
                    hal_BlitI8ToAI88(dst, w, h, mip[i], srcW, srcH, NULL, e->aBits ? 4 : 0);
            }
            break;
        }
        w >>= 1;
        h >>= 1;
        srcW >>= 1;
        srcH >>= 1;
    }
    return ok;
}
RE_HOOK(0x0041ECC0, d3dtex_ConvertImage);
