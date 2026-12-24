// The JPEG decoder: headers, Huffman codes, inverse transform, and tiles of 15 bit colour (with the rounding errors
// spread) or of 4 or 8 bit grey. If JpegDec_Create fails, what it has allocated is never freed.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/jpeg.h"
#include "main/hal_helper.h"

#include <stddef.h>
#include <string.h>

RE_CHECK_LAYOUT(sizeof(JpegConfig) == 0x20, "JpegConfig");
RE_CHECK_LAYOUT32(sizeof(JpegHuff) == 0xa8 && sizeof(JpegComp) == 0x2c, "jpeg");
RE_CHECK_LAYOUT32(offsetof(JpegDec, quant) == 0x2e8 && offsetof(JpegDec, blocks) == 0x76c, "JpegDec");
RE_CHECK_LAYOUT32(offsetof(JpegDec, carry) == 0x7e0 && sizeof(JpegDec) == 0x1fe0, "JpegDec");

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

#define g_JpegZigzag    RE_ARRAY(0x0051B3E8, const u8)          // [64]; a broken file reads up to 15 more
#define g_JpegScale     RE_ARRAY(0x0051B438, const double)      // [8] factors of the transform by row and column

#define READ_BE16(p)    ((u16)((p)[0] << 8 | (p)[1]))

JpegDec* __fastcall JpegDec_Create(const char* name, const JpegConfig* cfg, u8* err)
{
    JpegDec* d = gsys_malloc(sizeof(JpegDec), 0);
    if (d == NULL) {
        *err = JPEG_ERR_MEMORY;
        return NULL;
    }
    memset(d, 0, sizeof(JpegDec));
    u8 code = JpegDec_Init(d, cfg);
    if (code != JPEG_OK) {
        *err = code;
        return NULL;
    }
    d->file = Data_LoadResourceEx(name, 0);
    if (d->file == NULL) {
        *err = JPEG_ERR_MEMORY;
        return NULL;
    }
    JpegDec_AllocBlocks(d);
    d->cursor = d->file;
    while (*d->cursor++ == 0xff) {
        while (*d->cursor == 0xff)
            d->cursor++;
        u8 marker = *d->cursor++;
        switch (marker) {
        case 0xd8:
            code = JpegDec_FindJfif(d);
            break;
        case 0xc0:
            code = JpegDec_ParseSOF(d);
            break;
        case 0xdb:
            code = JpegDec_ParseDQT(d);
            break;
        case 0xc4:
            code = JpegDec_ParseDHT(d);
            break;
        case 0xfe: {
            u32 length = READ_BE16(d->cursor);
            d->cursor += 2;
            d->cursor += length - 2;
            break;
        }
        case 0xda:
            code = JpegDec_ParseSOS(d);
            if (code == JPEG_OK) {
                d->scan = d->cursor;
                *err = JPEG_OK;
                return d;
            }
            break;
        case 0xc1: case 0xc2: case 0xc3: case 0xc5: case 0xc6: case 0xc7: case 0xc8: case 0xc9: case 0xca: case 0xcb:
        case 0xcd: case 0xce: case 0xcf:
            code = JPEG_ERR_NOTBASELINE;
            break;
        default:
            code = JPEG_ERR_MARKER;
            break;
        }
        if (code != JPEG_OK) {
            *err = code;
            return NULL;
        }
    }
    *err = JPEG_ERR_NOTJFIF;
    return NULL;
}
RE_HOOK(0x004AAEB0, JpegDec_Create);

static void FreeTable(void* table)
{
    if (table != NULL)
        gsys_free(table);
}

static void FreeClamp(u8** table)
{
    if (*table != NULL) {
        *table -= 0x100;
        gsys_free(*table);
    }
}

