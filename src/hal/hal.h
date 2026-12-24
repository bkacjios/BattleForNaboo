// HAL, Factor 5's renderer interface: math, display lists, scene, materials.
// ghidra: 20
#pragma once
#include "gsys/base.h"

// ---------------------------------------------------------------- math (hal_misc.c)

typedef struct HalVec3 {
    f32 x, y, z;
} HalVec3;

/* Quaternion stored w first: cos(a/2), then axis * sin(a/2). */
typedef struct HalQuat {
    f32 w, x, y, z;
} HalQuat;

/* Affine transform: 3x3 rotation m (row-major) and translation t. p' = m * p + t. */
typedef struct HalMatrix {
    f32     m[9];               /* +0x00 */
    HalVec3 t;                  /* +0x24 */
} HalMatrix;

/* 4x4 projection / clip matrix, row-major. */
typedef struct HalMatrix44 {
    f32 m[16];
} HalMatrix44;

/* Keyed spline: positions and ascending key times (hal_SplineEval). */
typedef struct HalSpline {
    u32            numKeys;
    const HalVec3 * keys;        /* +0x04 */
    const f32     * times;       /* +0x08 */
} HalSpline;

/* Camera view passed to hal_RenderView and hal_SphereInView. Partial. */
typedef struct HalView {
    struct HalNode * root;       /* +0x00 scene drawn in this view */
    struct HalLight * lights;    /* +0x04 */
    struct HalBitmap * overlays; /* +0x08 2D bitmaps over the scene */
    struct HalBitmap * bitmaps;  /* +0x0c 2D bitmaps behind the scene */
    s16 width;                  /* +0x10 */
    s16 height;                 /* +0x12 */
    s16 centerX;                /* +0x14 */
    s16 centerY;                /* +0x16 */
    f32 fovDeg;                 /* +0x18 */
    f32 zNear;                  /* +0x1c */
    f32 zFar;                   /* +0x20 */
    HalMatrix view;             /* +0x24 */
} HalView;

// ---------------------------------------------------------------- display list (hal.c)

typedef struct HalDLBlock {
    struct HalDLBlock * next;    /* +0x00 */
    struct HalDLBlock * prev;    /* +0x04 */
    u8 data[0x1000];            /* +0x08 commands; the last usable byte is data + 0xfff */
} HalDLBlock;

/* A block chain that is being built on its own (hal_DLChainAlloc). */
typedef struct HalDLChain {
    HalDLBlock * head;           /* +0x00 */
    HalDLBlock * tail;           /* +0x04 */
    u8 * data;                   /* +0x08 data of the tail block */
} HalDLChain;

/* Frame-buffer description filled by hal_LockFrameBuffer. */
typedef struct HalFrameBufferInfo {
    void * pixels;               /* +0x00 */
    u16  width;                 /* +0x04 */
    u16  height;                /* +0x06 */
    s32  pitch;                 /* +0x08 bytes */
    u32  type;                  /* +0x0c */
    u8   bpp;                   /* +0x10 */
    u8   rShift, rBits;         /* +0x11 */
    u8   gShift, gBits;         /* +0x13 */
    u8   bShift, bBits;         /* +0x15 */
    u8   aShift, aBits;         /* +0x17 */
} HalFrameBufferInfo;

/* Output of hal_GetFrameTiming, in seconds. */
typedef struct HalFrameTiming {
    f32 unk_00[3];
    f32 frameTime;              /* +0x0c */
    f32 renderTime;             /* +0x10 */
    f32 avgFrameTime;           /* +0x14 */
    f32 avgRenderTime;          /* +0x18 */
    f32 refreshPeriod;
    f32 flipTime;               /* +0x20 */
    f32 totalTime;              /* +0x24 since the last call */
} HalFrameTiming;

/* Called from the multimedia timer thread (hal_hook.c). */
typedef void (*HalHookFn)(void);

// ---------------------------------------------------------------- scene (hal_scene.c)

/* HalObject.flags; bits not listed are passed to the display list. */
enum {
    HALOBJ_FLOATVERTS = 0x00000001,
    HALOBJ_FLOATNORMALS = 0x00000002,
    HALOBJ_INSTANCE   = 0x00000004,     /* geometry belongs to HalObject.source */
    HALOBJ_CACHE      = 0x00000008,     /* keep the compiled display list */
    HALOBJ_CACHED     = 0x00000010,     /* the kept list is valid */
    HALOBJ_POINTFILTER = 0x00008000,
    HALOBJ_NOFOG      = 0x00010000,
    HALOBJ_NOZWRITE   = 0x00020000,
    HALOBJ_NOZTEST    = 0x00040000,
    HALOBJ_FIXEDDEPTH = 0x00080000,     /* drawn at fogDist */
    HALOBJ_UNLIT      = 0x00100000,
    HALOBJ_QUALITY_MASK = 0x01c00000,   /* index of g_halRenderModeByQuality, 0 = the default */
    HALOBJ_QUALITY_B_MASK = 0x0e000000, /* a second index; nothing found reads it */
    HALOBJ_SPRITES    = 0x40000000,
    HALOBJ_HEIGHTMAP  = 0x00000200,
    HALOBJ_PREBUILT   = 0x80000000,     /* solidDL is ready made */
    HALOBJ2_BUILT     = 0x20000000      /* HalObject.flags2: compiled this frame */
};

