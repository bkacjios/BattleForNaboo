// What all menu pages run on: the video mode and resources of a page, its pictures and texts, the values that animate
// them, and the sounds of the menu.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/backdrop.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "main/random.h"
#include "main/speech.h"
#include "main/texpool.h"
#include "musyx/lib.h"
#include "sound/sound.h"
#include "dx_glue/screen_size.h"
#include "main/game_flags.h"

#ifdef RE_ENHANCEMENTS
RE_FUNC(0x0040BE50, u8, __fastcall, hal_SetViewRect, (u32 unused, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b));
RE_FUNC(0x0040BED0, u8, __cdecl, hal_ClearViewRect, (void));
#endif

RE_FUNC(0x0042B2A0, void, __fastcall, SpeechPlayer_Init, (u32 flags));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CF70, u8, __fastcall, hal_SetDefaultRenderMode, (u8 mode));
RE_FUNC(0x0040CFA0, u8, __cdecl, hal_Stub_40cfa0, (void));
RE_FUNC(0x0040D7F0, void, __cdecl, hal_Nop_40d7f0, (void));
RE_FUNC(0x0040D830, void, __cdecl, hal_Nop_40d830, (void));

// What a menu mode sets up.
typedef struct MenuMode {
    u16 width, height;              // +00 of the layout
    u8  borderTop, borderBottom;    // +04 lines of the layout left black
    u8  fullscreen;                 // +06
    u8  numVoices;                  // +07
    u8  musicVoices;                // +08
    u8  sfxVoices;                  // +09
    u16 sampleRate;                 // +0a
    u16 auxEnable;                  // +0c
    u16 unk_0e;
    u16 unk_10;
    u8  borderFlagC;                // +12
    u8  borderFlagB;                // +13
    u32 unk_14;
    u32 vsync;                      // +18
    const Picture* const* pictures; // +1c NULL-ended list of the groups of the mode, or NULL
} MenuMode;
RE_CHECK_LAYOUT32(sizeof(MenuMode) == 0x20, "MenuMode");

