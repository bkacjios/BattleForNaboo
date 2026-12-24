// Text in one of nine fonts, one bitmap per line of text, and lists of bitmaps to draw.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/textset.h"

#include <string.h>

#define NUM_TEXT_SETS 9
// The fonts of the text sets.
RE_VAR(0x00523228, TextSet [9], g_TextSetData);
RE_VAR_DATA(0x00523228, 0x1b0, TextSet [9], g_TextSetData,
{
    { .fontName = "console", .size = 8 },
    { .fontName = "credits", .size = 14 },
    { .fontName = "credits", .size = 19 },
    { .fontName = "credits", .size = 24, .lineSpacing = 6 },
    { .fontName = "industria", .size = 40, .lineSpacing = 10 },
    { .fontName = "title", .size = 12 },
    { .fontName = "title", .size = 12 },
    { .fontName = "narrow", .size = 12, .spacing = -1 },
    { .fontName = "console", .size = 8 },
});
RE_VAR_DATA(0x005233D8, 0x24, TextSet* [9], g_TextSets,
{
    &g_TextSetData[0], &g_TextSetData[1], &g_TextSetData[2], &g_TextSetData[3], &g_TextSetData[4],
    &g_TextSetData[5], &g_TextSetData[6], &g_TextSetData[7], &g_TextSetData[8],
});
#define g_TextWrapWidth   RE_GLOBAL(0x00543C50, s16)
#define g_TextLayoutFlags RE_GLOBAL(0x00543C52, u16)           // TEXTSET_*
RE_VAR(0x00543C54, TextLeftEdgeFn, g_TextLeftEdgeFn);
RE_VAR_DEF(0x00543C54, 4, TextLeftEdgeFn, g_TextLeftEdgeFn);
#define g_TextAlignWidth  RE_GLOBAL(0x00543C58, s16)
#define g_AppUnk_543418   RE_GLOBAL(0x00543418, u8)

void __cdecl TextSet_ResetAll(void)
{
    for (int i = 0; i < NUM_TEXT_SETS; i++) {
        TextSet* t = g_TextSets[i];
        t->count = 0;
        t->used = 0;
        t->texts = NULL;
        t->positions = NULL;
        t->tiles = NULL;
        t->list = NULL;
        t->tabs = NULL;
    }
    g_TextLayoutFlags = 1;
    g_TextAlignWidth = 320;
    g_TextWrapWidth = 320;
}
RE_HOOK(0x0042E0B0, TextSet_ResetAll);

void __fastcall TextSet_Create(BitmapList* list, u16 set, u16 count, u16 maxChars)
{
    TextSet* t = g_TextSets[set];
    t->font = Font_Load(t->fontName, t->size, 0);
    Font_SetSpacing(t->font, t->spacing, t->lineSpacing);

    t->texts = gsys_malloc(count * sizeof(HalBitmap), 0);
    t->origins = gsys_malloc(count * 4, 0);
    memset(t->texts, 0, count * sizeof(HalBitmap));
    for (int i = 0; i < count; i++) {
        HalBitmap* bm = &t->texts[i];
        bm->cols = 0;
        bm->rows = 1;
        bm->scaleY = 1.0f;
        bm->scaleX = 1.0f;
        bm->flags = HALBM_TRANS | HALBM_COLOUR | HALBM_FREEPOS;
    }

    u32 chars = maxChars * count;
    t->maxChars = maxChars;
    t->count = (u8)count;
    t->used = 0;
    t->list = list;
    t->tabs = NULL;
    t->positions = gsys_malloc(chars * 4, 0);
    t->tiles = gsys_malloc(chars * 2, 0);
}
RE_HOOK(0x0042E120, TextSet_Create);