/* A part of a mesh object: packed polygon records.
 * Record: word 0 flags (HALPOLY_*); word 1 five 6-bit fields: the offsets in words from the record start to the texture
 * coordinates (s16 pairs, 1/4096), normal indices (u16), colours (u32) and vertex indices (u16), then the record's
 * length in words; word 2 >> 16 the material, byte 1 the extra vertex count of a strip. */
typedef struct HalMesh {
    struct HalMesh * next;       /* +0x00 */
    u32  unk_04;
    u32 * polys;                 /* +0x08 */
    u32  numPolys;              /* +0x0c */
} HalMesh;

enum {
    HALPOLY_TRANS     = 0x0002,
    HALPOLY_TEXTURED  = 0x0004,
    HALPOLY_QUAD      = 0x0008,
    HALPOLY_DECAL     = 0x0010,     /* in the colour mode bits: face normal, a colour per vertex */
    HALPOLY_SHADE     = 0x0030,     /* 0x10, 0x20 (if lit), 0x30 gouraud */
    HALPOLY_LIT       = 0x0040,
    HALPOLY_ONESIDED  = 0x0080,
    HALPOLY_SKIP      = 0x0100,
    HALPOLY_STRIP     = 0x0800,     /* a strip of quads */
    HALPOLY_UV_TIMES_8 = 0x1000     /* in the display list */
};

/* A flat shaded quad record. */
typedef struct HalQuad {
    u32  flags;                 /* +0x00 HALPOLY_* */
    u32  layout;                /* +0x04 0x0a0c9005 */
    u32  material;              /* +0x08 in the upper half */
    u16  index[4];              /* +0x0c */
    s16  uv[4][2];              /* +0x14 in 1/4096 */
    u8   rgba[4];               /* +0x24 */
} HalQuad;                      /* 0x28 */
RE_CHECK_LAYOUT(sizeof(HalQuad) == 0x28, "HalQuad");

/* HalSprite.flags */
enum {
    HALSPR_ROTATE    = 0x0001,      /* by angle */
    HALSPR_ALIGN     = 0x0002,      /* along the projected direction */
    HALSPR_TRANS     = 0x0100,
    HALSPR_OWNCOLOUR = 0x0200,
    HALSPR_ROT90     = 0x0400,      /* texture turned a quarter; also added to the angle unless HALSPR_ALIGN */
    HALSPR_FLIPU     = 0x0800,
    HALSPR_FLIPV     = 0x1000
};

/* A camera-facing sprite of a HALOBJ_SPRITES object. */
typedef struct HalSprite {
    struct HalSprite * next;     /* +0x00 */
    s16  pos[3];                /* +0x04 in 1/256 */
    u16  unk_0a;
    u16  flags;                 /* +0x0c */
    u16  material;              /* +0x0e */
    s16  dir[3];                /* +0x10 in 1/256, HALSPR_ALIGN */
    u16  unk_16;
    f32  angle;                 /* +0x18 degrees, HALSPR_ROTATE */
    f32  width;                 /* +0x1c */
    f32  height;                /* +0x20 */
    u16  pivotX;                /* +0x24 rotation centre from the middle, in 1/256 */
    u16  pivotY;                /* +0x26 */
    u32  rgba;                  /* +0x28 */
} HalSprite;

/* A sprite of a heightmap object: ground of the first game, here rain, snow and the sparks of the engines. */
typedef struct HalPoint {
    s16  pos[3];
    u8   size;                  /* +0x06 four times the entry of HalHeightmap.sizes */
    u8   colour;                /* +0x07 four times the entry of HalHeightmap.colours */
} HalPoint;

/* How it moves (DLOP_MOVE_POINTS). */
typedef struct HalPointState {
    u16  age;                   /* +0x00 in 1/4096 of its life */
    u16  rate;                  /* +0x02 of its age, for a second */
    u8   velocityA;             /* +0x04 entries of the cell's velocities */
    u8   velocityB;
    u8   unk_06[2];
} HalPointState;

/* 32 of them. */
typedef struct HalHeightCell {
    u32  enabled;               /* +0x00 a bit for each point */
    u32  unk_04;
    struct HalHeightCell * next; /* +0x08 */
    HalPointState * state;       /* +0x0c  DLOP_POINT_STATE */
    s16 (* velocityA)[4];        /* +0x10  DLOP_VELOCITY_A */
    s16 (* velocityB)[4];        /* +0x14  DLOP_VELOCITY_B */
    HalPoint points[32];        /* +0x18 */
} HalHeightCell;
RE_LAYOUT32(HalHeightCell, 0x118);

