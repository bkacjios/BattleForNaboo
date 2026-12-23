// Bitmap fonts and text layout.
//
// A font resource "fonts/<name><size>" is a FontTable followed by the glyph pixels. Every character gets a material of
// its own. Text is positioned on a 640x448 screen around its middle (512x224 for the normalized positions).
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "frontend/fonts.h"
#include "dx_glue/screen_size.h"

#include <stdio.h>
#include <string.h>

#define g_ImageNameCount RE_GLOBAL(0x0054C550, u16)
#define g_AppDescriptor  RE_GLOBAL(0x00521590, AppDescriptor)
RE_VAR(0x00555FE0, Font* P32[3], g_Fonts);
RE_VAR_DEF(0x00555FE0, 12, Font* P32[3], g_Fonts);
#define g_HudFont g_Fonts[1]   // its characters from 0x80 on are taken from g_HudFontHigh
#define g_HudFontHigh g_Fonts[2]
#define g_MaterialSlots  RE_ARRAY(0x00604D02, u16)     // texture slot of a material, stride 0x24 bytes
RE_VAR(0x005448EC, u8* P32, g_Unk_5448ec);   // records of 0x28 bytes

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040D850, u32, __stdcall, hal_Stub_40d850, (u32 a, u32 b, u32 c, const void* d, u32 e));
RE_FUNC(0x0040D890, u32, __stdcall, hal_Stub_40d890, (u32 a, u32 b, const void* c, const void* d, u32 e, const void* f, u32 g));

// A single picture: kind 0 to 7 in the low bits of flags, size, colour key, then the palette or the pixels.
typedef struct ImageRes {
    u32 flags;
    u32 unk_04;
    u16 width;
    u16 height;
    u8  colourKey[3];
    u8  unk_0f;
    u8  data[];
} ImageRes;

// Makes a material named "_RM<n>" of a picture resource.
u16 __fastcall Image_LoadMaterial(const char* resName, u8 flagA, u8 flagB)
{
    ImageRes* image = Data_LoadResourceEx(resName, 0);
    u32 kind = image->flags & 7;
    u32 colours = kind == 0 ? 0x10 : kind == 1 ? 0x100 : 0;

    HalMaterial mat = { 0 };
    HalTexInfo tex = { 0 };
    char name[12];
    sprintf(name, "_RM%03d", g_ImageNameCount++);
    tex.name = name;
    tex.width = image->width;
    tex.height = image->height;
    tex.mipCount = 1;
    tex.flags = (flagA != 0 ? 0x20000000 : 0) | (flagB != 0 ? 0x03000000 : 0) | image->flags;
    u8* key = (u8*)&tex.colourKey;
    key[0] = image->colourKey[0];
    key[1] = image->colourKey[1];
    key[2] = image->colourKey[2];
    key[3] = 0xff;
    if (kind == 4 || kind == 5 || kind == 2 || kind == 3) {
        tex.mip[0] = image->data;
    } else {
        tex.palette = image->data;
        tex.mip[0] = image->data + colours * (image->flags & 0x80000000 ? 4 : 3);
    }
    u16 id = hal_MaterialCreateAuto(&mat, &tex, 0);
    gsys_free(image);
    return id;
}
RE_HOOK(0x00485040, Image_LoadMaterial);

// Quirk: a glyph of no size becomes 8x8 and gets whatever is on the stack as pixels (here: zeros). The material ids of
// the glyphs are stored as bytes relative to the first one.
Font* __fastcall Font_Load(const char* name, u8 size, u32 flags)
{
    Font* font = gsys_malloc(sizeof(Font), 0);
    memset(font, 0, sizeof(Font));
    HalMaterial mat = { 0 };
    HalTexInfo tex = { 0 };
    font->table = gsys_malloc(sizeof(FontTable), 0);
    char buf[0x20];
    u8 blank[0x30] = { 0 };
    sprintf(buf, "fonts/%s%d", name, size);
    u8* data = Data_LoadResourceEx(buf, 0);
    hal_MemCopy(font->table, data, sizeof(FontTable));
    strcpy(font->name, buf);
    font->flags = flags;
    tex.name = buf;
    tex.flags = flags & 1 ? 0x20020104 : 0x20000104;
    tex.mipCount = 1;

    s32 first = 0xffff;
    for (s32 i = 0; i < 256; i++) {
        FontGlyph* g = &font->table->glyphs[i];
        if ((u8)g->yOffset == 0xff)
            continue;
        sprintf(buf, "%s%02d_%03d", name, size, i);
        tex.width = g->width;
        tex.height = g->height;
        tex.mip[0] = data + g->offset + sizeof(FontTable);
        if (g->width == 0 || g->height == 0) {
            g->width = 8;
            tex.width = 8;
            g->height = 8;
            tex.height = 8;
            tex.mip[0] = blank;
        }
        u16 id = hal_MaterialCreateAuto(&mat, &tex, 0);
        font->texelBytes += (s32)(((g->width + 7) & 0xfff8) * g->height) >> 1;
        if ((u16)first == 0xffff) {
            first = id;
            g->material = 0;
        } else {
            g->material = (u8)(id - first);
        }
    }
    gsys_free(data);
    font->firstMaterial = (u16)first;
    return font;
}
RE_HOOK(0x004851D0, Font_Load);

