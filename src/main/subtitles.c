// The texts of the game ("txt_game") and of the spoken lines ("txt_voice"), and the subtitles.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/fonts.h"
#include "main/speech.h"
#include "dx_glue/screen_size.h"

#include <string.h>

enum { SUB_PAGES = 64, NO_LINE = 0xffff };

typedef struct TextFileHeader {
    u16 numLanguages;       // +00
    u16 numTexts;           // +02
    u32 offsets[8];         // +04 of each language, and the end
} TextFileHeader;           // 0x24
RE_CHECK_LAYOUT(sizeof(TextFileHeader) == 0x24, "TextFileHeader");

// A line of speech, shown in pages of one row.
typedef struct Subtitles {
    u16 line;               // +000 NO_LINE = none
    u8  unk_02[6];
    s32 speech;             // +008 of the speech player
    u8  unk_0c[0x14];
    s16 left;               // +020 from the middle of a screen of 640
    s16 right;              // +022
    s16 numPages;           // +024
    s16 page;               // +026 -1: the speech has not started
    TextBitmap* pages[SUB_PAGES]; // +028
    f32 ends[SUB_PAGES];    // +128 part of the text up to the end of the page
    f32 time;               // +228
    f32 duration;           // +22c
} Subtitles;                // 0x230
RE_CHECK_LAYOUT32(sizeof(Subtitles) == 0x230, "Subtitles");

#define g_SubtitlesOn     RE_GLOBAL(0x005423F4, u8)
#define g_ScreenWidth     RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight    RE_GLOBAL(0x00542D2E, u16)
#define g_Language        RE_GLOBAL(0x00543048, u8)
#define g_LevelResGroup   RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId    RE_GLOBAL(0x00543298, u32)
#define g_NumTexts        RE_ARRAY(0x005556A8, u16)                 // [2]
#define g_TextFileHeader  RE_GLOBAL(0x005556B0, TextFileHeader)
RE_VAR(0x005556D4, u8* [2], g_TextFiles);  // [2]
RE_VAR_DEF(0x005556D4, 8, u8* [2], g_TextFiles);
RE_VAR(0x005556E8, Subtitles*, g_Subtitles);
RE_VAR_DEF(0x005556E8, 4, Subtitles*, g_Subtitles);
#define g_BorderHeight    RE_GLOBAL(0x0055B704, f32)                // of the black bars in cutscenes
RE_VAR(0x00555FE0, Font* [3], g_Fonts);
#define g_SmallFont g_Fonts[0]

#define g_TextTableLoaded RE_GLOBAL(0x0054303C, u8)
char* __fastcall TextTable_Find(const char* key);
f32 __fastcall SpeechPlayer_GetProgress(s32 id, f32* durationSec);

void __fastcall TextFile_Load(const char* name, u8 file)
{
    file = file != 0;
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, sizeof(TextFileHeader), &g_TextFileHeader);
    g_NumTexts[file] = g_TextFileHeader.numTexts;
    if (g_TextTableLoaded)
        g_Language = 6;
    if (g_Language >= g_TextFileHeader.numLanguages)
        g_Language = 0;
    u32 size = g_TextFileHeader.offsets[g_Language + 1] - g_TextFileHeader.offsets[g_Language];
    g_TextFiles[file] = gsys_malloc(size, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, g_TextFileHeader.offsets[g_Language], size, g_TextFiles[file]);
    gsys_UnloadResource(g_GameThreadId, slot);
    // Behind the table with the offsets the texts are encoded.
    u8* p = g_TextFiles[file] + g_NumTexts[file] * 2;
    u8 key = 0xf5;
    for (u32 n = size - g_NumTexts[file] * 2; n != 0; n--) {
        *p ^= key;
        key ^= *p++;
    }
}
RE_HOOK(0x004AA3E0, TextFile_Load);

char* __fastcall Text_Get(s32 id, u8 file)
{
    file = file != 0;
    if (id < 0 || id >= g_NumTexts[file])
        return "NULL";
    u8* data = g_TextFiles[file];
    char* text = (char*)data + ((const u16*)data)[id];
    char* translated = TextTable_Find(text);
    return translated != NULL ? translated : text;
}
RE_HOOK(0x004AA520, Text_Get);

void __cdecl TextFile_FreeAll(void)
{
    for (s32 i = 0; i < 2; i++)
        if (g_TextFiles[i] != NULL)
            gsys_free(g_TextFiles[i]);
    g_TextFiles[1] = NULL;
    g_TextFiles[0] = NULL;
    g_NumTexts[1] = 0;
    g_NumTexts[0] = 0;
}
RE_HOOK(0x004AA590, TextFile_FreeAll);

void __cdecl Subtitles_Init(void)
{
    if (!g_SubtitlesOn)
        return;
    g_Subtitles = gsys_malloc(sizeof(Subtitles), 0);
    TextFile_Load("txt_voice", 1);
    g_Subtitles->line = NO_LINE;
    for (s32 i = 0; i < SUB_PAGES; i++)
        g_Subtitles->pages[i] = Text_Create(200, 1, 2, 2);
    g_Subtitles->left = -288;
    g_Subtitles->right = g_Subtitles->left + 576;
}
RE_HOOK(0x004AA5E0, Subtitles_Init);

u8 __fastcall Subtitles_IsSpace(s32 c)
{
    return c == '\t' || c == '\n' || c == ' ';
}
RE_HOOK(0x004AAA80, Subtitles_IsSpace);