// Also starts an open image again with other settings.
u8 __fastcall JpegDec_Init(JpegDec* d, const JpegConfig* cfg)
{
    hal_MemCopy(&d->cfg, cfg, sizeof(JpegConfig));
    for (s32 i = 0; i < 3; i++)
        if ((d->cfg.flags & (1 << i)) && (d->cfg.bias[i] < -0x100 || d->cfg.bias[i] > 0x100))
            return JPEG_ERR_CONFIG;
    if (d->cfg.allocFlags != 0 && d->cfg.allocFlags != 4)
        return JPEG_ERR_CONFIG;
    FreeClamp(&d->clamp);
    FreeClamp(&d->clamp5);
    JpegDec_BuildRangeLimit(d);
    FreeTable(d->crToR);
    FreeTable(d->cbToB);
    FreeTable(d->crToG);
    FreeTable(d->cbToG);
    JpegDec_InitIdctTables(d);
    if (d->cfg.mode != JPEG_RGB555 && d->cfg.mode != JPEG_GREY4 && d->cfg.mode != JPEG_GREY8)
        return JPEG_ERR_MODE;
    d->bitsLeft = 0;
    d->cursor = d->scan;
    d->writeRow = 0;
    d->decodedRows = 0;
    d->rowsDone = 0;
    d->x = 0;
    d->y = 0;
    d->atEnd = 0;
    return JPEG_OK;
}
RE_HOOK(0x004AB160, JpegDec_Init);

void __fastcall JpegDec_Free(JpegDec* d)
{
    if (d != NULL) {
        for (s32 i = 0; i < 4; i++) {
            if (d->huffMask & (1 << i)) {
                gsys_free(d->huff[i].sizes);
                gsys_free(d->huff[i].codes);
            }
        }
        for (s32 i = 0; i < 3; i++)
            FreeTable(d->comps[i].pixels);
        FreeTable(d->blocks[0]);
        FreeClamp(&d->clamp);
        FreeClamp(&d->clamp5);
        FreeTable(d->crToR);
        FreeTable(d->cbToB);
        FreeTable(d->crToG);
        FreeTable(d->cbToG);
        FreeTable(d->file);
    }
    gsys_free(d);
}
RE_HOOK(0x004AB2F0, JpegDec_Free);

// The APP0 segment has to be the first: JFIF 1.01 without a thumbnail.
u8 __fastcall JpegDec_FindJfif(JpegDec* d)
{
    static const u8 marker[2] = { 0xff, 0xe0 };
    static const u8 id[5] = { 'J', 'F', 'I', 'F', 0 };
    for (u32 i = 0; i < 2; i++)
        if (*d->cursor++ != marker[i])
            return JPEG_ERR_NOTJFIF;
    u16 length = READ_BE16(d->cursor);
    d->cursor += 2;
    for (u32 i = 0; i < 5; i++)
        if (*d->cursor++ != id[i])
            return JPEG_ERR_NOTJFIF;
    u16 version = READ_BE16(d->cursor);
    d->cursor += 2;
    if (version != 0x101)
        return JPEG_ERR_VERSION;
    d->cursor += 5;
    u8 width = *d->cursor++;
    u8 height = *d->cursor++;
    if (width != 0 || height != 0)
        return JPEG_ERR_THUMBNAIL;
    return d->cursor - d->file == length + 4 ? JPEG_OK : JPEG_ERR_JFIFSIZE;
}
RE_HOOK(0x004AB430, JpegDec_FindJfif);

u8 __fastcall JpegDec_ParseSOF(JpegDec* d)
{
    d->cursor += 2;
    if (*d->cursor++ != 8)
        return JPEG_ERR_PRECISION;
    d->height = READ_BE16(d->cursor);
    d->cursor += 2;
    d->width = READ_BE16(d->cursor);
    d->cursor += 2;
    if ((d->cfg.flags & JPEG_ANYSIZE) == 0 && (d->width % d->cfg.tileW != 0 || d->height % d->cfg.tileH != 0))
        return JPEG_ERR_SIZE;
    d->numComps = *d->cursor++;
    if (d->numComps != 3 && d->numComps != 1)
        return JPEG_ERR_COMPONENTS;
    for (u8 i = 0; i < d->numComps; i++) {
        JpegComp* c = &d->comps[i];
        c->id = *d->cursor++;
        if (c->id != i + 1)
            return JPEG_ERR_COMPONENTID;
        u8 sampling = *d->cursor++;
        c->h = sampling >> 4;
        c->v = sampling & 0xf;
        c->quant = *d->cursor++;
    }
    d->sampH = 1;
    d->sampV = 1;
    for (u8 i = 0; i < d->numComps; i++) {
        if (d->sampH <= d->comps[i].h)
            d->sampH = d->comps[i].h;
        if (d->sampV <= d->comps[i].v)
            d->sampV = d->comps[i].v;
    }
    s32 rows = (d->sampV * 8 + d->height - 1) / (d->sampV * 8);
    d->mcuHeight = (rows + d->height - 1) / rows;
    for (u8 i = 0; i < d->numComps; i++) {
        JpegComp* c = &d->comps[i];
        c->width = (c->h * d->width + d->sampH - 1) / d->sampH;
        c->height = (c->v * d->height + d->sampV - 1) / d->sampV;
    }
    return JPEG_OK;
}
RE_HOOK(0x004AB560, JpegDec_ParseSOF);