enum {
    HALHM_CELLS  = 0x0001,      /* drawn cell by cell */
    HALHM_MOVE = 0x0002,      /* with a second set of passes first */
    HALHM_WRAP   = 0x0008,      /* points that leave wrapBox come in on the other side */
    HALHM_COLOUR_BY_AGE = 0x0020,
    HALHM_SIZE_BY_AGE   = 0x0040,
    HALHM_VELOCITY_A    = 0x0380,   /* adds an entry of velocityA: by one of these */
    HALHM_A_BY_AGE      = 0x0080,
    HALHM_A_BY_STATE    = 0x0100,   /* HalPointState.velocityA */
    HALHM_A_BY_POINT    = 0x0200,
    HALHM_VELOCITY_B    = 0x1c00,   /* the same for velocityB */
    HALHM_B_BY_AGE      = 0x0400,
    HALHM_B_BY_STATE    = 0x0800,
    HALHM_B_BY_POINT    = 0x1000,
    HALHM_NO_AGE        = 0x2000,
    HALHM_RESPAWN       = 0x4000    /* old points begin again somewhere in respawnBox, else they are disabled */
};

/* Geometry of a HALOBJ_HEIGHTMAP object. */
typedef struct HalHeightmap {
    u32  flags;                 /* +0x00 HALHM_* */
    u16  material;              /* +0x04 */
    u16  size;                  /* +0x06 a multiple of 32 */
    f32  width;                 /* +0x08 of a point, in textures */
    f32  height;
    u8   rgba[4];               /* +0x10 alpha 0: not drawn */
    const u8 (* colours)[4];     /* +0x14 */
    const u16 (* sizes)[2];      /* +0x18 */
    u16  numColours;
    u16  numSizes;
    f32  maxWidth;              /* +0x20 on the screen */
    f32  maxHeight;
    HalHeightCell * cells;       /* +0x28 */
    f32  frameTime;             /* +0x2c */
    s16  velocity[4];           /* +0x30 of all points; the last is not used */
    s16  wrapBox[8];            /* +0x38 DLOP_WRAP_BOX: x, y, z minima, then sizes */
    s16  respawnBox[8];         /* +0x48 DLOP_RESPAWN_BOX: x, y, z masks, then offsets */
    u8   unk_58[8];
} HalHeightmap;
RE_LAYOUT32(HalHeightmap, 0x60);

/* Node of a sort bucket while a mesh is compiled. */
typedef struct HalSortNode {
    struct HalSortNode * next;
    const u32 * poly;
} HalSortNode;

/* HalObject.renderFlags */
enum {
    HALOBJR_COLOUR = 0x00000001,
    HALOBJR_UNLIT   = 0x00000008,
    HALOBJR_LATE   = 0x00000010,    /* opaque, but drawn after the translucent lists */
    HALOBJR_NO_VIEW_LIGHTS = 0x00000800
};

typedef struct HalObject {
    struct HalObject * next;     /* +0x00 */
    struct HalObject * source;   /* +0x04 for instances */
    u32  flags;                 /* +0x08 */
    u32  renderFlags;           /* +0x0c HALOBJR_* */
    struct HalLight * lights;    /* +0x10 */
    u32  colour;                /* +0x14 colour of HALOBJR_COLOUR */
    u32  unk_18;
    u32  unk_1c;
    void * prims;                /* +0x20 HalMesh, HalSprite or terrain data, by flags */
    void * verts;                /* +0x24 f32[3] with HALOBJ_FLOATVERTS, else s16[4] in 1/256 */
    void * normals;              /* +0x28 */
    u32  flags2;                /* +0x2c */
    u32  frameStamp;            /* +0x30 */
    u8  * solidDL;               /* +0x34 */
    u8  * transDL;               /* +0x38 */
    HalDLBlock * dlBlocks;       /* +0x3c */
    u32  unk_40;
    HalDLBlock * dlTail;         /* +0x44 */
    u16  numVerts;              /* +0x48 */
    u16  numNormals;            /* +0x4a */
    f32  fogDist;               /* +0x4c */
} HalObject;

/* The part of a scene node that is drawn. */
typedef struct HalNodeData {
    HalObject * objects;         /* +0x00 */
    HalMatrix local;            /* +0x04 node to parent */
} HalNodeData;

typedef struct HalNode {
    struct HalNode * next;       /* +0x00 */
    struct HalNode * prev;       /* +0x04 */
    struct HalNode * children;   /* +0x08 */
    HalNodeData * data;          /* +0x0c */
} HalNode;

/* Per view and frame: its ranges in the solid list and in the bitmap list. */
typedef struct HalViewRecord {
    u32 firstSolid;             /* +0x00 the view's setup list */
    u32 endSolid;               /* +0x04 */
    u16 overlayFirst;           /* +0x08 */
    u16 overlayEnd;             /* +0x0a */
    u16 bitmapFirst;            /* +0x0c */
    u16 bitmapEnd;              /* +0x0e */
} HalViewRecord;

/* A list of screen rectangles cleared with the border colour (hal_SetClearRectList); only the count is used. */
typedef struct ClearRectList {
    u32 count;
    s16 * rects;                 /* x0, y0, x1, y1 */
} ClearRectList;