// Loads the glyph pixels again and hands them to the renderer's texture update, which does nothing in this version.
// Returns `previous` if the font has no characters, else 0.
u32 __fastcall Font_UpdateTextures(Font* font, u32 previous)
{
    u8* data = Data_LoadResourceEx((const char*)font, 0);
    const FontTable* table = (const FontTable*)data;
    for (s32 i = 0; i < 256; i++) {
        const FontGlyph* g = &table->glyphs[i];
        if ((u8)g->yOffset == 0xff)
            continue;
        const u8* P32 pixels = data + g->offset + sizeof(FontTable);
        u16 material = (u16)(font->table->glyphs[i].material + font->firstMaterial);
        u8* rec = g_Unk_5448ec + g_MaterialSlots[material * 18] * 0x28;
        *(u32*)(rec + 8) = previous;
        previous = hal_Stub_40d850(g->width, g->height, 1, &pixels, 0);
        if (*(u32*)(rec + 0x24) != 0) {
            u32 local[2] = { 0, *(u32*)(rec + 8) };
            u32 src = *(u32*)(rec + 0x24) + 0x1f;
            hal_Stub_40d890(0, 0, &src, &local[0], 0, &local[1], 0);
        }
    }
    gsys_free(data);
    return previous;
}
RE_HOOK(0x00485440, Font_UpdateTextures);

// pairs: character, then what is added to its advance.
void __fastcall Font_AdjustAdvances(Font* font, const char* pairs)
{
    // Quirk: characters from 0x80 on index in front of the table.
    for (; pairs[0] != 0; pairs += 2)
#ifdef RE_FIXES
        font->table->glyphs[(u8)pairs[0]].advance += pairs[1];
#else
        font->table->glyphs[(s8)pairs[0]].advance += pairs[1];
#endif
}
RE_HOOK(0x00485580, Font_AdjustAdvances);

void __fastcall Text_SetColour(TextBitmap* text, const u32* rgba)
{
    *(u32*)text->bm.rgba[0] = *rgba;
}
RE_HOOK(0x004855C0, Text_SetColour);

// The colours of the first three corners, from records of four bytes; the alphas stay.
void __fastcall Text_SetCornerColours(TextBitmap* text, const u8* colours)
{
    for (int corner = 0; corner < 3; corner++) {
        for (int i = 0; i < 3; i++)
            text->bm.rgba[corner][i] = colours[corner * 4 + i];
    }
}
RE_HOOK(0x004855E0, Text_SetCornerColours);

void __fastcall Font_SetSpacing(Font* font, u8 spacing, u8 lineSpacing)
{
    font->spacing = (s8)spacing;
    font->lineSpacing = (s8)lineSpacing;
}
RE_HOOK(0x004856F0, Font_SetSpacing);

TextBitmap* __fastcall Text_Create(s32 maxChars, u8 shadow, u8 shadowDx, u8 shadowDy)
{
    u32 size = (maxChars * 3 + 0x24) * 2;
    TextBitmap* text = gsys_malloc(size, 0);
    memset(text, 0, size);
    s16* positions = (s16*)(text + 1);
    text->maxChars = (u16)maxChars;
    text->positions = positions;
    text->bm.positions = positions;
    text->tiles = (u16*)(positions + maxChars * 2);
    text->bm.tiles = text->tiles;
    memset(text->bm.rgba[0], 0xff, 4);
    text->bm.rows = 1;
    text->bm.flags = HALBM_TRANS | HALBM_FREEPOS | HALBM_TILECOLOUR;
    text->bm.scaleX = 1.0f;
    text->bm.scaleY = 1.0f;
    if (shadow != 0) {
        text->bm.flags = HALBM_TRANS | HALBM_FREEPOS | HALBM_DROPSHADOW | HALBM_SHADOWFADE;
        text->bm.shadowDx = (s8)shadowDx;
        text->bm.shadowDy = (s8)shadowDy;
        text->bm.shadowAlpha = 0xbe;
    }
    return text;
}
RE_HOOK(0x00485710, Text_Create);