u8 __fastcall JpegDec_ParseDQT(JpegDec* d)
{
    u16 left = READ_BE16(d->cursor) - 2;
    d->cursor += 2;
    do {
        u8 table = *d->cursor++;
        if (table >= 4)
            return JPEG_ERR_QUANTID;
        f32 raw[64];
        for (s32 i = 0; i < 64; i++)
            raw[g_JpegZigzag[i]] = *d->cursor++;
        d->quantMask |= 1 << table;
        for (s32 row = 0; row < 8; row++)
            for (s32 col = 0; col < 8; col++)
                d->quant[table][row * 8 + col] = hal_Rounded((long double)raw[row * 8 + col] * g_JpegScale[col]
                                                             * g_JpegScale[row]);
        left -= 65;
    } while (left != 0);
    return JPEG_OK;
}
RE_HOOK(0x004AB7D0, JpegDec_ParseDQT);

// Quirk: never ends for a table of 256 symbols or more.
u8 __fastcall JpegDec_ParseDHT(JpegDec* d)
{
    u16 left = READ_BE16(d->cursor) - 2;
    d->cursor += 2;
    do {
        u8 info = *d->cursor++;
        const u8* counts = d->cursor;
        if (info >> 4 > 1 || (info & 0xf) >= 2)
            return JPEG_ERR_HUFFID;
        u8 table = (info & 0xf) * 2 + (info >> 4);
        u16 total = 0;
        for (s32 i = 0; i < 16; i++)
            total += *d->cursor++;
        JpegHuff* h = &d->huff[table];
        h->counts = counts;
        h->values = d->cursor;
        h->numValues = total;
#ifdef RE_FIXES
        d->cursor += total;
#else
        for (u8 i = 0; i < total; i++)
            d->cursor++;
#endif
        u8 code = JpegDec_BuildHuffSizes(d, table, counts);
        if (code == JPEG_OK)
            code = JpegDec_BuildHuffCodes(d, table);
        if (code != JPEG_OK)
            return code;
        JpegDec_BuildHuffLookup(d, table);
        d->huffMask |= 1 << table;
        left -= total + 17;
    } while (left != 0);
    return JPEG_OK;
}
RE_HOOK(0x004AB930, JpegDec_ParseDHT);

// Quirk: looks for the tables "dc" and "ac + 1", but 2 * dc and 2 * ac + 1 are used.
u8 __fastcall JpegDec_ParseSOS(JpegDec* d)
{
    d->cursor += 2;
    u8 count = *d->cursor++;
    if (count != d->numComps)
        return JPEG_ERR_COMPONENTS;
    for (u8 i = 0; i < count; i++) {
        JpegComp* c = &d->comps[i];
        if (*d->cursor++ != i + 1)
            return JPEG_ERR_SCAN;
        u8 tables = *d->cursor++;
        c->dcTable = tables >> 4;
        c->acTable = tables & 0xf;
        if ((d->huffMask & (1 << c->dcTable)) == 0 || (d->huffMask & (1 << (c->acTable + 1))) == 0)
            return JPEG_ERR_NOTABLE;
        d->stepX = d->cfg.tileW;
        d->stepY = d->cfg.tileH;
        if (d->cfg.flags & JPEG_SCALE) {
            d->stepX = d->width * d->cfg.tileW / d->cfg.srcTileW;
            d->stepY = d->height * d->cfg.tileH / d->cfg.srcTileH;
        }
        // Whole MCU rows, and one more if a tile does not end with one.
        u16 rows = (d->stepY + d->mcuHeight - 1) / d->mcuHeight + (d->stepY % d->mcuHeight != 0);
        rows *= d->mcuHeight;
        rows >>= (d->sampV - c->v) & 0x1f;
        c->pixels = gsys_malloc(rows * (u16)c->width, d->cfg.allocFlags);
    }
    u8 first = *d->cursor++;
    u8 last = *d->cursor++;
    u8 approx = *d->cursor++;
    if (first != 0 || last != 63 || approx != 0)
        return JPEG_ERR_SCAN;
    return JpegDec_ComputeMcus(d);
}
RE_HOOK(0x004ABAA0, JpegDec_ParseSOS);