// The pages that share a mode.
RE_VAR(0x00530F10, const Picture* const [2], g_ModePictures3);
RE_VAR_DATA(0x00530F10, 0x8, const Picture* const [2], g_ModePictures3,
{ g_LevelPictures, NULL });
RE_VAR(0x00530F18, const Picture* const [2], g_ModePictures2);
RE_VAR_DATA(0x00530F18, 0x8, const Picture* const [2], g_ModePictures2,
{ g_ResultsPictures, NULL });
RE_VAR(0x00530F20, const Picture* const [8], g_ModePictures1);
RE_VAR_DATA(0x00530F20, 0x20, const Picture* const [8], g_ModePictures1,
{ g_TitlePictures, g_OptionsPictures, g_RecordPictures, g_CodePictures, g_ControlPictures, g_SelectGamePictures, NULL, NULL });
RE_VAR(0x00530F40, MenuMode [8], g_MenuModes);
RE_VAR_DATA(0x00530F40, 0x100, MenuMode [8], g_MenuModes,
{
    { 640, 480, 0, 0, 1, 34, 34, 2, 24000, 160, 100, 150, 1, 0, 64, 0, NULL },
    { 512, 448, 16, 16, 1, 20, 18, 2, 22050, 160, 80, 300, 1, 0, 128, 0, g_ModePictures1 },
    { 512, 448, 16, 16, 2, 20, 18, 2, 28000, 160, 200, 250, 0, 0, 128, 0, g_ModePictures2 },
    { 512, 448, 16, 16, 2, 20, 18, 2, 22050, 160, 60, 180, 1, 0, 128, 0, g_ModePictures3 },
    { 640, 300, 90, 90, 2, 32, 32, 16, 26000, 160, 430, 260, 1, 1, 64, 0, NULL },
    { 640, 300, 90, 90, 2, 32, 32, 2, 28000, 160, 600, 200, 0, 0, 64, 0, NULL },
    { 320, 224, 8, 8, 1, 8, 8, 1, 24000, 160, 100, 100, 1, 1, 16, 0, NULL },
    { 640, 384, 48, 48, 2, 32, 32, 2, 29000, 160, 600, 300, 1, 0, 128, 0, NULL },
});
#define g_MenuMode          RE_GLOBAL(0x00531040, u32)          // ~0: no menu is open
RE_VAR_DEF(0x00555F58, 0x54, HalView, g_MenuView);
#define g_MenuReverb        RE_GLOBAL(0x00531048, SAL_REVERB)
RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
RE_VAR(0x00555FF0, AppDescriptor, g_SavedDescriptor);
RE_VAR_DEF(0x00555FF0, 0x4c, AppDescriptor, g_SavedDescriptor);
#define g_AnimCount         RE_GLOBAL(0x00555F24, u32)
RE_VAR(0x00555F28, MenuAnim*, g_Anims);
RE_VAR_DEF(0x00555F28, 4, MenuAnim*, g_Anims);
#define g_LineCount         RE_GLOBAL(0x00555F38, u32)
RE_VAR(0x00555F40, const MenuLine*, g_Lines);
RE_VAR_DEF(0x00555F40, 4, const MenuLine*, g_Lines);
#define g_SliderMaterial    RE_GLOBAL(0x00555F44, u16)
RE_VAR(0x00555F3C, u8*, g_PictureBuffer);   // colours of a tile, at 0x800 its alpha
RE_VAR(0x00555F48, HalBitmap*, g_ScreenOverlay);
RE_VAR_DEF(0x00555F48, 4, HalBitmap*, g_ScreenOverlay);
#define g_PictureCount      RE_GLOBAL(0x00555FDC, u32)
#define g_RectCount         RE_GLOBAL(0x00555F50, u32)
RE_VAR(0x00555FE0, Font* [3], g_Fonts);         // small, big, big above 0x80
#define g_SmallFont         g_Fonts[0]
#define g_HudFont           g_Fonts[1]
#define g_HudFontHigh       g_Fonts[2]
RE_VAR(0x0055603C, TextBitmap*, g_ExitText);
RE_VAR_DEF(0x0055603C, 4, TextBitmap*, g_ExitText);
RE_VAR(0x00556040, const MenuRect*, g_Rects);
RE_VAR_DEF(0x00556040, 4, const MenuRect*, g_Rects);
#define g_Song              RE_GLOBAL(0x00556050, s32)
RE_VAR(0x00556058, const Picture*, g_Pictures);
RE_VAR_DEF(0x00556058, 4, const Picture*, g_Pictures);
#define g_ScreenWidth       RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_InputLocked       RE_GLOBAL(0x00543080, u8)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
RE_VAR(0x005F5288, void*, g_BeforeFlipFn);
#define g_BorderTop          g_AppDescriptor.hal.borderTop
#define g_BorderBottom       g_AppDescriptor.hal.borderBottom
#define g_Unk5F529C         RE_GLOBAL(0x005F529C, u32)

enum { MODE_LOADED = 4, TEXT_EXIT = 0x47, TEXT_EXIT2 = 0x13E, MENU_TEXTS = 19, MENU_PICTURES = 32 };

