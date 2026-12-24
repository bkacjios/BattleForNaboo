// State of the DirectDraw 7 / Direct3D 7 back end.
// ghidra: 21
#pragma once
#include "hal/hal.h"
#include "hal/hal_dl.h"
#include "gsys/gsys.h"

struct IDirectDraw7;
struct IDirectDrawSurface7;
struct IDirect3D7;
struct IDirect3DDevice7;
struct IDirectDrawPalette;
struct _GUID;
struct _DDSURFACEDESC2;
struct _DDPIXELFORMAT;

// Per texture record, one allocation for each entry of g_d3dTextures.
typedef struct D3DTexRecord {
    u32 flags;                  // +0x00 flags of the texture description
    u16 palIdx;                 // +0x04 0xffff = none
    u16 srcW;                   // +0x06 source size
    u16 srcH;                   // +0x08
    u16 width;                  // +0x0a surface size
    u16 height;                 // +0x0c
    u16 unk_0e;
    f32 uScale[2];              // +0x10 [0] point sampling, [1] linear
    f32 vScale[2];              // +0x18
    f32 uOffset[2];             // +0x20
    f32 vOffset[2];             // +0x28
    u32 colourKey;              // +0x30
    u32 byteSize;               // +0x34 surface bytes
    struct IDirectDrawSurface7* surface;    // +0x38
    struct _DDPIXELFORMAT* pf;  // +0x3c
    u8  mipCount;               // +0x40
    char name[0x23];            // +0x41
} D3DTexRecord;                 // 0x64

// A texture format the device offers.
typedef struct D3DTexFormat {
    u32 flags;                  // +0x00 kind (D3D_TEXKIND_*) in bits 0-2, bit 31: has alpha
    u8  rShift, rBits;          // +0x04 channel positions (luminance formats: grey in the green pair)
    u8  gShift, gBits;
    u8  bShift, bBits;
    u8  aShift, aBits;
    u32 pf[8];                  // +0x0c DDPIXELFORMAT
} D3DTexFormat;                 // 0x2c

enum {
    D3D_TEXKIND_P4, D3D_TEXKIND_P8, D3D_TEXKIND_RGB16, D3D_TEXKIND_RGB32, D3D_TEXKIND_UNUSED,
    D3D_TEXKIND_LUMINANCE,
    D3D_MAX_TEXFORMATS = 16
};

// Which format a texture gets, by the kind of its source image and whether it has transparency.
enum {
    D3D_FMT_I8, D3D_FMT_I4_ALPHA, D3D_FMT_P8, D3D_FMT_P8_ALPHA, D3D_FMT_RGB24, D3D_FMT_RGB1555, D3D_FMT_I8_ALPHA,
    D3D_FMT_P8_KEYED, D3D_FMT_P4, D3D_FMT_I4, D3D_FMT_RGBA32, D3D_FMT_RGB1555_ALPHA,
    D3D_FMT_COUNT
};

// Palette slot of g_d3dPalettes.
typedef struct D3DPaletteRec {
    u8* rgb;                    // +0x00 RGB triplets, NULL = free
    struct IDirectDrawPalette* ddpal;       // +0x04 NULL for a software palette
    u16 count;                  // +0x08 16 or 256
    u16 pad_0a;
} D3DPaletteRec;

// Pixel format of a texture surface.
typedef struct HalPixelFormatDesc {
    u32 type;                   // +0x00 HAL_TEXFORM_*
    u8  bpp;                    // +0x04
    u8  rShift, rBits;          // +0x05
    u8  gShift, gBits;          // +0x07
    u8  bShift, bBits;          // +0x09
    u8  aShift, aBits;          // +0x0b
} HalPixelFormatDesc;

// HalPixelFormatDesc.type
enum { HAL_TEXFORM_PAL4 = 1, HAL_TEXFORM_PAL8 = 2, HAL_TEXFORM_RGBA = 4, HAL_TEXFORM_GRAY = 8 };