void __fastcall JpegDec_AllocBlocks(JpegDec* d)
{
    s16* block = gsys_malloc(16 * 64 * sizeof(s16), d->cfg.allocFlags);
    for (s32 i = 0; i < 16; i++)
        d->blocks[i] = block + i * 64;
}
RE_HOOK(0x004ABD10, JpegDec_AllocBlocks);

// Quirk: the table made first is never freed.
void __fastcall JpegDec_BuildRangeLimit(JpegDec* d)
{
    u8* table = gsys_malloc(0x580, d->cfg.allocFlags);
    memset(table, 0, 0x580);
    d->clamp = table + 0x100;
    for (s32 i = 0; i <= 0xff; i++)
        d->clamp[i] = i;
    memset(table + 0x200, 0xff, 0x180);
    hal_MemCopy(table + 0x500, d->clamp, 0x80);
    d->clamp5 = gsys_malloc(0x580, d->cfg.allocFlags);
    hal_MemCopy(d->clamp5, table, 0x580);
    for (s32 i = 0; i < 0x580; i++)
        d->clamp5[i] >>= 3;
    d->clamp5 += 0x100;
}
RE_HOOK(0x004ABD50, JpegDec_BuildRangeLimit);

u8 __fastcall JpegDec_ComputeMcus(JpegDec* d)
{
    const s32 mcuW = d->sampH * 8, mcuH = d->sampV * 8;
    d->mcuCols = (d->width + mcuW - 1) / mcuW;
    d->mcuRows = (d->height + mcuH - 1) / mcuH;
    d->blocksPerMcu = 0;
    for (u32 i = 0; i < d->numComps; i++) {
        JpegComp* c = &d->comps[i];
        c->mcuCols = (d->width * c->h + mcuW - 1) / mcuW;
        c->blocksH = c->h;
        c->blocksV = c->v;
        c->mcuRows = (d->height * c->v + mcuH - 1) / mcuH;
        c->mcuWidth = c->blocksH * 8;
        c->blocks = c->blocksV * c->blocksH;
        if (d->blocksPerMcu + c->blocks > 16)
            return JPEG_ERR_BLOCKS;
        for (s32 n = c->blocks; n > 0; n--)
            d->blockComp[d->blocksPerMcu++] = i;
        c->dc = 0;
    }
    return JPEG_OK;
}
RE_HOOK(0x004ABE30, JpegDec_ComputeMcus);

u8 __fastcall JpegDec_BuildHuffSizes(JpegDec* d, u8 table, const u8* counts)
{
    s32 total = 0;
    for (s32 length = 1; length <= 16; length++) {
        if (counts[length - 1] + total > 0x100)
            return JPEG_ERR_HUFFTABLE;
        total += counts[length - 1];
    }
    JpegHuff* h = &d->huff[table];
    h->sizes = gsys_malloc(total + 1, d->cfg.allocFlags);
    if (h->sizes == NULL)
        return JPEG_ERR_MEMORY;
    s32 symbol = 0;
    for (s32 length = 1; length <= 16; length++)
        for (s32 n = counts[length - 1]; n != 0; n--)
            h->sizes[symbol++] = length;
    h->sizes[symbol] = 0;
    h->count = symbol;
    return JPEG_OK;
}
RE_HOOK(0x004ABFB0, JpegDec_BuildHuffSizes);

u8 __fastcall JpegDec_BuildHuffCodes(JpegDec* d, u8 table)
{
    JpegHuff* h = &d->huff[table];
    s32 symbol = 0, code = 0;
    for (s32 length = h->sizes[0]; h->sizes[symbol] != 0; length++) {
        for (; h->sizes[symbol] == length; symbol++)
            code++;
        if (code >= 1 << length)
            return JPEG_ERR_HUFFTABLE;
        code <<= 1;
    }
    h->codes = gsys_malloc(symbol * sizeof(s32), d->cfg.allocFlags);
    if (h->codes == NULL)
        return JPEG_ERR_MEMORY;
    symbol = 0;
    code = 0;
    for (s32 length = h->sizes[0]; h->sizes[symbol] != 0; length++) {
        for (; h->sizes[symbol] == length; symbol++)
            h->codes[symbol] = code++;
        code <<= 1;
    }
    return JPEG_OK;
}
RE_HOOK(0x004AC0A0, JpegDec_BuildHuffCodes);