/* HalBitmap.flags; bits 22-27 as in HalObject.flags. */
enum {
    HALBM_TRANS      = 0x0001,
    HALBM_COLOUR     = 0x0002,      /* use rgba[0] */
    HALBM_DEPTHWRITE = 0x0004,
    HALBM_DEPTHTEST  = 0x0008,
    HALBM_FREEPOS    = 0x0010,      /* a position and size per tile */
    HALBM_POINT      = 0x0020,
    HALBM_TILECOLOUR = 0x0040,
    HALBM_DROPSHADOW = 0x0080,      /* translucent only */
    HALBM_SHADOW     = 0x0100,      /* translucent only */
    HALBM_SHADOWFADE = 0x0200,      /* rgba[3].a = shadowAlpha * rgba[0].a, written to the bitmap */
    HALBM_TILEFADE   = 0x0800,      /* shadow alpha from the tile's colour */
    HALBM_UNSORTED   = 0x1000,      /* translucent, listed with the opaque bitmaps */
    HALBM_FLIPX      = 0x2000,
    HALBM_FLIPY      = 0x4000
};

typedef struct HalBitmap {
    struct HalBitmap * next;     /* +0x00 */
    u16  cols;                  /* +0x04 */
    u16  rows;                  /* +0x06 */
    u16 * tiles;                 /* +0x08 material per tile, top 2 bits: colour */
    s16 * positions;             /* +0x0c (x, y) per tile with HALBM_FREEPOS */
    u32  flags;                 /* +0x10 */
    f32  x;                     /* +0x14 from the view centre */
    f32  y;                     /* +0x18 */
    f32  depth;                 /* +0x1c */
    f32  scaleX;                /* +0x20 */
    f32  scaleY;                /* +0x24 */
    u8   rgba[4][4];            /* +0x28 rgba[3] is the shadow colour */
    s8   shadowDx;              /* +0x38 quarter pixels */
    s8   shadowDy;              /* +0x39 */
    u8   shadowAlpha;           /* +0x3a */
} HalBitmap;

/* A translucent bitmap's list in a depth bucket. */
typedef struct HalBitmapNode {
    struct HalBitmapNode * next;
    u8 * dl;
} HalBitmapNode;

/* The translucent lists of a view, by depth. */
typedef struct HalViewBuckets {
    struct HalTransEntry * trans[0x40]; /* +0x000 objects, two units each */
    HalBitmapNode * bitmaps[0x20];      /* +0x100 */
} HalViewBuckets;                /* 0x180 */

/* Opaque list entry. */
typedef struct HalSolidEntry {
    u8 * dl;                     /* +0x00 */
    HalMatrix * modelView;       /* +0x04 matrix pair in the frame's matrix pool */
    HalMatrix * viewToModel;     /* +0x08 */
    HalObject * object;          /* +0x0c */
} HalSolidEntry;

/* Translucent list entry, linked into one of 64 depth buckets of its view. */
typedef struct HalTransEntry {
    struct HalTransEntry * next; /* +0x00 */
    u8 * dl;                     /* +0x04 */
    HalMatrix * modelView;       /* +0x08 */
    HalMatrix * viewToModel;     /* +0x0c */
    HalObject * object;          /* +0x10 */
} HalTransEntry;

// ---------------------------------------------------------------- materials

/* HalMaterial.flags */
enum {
    HALMATF_TEXTURED = 1,
    HALMATF_USED     = 4        /* what the first material has, which has no texture */
};

typedef struct HalMaterial {
    u16  flags;                 /* +0x00 HALMATF_*, 0 = free */
    u16  texture;               /* +0x02 texture handle */
    u8   unk_04[0x10];
    char name[16];              /* +0x14 */
} HalMaterial;                  /* 0x24 */

/* HalTexInfo.flags: the kind of the pixels in the lowest bits. */
enum {
    HALTEX_CI4    = 0,          /* paletted */
    HALTEX_CI8    = 1,
    HALTEX_RGBA16 = 2,          /* 1555 */
    HALTEX_RGBA32 = 3,          /* RGB24 without HALTEXF_ALPHA */
    HALTEX_I4     = 4,          /* grey, with HALTEXF_ALPHA IA44 */
    HALTEX_I8     = 5,          /* grey, with HALTEXF_ALPHA IA88 */
    HALTEXF_KIND_MASK    = 0x00000007,
    HALTEXF_ENVMAP       = 0x00000040,  /* coordinates from the direction to g_d3dEnvCentre */
    HALTEXF_WRAP_V       = 0x01000000,  /* else clamped */
    HALTEXF_WRAP_U       = 0x02000000,
    HALTEXF_ALPHAPLANE8  = 0x04000000,  /* the alpha is an image of its own in the next mip */
    HALTEXF_ALPHAPLANE4  = 0x08000000,
    HALTEXF_SINGLELEVEL  = 0x10000000,  /* mipCount is not used */
    HALTEXF_INTENSITY_A  = 0x20000000,  /* I4 and I8: the grey is the alpha too */
    HALTEXF_COLOURKEY    = 0x40000000,
    HALTEXF_ALPHA        = 0x80000000,
    HALTEXF_ALPHAPLANE   = 0x0c000000,  /* either */
    HALTEXF_TRANSLUCENT  = 0xac000000   /* any alpha but the colour key */
};