// Fills a picture of the page from a resource that holds its tiles one after the other.
void __fastcall Menu_LoadTextureSet(const char* name, u8 create, u32 unused1, u32 tile, u32 unused3, u32 unused4)
{
    (void)unused1;
    (void)unused3;
    (void)unused4;
    u32 length = gsys_GetResourceLength(g_LevelResGroup, name);
    u8* data = gsys_malloc(length, 4);
    if (data == NULL)
        data = gsys_malloc(length, 0);
    u32 size = gsys_GetResourceSize(g_LevelResGroup, name);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, size, data);
    gsys_UnloadResource(g_GameThreadId, slot);

    s32 count = 0;
    for (u32 at = 0; at < size - 0x10; count++)
        at += (*(const u32*)(data + at) + 7) & ~3u;

    HalMaterial material = { .flags = 1 };
    u32 at = 0;
    for (; count > 0; count--, tile++) {
        const u32* size = (const u32*)(data + at);      // a BitmapRes
        HalTexInfoFile* file = (HalTexInfoFile*)(size + 1);
#if UINTPTR_MAX > 0xffffffffu
        HalTexInfo info;
        HalTexInfo* tex = HalTexInfo_FromFile(&info, file, file);
#else
        HalTexInfo* tex = (HalTexInfo*)file;
        Bitmap_Relocate(tex, (u32)tex);
#endif
        tex->flags |= 0x20100;
        if (create)
            g_PictureTiles[tile] = hal_MaterialCreateAuto(&material, tex, 0);
        else
            hal_MaterialReload(g_PictureTiles[tile], &material, tex, 0);
        at += (*size + 7) & ~3u;
    }
    gsys_free(data);
}
RE_HOOK(0x004C0C80, Menu_LoadTextureSet);

// Makes the materials of all pictures of the mode, and loads those of the page.
void __cdecl Menu_LoadPictures(void)
{
    const Picture* const* groups = g_MenuModes[g_MenuMode].pictures;
    if (groups == NULL)
        return;
    u32 largest = 0, total = 0;
    for (const Picture* const* g = groups; *g != NULL; g++) {
        u32 tiles = 0;
        for (const Picture* p = *g; p->numTiles != 0; p++) {
            tiles += p->numTiles;
            total += p->numTiles;
        }
        if (tiles > largest)
            largest = tiles;
    }
    g_PictureBuffer = gsys_malloc(largest << 12, 0);
    g_PictureTiles = gsys_malloc(total * 2, 0);

    HalMaterial material = { .flags = 1 };
    HalTexInfo texture = { 0 };
    texture.mip[0] = g_PictureBuffer;
    texture.mip[1] = g_PictureBuffer + 0x800;
    texture.name = material.name;
    texture.mipCount = 1;
    u32 tile = 0;
    for (u32 i = 0; g_MenuModes[g_MenuMode].pictures[i] != NULL; i++) {
        const Picture* group = g_MenuModes[g_MenuMode].pictures[i];
        u32 done = 0;                   // tiles of the group
        for (Picture* p = (Picture*)group; p->numTiles != 0; p++) {
            p->firstTile = (u16)tile;
            if (p->tileW != 0) {
                texture.flags = p->flags | 0x20100;
                if (!(p->flags & 7))
                    texture.flags |= 2;
                texture.width = p->tileW;
                texture.height = p->tileH;
                u32 offset = done << 12;
                for (u32 k = 0; k < p->numTiles; k++, tile++, done++, offset += 0x1000) {
                    g_PictureTiles[tile] = hal_MaterialCreateAuto(&material, &texture, 0);
                    hal_Nop_40d830();
                }
                if (group == g_Pictures && !(p->flags & 0x20000)) {
                    Picture_Load(p);
                    Picture_NopWait();
                }
            } else {
                u32 now = group == g_Pictures && !(p->flags & 0x20000);
                Menu_LoadTextureSet(p->name, 1, now, tile, done, 0x1000);
                tile += p->numTiles;
                done += p->numTiles;
            }
        }
    }
}
RE_HOOK(0x004C08E0, Menu_LoadPictures);

// The same mode again: the materials are there, only the page's pictures are loaded.
void __cdecl Menu_ReloadPictures(void)
{
    const Picture* const* g = g_MenuModes[g_MenuMode].pictures;
    if (g == NULL)
        return;
    u32 tile = 0;
    const Picture* p;
    for (; (p = *g) != NULL && p != g_Pictures; g++)
        for (const Picture* q = p; q->numTiles != 0; q++)
            tile += q->numTiles;
    // Quirk: a page whose pictures are not in the list of its mode reads from address 0 here.
#ifdef RE_FIXES
    if (p == NULL)
        return;
#endif
    for (u32 done = 0; p->numTiles != 0; p++) {
        if (!(p->flags & 0x20000)) {
            if (p->tileW != 0) {
                Picture_Load(p);
                Picture_NopWait();
            } else {
                Menu_LoadTextureSet(p->name, 0, 1, tile, done, 0x1000);
            }
        }
        tile += p->numTiles;
        done += p->numTiles;
    }
}
RE_HOOK(0x004C0BA0, Menu_ReloadPictures);