u8 __fastcall Subtitles_IsSentenceEnd(s32 c)
{
    return c == '!' || c == ',' || c == '.' || c == '?';
}
RE_HOOK(0x004AAAB0, Subtitles_IsSentenceEnd);

// How many characters to go back from "end" to break the text: to a space, or better to the end of a part of a sentence
// if that does not make the row shorter than "least".
static s32 FindBreak(const char* text, s32 end, s32 least)
{
    if (text[end] == '\0' || text[end] == '\n')
        return 0;
    s32 back = 0;
    while (back < end && !Subtitles_IsSpace(text[end - back]))
        back++;
    if (back >= end)
        return 0;
    s32 left = end - back, more = 0;
    while (more < left && !Subtitles_IsSentenceEnd(text[end - back - more]))
        more++;
    if (more < left && more - 1 < end - least)
        back += more - 1;
    return back;
}

// Quirk: longer texts than 64 rows are not noticed.
void __fastcall Subtitles_Show(u16 line, s32 speech)
{
    static const u8 colour[4] = { 0xe1, 0xaf, 0x00, 0xff };
    if (!g_SubtitlesOn)
        return;
    g_Subtitles->line = line;
    char* text = Text_Get(line, 1);
    g_Subtitles->speech = speech;
    g_Subtitles->page = -1;
#ifdef RE_ENHANCEMENTS
    f32 scale = hal_Rounded((long double)screen_LayoutWidth() * 0.0015625f);
#else
    f32 scale = hal_Rounded((long double)g_ScreenWidth * 0.0015625f);
#endif
    Font_SetSpacing(g_SmallFont, 1, 0);
    s32 length = strlen(text);
    f32 margin = hal_Rounded((long double)scale * 8.0f);
    s32 width = g_Subtitles->right - g_Subtitles->left;
    s32 y = (s32)((long double)(g_ScreenHeight >> 1) - g_BorderHeight - margin);
    s32 done = 0, count = 0;
    for (;;) {
        s32 end = 0, least = 0, rowWidth = 0;
        for (; text[end] != '\0' && text[end] != '\n'; end++) {
            rowWidth += Font_GetAdvance(g_SmallFont, text[end]) + 1;
            if (rowWidth >= width)
                break;
            if (rowWidth < width * 2 / 3)
                least = end;
        }
        end -= FindBreak(text, end, least);
        char saved = text[end];
        text[end] = '\0';
        Text_SetColour(g_Subtitles->pages[count], (const u32*)colour);
        s32 textWidth = (s32)Text_Layout(text, g_SmallFont, 0.0f, 0.0f, g_Subtitles->pages[count], TEXT_ORIGIN);
        HalBitmap* bitmap = &g_Subtitles->pages[count]->bm;
        bitmap->scaleY = scale;
        bitmap->scaleX = scale;
        bitmap->x = hal_Rounded((long double)((width - textWidth) / 2 + g_Subtitles->left) * scale);
        bitmap->y = y;
        done += end;
        g_Subtitles->ends[count] = hal_Rounded((long double)done / length);
        count++;
        text[end] = saved;
        while (text[end] == '\n' || text[end] == ' ')
            end++;
#ifdef RE_FIXES
        if (count == SUB_PAGES - 1)
            break;
#endif
        if (text[end] == '\0')
            break;
        text += end;
    }
    g_Subtitles->numPages = count;
    g_Subtitles->ends[count] = 1.0f;
}
RE_HOOK(0x004AA680, Subtitles_Show);

void __cdecl Subtitles_Clear(void)
{
    if (g_SubtitlesOn)
        g_Subtitles->line = NO_LINE;
}
RE_HOOK(0x004AAB20, Subtitles_Clear);

void __cdecl Subtitles_Shutdown(void)
{
    if (!g_SubtitlesOn)
        return;
    for (s32 i = 0; i < SUB_PAGES; i++)
        gsys_free(g_Subtitles->pages[i]);
    gsys_free(g_Subtitles);
}
RE_HOOK(0x004AAB50, Subtitles_Shutdown);

void __fastcall Subtitles_Draw(HalView* view)
{
    const Subtitles* s = g_Subtitles;
    if (!g_SubtitlesOn || s->line == NO_LINE || s->page < 0 || s->page >= s->numPages)
        return;
    HalBitmap* bitmap = &s->pages[s->page]->bm;
    bitmap->next = view->overlays;
    view->overlays = bitmap;
}
RE_HOOK(0x004AABA0, Subtitles_Draw);

// Changes the page as the speech goes on.
void __stdcall Subtitles_Update(f32 dt)
{
    Subtitles* s = g_Subtitles;
    if (!g_SubtitlesOn || s->line == NO_LINE)
        return;
    if (s->page < 0) {
        f32 duration;
        if (SpeechPlayer_GetProgress(s->speech, &duration) > 0.0f) {
            s->time = 0.0f;
            s->duration = duration;
            s->page = 0;
        }
        return;
    }
    s->time = hal_Rounded((long double)s->time + dt);
    long double end;
    if (s->page + 1 < s->numPages)
        end = (long double)s->duration * s->ends[s->page];
    else
        end = (long double)s->duration + 0.5f;
    if (end > s->time)
        return;
    s->page++;
    if (s->page >= s->numPages)
        s->line = NO_LINE;
}
RE_HOOK(0x004AAC20, Subtitles_Update);