// D3DState.flags
enum {
    D3D_FLAG_FIXED_DEPTH = 0x01,    // DLRM_FIXED_DEPTH
    D3D_FLAG_VSYNC       = 0x02,
    D3D_FLAG_CULL        = 0x04,
    D3D_FLAG_FOG         = 0x08,    // DLRM_FOG
    D3D_FLAG_SORT_PASS   = 0x10,    // DLOP_SORT_PASS; nothing reads it
    D3D_FLAG_KEY_BLEND   = 0x20,    // alpha blending is on for a texture with a colour key
    D3D_FLAG_LINEAR      = 0x40,    // not DLRM_POINT
    D3D_FLAG_Z_AS_SCREEN = 0x80     // the depth buffer must have as many bits as the screen
};

// Back end state at 0x0059E6C0.
typedef struct D3DState {
    s16 width;                  // +0x000 display width; -1 = no mode set
    s16 height;                 // +0x002 visible height
    s16 modeHeight;             // +0x004 height plus the top and bottom borders
    u8  bpp;                    // +0x006
    u8  pad_007;
    u32 zBufferDepth;           // +0x008
    s16 borderTop;              // +0x00c
    s16 borderBottom;           // +0x00e
    u8  useZBuffer;             // +0x010
    u8  lightingOn;             // +0x011
    u8  unk_12[2];
    struct IDirectDrawSurface7* primary;    // +0x014
    struct IDirectDrawSurface7* backBuffer; // +0x018
    struct IDirectDrawSurface7* zBuffer;    // +0x01c
    struct IDirect3D7* d3d;                 // +0x020
    struct IDirect3DDevice7* device;        // +0x024
    u8  caps[0xec];             // +0x028 D3DDEVICEDESC7
    u32 flags;                  // +0x114 D3D_FLAG_*
    u8* clipVerts;              // +0x118 0x50000 bytes
    u8* tlVerts;                // +0x11c 0x40000 bytes
    f32 zFar;                   // +0x120
    f32 zNear;                  // +0x124
    f32 fixedRhw;               // +0x128
    f32 fixedZ;                 // +0x12c
    f32 fogStart;               // +0x130
    f32 fogEnd;                 // +0x134
    f32 fogStartZ;              // +0x138
    f32 fogEndZ;                // +0x13c
    f32 fogScale;               // +0x140 255 / (fogEndZ - fogStartZ)
    u32 flatColor;              // +0x144
    u32 numVerts;               // +0x148
    HalMaterial* material;      // +0x14c
    struct D3DTexRecord* texture;   // +0x150
    f32 uOffset;                // +0x154
    f32 vOffset;                // +0x158
    f32 uScale;                 // +0x15c
    f32 vScale;                 // +0x160
    f32 screenX;                // +0x164 viewport centre
    f32 screenY;                // +0x168
    f32 halfWidth;              // +0x16c
    f32 halfHeight;             // +0x170
    u8  invertAlpha;            // +0x174
    u8  noAdditive;             // +0x175
    u8  useAlphaTest;           // +0x176
    u8  mipFilter;              // +0x177 the device can filter between mip levels
    u8  trilinear;              // +0x178 and linearly
    u8  vertexFog;              // +0x179 fog factor in the specular alpha
    u8  uvQuirkMode;            // +0x17a
    u8  modulate[4];            // +0x17b R, G, B, A of DLOP_MODULATE
} D3DState;                     // 0x180

// Entry of the mode lists of a VideoDeviceList.
typedef struct D3DDisplayMode {
    u16 width;                  // +0x00
    u16 height;                 // +0x02
    u8  bpp;                    // +0x04
    u8  pad_05;
} D3DDisplayMode;               // 0x06

enum { D3D_MAX_MODES = 32 };

// DirectDraw state at 0x005906A0.
typedef struct DDrawState {
    struct IDirectDraw7* dd;    // +0x000
    u32 deviceGuid[4];          // +0x004
    u8  useGuid;                // +0x014
    u8  pad_015[3];
    u8  ident[0x428];           // +0x018 DDDEVICEIDENTIFIER2
    u32 driverCaps[0x17c / 4];  // +0x440 DDCAPS
    u32 helCaps[0x17c / 4];     // +0x5bc DDCAPS
} DDrawState;