// The patch of a font: the "'" is the ',' moved up, and the space gets its own width.
static void PatchFont(Font* font, u8 offset, u8 advance)
{
    FontGlyph* glyphs = font->table->glyphs;
    hal_MemCopy(&glyphs[39], &glyphs[44], sizeof(FontGlyph));
    glyphs[39].yOffset = (s8)offset;
    glyphs[32].advance = (s8)advance;
}

// The fonts of the page, and the text in the corner while the input is locked.
void __fastcall Menu_LoadFonts(u8 exiting, u8 smallFont, u8 hudFont)
{
    if (smallFont) {
        g_SmallFont = Font_Load((const char*)RE_ADDR(0x0052346C), 0x10, 0);     // "industria"
        PatchFont(g_SmallFont, 0x0E, 3);
    } else {
        g_SmallFont = NULL;
    }
    if (hudFont) {
        g_HudFont = Font_Load((const char*)RE_ADDR(0x0052346C), 0x28, 0);
        g_HudFontHigh = Font_Load((const char*)RE_ADDR(0x005310E8), 0x28, 0);   // "diacritic"
        PatchFont(g_HudFont, 0x23, 8);
    } else {
        g_HudFont = NULL;
    }
    g_ScreenOverlay = NULL;
    if (!g_InputLocked)
        return;
    TextBitmap* text = Text_Create(0x20, 0, 0, 0);
    g_ExitText = text;
    g_ScreenOverlay = &text->bm;
    g_ScreenOverlay->flags = 0x51;
    g_ScreenOverlay->rgba[0][0] = 255;
    g_ScreenOverlay->rgba[0][1] = 0xAF;
    g_ScreenOverlay->rgba[0][2] = 0;
    g_ScreenOverlay->rgba[0][3] = 255;
    const char* s = Text_Get(exiting ? TEXT_EXIT2 : TEXT_EXIT, 0);
    Text_SetScale(g_ExitText, 0.8f, 0.8f);
    Font_SetSpacing(g_SmallFont, 0, 0);
    Text_Layout(s, g_SmallFont, 0.0f, 0.0f, g_ExitText, 0x14);
    g_ScreenOverlay->x = (f32)((long double)g_ScreenOverlay->scaleX * 165.0f);
    g_ScreenOverlay->y = (f32)((long double)g_ScreenOverlay->scaleY * 100.0f);
}
RE_HOOK(0x004C06E0, Menu_LoadFonts);

void __fastcall Menu_StartMusic(s32 song)
{
    g_Song = song;
    if (song < 0)
        return;
    Sound_Init();
    sndSetReverb(0, &g_MenuReverb);
    Sound_LoadSongGroup((u16)song);
    Audio_LoadSong(song);
    Sound_SongPlay((u16)song, NULL);
    sndVolume(0x7F, 0, 0xFD);
    sndVolume(0x6E, 500, 0xFE);
    SpeechPlayer_Init(1);
    Speech_LoadBank();
}
RE_HOOK(0x004C04B0, Menu_StartMusic);

