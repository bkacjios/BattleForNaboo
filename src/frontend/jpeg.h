// The game's own decoder for baseline JPEG files, a tile at a time.
// ghidra: 61
#pragma once
#include "hal/hal.h"

enum {
    JPEG_BIAS_R      = 0x01,        /* JpegConfig.bias[0..2] are used */
    JPEG_BIAS_G      = 0x02,
    JPEG_BIAS_B      = 0x04,
    JPEG_COEFFS      = 0x08,        /* JpegConfig.coeffs are used */
    JPEG_ANYSIZE     = 0x10,        /* the size need not be a multiple of the tile's */
    JPEG_SCALE       = 0x20         /* scaled down: the image is srcTileW / tileW times as large */
};

enum { JPEG_RGB555 = 2, JPEG_GREY4 = 4, JPEG_GREY8 = 5 };

/* Written to JpegDec_Create's err. */
typedef enum JpegError {
    JPEG_OK = 0, JPEG_ERR_NOTJFIF = 3, JPEG_ERR_VERSION = 4, JPEG_ERR_NOTBASELINE = 5, JPEG_ERR_MEMORY = 6,
    JPEG_ERR_THUMBNAIL = 7, JPEG_ERR_JFIFSIZE = 8, JPEG_ERR_QUANTID = 9, JPEG_ERR_PRECISION = 0xa, JPEG_ERR_MARKER = 0xb,
    JPEG_ERR_COMPONENTS = 0xc, JPEG_ERR_HUFFID = 0xd, JPEG_ERR_SCAN = 0xe, JPEG_ERR_NOTABLE = 0xf, JPEG_ERR_HUFFTABLE = 0x10,
    JPEG_ERR_BLOCKS = 0x11, JPEG_ERR_CONFIG = 0x12, JPEG_ERR_COMPONENTID = 0x13, JPEG_ERR_SIZE = 0x15, JPEG_ERR_MODE = 0x16
} JpegError;

typedef struct JpegConfig {
    u8  tileW;                      /* +0x00 */
    u8  tileH;                      /* +0x01 */
    u8  flags;                      /* +0x02 */
    u8  mode;                       /* +0x03 JPEG_RGB555, JPEG_GREY4 or JPEG_GREY8 */
    u8  srcTileW;                   /* +0x04 with JPEG_SCALE */
    u8  srcTileH;                   /* +0x05 */
    u8  allocFlags;                 /* +0x06 0 or 4 */
    u8  unk_07;
    s16 bias[3];                    /* +0x08 added to R, G, B: -256..256 */
    u16 unk_0e;
    f32 coeffs[4];                  /* +0x10 Cr to R, Cb to B, Cr to G, Cb to G */
} JpegConfig;                       /* 0x20 */

typedef struct JpegHuff {
    const u8* P32 counts;               /* +0x00 of codes by length - 1, in the file */
    u8* P32  sizes;                     /* +0x04 length by symbol, 0 behind the last */
    s32* P32 codes;                     /* +0x08 by symbol */
    s16  numValues;                 /* +0x0c */
    const u8* P32 values;               /* +0x10 in the file */
    s32  maxCode[18];               /* +0x14 by length, -1 = none */
    s32  offset[18];                /* +0x5c by length: from a code to its symbol */
    s32  count;                     /* +0xa4 */
} JpegHuff;                         /* 0xa8 */

typedef struct JpegComp {
    u8   id;                        /* +0x00 */
    u8   h, v;                      /* +0x01 sampling factors */
    u8   quant;                     /* +0x03 table */
    u8   dcTable, acTable;          /* +0x04 */
    s16  dc;                        /* +0x06 the last block's */
    s32  width, height;             /* +0x08 pixels */
    u8* P32  pixels;                    /* +0x10 the rows of the current tiles */
    s32  blocksH, blocksV;          /* +0x14 per MCU */
    s32  blocks;                    /* +0x1c */
    s32  mcuWidth;                  /* +0x20 pixels */
    s32  mcuRows, mcuCols;          /* +0x24 */
} JpegComp;                         /* 0x2c */