// Screen vertex (D3DTLVERTEX, FVF 0x1c4).
typedef struct D3DTLVert {
    f32 x, y, z, rhw;
    u32 color;                  // +0x10 B, G, R, A in memory
    u32 specular;               // +0x14 the alpha byte is the vertex fog factor
    f32 tu, tv;
} D3DTLVert;                    // 0x20

// Vertex in clip space (D3DState.clipVerts).
typedef struct D3DClipVert {
    f32 x, y, z, w;             // +0x00
    f32 u, v;                   // +0x10 texture coordinates before the texture's scale
    f32 ndcX, ndcY;             // +0x18 x / w, y / w
    f32 invW;                   // +0x20
    u8  code;                   // +0x24 outside: 1 z > 1, 2 x > w, 4 -x > w, 8 y > w, 0x10 -y > w, 0x20 z < 0
    u8  pad_25[3];
} D3DClipVert;                  // 0x28

// Primitive commands of the display list. flags are HALPOLY_* (plus 0x1000: coordinates times 8).
typedef struct D3DCmdTriG {
    u32 op;
    u32 flags;                  // +0x04
    u16 v[3];                   // +0x08 vertices
    u16 n[3];                   // +0x0e normals
    u32 rgba[3];                // +0x14
} D3DCmdTriG;                   // 0x20

typedef struct D3DCmdTriGT {
    D3DCmdTriG tri;
    f32 uv[3][2];               // +0x20
} D3DCmdTriGT;                  // 0x38

typedef struct D3DCmdTriFT {
    u32 op;
    u32 flags;
    u16 v[3];
    u16 n;                      // +0x0e
    u32 rgba;                   // +0x10
    f32 uv[3][2];               // +0x14
} D3DCmdTriFT;                  // 0x2c

typedef struct D3DCmdQuadG {
    u32 op;
    u32 flags;
    u16 v[4];                   // +0x08
    u16 n[4];                   // +0x10
    u32 rgba[4];                // +0x18
} D3DCmdQuadG;                  // 0x28

typedef struct D3DCmdQuadGT {
    D3DCmdQuadG quad;
    f32 uv[4][2];               // +0x28
} D3DCmdQuadGT;                 // 0x48

typedef struct D3DCmdQuadF {
    u16 op;
    u16 n;                      // +0x02
    u32 flags;
    u16 v[4];                   // +0x08
    u32 rgba;                   // +0x10
} D3DCmdQuadF;                  // 0x14

typedef struct D3DCmdQuadFT {
    D3DCmdQuadF quad;
    f32 uv[4][2];               // +0x14
} D3DCmdQuadFT;                 // 0x34

// ghidra: off
RE_CHECK_LAYOUT(sizeof(D3DClipVert) == 0x28, "D3DClipVert");
RE_CHECK_LAYOUT(sizeof(D3DCmdTriGT) == 0x38, "D3DCmdTriGT");
RE_CHECK_LAYOUT(sizeof(D3DCmdTriFT) == 0x2c, "D3DCmdTriFT");
RE_CHECK_LAYOUT(sizeof(D3DCmdQuadGT) == 0x48, "D3DCmdQuadGT");
RE_CHECK_LAYOUT(sizeof(D3DCmdQuadFT) == 0x34, "D3DCmdQuadFT");
RE_CHECK_LAYOUT32(offsetof(D3DState, flags) == 0x114, "D3DState");
RE_CHECK_LAYOUT32(offsetof(D3DState, vertexFog) == 0x179, "D3DState");
RE_CHECK_LAYOUT32(offsetof(DDrawState, helCaps) == 0x5bc, "DDrawState");