/* Texture description given to hal_MaterialCreate. */
typedef struct HalTexInfo {
    u8  * mip[8];                /* +0x00 pixel data per level */
    u8  * palette;               /* +0x20 RGB triplets for the paletted kinds */
    char * name;                 /* +0x24 */
    u16  width;                 /* +0x28 */
    u16  height;                /* +0x2a */
    u8   mipCount;              /* +0x2c */
    u8   alphaPlaneShift;       /* +0x2d */
    u16  unk_2e;
    u32  flags;                 /* +0x30 HALTEX_*, HALTEXF_* */
    u32  colourKey;             /* +0x34 */
} HalTexInfo;

/* The same as files have it: an offset in the place of each pointer, 0 = none. A 32-bit build turns the offsets into
 * pointers in place, as the original does; others copy the record to a HalTexInfo (HalTexInfo_FromFile). */
typedef struct HalTexInfoFile {
    u32  mip[8];                /* +0x00 */
    u32  palette;               /* +0x20 */
    u32  name;                  /* +0x24 */
    u16  width;                 /* +0x28 */
    u16  height;                /* +0x2a */
    u8   mipCount;              /* +0x2c */
    u8   alphaPlaneShift;       /* +0x2d */
    u16  unk_2e;
    u32  flags;                 /* +0x30 */
    u32  colourKey;             /* +0x34 */
} HalTexInfoFile;

// ghidra: off
RE_LAYOUT(HalTexInfoFile, 0x38);
RE_LAYOUT32(HalTexInfo, 0x38);

/* Makes the description from a file record whose offsets count from `base`. Returns out. */
static inline HalTexInfo* HalTexInfo_FromFile(HalTexInfo* out, const HalTexInfoFile* file, void* base)
{
    u8* start = (u8*)base;
    for (int i = 0; i < 8; i++)
        out->mip[i] = file->mip[i] != 0 ? start + file->mip[i] : NULL;
    out->palette = file->palette != 0 ? start + file->palette : NULL;
    out->name = file->name != 0 ? (char*)start + file->name : NULL;
    out->width = file->width;
    out->height = file->height;
    out->mipCount = file->mipCount;
    out->alphaPlaneShift = file->alphaPlaneShift;
    out->unk_2e = file->unk_2e;
    out->flags = file->flags;
    out->colourKey = file->colourKey;
    return out;
}
// ghidra: on

/* A texture being rewritten in place (hal_TexAnimBegin). */
typedef struct HalTexLock {
    u16 matIdx;                 /* +0x00 */
    u8  ownsBuffer;             /* +0x02 hal allocated the shadow buffer */
    u8  unk_03;
    u16 texFlags;               /* +0x04 low 16 bits of the texture's flags */
    u8  colourKey[4];           /* +0x06 */
    u16 unk_0a;
    u32 bufferSize;             /* +0x0c texels, then the palette */
    u32 texIdx;                 /* +0x10 */
} HalTexLock;                   /* 0x14 */

// ---------------------------------------------------------------- debug text (hal_debug.c)

typedef struct HalDebugChar {
    s16  x, y;                  /* +0x00 pixels */
    char c;                     /* +0x04 */
    u8   pad_05;
} HalDebugChar;                 /* 0x06 */

// ---------------------------------------------------------------- lights (light.c)

/* HalLight.type */
enum {
    HALLIGHT_AMBIENT      = 0,
    HALLIGHT_DIRECTIONAL  = 1,
    HALLIGHT_POINT        = 2,
    HALLIGHT_RADIAL       = 3,  /* falls off with the square of the distance, up to a radius; no normals */
    HALLIGHT_RADIAL_UNLIT = 4   /* the same, without the vertex colours */
};

typedef struct HalLight {
    struct HalLight * next;      /* +0x00 */
    struct HalLight * prev;      /* +0x04 */
    u8   type;                  /* +0x08 HALLIGHT_* */
    u8   unk_09[3];
    HalVec3 pos;                /* +0x0c */
    HalVec3 dir;                /* +0x18 */
    HalVec3 color;              /* +0x24 */
    f32  range;                 /* +0x30 0 = no range limit (point); radius (radial) */
    HalVec3 xf;                 /* +0x34 direction (type 1) or position, in object space */
    f32  rangeXf;               /* +0x40 range in object space; squared radius for types 3 and 4 */
} HalLight;                     /* 0x44 */

// ghidra: off
/* Angle and length functions return in st0 with the precision the FPU has; keep it in C. */
#if defined(__i386__) || defined(RE_64)      // RE_64: a double
typedef long double x87;
typedef x87 x87_ret;
#else
typedef f32 x87_ret;
#endif