// Quirk: the check of the DC symbols includes the byte behind the last; the caller ignores the result.
u8 __fastcall JpegDec_BuildHuffLookup(JpegDec* d, u8 table)
{
    JpegHuff* h = &d->huff[table];
    s32 symbol = 0;
    for (s32 length = 1; length <= 16; length++) {
        if (h->counts[length - 1] != 0) {
            h->offset[length] = symbol - h->codes[symbol];
            symbol += h->counts[length - 1];
            h->maxCode[length] = h->codes[symbol - 1];
        } else {
            h->maxCode[length] = -1;
            h->offset[length] = -1;
        }
    }
    h->maxCode[17] = 0xfffff;
    if ((table & 1) == 0)
        for (u32 i = 0; i <= (u32)h->count; i++)
            if (h->values[i] > 15)
                return JPEG_ERR_HUFFTABLE;
    return JPEG_OK;
}
RE_HOOK(0x004AC1B0, JpegDec_BuildHuffLookup);

static s32 ToFixed(f32 value)
{
    return (s32)(long long)((long double)value * 65536.0f + 0.5f);
}

void __fastcall JpegDec_InitIdctTables(JpegDec* d)
{
    static const f32 standard[4] = { 1.402f, 1.772f, 0.71414f, 0.34414f };
    const f32* coeffs = d->cfg.flags & JPEG_COEFFS ? d->cfg.coeffs : standard;
    d->crToR = gsys_malloc(256 * sizeof(s32), d->cfg.allocFlags);
    d->cbToB = gsys_malloc(256 * sizeof(s32), d->cfg.allocFlags);
    d->crToG = gsys_malloc(256 * sizeof(s32), d->cfg.allocFlags);
    d->cbToG = gsys_malloc(256 * sizeof(s32), d->cfg.allocFlags);
    const u32 crR = ToFixed(coeffs[0]), cbB = ToFixed(coeffs[1]), crG = ToFixed(coeffs[2]), cbG = ToFixed(coeffs[3]);
    for (s32 i = 0; i < 256; i++) {
        const u32 v = i - 128;
        d->crToR[i] = (s32)(crR * v + 0x8000) >> 16;
        d->cbToB[i] = (s32)(cbB * v + 0x8000) >> 16;
        d->crToG[i] = -(crG * v);
        d->cbToG[i] = 0x8000 - cbG * v;
    }
}
RE_HOOK(0x004AC280, JpegDec_InitIdctTables);

// To the neighbour that is averaged in: odd positions take the next, even ones the last.
static s32 Neighbour(u32 position)
{
    return position & 1 ? 1 : -1;
}

static void AddCarry(u8* carry, const s32 error[3], s32 factor, s32 shift)
{
    for (s32 i = 0; i < 3; i++)
        carry[i] += error[i] * factor >> shift;
}