// A colour of its own for the characters that follow the control code corner + 1.
void __fastcall TextSet_SetCornerColour(u16 set, u16 index, u8 corner, const u8* rgb)
{
    HalBitmap* bm = &g_TextSets[set]->texts[index];
    bm->rgba[corner][0] = rgb[0];
    bm->rgba[corner][1] = rgb[1];
    bm->rgba[corner][2] = rgb[2];
    bm->rgba[corner][3] = 0xff;
    bm->flags = (bm->flags & ~HALBM_COLOUR) | HALBM_TILECOLOUR;
}
RE_HOOK(0x0042E260, TextSet_SetCornerColour);

void __fastcall TextSet_SetAlpha(u16 set, u16 index, u8 alpha)
{
    TextSet* t = g_TextSets[set];
    if ((t->used & (1u << (index & 31))) == 0)
        return;
    HalBitmap* bm = &t->texts[index];
    bm->rgba[0][3] = alpha;
    if (t->list != NULL)
        BitmapList_SetVisible(t->list, bm, alpha != 0 && bm->cols != 0);
}
RE_HOOK(0x0042E2E0, TextSet_SetAlpha);

// Scales a text about its middle. Returns how far that moves its top down.
x87_ret __fastcall TextSet_SetScale(u16 set, u16 index, f32 scale)
{
    TextSet* t = g_TextSets[set];
    HalBitmap* bm = &t->texts[index];
    f32 xMin = 10000.0f, yMin = 10000.0f, xMax = -10000.0f, yMax = -10000.0f;

    for (int i = 0; i < bm->cols; i++) {
        const s16* pos = &bm->positions[i * 2];
        s32 x = pos[0];
        f32 right = (f32)(x + Font_GetMaterialAdvance(t->font, bm->tiles[i]));
        s32 y = pos[1];
        f32 bottom = (f32)(y + t->size);
        if (right > xMax)
            xMax = right;
        if ((f32)x < xMin)
            xMin = (f32)x;
        if (bottom > yMax)
            yMax = bottom;
        if ((f32)y < yMin)
            yMin = (f32)y;
    }

    long double rest = (long double)1.0f - scale;
    long double down = ((long double)yMax - yMin) * rest * 0.5f;
    bm->scaleX = scale;
    bm->scaleY = scale;
    bm->x = hal_Rounded((((long double)xMax - xMin) * 0.5f + xMin) * rest + t->origins[index * 2]);
    bm->y = hal_Rounded(t->origins[index * 2 + 1] + down);
    return down;
}
RE_HOOK(0x0042E370, TextSet_SetScale);

void __fastcall TextSet_AddToList(u16 set, u8 priority)
{
    TextSet* t = g_TextSets[set];
    if (t->list == NULL)
        return;
    for (int i = 0; i < t->count; i++)
        BitmapList_Add(t->list, &t->texts[i], priority);
}
RE_HOOK(0x0042E570, TextSet_AddToList);

void __fastcall TextSet_SetShadow(u16 set, u8 dx, u8 dy, const u32* rgba, u8 alpha)
{
    TextSet* t = g_TextSets[set];
    for (int i = 0; i < t->count; i++) {
        HalBitmap* bm = &t->texts[i];
        bm->shadowDx = dx;
        bm->flags |= HALBM_DROPSHADOW | HALBM_SHADOWFADE;
        bm->shadowDy = dy;
        memcpy(bm->rgba[3], rgba, 4);
        bm->shadowAlpha = alpha;
    }
}
RE_HOOK(0x0042E5E0, TextSet_SetShadow);

// Quirk: a text that has to be wrapped gets line feeds written into it.
HalBitmap* __fastcall TextSet_SetText(u16 set, char* text, u16 index, f32 x, f32 y)
{
    TextSet* t = g_TextSets[set];
    t->used |= 1u << (index & 31);
    HalBitmap* bm = &t->texts[index];
    bm->positions = t->positions + t->maxChars * index * 2;
    bm->tiles = t->tiles + t->maxChars * index;
    TextSet_Layout(set, bm, t->maxChars, text, x, y);
    if (t->list != NULL)
        BitmapList_SetVisible(t->list, bm, bm->cols != 0);
    bm->flags |= HALBM_TRANS;
    t->origins[index * 2] = (s16)(s32)x;
    t->origins[index * 2 + 1] = (s16)(s32)y;
    return &t->texts[index];
}
RE_HOOK(0x0042E660, TextSet_SetText);