#ifdef __i386__
// A store to a float that the original reloads: keeps the compiler from using the unrounded register value.
static inline f32 hal_Rounded(long double v)
{
    volatile f32 s = (f32)v;
    return s;
}
#else
static inline f32 hal_Rounded(double v) { return (f32)v; }
#endif
// ghidra: on

// ghidra: off
x87_ret __stdcall Math_Asin(f32 x);
x87_ret __stdcall Math_Acos(f32 x);
x87_ret __stdcall Math_Atan2(f32 y, f32 x);
// ghidra: on
void __fastcall Mtx44_Perspective(HalMatrix44* out, f32 fovDeg, f32 aspect, f32 zNear, f32 zFar);
void __fastcall hal_MtxMul(const HalMatrix* a, const HalMatrix* b, HalMatrix* out);
void __fastcall hal_Mtx44MulMtx(const HalMatrix44* proj, const HalMatrix* m, HalMatrix44* out);
void __fastcall hal_MtxInverse(HalMatrix* out, const HalMatrix* in);
void __fastcall hal_MtxIdentity(HalMatrix* m);
// ghidra: off
void __thiscall hal_MtxAddTranslation(HalMatrix* m, f32 x, f32 y, f32 z);
void __thiscall hal_MtxSetTranslation(HalMatrix* m, f32 x, f32 y, f32 z);
void __thiscall hal_MtxPreScale(HalMatrix* m, f32 sx, f32 sy, f32 sz);
void __thiscall hal_MtxSetScale(HalMatrix* m, f32 sx, f32 sy, f32 sz);
// ghidra: on
void __fastcall hal_MtxRotateX(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotX(HalMatrix* m, f32 deg);
void __fastcall hal_MtxRotateY(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotY(HalMatrix* m, f32 deg);
void __fastcall hal_MtxRotateZ(HalMatrix* m, f32 deg);
void __fastcall hal_MtxSetRotZ(HalMatrix* m, f32 deg);
void __fastcall hal_MtxTransformPoint(const HalMatrix* m, const HalVec3* in, HalVec3* out);
void __fastcall hal_MtxRotateVector(const HalMatrix* m, const HalVec3* in, HalVec3* out);
// ghidra: off
x87_ret __fastcall hal_VecLength(const HalVec3* v);
x87_ret __fastcall hal_VecNormalize(HalVec3* v);
x87_ret __fastcall hal_VecNormalizeTo(HalVec3* out, const HalVec3* in);
x87_ret __fastcall hal_VecDot(const HalVec3* a, const HalVec3* b);
// ghidra: on
void __fastcall hal_VecCross(HalVec3* out, const HalVec3* a, const HalVec3* b);
// ghidra: off
x87_ret __fastcall hal_VecCross2D(const f32* a, const f32* b);
// ghidra: on
void __fastcall hal_QuatFromAxisIndex(HalQuat* q, u8 axis, f32 deg);
void __fastcall hal_QuatFromAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg);
void __fastcall hal_QuatFromUnitAxisAngle(HalQuat* q, const HalVec3* axis, f32 deg);
void __fastcall hal_QuatMul(const HalQuat* a, const HalQuat* b, HalQuat* out);
void __fastcall hal_QuatRotateVector(const HalQuat* q, const HalVec3* v, HalVec3* out);
void __fastcall hal_QuatToMtx(const HalQuat* q, HalMatrix* m);
void __fastcall hal_QuatFromMtx(const HalMatrix* m, HalQuat* q);
void __fastcall hal_QuatSlerp(const HalQuat* a, const HalQuat* b, f32 t, HalQuat* out);
void __fastcall hal_MtxMulQuat(HalMatrix* m, const HalQuat* q);
u32 __fastcall hal_SphereInView(const HalView* view, const HalMatrix* m, const HalVec3* center, f32 radius, f32* outDepth);
void __fastcall hal_SplineEval(const HalSpline* spline, HalVec3* out, f32 t);
void __fastcall hal_SplineSegment(const HalSpline* spline, int index, f32 t, HalVec3* out);
void __fastcall hal_Mtx44MulVec4(f32* out, const f32* mat, const f32* vec);

// ---------------------------------------------------------------- core (hal.c)

u8 __cdecl hal_SelectDriverType(void);
HalDLBlock* __cdecl hal_DLAllocBlock(void);
void __fastcall hal_DLFreeChain(HalDLBlock* block);
HalDLBlock* __fastcall hal_DLBlockFromData(u8* data);
void __fastcall hal_DLChainAlloc(HalDLChain* chain);
void __fastcall hal_DLAppendChain(const HalDLChain* chain);
void __cdecl hal_TimerStart(u32* stopwatch);
u32 __cdecl hal_TimerLap(u32* stopwatch);
void __cdecl hal_TimerStartRender(void);
void __cdecl hal_TimerStopRender(void);
void __cdecl hal_TimerStartFrame(void);
void __cdecl hal_TimerStopFrame(void);
void __cdecl hal_TimerStartFlip(void);
void __cdecl hal_TimerStopFlip(void);
void __cdecl hal_TimerStartTotal(void);
void __cdecl hal_TimerStopTotal(void);
void __cdecl hal_TimerReset(void);
u8 __fastcall hal_GetFrameTiming(HalFrameTiming* out);
void __cdecl hal_ClearTransBuckets(void);
void __cdecl hal_ResetFrameDL(void);
void __cdecl hal_ClearSortTables(void);
u8* __fastcall hal_EmitRenderMode(u8* dl, u32 objectFlags, const HalView* view);
u8 __fastcall hal_MaterialHasColourKey(u16 handle);
void __cdecl hal_FreeUncached(void);
void __cdecl hal_RenderLock(void);
void __cdecl hal_RenderUnlock(void);
void __stdcall hal_SetAspect(f32 aspect);
void __fastcall hal_SetFog(u32 r, u32 g, u32 b, f32 start, f32 end);
void __fastcall hal_SetFogColor(u32 r, u32 g, u32 b);
void __fastcall hal_EnableFog(u8 on);
void __fastcall hal_SetBorderColor(u8 r, u8 g, u8 b);
void __fastcall hal_SetBorderFlagA(u8 on);
void __fastcall hal_SetBorderFlagB(u8 on);
void __fastcall hal_SetBorderFlagC(u8 on);
u8 __fastcall hal_InitCommon(u16 width, u16 height, u32 colorDepth, u32 topBorder, u32 bottomBorder, u32 driverType);
void __cdecl hal_SetDefaultFog(void);
void __cdecl hal_CloseRenderSemaphore(void);
void __cdecl hal_CreateFBSemaphore(void);
void __cdecl hal_CloseFBSemaphore(void);
void __cdecl hal_FBLockWait(void);
void __cdecl hal_FBLockRelease(void);
u8 __fastcall hal_LockFrameBuffer(u8 back, HalFrameBufferInfo* info);
u8 __cdecl hal_UnlockFrameBuffer(void);

// ---------------------------------------------------------------- hooks, textures, materials (hal_tex.c)

u8 __fastcall hal_AddHook(HalHookFn fn);
void __fastcall hal_RemoveHook(HalHookFn fn);
void __cdecl hal_ClearHooks(void);
void __cdecl hal_HookInit(void);
void __cdecl hal_HookShutdown(void);
void __cdecl hal_TexInit(void);
void __cdecl hal_TexFreeAll(void);
void __fastcall hal_TexFree(u16 texture);
u16 __fastcall hal_TexCreate(u16 oldTexture, u8** mip, const u8* palette, u16 width, u16 height, u32 flags,
                             u8 mipCount, u8 alphaPlaneShift, u32* colourKey, char* name);
u16 __fastcall hal_PaletteCreate(u16 oldPalette, const u8* rgb, u32 kind, u32 unused);
u16 __fastcall hal_PaletteCreateNew(const u8* rgb, u8 entries, u32 unused, u32 unused2);
u16 __fastcall hal_PaletteReplace(u16 palette, const u8* rgb, u8 entries, u32 unused, u32 unused2);
u8 __fastcall hal_PaletteSetColours(u16 palette, const u8* rgb, u32 first, u32 count, u32 hasAlpha, u32 mode);
u8 __fastcall hal_PaletteGetColours(u16 palette, u8* rgb, u32 first, u32 count, u32 hasAlpha);
u8 __fastcall hal_TexRotatePalette(u16 palette, u8 first, u16 count, s8 dir);
void __fastcall hal_TexGetSize(u16 texture, u16* width, u16* height);
u8 __fastcall hal_TexCheckFlags(u16 texture, u16 flags);
u8 __fastcall hal_MaterialFree(u16 material);
u8 __cdecl hal_MaterialFreeAll(void);
u8 __fastcall hal_MaterialGetTexSize(u16 material, u16* width, u16* height);
u16 __fastcall hal_MaterialCreateAuto(const HalMaterial* desc, const HalTexInfo* tex, u32 unused);
u16 __fastcall hal_MaterialCreate(u32 index, HalMaterial* desc, const HalTexInfo* tex, u32 unused, u8 reuseTexture);
u16 __fastcall hal_MaterialReload(u32 index, HalMaterial* desc, const HalTexInfo* tex, u32 unused);
u16 __fastcall hal_MaterialFind(const char* name);
u8 __fastcall hal_TexAnimBegin(u16 material, HalTexLock* lock);
u8 __fastcall hal_TexAnimLockBuffer(u16 material, HalTexLock* lock, u8** buffer);
u8 __fastcall hal_TexAnimConvertFrame(HalTexLock* lock, u8** buffer, u8** mip, const u8* palette);
u8 __fastcall hal_TexAnimUpload(HalTexLock* lock, u8* frame);
u16 __fastcall hal_TexGetPalette(u16 material);
void* __fastcall hal_TexLockSurface(u16 material);
u8 __fastcall hal_TexUnlockSurface(u16 material);
void __fastcall hal_TexGetPixelFormat(u16 material, void* out);
u8* __fastcall hal_PaletteGetData(u16 palette);
u8 __fastcall hal_PaletteUpload(u16 palette);

// ---------------------------------------------------------------- debug text (hal_debug.c)

typedef struct HalDebugChar {
    s16  x, y;                  /* +0x00 pixels */
    char c;                     /* +0x04 */
    u8   pad_05;
} HalDebugChar;                 /* 0x06 */

// ---------------------------------------------------------------- lights (light.c)

void __fastcall light_SetVertexArrays(const void* verts, u32 numVerts, u8 vertsFloat, const void* normals,
                                      u8 normalsFloat);
void __fastcall light_SetMatrix(const HalMatrix* m);
void __cdecl light_InitPool(void);
void __cdecl light_FreeObjectLights(void);
void __fastcall light_Add(const HalLight* src, u8 viewLight);
void __cdecl light_TransformAll(void);
void __fastcall light_Transform(HalLight* light, const HalMatrix* m);
void __fastcall light_ShadeVertices(f32* out, const u16* vertexIdx, const u8* colors, const u16* normalIdx, u32 flags);

// ---------------------------------------------------------------- display-list state (hal_state.c)

u8* __fastcall hal_EmitMaterial(u8* dl, u16 material, u8 flags);
u8* __fastcall hal_EmitBlendOpaque(u8* dl, u32 objectFlags, u16 material, u8 materialFlags);
u8* __fastcall hal_EmitBlendTrans(u8* dl, u32 objectFlags, u16 material, u8 materialFlags);

// ---------------------------------------------------------------- scene (hal_scene.c)

void __fastcall hal_CompileObject(HalObject* obj);
HalSortNode* __cdecl hal_NextSortStamp(void);
u8* __fastcall hal_EmitSurface(u8* dl, u16 material, u32 objectFlags, u8 materialFlags);
u8* __fastcall hal_EmitSurfaceTrans(u8* dl, u16 material, u32 objectFlags, u8 materialFlags);
void __fastcall hal_ObjectBeginDL(HalObject* obj);
void __fastcall hal_ObjectStamp(HalObject* obj);
void __fastcall hal_SetFogDistance(const HalView* view, f32 distance);
void __fastcall hal_DrawObject(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* obj, const HalView* view);
void __fastcall hal_BuildObjectDL(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* geometry, HalObject* obj,
                                  const HalView* view);
void __fastcall hal_QueuePrebuiltObject(const HalMatrix* modelView, HalObject* obj, const HalView* view);
void __fastcall hal_BuildHeightmapDL(const HalMatrix* modelView, HalObject* obj, const HalView* view);
void __fastcall hal_BuildSpriteDL(const HalMatrix* modelView, HalObject* obj, const HalView* view);
u8* __fastcall hal_EmitSprite(u8* dl, const HalSprite* spr, const HalMatrix* modelView);
u8 __fastcall hal_DrawNodeList(HalNode* node, const HalMatrix* parentModelView, const HalMatrix* parentViewToModel,
                               const HalView* view);

// ---------------------------------------------------------------- frame (hal_frame.c)

void __fastcall hal_RenderView(HalView* view);
u8* __fastcall hal_EmitViewClear(u8* dl, u8 flagA, u8 flagB);
void __fastcall hal_DrawBitmapList(struct HalBitmap* list, const HalView* view, u8 overlay);
void __cdecl hal_FinishView(void);
void __cdecl hal_LinkFrameDL(void);
u8* __fastcall hal_EmitObjectLights(u8* dl, const HalObject* obj);
u8* __fastcall hal_EmitSolidEntry(u8* dl, u32 index, const HalObject* obj);
void __cdecl hal_TerminateFrameDL(void);
u8* __fastcall hal_EmitViewRectBars(u8* dl);
void __cdecl hal_BackendEndScene(void);
void __cdecl hal_EndFrame(void);

void __fastcall hal_EmitBitmap(HalBitmap* bm, const HalView* view);

// ---------------------------------------------------------------- mesh (hal_mesh.c)

void __fastcall hal_EmitPolygon(u8** dlp, const u32* poly, const u16* verts, const u16* normals, const u32* colours,
                                const s16* uvs, const HalObject* geometry, const HalView* view);
u32 __fastcall hal_EmitPolygonRecord(u8** dlp, const u32* poly, const HalObject* geometry, u32 prevFlags,
                                     const HalView* view);
void __fastcall hal_BuildMeshDL(HalMatrix* modelView, HalMatrix* viewToModel, HalObject* geometry, HalObject* obj,
                                const HalView* view, u8 queue);

u32 __fastcall hal_Crc32(const void* data, u32 size);
void __fastcall hal_DebugFontInit(u32 thread);
void __fastcall hal_DebugPutChar(s16 x, s16 y, char c);
void __fastcall hal_DebugSetCursor(s32 column, s32 row);
void __fastcall hal_DebugPrint(const char* s);
u8* __fastcall hal_EmitDebugText(u8* dl);
u8 __fastcall hal_CaptureScreen(u8** outPixels, u16* outW, u16* outH, u8* outBpp);