RE_VAR(0x0059E6C0, D3DState, g_d3d);
RE_VAR(0x005906A0, DDrawState, g_ddraw);
#define g_d3dModulate g_d3d.modulate
#define g_d3dMaxTextureWidth  RE_AT(g_d3d.caps + 0x84, u32)      // dwMaxTextureWidth, 0 = no limit
#define g_d3dMaxTextureHeight RE_AT(g_d3d.caps + 0x88, u32)
#define g_ddrawVendorId       RE_AT(g_ddraw.ident + 0x408, u32)  // dwVendorId

// What the display list and the game set for the whole back end.
RE_VAR(0x0059E848, const void*, g_d3dPointState);        // DLOP_POINT_STATE
RE_VAR(0x0059E858, const HalVec3*, g_d3dEnvCentre);     // of the environment map (hal_SetEnvMapCentre)
#define g_d3dEnvScale RE_GLOBAL(0x0059E85C, f32)

// d3d.c
f32 __stdcall d3d_NormalizeZ(f32 z);
void __fastcall d3d_SetFogColor(u8 r, u8 g, u8 b);
void __stdcall d3d_SetFogRange(f32 start, f32 end);
void __fastcall d3d_ApplyFog(void);
void d3d_Flip(void);
void d3d_ReleaseDevice(void);
u8 __fastcall d3d_Init(u16 width, u16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync, u32 unused);
void d3d_Shutdown(void);
void d3d_Suspend(void);
void d3d_Resume(void);
u8 __stdcall d3d_SetGamma(f32 gamma);
u8 __fastcall d3d_LockFrameBuffer(u8 back, HalFrameBufferInfo* info);
u8 d3d_UnlockFrameBuffer(void);
void __fastcall d3d_SetDepthState(u8 zTest, u8 zWrite);
void d3d_AlphaBlendOff(void);
void d3d_AlphaBlendOn(void);
void d3d_BeginFrame(void);
void d3d_EndScene(void);
u32 d3d_GetVendorQuirk(void);

// d3d_mode.c
// ghidra: off
s32 __fastcall d3d_EnumerateDevices(VideoDeviceList* list);
s32 __stdcall d3d_EnumDeviceCallback(struct _GUID* guid, char* desc, char* name, VideoDeviceList* list, void* monitor);
// ghidra: on
s32 __stdcall d3d_EnumModeCallback(const struct _DDSURFACEDESC2* desc, u8* count);
u8 __fastcall d3d_SetMode(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync);

// d3d_convert.c

// A separate alpha plane.
typedef struct BlitAlpha {
    const u8* plane;
    u32 log2Scale;              // +0x04
} BlitAlpha;
u8 __fastcall d3dtex_ConvertImage(const void* levels, u16 texture, u8** mip, const u8* palette, u32 alphaShift,
                                  const u8* colourKey);