static void ConvertColour(JpegDec* d, u16* out, u8 swapped)
{
    const u8* limits[3];
    for (s32 i = 0; i < 3; i++)
        limits[i] = d->cfg.flags & (1 << i) ? d->clamp + d->cfg.bias[i] : d->clamp;
    const s32 pitch = d->comps[0].width, chromaPitch = d->comps[1].width;
    const s32 tileW = d->cfg.tileW, tileH = d->cfg.tileH;
    const u8 shiftX = d->sampH - d->comps[1].h, shiftY = d->sampV - d->comps[1].v;
    const u8* luma = d->comps[0].pixels;
    const u8* cbs = d->comps[1].pixels;
    const u8* crs = d->comps[2].pixels;
    memset(d->carry, 0, sizeof(d->carry));
    s32 index = 0;
    for (s32 y = 0; y < tileH; y++) {
        const s32 stepY = y != 0 && y != tileH - 1 ? Neighbour(y) * chromaPitch : 0;
        for (s32 x = 0; x < tileW; x++, index++) {
            u16 px = x + d->x, py = y;
            if (d->cfg.flags & JPEG_SCALE) {
                px = d->width * x / d->cfg.srcTileW + d->x;
                py = d->height * y / d->cfg.srcTileH;
            }
            const s32 lum = luma[py * pitch + px];
            const s32 at = (py >> (shiftY & 0x1f)) * chromaPitch + (px >> (shiftX & 0x1f));
            const s32 beside = at + (px != 0 && px < d->width - 1 ? Neighbour(x) : 0);
            const s32 cb = (cbs[at] * 10 + cbs[beside] * 3 + cbs[beside + stepY] * 3) >> 4;
            const s32 cr = (crs[at] * 10 + crs[beside] * 3 + crs[beside + stepY] * 3) >> 4;

            u8* carry = d->carry[y * tileW + x];
            const s32 r = limits[0][limits[0][d->crToR[cr] + lum] + carry[0]];
            const s32 g = limits[1][limits[1][((d->crToG[cr] + d->cbToG[cb]) >> 16) + lum] + carry[1]];
            const s32 b = limits[2][limits[2][d->cbToB[cb] + lum] + carry[2]];
            if (swapped)
                out[index ^ (y & 1) << 1] = (r & 0xf8) << 8 | (g & 0xf8) << 3 | (b >> 2 & 0xfe);
            else
                out[index] = (r & 0xf8) << 7 | (g & 0xf8) << 2 | b >> 3;

            const s32 error[3] = { r & 7, g & 7, b & 7 };
            u8* next = carry;
            if (x != tileW - 1) {
                next = carry + 3;
                AddCarry(next, error, 1, 1);
            }
            if (y != tileH - 1) {
                u8* below = d->carry[(y + 1) * tileW + x];
                if (x != 0) {
                    // Quirk: green and blue go to the pixel on the right again, only red below to the left.
                    below[-3] += error[0] * 3 >> 4;
                    next[1] += error[1] * 3 >> 4;
                    next[2] += error[2] * 3 >> 4;
                }
                AddCarry(below, error, 5, 4);
            }
        }
    }
}

// The next tile, from left to right and from top to bottom; false if there is none left. "swapped" is the order of the
// N64's texture memory: in every other row the two halves of 8 bytes change places.
u8 __fastcall JpegDec_DecodeStrip(JpegDec* d, void* dest, u8 swapped)
{
    if (d->x == d->width && d->y == d->height)
        return 0;
    if (d->decodedRows < d->y + d->stepY) {
        const s16 keep = d->decodedRows - d->y;
        if (keep > 0) {
            for (s32 i = 0; i < d->numComps; i++) {
                JpegComp* c = &d->comps[i];
                hal_MemCopy(c->pixels, c->pixels + d->stepY * c->width, c->width * keep);
            }
            d->writeRow = keep;
        } else {
            d->writeRow = 0;
        }
        while (d->decodedRows < d->y + d->stepY) {
            JpegDec_DecodeMcuRow(d);
            d->decodedRows += d->mcuHeight;
        }
    }

    const u8* luma = d->comps[0].pixels;
    const s32 pitch = d->comps[0].width;
    u8* out = dest;
    s32 index = 0;
    if (d->cfg.mode == JPEG_GREY4) {
        for (s32 y = 0; y < d->cfg.tileH; y++) {
            for (u32 x = d->x; x < (u32)d->x + d->cfg.tileW; x++) {
                const u8 grey = luma[y * pitch + (u16)x];
                if (!swapped) {
                    if (x & 1)
                        out[index++] |= grey & 0xf0;
                    else
                        out[index] = grey >> 4;
                } else {
                    u8* to = &out[index ^ (y & 1) << 2];
                    if (x & 1) {
                        *to |= grey >> 4;
                        index++;
                    } else {
                        *to = grey & 0xf0;
                    }
                }
            }
        }
    } else if (d->cfg.mode == JPEG_GREY8) {
        for (s32 y = 0; y < d->cfg.tileH; y++)
            for (u32 x = d->x; x < (u32)d->x + d->cfg.tileW; x++, index++)
                out[swapped ? index ^ (y & 1) << 2 : index] = luma[y * pitch + (u16)x];
    } else if (d->cfg.mode == JPEG_RGB555) {
        ConvertColour(d, dest, swapped);
    }

    d->x += d->stepX;
    if (d->x == d->width) {
        d->x = 0;
        d->y += d->stepY;
    }
    return 1;
}
RE_HOOK(0x004AC4A0, JpegDec_DecodeStrip);

