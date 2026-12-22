// State of the DirectDraw 7 / Direct3D 7 back end.
// ghidra: 21
#pragma once
#include "hal/hal.h"

struct IDirectDraw7;
struct IDirectDrawSurface7;
struct IDirect3D7;
struct IDirect3DDevice7;
struct IDirectDrawPalette;
struct _DDPIXELFORMAT;

// Per texture record, one allocation for each entry of g_d3dTextures.
typedef struct D3DTexRecord {
    u32 flags;                  // +0x00 flags of the texture description
    u16 palIdx;                 // +0x04 0xffff = none
    u16 srcW;                   // +0x06 source size
    u16 srcH;                   // +0x08
    u8  unk_0a[0x26];
    u32 colourKey;              // +0x30
    u32 byteSize;               // +0x34 surface bytes
    struct IDirectDrawSurface7* surface;    // +0x38
    struct _DDPIXELFORMAT* pf;  // +0x3c
} D3DTexRecord;

// Palette slot of g_d3dPalettes.
typedef struct D3DPaletteRec {
    u8* rgb;                    // +0x00 RGB triplets, NULL = free
    struct IDirectDrawPalette* ddpal;       // +0x04 NULL for a software palette
    u16 count;                  // +0x08 16 or 256
    u16 pad_0a;
} D3DPaletteRec;

// Pixel format of a texture surface: type 1 PAL4, 2 PAL8, 4 RGB, 8 luminance.
typedef struct HalPixelFormatDesc {
    u32 type;                   // +0x00
    u8  bpp;                    // +0x04
    u8  rShift, rBits;          // +0x05
    u8  gShift, gBits;          // +0x07
    u8  bShift, bBits;          // +0x09
    u8  aShift, aBits;          // +0x0b
} HalPixelFormatDesc;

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
    u32 flags;                  // +0x114 1 fixed depth, 2 vsync, 4 cull, 8 fog, ...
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
    u8  unk_177;                // +0x177
    u8  unk_178;                // +0x178
    u8  vertexFog;              // +0x179 fog factor in the specular alpha
} D3DState;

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

// ghidra: off
_Static_assert(offsetof(D3DState, flags) == 0x114, "D3DState");
_Static_assert(offsetof(D3DState, vertexFog) == 0x179, "D3DState");
_Static_assert(offsetof(DDrawState, helCaps) == 0x5bc, "DDrawState");

#define g_d3d   RE_GLOBAL(0x0059E6C0, D3DState)
#define g_ddraw RE_GLOBAL(0x005906A0, DDrawState)

f32 __stdcall d3d_NormalizeZ(f32 z);
void __fastcall d3d_ApplyFog(void);
void d3d_Flip(void);
void d3d_ReleaseDevice(void);
RE_FUNC(0x0041E220, u8, __fastcall, d3d_SetMode, (s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync));
RE_FUNC(0x004188B0, void, __fastcall, d3d_ReportError, (const char* what, s32 hr));

_Static_assert(offsetof(D3DTexRecord, pf) == 0x3c, "D3DTexRecord");
_Static_assert(sizeof(D3DPaletteRec) == 0xc, "D3DPaletteRec");

#define g_d3dTextures RE_ARRAY(0x00594920, D3DTexRecord*)     // [0x800]
#define g_d3dPalettes RE_ARRAY(0x005983E0, D3DPaletteRec)     // [0x800]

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