static s32 LineStart(s32 y)
{
    return (g_TextLayoutFlags & TEXTSET_LEFTFN) ? g_TextLeftEdgeFn(y) : 0;
}

// Control codes: 1-4 select a corner colour, '~' starts a line one pixel further down.
// Quirk: maxChars is not checked.
void __fastcall TextSet_Layout(u16 set, HalBitmap* bm, u16 maxChars, char* text, f32 x, f32 y)
{
    TextSet* t = g_TextSets[set];
    u16* tiles = bm->tiles;
    s16* pos = bm->positions;
    s32 n = 0, at = 0, penY = 0, colour = 0;
    u8 tab = 0;
    s32 pen = LineStart(0);

    for (;;) {
        u8 c = (u8)text[at++];
        if (c == ' ') {
            if (set == 4)
                pen += 8;
            else
                pen += Font_GetAdvance(t->font, ' ') + t->font->spacing;
        } else if (c == '\t') {
            if (t->tabs != NULL) {
                pen = t->tabs[tab];
                if (tab < t->numTabs - 1)
                    tab++;
            }
        } else if (c == '~') {
            penY++;
            pen = LineStart(penY);
            tab = 0;
        } else if (c == '\n') {
            penY += t->size + t->font->lineSpacing;
            pen = LineStart(penY);
            tab = 0;
        } else if (c == 0) {
            break;
        } else if (c <= 4) {
            colour = c - 1;
        } else {
#ifdef RE_FIXES
            if (tiles + n >= t->tiles + t->count * t->maxChars)     // the end of the set's memory
                break;
#endif
            tiles[n] = (u16)(Font_GetMaterial(t->font, c) | (colour << 14));
            pos[n * 2] = (s16)pen;
            pos[n * 2 + 1] = (s16)(penY - t->font->table->glyphs[c].yOffset);
            n++;
            s32 advance = Font_GetAdvance(t->font, c);
            pen += t->font->spacing + advance;
            if ((g_TextLayoutFlags & TEXTSET_WRAP) && pen > g_TextWrapWidth) {
                if (g_AppUnk_543418) {
                    text[at] = '\n';        // Quirk: the rest of the text is dropped
                    break;
                }
                // Quirk: a word that is wider than the line makes this run past the start.
#ifdef RE_FIXES
                s32 back = at, less = n;
                do {
                    back--;
                    less--;
                } while (back > 0 && text[back] != ' ' && text[back] != '\n');
                if (back > 0 && text[back] == ' ') {
                    at = back;
                    n = less;
                    text[at] = '\n';
                }
#else
                do {
                    at--;
                    n--;
                } while (text[at] != ' ');
                text[at] = '\n';
#endif
            }
        }
    }

    bm->cols = (u16)n;
    bm->x = x;
    bm->y = y;

    if ((g_TextLayoutFlags & (TEXTSET_CENTRE | TEXTSET_RIGHT)) == 0)
        return;
    // A line ends where x does not grow.
    for (s32 first = 0; first < n;) {
        s32 end = first + 1;
        while (end < n && pos[end * 2] > pos[end * 2 - 2])
            end++;
        s16 width = (s16)(Font_GetMaterialAdvance(t->font, tiles[end - 1]) + pos[end * 2 - 2]);
        for (s32 i = first; i < end; i++)
            pos[i * 2] += (s16)((g_TextAlignWidth - width) / ((g_TextLayoutFlags & TEXTSET_CENTRE) ? 2 : 1));
        first = end;
    }
}
RE_HOOK(0x0042E780, TextSet_Layout);

void __fastcall TextSet_SetLayout(u8 flags, s16 alignWidth, s16 wrapWidth)
{
    g_TextAlignWidth = alignWidth;
    g_TextLayoutFlags = flags;
    g_TextWrapWidth = wrapWidth;
}
RE_HOOK(0x0042EB30, TextSet_SetLayout);