// True after the last row.
u32 __fastcall JpegDec_DecodeMcuRow(JpegDec* d)
{
    for (u8 mcu = 0; mcu < d->mcuCols; mcu++) {
        for (u8 i = 0; i < d->blocksPerMcu; i++)
            JpegDec_DecodeBlock(d, d->blockComp[i], d->blocks[i]);
        u8 block = 0;
        for (u8 i = 0; i < d->numComps; i++) {
            const JpegComp* c = &d->comps[i];
            s32 row = d->writeRow >> ((d->sampV - c->v) & 0x1f);
            for (u8 v = 0; v < c->blocksV; v++) {
                for (u8 h = 0; h < c->blocksH; h++)
                    JpegDec_Idct8x8(d, i, d->blocks[block + h], c->mcuWidth * mcu + h * 8, row);
                block += c->blocksH;
                row += 8;
            }
        }
    }
    d->rowsDone++;
    d->writeRow += d->mcuHeight;
    return d->rowsDone >= d->mcuRows;
}
RE_HOOK(0x004ACEE0, JpegDec_DecodeMcuRow);

#define SQRT2   1.4142135f
#define C1847   1.847759f
#define C2613   2.613126f
#define C1082   1.0823922f

// The inverse cosine transform after Arai, Agui and Nakajima: the columns, then the rows. Which steps are rounded to
// f32 differs between the two.
void __fastcall JpegDec_Idct8x8(JpegDec* d, u8 comp, const s16* coeffs, s32 x, s32 row)
{
    const JpegComp* c = &d->comps[comp];
    const f32* quant = d->quant[c->quant];
    const u8* limit = d->clamp + 0x80;
    f32 work[64];
    for (s32 i = 0; i < 8; i++) {
        const s16* in = coeffs + i;
        const f32* q = quant + i;
        f32* w = work + i;
        if (in[8] == 0 && in[16] == 0 && in[24] == 0 && in[32] == 0 && in[40] == 0 && in[48] == 0 && in[56] == 0) {
            const f32 dc = hal_Rounded((long double)in[0] * q[0]);
            for (s32 k = 0; k < 8; k++)
                w[k * 8] = dc;
            continue;
        }
        const long double d0 = (long double)in[0] * q[0], d4 = (long double)in[32] * q[32];
        const f32 d2 = hal_Rounded((long double)in[16] * q[16]), d6 = hal_Rounded((long double)in[48] * q[48]);
        const f32 t10 = hal_Rounded(d4 + d0);
        const long double t11 = d0 - d4;
        const long double t13 = (long double)d6 + d2;
        const f32 t12 = hal_Rounded(((long double)d2 - d6) * SQRT2 - t13);
        const f32 e0 = hal_Rounded(t13 + t10), e3 = hal_Rounded(t10 - t13), e1 = hal_Rounded(t12 + t11);
        const long double e2 = t11 - t12;

        const long double d1 = (long double)q[8] * in[8], d3 = (long double)in[24] * q[24];
        const long double d5 = (long double)in[40] * q[40];
        const f32 d7 = hal_Rounded((long double)in[56] * q[56]);
        const f32 z13 = hal_Rounded(d5 + d3), z10 = hal_Rounded(d5 - d3), z11 = hal_Rounded(d7 + d1);
        const long double z12 = d1 - d7;
        const f32 t7 = hal_Rounded((long double)z11 + z13);
        const long double z5 = (z12 + z10) * C1847;
        const f32 t6 = hal_Rounded(z5 - (long double)z10 * C2613 - t7);
        const f32 t5 = hal_Rounded(((long double)z11 - z13) * SQRT2 - t6);
        const f32 t4 = hal_Rounded(z12 * C1082 - z5 + t5);

        w[0] = hal_Rounded((long double)t7 + e0);
        w[56] = hal_Rounded((long double)e0 - t7);
        w[8] = hal_Rounded((long double)t6 + e1);
        w[48] = hal_Rounded((long double)e1 - t6);
        w[16] = hal_Rounded(t5 + e2);
        w[40] = hal_Rounded(e2 - t5);
        w[32] = hal_Rounded((long double)t4 + e3);
        w[24] = hal_Rounded((long double)e3 - t4);
    }

    for (s32 i = 0; i < 8; i++) {
        const f32* w = work + i * 8;
        u8* out = c->pixels + (row + i) * c->width + x;
        const long double t10 = (long double)w[4] + w[0], t13 = (long double)w[2] + w[6];
        const f32 t11 = hal_Rounded((long double)w[0] - w[4]);
        const f32 t12 = hal_Rounded(((long double)w[2] - w[6]) * SQRT2 - t13);
        const f32 e0 = hal_Rounded(t13 + t10), e2 = hal_Rounded((long double)t11 - t12);
        const long double e3 = t10 - t13, e1 = (long double)t12 + t11;

        const long double z13 = (long double)w[5] + w[3], z10 = (long double)w[5] - w[3];
        const f32 z11 = hal_Rounded((long double)w[7] + w[1]), z12 = hal_Rounded((long double)w[1] - w[7]);
        const f32 t7 = hal_Rounded(z11 + z13);
        const f32 z5 = hal_Rounded((z12 + z10) * C1847);
        const f32 t6 = hal_Rounded(z5 - z10 * C2613 - t7);
        const f32 t5 = hal_Rounded((z11 - z13) * SQRT2 - t6);
        const f32 t4 = hal_Rounded((long double)z12 * C1082 - z5 + t5);

#define PIXEL(value) limit[((s32)(long long)(value) + 4) >> 3 & 0x3ff]
        out[0] = PIXEL((long double)t7 + e0);
        out[7] = PIXEL((long double)e0 - t7);
        out[1] = PIXEL(t6 + e1);
        out[6] = PIXEL(e1 - t6);
        out[2] = PIXEL((long double)t5 + e2);
        out[5] = PIXEL((long double)e2 - t5);
        out[4] = PIXEL(t4 + e3);
        out[3] = PIXEL(e3 - t4);
#undef PIXEL
    }
}
RE_HOOK(0x004AD100, JpegDec_Idct8x8);