// In units of a 320x224 screen.
void __thiscall Text_SetScale(TextBitmap* text, f32 x, f32 y)
{
#ifdef RE_ENHANCEMENTS
    text->bm.scaleX = (f32)((long double)screen_LayoutWidth() * x * 0.003125f);
#else
    text->bm.scaleX = (f32)((long double)(s32)(s16)g_AppDescriptor.video.width * x * 0.003125f);
#endif
    text->bm.scaleY = (f32)((long double)(s32)(s16)g_AppDescriptor.video.height * y * 0.004464286f);
}
RE_HOOK(0x004857D0, Text_SetScale);

static inline const FontGlyph* GlyphOf(const Font* font, u8 c)
{
    if (font == g_HudFont && c >= 0x80)
        return &g_HudFontHigh->table->glyphs[c];
    return &font->table->glyphs[c];
}

s32 __fastcall Font_GetAdvance(Font* font, u8 c)
{
    return GlyphOf(font, c)->advance;
}
RE_HOOK(0x00485820, Font_GetAdvance);

// The advance of the character that uses the material; 0 if the font has none.
s32 __fastcall Font_GetMaterialAdvance(Font* font, u16 material)
{
    const FontTable* table = font->table;
    for (s32 i = 0; i < 256; i++) {
        const FontGlyph* g = &table->glyphs[i];
        if ((u8)g->yOffset != 0xff && font->firstMaterial + g->material == material)
            return g->advance;
    }
    return 0;
}
RE_HOOK(0x00485860, Font_GetMaterialAdvance);

// The first material of the font if it has no such character.
u16 __fastcall Font_GetMaterial(Font* font, u8 c)
{
    const FontGlyph* g = &font->table->glyphs[c];
    if ((u8)g->yOffset != 0xff)
        return (u16)(font->firstMaterial + g->material);
    return font->firstMaterial;
}
RE_HOOK(0x004858D0, Font_GetMaterial);

u8 __fastcall Font_HasChar(Font* font, u8 c)
{
    return (u8)GlyphOf(font, c)->yOffset != 0xff;
}
RE_HOOK(0x00485910, Font_HasChar);

// Sets the characters of s. x and y are 0 to 1 across the screen; newlines start a line at x again. Returns the x behind
// the last character (512x224 units around the middle).
x87_ret __fastcall Text_Layout(const char* s, Font* font, f32 x, f32 y, TextBitmap* text, u8 flags)
{
    s16* positions = text->positions;
    u16* tiles = text->tiles;
    long double pen = 0.0f;
    f32 line = 0.0f;
    if (!(flags & TEXT_ORIGIN)) {
        pen = ((long double)x - 0.5f) * 512.0f;
        line = (f32)(((long double)y - 0.5f) * 224.0f);
    }
    const FontTable* table = font->table;
    f32 start = (f32)pen;
    s32 count = 0;
    s32 lineFirst = 0;
    s32 length = (s32)strlen(s);
    for (s32 i = 0; i <= length; i++) {
        u8 c = (u8)s[i];
        if (c != '\n' && c != 0) {
            const FontGlyph* g = &table->glyphs[c];
            bool high = font == g_HudFont && c >= 0x80;
            if (high)
                g = &g_HudFontHigh->table->glyphs[c];
            if ((u8)g->yOffset != 0xff) {
                *tiles = (u16)(font->firstMaterial + g->material);
                if (font == g_HudFont && c >= 0x80)
                    *tiles = (u16)(g_HudFontHigh->firstMaterial + g->material);
                long double at = pen;
                if (flags & TEXT_FIXEDWIDTH)
                    at = (long double)(font->spacing - g->advance) * 0.5f + pen;
                positions[count * 2] = (s16)(s32)at;
                positions[count * 2 + 1] = (s16)(s32)((long double)line - g->yOffset);
                count++;
                tiles++;
            }
            if (flags & TEXT_FIXEDWIDTH)
                pen += font->spacing;
            else
                pen += g->advance + font->spacing;
        } else {
            if (flags & (TEXT_CENTRE | TEXT_ALIGN)) {
                f32 factor = flags & TEXT_CENTRE ? 0.5f : 1.0f;
                s16 shift = (s16)(s32)((pen - start) * factor);
                for (s32 k = lineFirst; k < count; k++)
                    positions[k * 2] -= shift;
            }
            lineFirst = count;
            if (c != 0) {
                pen = start;
                line = (f32)((long double)(table->lineHeight + font->lineSpacing) + line);
            }
        }
    }
    text->bm.cols = (u16)count;
    return pen;
}
RE_HOOK(0x00485960, Text_Layout);

void __thiscall Text_SetPosition(TextBitmap* text, f32 x, f32 y)
{
    text->bm.x = (f32)(((long double)x - 0.5f) * 512.0f);
    text->bm.y = (f32)(((long double)y - 0.5f) * 224.0f);
}
RE_HOOK(0x00485C60, Text_SetPosition);