// d3d_blit.c
void __fastcall hal_BlitSetInvertAlpha(u8 invert);
// ghidra: off
void* __fastcall hal_BlitI4AlphaPlaneToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitI4ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags);
void* __fastcall hal_BlitI4To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 flags);
void* __fastcall hal_BlitI4To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 flags);
void* __fastcall hal_BlitI8To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 flags);
void* __fastcall hal_BlitI8To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 flags);
void* __fastcall hal_BlitI4AlphaPlaneTo16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitI4AlphaPlaneTo32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitI8AlphaPlaneToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitI8AlphaPlaneToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitIA88ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused);
void* __fastcall hal_BlitIA44ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused);
void* __fastcall hal_BlitIA88ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused);
void* __fastcall hal_BlitI4ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags);
void* __fastcall hal_BlitIA44ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused);
void* __fastcall hal_BlitI8ToAI88(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags);
void* __fastcall hal_BlitI8ToAI44(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* keyIndex, u32 flags);
void* __fastcall hal_BlitI8AlphaPlaneTo16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitI8AlphaPlaneTo32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitIA44To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_BlitIA44To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_BlitIA88To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_BlitIA88To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_BlitRGB24To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_BlitRGB24To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB);
void* __fastcall hal_Blit1555To16(u8* dst, u16 dstW, u16 dstH, const u16* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_Blit1555To32(u8* dst, u16 dstW, u16 dstH, const u16* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* keyRGB, u32 planeMode, const BlitAlpha* alpha);
void* __fastcall hal_BlitRGB24ToARGB8332(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH);
void* __fastcall hal_BlitRGBA32To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 unused);
void* __fastcall hal_BlitRGBA32To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, u32 unused);
void* __fastcall hal_BlitP4To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha);
void* __fastcall hal_BlitP4To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha);
void* __fastcall hal_BlitP8To16(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha);
void* __fastcall hal_BlitP8To32(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u8 rShift, u8 rBits, u8 gShift, u8 gBits, u8 bShift, u8 bBits, u8 aShift, u8 aBits, const u8* palette, const u8* keyRGB, u8 paletteHasAlpha);
void* __fastcall hal_BlitP4ToAP88PalAlpha(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGBA, u32 unused);
void* __fastcall hal_BlitP8ToAP88PalAlpha(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGBA, u32 unused);
void* __fastcall hal_BlitP8ToP8Keyed(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGB, const u8* keyRGB);
void* __fastcall hal_BlitP4ToP8Keyed(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, const u8* paletteRGB, const u8* keyRGB);
void* __fastcall hal_BlitP4Copy(u8* dst, u16 dstW, u16 dstH, const u8* src, u16 srcW, u16 srcH, u32 unused, u8 swapNibbles);
// ghidra: on

// d3d_texture.c (textures)
void d3dtex_Init(void);
u16 __fastcall d3dtex_CreateTexture(u16 oldTexture, u8** mip, const u8* palette, u16 width, u16 height, u32 flags,
                                    u8 mipCount, u8 alphaPlaneShift, u32* colourKey, char* name);
struct _DDPIXELFORMAT* __fastcall d3dtex_ChooseFormat(u16* width, u16* height, struct _DDPIXELFORMAT* pfOut,
                                                      f32* uScale, f32* vScale, f32* uOffset, f32* vOffset,
                                                      u32* byteSize, D3DTexRecord* t);
void d3dtex_SelectUVQuirkMode(void);
s32 __stdcall d3dtex_EnumFormatCallback(struct _DDPIXELFORMAT* pf, void* context);
void __fastcall d3dtex_ScoreFormat(s32* bestIndex, s32* bestSum, s32* bestMax, s32 index, u8 r, u8 g, u8 b, u8 a);

// d3d_error.c
void __fastcall d3d_ReportError(const char* what, s32 hr);

// d3d_exec.c
// ghidra: off
s32 __thiscall d3d_SetProjection(struct IDirect3DDevice7* device, f32 nearV, f32 farV);
// ghidra: on
u8 d3d_IsRenderReady(void);
void __fastcall d3d_DrawFrameDL(u8* dl);
u8 __fastcall d3d_ExecuteDL(u8* dl);
void __fastcall d3d_SetViewport(u8* cmd);
void __fastcall d3d_ClearBorders(u16 x0, u16 y0, u16 x1, u16 y1);
void __fastcall d3d_Clear(const u8* cmd);

// d3d_data.c
void d3d_UpdateParticles(const DLCmdMovePoints* cmd, u32* age);         // display list command 0x61
struct IDirectDrawPalette* __fastcall d3dtex_GetDDPalette(u16 palette);
u32 __fastcall d3dtex_GetFlags(u16 texture);
u8 d3d_IsAlphaTestSupported(void);

// ghidra: off
RE_CHECK_LAYOUT32(offsetof(D3DTexRecord, pf) == 0x3c, "D3DTexRecord");
RE_CHECK_LAYOUT32(sizeof(D3DPaletteRec) == 0xc, "D3DPaletteRec");

RE_VAR(0x00594920, D3DTexRecord* [0x800], g_d3dTextures);
RE_VAR(0x005983E0, D3DPaletteRec[0x800], g_d3dPalettes);
// ghidra: on