static s32 NextBit(JpegDec* d)
{
    if (d->bitsLeft == 0)
        return JpegDec_GetBit(d);
    d->bits <<= 1;
    d->bitsLeft--;
    return d->bits >> 8 & 1;
}

// A number of "size" bits; those with a 0 in front are negative.
static s32 ReadValue(JpegDec* d, s32 size, bool isShort)
{
    s32 value = 0;
    for (s32 i = 0; i < size; i++)
        value = value * 2 + NextBit(d);
    if (isShort)
        value = (s16)value;
    if (value < 1 << ((size - 1) & 0x1f))
        value += 1 - (1 << (size & 0x1f));
    return value;
}

void __fastcall JpegDec_DecodeBlock(JpegDec* d, u8 comp, s16* out)
{
    JpegComp* c = &d->comps[comp];
    memset(out, 0, 64 * sizeof(s16));
    const u8 acTable = c->acTable * 2 + 1;
    const s32 size = JpegDec_DecodeHuff(d, c->dcTable * 2);
    c->dc += size != 0 ? ReadValue(d, size, true) : 0;
    out[0] = c->dc;
    for (s32 i = 1; i < 64; i++) {
        const s32 code = JpegDec_DecodeHuff(d, acTable);
        const s32 bits = code & 0xf;
        if (bits != 0) {
            i += code >> 4;
            const s32 value = ReadValue(d, bits, false);
            out[g_JpegZigzag[i]] = value;
        } else {
            if (code >> 4 != 15)
                break;
            i += 15;
        }
    }
}
RE_HOOK(0x004AD680, JpegDec_DecodeBlock);

// The byte behind an 0xff is skipped; 0xd9 is the end, after which there are only zeros.
s32 __fastcall JpegDec_GetBit(JpegDec* d)
{
    if (d->bitsLeft == 0) {
        d->bitsLeft = 8;
        d->bits = d->atEnd ? 0 : *d->cursor++;
        if (d->bits == 0xff && *d->cursor++ == 0xd9)
            d->atEnd = 1;
    }
    const u16 bits = d->bits;
    d->bitsLeft--;
    d->bits = bits << 1;
    return bits >> 7 & 1;
}
RE_HOOK(0x004AD860, JpegDec_GetBit);

// The next symbol; the first one for a code that does not exist.
s32 __fastcall JpegDec_DecodeHuff(JpegDec* d, u8 table)
{
    const JpegHuff* h = &d->huff[table];
    s32 length = 1;
    s32 code = NextBit(d);
    while (code > h->maxCode[length]) {
        code <<= 1;
        code |= NextBit(d);
        length++;
    }
    if (length > 16) {
        code = 0;
        length = 1;
    }
    return h->values[h->offset[length] + code];
}
RE_HOOK(0x004AD8E0, JpegDec_DecodeHuff);