TextFade* __fastcall TextFade_Create(u16 set, char* text, u8 speed, u16 index, s16 x, s16 y)
{
    TextSet* t = g_TextSets[set];
    TextSet_SetText(set, text, index, (f32)x, (f32)y);
    TextSet_SetText(set, text, (u16)(index + 1), (f32)x, (f32)y);

    TextFade* fade = gsys_malloc(sizeof(TextFade), 0);
    memset(fade, 0, sizeof(TextFade));
    fade->index = (u8)index;
    fade->x = x;
    fade->set = (u8)set;
    fade->y = y;
    fade->speed = speed;
    fade->text = text;
    fade->list = t->list;
    TextFade_Update(fade, 1.0f, 0.0f);
    return fade;
}
RE_HOOK(0x0042EB70, TextFade_Create);

// Returns the index of the text that is fading in.
u8 __fastcall TextFade_SetText(TextFade* fade, char* text)
{
    fade->current = 1 - fade->current;
    TextSet_SetText(fade->set, text, (u16)(fade->index + fade->current), (f32)fade->x, (f32)fade->y);
    TextSet_SetText(fade->set, fade->text, (u16)(fade->index - fade->current + 1), (f32)fade->x, (f32)fade->y);
    if (fade->direction != 0)
        fade->level = fade->direction == -1 ? 0.0f : 255.0f;
    fade->direction = fade->level == 255.0f ? -1 : 1;
    fade->text = text;
    return fade->index + fade->current;
}
RE_HOOK(0x0042EC80, TextFade_SetText);

void __thiscall TextFade_Update(TextFade* fade, f32 alpha, f32 dt)
{
    if (fade->direction != 0) {
        long double level = (long double)(fade->speed * fade->direction) * dt * 30.0f + fade->level;
        fade->level = hal_Rounded(level);
        if (level < 0.0f || level > 255.0f) {
            fade->direction = 0;
            if (fade->level < 0.0f)
                fade->level = 0.0f;
            if (fade->level > 255.0f)
                fade->level = 255.0f;
        }
    }
    TextSet_SetAlpha(fade->set, fade->index, (u8)(s32)(((long double)255.0f - fade->level) * alpha));
    TextSet_SetAlpha(fade->set, (u16)(fade->index + 1), (u8)(s32)((long double)alpha * fade->level));
}
RE_HOOK(0x0042EDA0, TextFade_Update);

void __fastcall TextSet_SetLeftEdgeFn(TextLeftEdgeFn fn)
{
    g_TextLeftEdgeFn = fn;
}
RE_HOOK(0x0042EE90, TextSet_SetLeftEdgeFn);

s32 __fastcall TextSet_GetHeight(u16 set, u16 index)
{
    const TextSet* t = g_TextSets[set];
    const HalBitmap* bm = &t->texts[index];
    s16 height = (s16)(t->size - bm->positions[1] + bm->positions[bm->cols * 2 - 1]);
    return (s32)((long double)height * bm->scaleY);
}
RE_HOOK(0x0042EEB0, TextSet_GetHeight);

BitmapList* __fastcall BitmapList_Create(u16 max)
{
    BitmapList* list = gsys_malloc(sizeof(BitmapList), 0);
    list->entries = gsys_malloc(max * sizeof(BitmapEntry), 0);
    list->max = max;
    list->count = 0;
    return list;
}
RE_HOOK(0x0042EF20, BitmapList_Create);

void __fastcall BitmapList_Free(BitmapList* list)
{
    gsys_free(list->entries);
    gsys_free(list);
}
RE_HOOK(0x0042EF70, BitmapList_Free);

// The index of bm, or the count. Quirk: 8 bits, so it never ends for a missing one of more than 255.
static u8 FindBitmap(const BitmapList* list, const HalBitmap* bm)
{
    u8 i = 0;
    while (i < list->count && list->entries[i].bm != bm)
        i++;
    return i;
}