// Makes the page ready: the video mode and its resources (only when the mode changes), the pictures, the texts.
void __fastcall Menu_Open(u32 mode, s32 song, u32 numPictures, u32 numLines, u32 numRects, u32 numAnims, const Picture* pictures,
                          const MenuLine* lines, const MenuRect* rects, MenuAnim* anims)
{
    g_PictureCount = numPictures;
    g_AnimCount = numAnims;
    g_LineCount = numLines;
    g_Rects = rects;
    g_RectCount = numRects;
    g_Pictures = pictures;
    g_Lines = lines;
    g_Anims = anims;
    const MenuMode* m = &g_MenuModes[mode];

    if (mode != g_MenuMode) {
        hal_MemCopy(&g_SavedDescriptor, &g_AppDescriptor, sizeof(AppDescriptor));
        g_MenuMode = mode;
        g_AppDescriptor.video.width = g_ScreenWidth;
        const u16 screenH = g_ScreenHeight;
#ifdef RE_ENHANCEMENTS
        g_MenuScaleX = hal_Rounded((long double)screen_LayoutWidth() / m->width);
#else
        g_MenuScaleX = hal_Rounded((long double)g_ScreenWidth / m->width);
#endif
        g_MenuScaleY = hal_Rounded((long double)screenH / (m->height + m->borderTop + m->borderBottom));
        if (mode == 1 || mode == 2 || mode == 3) {
            g_MenuScaleX = hal_Rounded((long double)g_MenuScaleX * 1.015625f);
            g_MenuScaleY = hal_Rounded((long double)g_MenuScaleY * 1.0208334f);
        }
        g_AppDescriptor.hal.vsync = m->vsync;
        g_BorderTop = (u16)(s32)((long double)m->borderTop * g_MenuScaleY);
        g_BorderBottom = (u16)(s32)((long double)m->borderBottom * g_MenuScaleY);
        g_AppDescriptor.video.height = (u16)(screenH - g_BorderBottom - g_BorderTop);
        g_AppDescriptor.video.fullscreen = m->fullscreen;
        g_AppDescriptor.sound.numVoices = m->numVoices;
        g_AppDescriptor.sound.musicVoices = m->musicVoices;
        g_AppDescriptor.sound.sfxVoices = m->sfxVoices;
        g_AppDescriptor.sound.sampleRate = m->sampleRate;
        g_AppDescriptor.sound.auxEnable = m->auxEnable;
        gsys_ChangeMode(&g_AppDescriptor.video, &g_AppDescriptor.hal, &g_AppDescriptor.sound);

        g_LevelResGroup = gsys_RegisterResource((const char*)RE_ADDR(0x005216A4));   // "data"
        Input_ClearQueue();
        TextFile_Load((const char*)RE_ADDR(0x005310D8), 0);                          // "txt_frontend"
        Backdrop_ClearHeights();
        const u8 level = g_StartLevel;
        g_StartLevel = (u8)((mode != MODE_LOADED) + LEVEL_MENU);                  // the texture pool sizes itself by it
        TexPool_Init();
        g_StartLevel = level;
        Model_InitSystem(0xFFFF, 0xFFFF);
        Stream_StartThread();
        Picture_NopInit();
        Menu_LoadPictures();
        g_SliderMaterial = Image_LoadMaterial((const char*)RE_ADDR(0x005310B8), 0, 0);  // "backdrop/slider_rectangle"
        g_MenuPictures = gsys_malloc(MENU_PICTURES * sizeof(HalBitmap), 0);
        g_Texts = gsys_malloc(MENU_TEXTS * sizeof *g_Texts, 0);
        Menu_LoadFonts(1, 1, 1);
        for (u32 i = 0; i < MENU_TEXTS; i++)
            g_Texts[i] = (HudSprite*)Text_Create(0x258, 0, 0, 0);
        g_MenuBitmaps = BitmapList_Create(0x20);
        Menu_StartMusic(song);
        Menu_NopOpen();
    } else {
        Menu_ReloadPictures();
        while (g_MenuBitmaps->count != 0)
            BitmapList_Remove(g_MenuBitmaps, g_MenuBitmaps->entries[0].bm);
    }

#ifdef RE_ENHANCEMENTS
    // The pages are 4:3. Pictures wait beside them before they slide in: black bars over the sides of a wide screen.
    if (screen_SideWidth() > 0)
        hal_SetViewRect(0, (s16)screen_SideWidth(), -1, (s16)(g_ScreenWidth - screen_SideWidth()), (s16)g_AppDescriptor.video.height,
                        0, 0, 0);
    else
        hal_ClearViewRect();
#endif
    hal_SetBorderColor(0, 0, 0);
    hal_SetDefaultRenderMode(1);
    hal_Stub_40cfa0();
    hal_SetBorderFlagC(m->borderFlagC);
    hal_SetBorderFlagB(m->borderFlagB);
    hal_SetBorderFlagA(m->borderFlagB || m->borderFlagC);
#ifdef RE_STANDALONE
    memset(&g_MenuView, 0, sizeof g_MenuView);
#else
    memset(&g_MenuView, 0, 0x84);       // with an unused matrix behind it
#endif
    g_MenuView.width = (s16)g_AppDescriptor.video.width;
    g_MenuView.height = (s16)g_AppDescriptor.video.height;
    g_MenuView.centerX = (s16)((s16)g_AppDescriptor.video.width >> 1);
    g_MenuView.centerY = (s16)((s16)g_AppDescriptor.video.height >> 1);
    g_MenuView.fovDeg = 45.0f;
    g_MenuView.zNear = 1.953125f;
    g_MenuView.zFar = 70.3125f;
    hal_MtxIdentity(&g_MenuView.view);
    memset(g_MenuPictures, 0, MENU_PICTURES * sizeof(HalBitmap));
    for (u32 i = 0; i < MENU_TEXTS; i++)
        g_Texts[i]->count = 0;
    Random_SetSeed(0x10);
    g_Time = 0.0f;
}
RE_HOOK(0x004BFF20, Menu_Open);