typedef struct JpegDec {
    JpegConfig cfg;
    u8* P32  file;                      /* +0x20 */
    const u8* P32 cursor;               /* +0x24 */
    const u8* P32 scan;                 /* +0x28 start of the image data */
    u16  width, height;             /* +0x2c */
    u16  stepX, stepY;              /* +0x30 pixels of the image per tile */
    u16  bits;                      /* +0x34 */
    u16  bitsLeft;                  /* +0x36 */
    u8   huffMask;                  /* +0x38 tables that are there */
    u8   quantMask;                 /* +0x39 */
    u8   sampH, sampV;              /* +0x3a the largest */
    u8   numComps;                  /* +0x3c */
    u8   atEnd;                     /* +0x3d */
    u8* P32  clamp;                     /* +0x40 -0x100..0x47f to 0..255 */
    u8* P32  clamp5;                    /* +0x44 the same / 8, not used */
    JpegHuff huff[4];               /* +0x48 DC 0, AC 0, DC 1, AC 1 */
    f32  quant[4][64];              /* +0x2e8 */
    JpegComp comps[3];              /* +0x6e8 */
    s16* P32 blocks[16];                /* +0x76c the coefficients of an MCU */
    u8   blockComp[16];             /* +0x7ac */
    u16  mcuCols;                   /* +0x7bc */
    u16  blocksPerMcu;              /* +0x7be */
    u16  mcuRows;                   /* +0x7c0 */
    u16  rowsDone;                  /* +0x7c2 MCU rows */
    u16  mcuHeight;                 /* +0x7c4 pixels */
    s32* P32 crToR;                     /* +0x7c8 [256], also below */
    s32* P32 cbToB;                     /* +0x7cc */
    s32* P32 crToG;                     /* +0x7d0 16.16 */
    s32* P32 cbToG;                     /* +0x7d4 16.16 */
    u16  x, y;                      /* +0x7d8 of the next tile */
    u16  writeRow;                  /* +0x7dc in the components' pixels */
    u16  decodedRows;               /* +0x7de */
    u8   carry[2048][3];            /* +0x7e0 rounding errors handed on to the tile's other pixels */
} JpegDec;                          /* 0x1fe0 */

JpegDec* __fastcall JpegDec_Create(const char* name, const JpegConfig* cfg, u8* err);
u8 __fastcall JpegDec_Init(JpegDec* d, const JpegConfig* cfg);
void __fastcall JpegDec_Free(JpegDec* d);
u8 __fastcall JpegDec_FindJfif(JpegDec* d);
u8 __fastcall JpegDec_ParseSOF(JpegDec* d);
u8 __fastcall JpegDec_ParseDQT(JpegDec* d);
u8 __fastcall JpegDec_ParseDHT(JpegDec* d);
u8 __fastcall JpegDec_ParseSOS(JpegDec* d);
void __fastcall JpegDec_AllocBlocks(JpegDec* d);
void __fastcall JpegDec_BuildRangeLimit(JpegDec* d);
u8 __fastcall JpegDec_ComputeMcus(JpegDec* d);
u8 __fastcall JpegDec_BuildHuffSizes(JpegDec* d, u8 table, const u8* counts);
u8 __fastcall JpegDec_BuildHuffCodes(JpegDec* d, u8 table);
u8 __fastcall JpegDec_BuildHuffLookup(JpegDec* d, u8 table);
void __fastcall JpegDec_InitIdctTables(JpegDec* d);
u8 __fastcall JpegDec_DecodeStrip(JpegDec* d, void* dest, u8 swapped);
u32 __fastcall JpegDec_DecodeMcuRow(JpegDec* d);
void __fastcall JpegDec_Idct8x8(JpegDec* d, u8 comp, const s16* coeffs, s32 x, s32 row);
void __fastcall JpegDec_DecodeBlock(JpegDec* d, u8 comp, s16* out);
s32 __fastcall JpegDec_GetBit(JpegDec* d);
s32 __fastcall JpegDec_DecodeHuff(JpegDec* d, u8 table);