// Adds a hidden bitmap before those of the same priority.
void __fastcall BitmapList_Add(BitmapList* list, HalBitmap* bm, u8 priority)
{
    if (FindBitmap(list, bm) < list->count)
        return;
#ifdef RE_FIXES
    if (list->count >= list->max) {
        BitmapEntry* more = gsys_malloc(list->max * 2 * sizeof(BitmapEntry), 0);
        memcpy(more, list->entries, list->count * sizeof(BitmapEntry));
        gsys_free(list->entries);
        list->entries = more;
        list->max *= 2;
    }
#endif
    u8 at = 0;
    while (at < list->count && list->entries[at].priority < priority)
        at++;
    for (s32 i = (u8)list->count; i > at; i--) {
        list->entries[i].bm = list->entries[i - 1].bm;
        list->entries[i].priority = list->entries[i - 1].priority;
        list->entries[i].visible = list->entries[i - 1].visible;
    }
    list->entries[at].bm = bm;
    list->entries[at].priority = priority;
    list->entries[at].visible = 0;
    list->count++;
}
RE_HOOK(0x0042EFA0, BitmapList_Add);

// Quirk: if bm is not in the list, the last entry is dropped.
void __fastcall BitmapList_Remove(BitmapList* list, HalBitmap* bm)
{
    if (list->count == 0)
        return;
#ifdef RE_FIXES
    if (FindBitmap(list, bm) >= list->count)
        return;
#endif
    for (u8 i = FindBitmap(list, bm); i < list->count - 1; i++) {
        list->entries[i].bm = list->entries[i + 1].bm;
        list->entries[i].priority = list->entries[i + 1].priority;
        list->entries[i].visible = list->entries[i + 1].visible;
    }
    list->count--;
}
RE_HOOK(0x0042F0E0, BitmapList_Remove);

void __fastcall BitmapList_SetVisible(BitmapList* list, HalBitmap* bm, u8 visible)
{
    u8 i = FindBitmap(list, bm);
    if (i < list->count)
        list->entries[i].visible = visible;
}
RE_HOOK(0x0042F1B0, BitmapList_SetVisible);

u8 __fastcall BitmapList_IsVisible(BitmapList* list, HalBitmap* bm)
{
    u8 i = FindBitmap(list, bm);
    return i < list->count ? list->entries[i].visible : 0;
}
RE_HOOK(0x0042F230, BitmapList_IsVisible);

void __fastcall BitmapList_SetPriority(BitmapList* list, HalBitmap* bm, u8 priority)
{
    u8 i = FindBitmap(list, bm);
    if (i >= list->count)
        return;
    u8 visible = list->entries[i].visible;
    BitmapList_Remove(list, bm);
    BitmapList_Add(list, bm, priority);
    BitmapList_SetVisible(list, bm, visible);
}
RE_HOOK(0x0042F2A0, BitmapList_SetPriority);

// Chains the visible bitmaps for HalView.overlays; alpha -1 leaves theirs as it is.
HalBitmap* __fastcall BitmapList_Link(BitmapList* list, s32 alpha)
{
    HalBitmap** drawn = gsys_malloc(256 * sizeof(HalBitmap*), 0);
    u8 n = 0;
    drawn[0] = NULL;
    for (u8 i = 0; i < list->count; i++) {
        if (!list->entries[i].visible)
            continue;
        HalBitmap* bm = list->entries[i].bm;
        if ((bm->flags & HALBM_TRANS) && bm->rgba[0][3] == 0 && alpha <= 0)
            continue;
        if (bm->cols != 0 && bm->rows != 0)
            drawn[n++] = bm;
    }
    for (int i = 0; i < n; i++) {
        drawn[i]->next = i == n - 1 ? NULL : drawn[i + 1];
        if (alpha != -1) {
            drawn[i]->rgba[0][3] = (u8)alpha;
            drawn[i]->rgba[1][3] = (u8)alpha;
        }
    }
    HalBitmap* first = drawn[0];
    gsys_free(drawn);
    return first;
}
RE_HOOK(0x0042F340, BitmapList_Link);