void __cdecl Menu_Close(void)
{
    g_Unk5F529C = 0;
    g_BeforeFlipFn = NULL;
    hal_Nop_40d7f0();
    hal_BackendEndScene();
    Menu_NopClose();
    if (g_Song >= 0) {
        sndSilence();
        while (!sndIsIdle()) {
        }
        Speech_Shutdown();
    }
    Picture_NopFree();
    Nop_439B60();
    Model_FreeAll();
    TextFile_FreeAll();
    gsys_UnregisterResource(g_LevelResGroup);
    hal_MemCopy(&g_AppDescriptor, &g_SavedDescriptor, sizeof(AppDescriptor));
    g_MenuMode = ~0u;
}
RE_HOOK(0x004C03F0, Menu_Close);

// Counts the delay down and plays the sound of a picture that slides in.
void __fastcall Menu_SoundDelayed(f32* delay)
{
    const long double left = (long double)*delay - g_MenuDelta;
    *delay = (f32)left;
    if (left < 0.0f) {
        *delay = 1000000000.0f;
        sndFXPitchBend(sndFXStart(0x9A, 0x38, 0x40, 0), 0x1000);
    }
}
RE_HOOK(0x004C0540, Menu_SoundDelayed);

void __cdecl Menu_SoundCancel(void)
{
    sndFXStart(0x5B, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C0590, Menu_SoundCancel);

// A letter is taken off a name.
void __cdecl Menu_SoundErase(void)
{
    sndFXStart(0x5F, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C05C0, Menu_SoundErase);

void __cdecl Menu_SoundConfirm(void)
{
    sndFXStart(0x59, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C05F0, Menu_SoundConfirm);

// A letter is added to a name.
void __cdecl Menu_SoundType(void)
{
    sndFXStart(0x84, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C0620, Menu_SoundType);

void __cdecl Menu_SoundMove(void)
{
    sndFXStart(0x5A, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C0650, Menu_SoundMove);

void __cdecl Menu_SoundToggle(void)
{
    sndFXStart(0x5D, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C0680, Menu_SoundToggle);

void __cdecl Menu_SoundAccept(void)
{
    sndFXStart(0x5C, 0x7F, 0x40, 0);
}
RE_HOOK(0x004C06B0, Menu_SoundAccept);

void __fastcall Menu_PlacePicture(u32 index, u32 picture, u32 rect, u32 priority, u16 cols, u16 rows, u32 flags, s16* positions)
{
    HalBitmap* bm = &g_MenuPictures[index];
    bm->cols = cols;
    bm->rows = rows;
    bm->tiles = &g_PictureTiles[g_Pictures[picture].firstTile];
    bm->positions = positions;
    bm->flags = flags;
    bm->x = (f32)((long double)g_Rects[rect].x * g_MenuScaleX);
    bm->y = (f32)((long double)g_Rects[rect].y * g_MenuScaleY);
    bm->scaleX = (f32)((long double)g_Rects[rect].scaleX * g_MenuScaleX);
    bm->scaleY = (f32)((long double)g_Rects[rect].scaleY * g_MenuScaleY);
    BitmapList_Add(g_MenuBitmaps, bm, (u8)priority);
    BitmapList_SetVisible(g_MenuBitmaps, bm, 1);
}
RE_HOOK(0x004C0E30, Menu_PlacePicture);

void __fastcall Text_CreateLines(u32 count, const MenuLine* lines)
{
    g_LineCount = count;
    g_Lines = lines;
    g_Texts = gsys_malloc(count * sizeof *g_Texts, 0);
    for (u32 i = 0; i < g_LineCount; i++)
        g_Texts[i] = (HudSprite*)Text_Create(0x258, 0, 0, 0);
    for (u32 i = 0; i < g_LineCount; i++)
        g_Texts[i]->count = 0;
}
RE_HOOK(0x004C0F40, Text_CreateLines);

void __cdecl Text_FreeLines(void)
{
    for (s32 i = (s32)g_LineCount - 1; i >= 0; i--)
        gsys_free(g_Texts[i]);
    gsys_free(g_Texts);
}
RE_HOOK(0x004C0FE0, Text_FreeLines);

// Lays out the text of a line as its MenuLine says. With appendTo not -1 its characters move into that line's bitmap,
// so that both are drawn as one.
void __fastcall Text_PrintLine(s32 line, const char* text, f32 scale, s32 appendTo)
{
    const MenuLine* l = &g_Lines[line];
    HalBitmap* bm = (HalBitmap*)g_Texts[line];
    bm->scaleX = (f32)((long double)scale * l->scaleX * g_MenuScaleX);
    bm->scaleY = (f32)((long double)scale * l->scaleY * g_MenuScaleY);
    bm->flags = 0x51;
    memcpy(bm->rgba[0], l->rgba, 4);
    if (l->shadow) {
        bm->flags = 0x291;
        bm->shadowDx = (s8)(s32)((long double)l->shadowDx * g_MenuScaleX);
        bm->shadowDy = (s8)(s32)((long double)l->shadowDy * g_MenuScaleY);
        bm->shadowAlpha = 0xBE;
        memcpy(bm->rgba[3], l->shadowRgba, 4);
    }
    Font_SetSpacing(g_Fonts[l->font], l->spacing, (u8)l->lineSpacing);
    Text_Layout(text, g_Fonts[l->font], 0.0f, 0.0f, (TextBitmap*)g_Texts[line], (u8)l->flags);
    if (l->flags & TEXT_ORIGIN) {
        bm->x = (f32)((long double)l->x * g_MenuScaleX);
        bm->y = (f32)((long double)l->y * g_MenuScaleY);
    }
    if (appendTo == -1)
        return;

    HalBitmap* from = (HalBitmap*)g_Texts[line];
    HalBitmap* to = (HalBitmap*)g_Texts[appendTo];
    const s16 dx = (s16)(s32)(((long double)from->x - to->x) / to->scaleX);
    const s16 dy = (s16)(s32)(((long double)from->y - to->y) / from->scaleY);
    hal_MemCopy(to->tiles + to->cols, from->tiles, from->cols * 2);
    hal_MemCopy(to->positions + 2 * to->cols, from->positions, from->cols * 4);
    for (s32 i = to->cols; (i & 0xFFFF) < from->cols + to->cols; i++) {
        to->positions[2 * (i & 0xFFFF)] += dx;
        to->positions[2 * (i & 0xFFFF) + 1] += dy;
    }
    to->cols += from->cols;
    from->cols = 0;
}
RE_HOOK(0x004C1020, Text_PrintLine);

// Chains the texts that have something to show, and the overlay before them.
HudSprite* __cdecl Text_LinkLines(void)
{
    HudSprite* head = NULL;
    for (u32 i = 0; i < g_LineCount; i++) {
        HudSprite* text = g_Texts[i];
        if (text->count != 0 && text->alpha != 0) {
            text->next = head;
            head = g_Texts[i];
        }
    }
    if (g_ScreenOverlay != NULL) {
        g_ScreenOverlay->next = (HalBitmap*)head;
        head = (HudSprite*)g_ScreenOverlay;
    }
    return head;
}
RE_HOOK(0x004C1270, Text_LinkLines);

void __cdecl Menu_AnimateIn(void)
{
    for (u32 i = 0; i < g_AnimCount; i++) {
        MenuAnim* a = &g_Anims[i];
        a->time = 0.0f;
        if (a->type == MENUANIM_SWING) {
            a->delay = a->from;
            a->tail = a->to;
        }
    }
    g_MenuForward = 1;
}
RE_HOOK(0x004C12F0, Menu_AnimateIn);

void __cdecl Menu_AnimateOut(void)
{
    for (u32 i = 0; i < g_AnimCount; i++) {
        MenuAnim* a = &g_Anims[i];
        if (a->type != MENUANIM_SWING)
            a->time = a->length;
    }
    g_MenuForward = 0;
}
RE_HOOK(0x004C1380, Menu_AnimateOut);

// One step of an animation: writes its value times scale, and returns 1 once it has arrived.
u8 __fastcall Menu_Animate(u32 anim, f32* out, f32 scale)
{
    MenuAnim* a = &g_Anims[anim];
    if (a->type == MENUANIM_SWING) {
        const long double time = (long double)g_MenuDelta + a->time;
        a->time = (f32)time;
        const long double period = (long double)6.2831855f / a->delay;
        if (time > period)
            a->time = (f32)(time - period);
        *out = (f32)((sinl((long double)hal_Rounded(a->time) * a->delay - 1.5707963705062866) + 1.0f) * a->tail * scale);
        return 0;
    }
    if (g_MenuForward) {
        const long double time = (long double)g_MenuDelta + a->time;
        a->time = (f32)time;
        if (time >= a->length) {
            *out = (f32)((long double)scale * a->to);
            return 1;
        }
    } else {
        const long double time = (long double)a->time - g_MenuDelta;
        a->time = (f32)time;
        if (!(time > 0.0f)) {
            *out = (f32)((long double)scale * a->from);
            return 1;
        }
    }

    const long double time = hal_Rounded(a->time);
    long double t;
    if (!(time > a->delay))
        t = 0.0f;
    else if (!((long double)a->length - a->tail > time))
        t = 1.0f;
    else
        t = (time - a->delay) / (a->length - ((long double)a->tail + a->delay));
    switch (a->type & 0xF) {
    case MENUANIM_SLOWDOWN: {
        const long double u = 1.0f - t;
        t = 1.0f - u * u;
        break;
    }
    case MENUANIM_BOUNCE: {
        const f32 r = hal_Rounded(1.0f / (t * 0.8f + 0.3f));
        t = (cosl(t * 7.853981852531433) * r * r * r - 37.037f) * -0.027000029f;
        break;
    }
    }
    *out = (f32)((((long double)a->to - a->from) * t + a->from) * scale);
    return 0;
}
RE_HOOK(0x004C13F0, Menu_Animate);

// Both are left over: they only return.
void __cdecl Menu_NopOpen(void)
{
}
RE_HOOK(0x004C6960, Menu_NopOpen);

void __cdecl Menu_NopClose(void)
{
}
RE_HOOK(0x004C6980, Menu_NopClose);