// draw and clip (d3d_draw.c)
void __cdecl d3d_TransformVertices(const void* verts, u32 count, u8 isFloat);
void __cdecl d3d_ProjectVertex(D3DTLVert* out, D3DClipVert* c);
void __fastcall d3d_DrawRect2D(const u8* rgba, u8 useDepth, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1,
                               f32 v1, f32 z, f32 rhw);
void __fastcall d3d_DrawTriangle(u32 i0, u32 i1, u32 i2, u8 textured, u8 gouraud);
void __fastcall d3d_DrawQuad(u32 i0, u32 i1, u32 i2, u32 i3, u8 textured, u8 gouraud);
void __fastcall d3d_ClipTriangle(u8 textured, u8 gouraud);
void __fastcall d3d_SetVertexColors(D3DTLVert** verts, const u8* rgba, u32 flags, const u16* vertexIdx,
                                    const u16* normalIdx);
void __fastcall d3d_SetFlatColor(const u8* rgba, u32 flags, const u16* vertexIdx, const u16* normalIdx);
void __fastcall d3d_OpTriG(const D3DCmdTriG* cmd);
void __fastcall d3d_OpTriGT(const D3DCmdTriGT* cmd);
void __fastcall d3d_OpTriFT(const D3DCmdTriFT* cmd);
void __fastcall d3d_OpQuadG(const D3DCmdQuadG* cmd);
void __fastcall d3d_OpQuadGT(const D3DCmdQuadGT* cmd);
void __fastcall d3d_OpQuadF(const D3DCmdQuadF* cmd);
void __fastcall d3d_OpQuadFT(const D3DCmdQuadFT* cmd);

void __fastcall d3dtex_MaskToShiftBits(u8* outShift, u8* outBits, u32 mask);
u8* __fastcall d3dtex_GetPaletteData(u16 palette);
void __fastcall d3dtex_FreePalette(u16 palette);
void __fastcall d3dtex_UploadPalette(u16 palette);
void __fastcall d3dtex_UploadPaletteEntries(u16 palette, u16 count);
u8 __fastcall d3dtex_CopyPaletteRange(u8* dst, const u8* src, u8 first, u16 end, u8 hasAlpha, u32 mode);
u8 __fastcall d3dtex_SetPaletteColours(u16 palette, const u8* rgb, u8 first, u16 end, u8 hasAlpha, u32 mode);
u16 __fastcall d3dtex_CreatePalette(u16 palette, const u8* rgb, u16 count);
u16 __fastcall d3dtex_CreateSoftPalette(u16 palette, const u8* rgb, u16 count);
u8 __fastcall d3dtex_GetPaletteColours(u16 palette, u8* rgb, u8 first, u16 end, u8 hasAlpha);
u8 __fastcall d3dtex_RotatePalette(u16 palette, u8 first, u16 count, s8 dir);
u16 __fastcall d3dtex_GetPaletteIndex(u16 texture);
void __fastcall d3dtex_FreeTexture(u16 texture);
void __fastcall d3dtex_GetSize(u16 texture, u16* width, u16* height);
u8 __fastcall d3dtex_FlagsEqual(u16 texture, u16 flags);
void __fastcall d3dtex_TexAnimBeginLock(u16 texture, HalTexLock* lock);
void __fastcall d3dtex_TexAnimReadBack(u8* dst, HalTexLock* lock);
void __fastcall d3dtex_TexAnimUnlock(HalTexLock* lock, u8* src);
void* __fastcall d3dtex_LockSurface(u16 texture);
void __fastcall d3dtex_UnlockSurface(u16 texture);
void __fastcall d3dtex_GetPixelFormatDesc(u16 texture, HalPixelFormatDesc* out);
void d3dtex_FreeAll(void);
u32 d3d_GetVendorQuirk(void);
u8 d3d_IsAlphaTestSupported(void);
void __fastcall d3d_SetDepthState(u8 zTest, u8 zWrite);
void d3d_AlphaBlendOff(void);
void d3d_AlphaBlendOn(void);
// ghidra: on
