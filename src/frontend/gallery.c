// The extra pages that show pictures: the team, the time line, and the concept art with its juke box.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/backdrop.h"
#include "frontend/gallery.h"
#include "frontend/jpeg.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "musyx/lib.h"
#include "sound/sound.h"
#include "dx_glue/screen_size.h"
#include "main/game_flags.h"

RE_FUNC(0x0040CF70, u8, __fastcall, hal_SetDefaultRenderMode, (u8 mode));
RE_FUNC(0x0040CFA0, u8, __cdecl, hal_Stub_40cfa0, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));

enum { SONGS = 69, ART_STRIPS = 120, COLOUR_SET = 4, TITLE_TEXT = 8 };

// What an item of the menu does.
enum {
    GALLERY_ITEM_PAGE = 1,
    GALLERY_ITEM_BACK = 0x13,
    GALLERY_ITEM_PREV = 0x16,
    GALLERY_ITEM_PLAY = 0x17,
    GALLERY_ITEM_NEXT = 0x18,
    GALLERY_ITEM_SHOW = 0x19            // the pictures one after the other
};

RE_VAR(0x00556EE8, GalleryMenu, g_GalleryMenu);
RE_VAR_DEF(0x00556EE8, 0x118, GalleryMenu, g_GalleryMenu);
RE_VAR(0x00557000, Backdrop*, g_GalleryBackdrop);
RE_VAR_DEF(0x00557000, 4, Backdrop*, g_GalleryBackdrop);
#define g_SongName          RE_ARRAY(0x00557004, char)
RE_VAR(0x005313B8, const char* [70], g_SongNames);
RE_VAR_DATA(0x005313B8, 0x118, const char* [70], g_SongNames,
{
    "MAIN TITLE", "JINGLE1", "JINGLE2", "JINGLE3", "JINGLE4", "JINGLE5", "JINGLE6", "JINGLE7", "JINGLE8", "JINGLE9",
    "JINGLE10", "JINGLE11", "JINGLE12", "JINGLE13", "ENCOUNTER", "FLAG PARADE", "BATTLEPLANS", "DROIDBATTLE",
    "ANAKIN DESTROYS", "ANAKIN DESTROYS CUT", "PANAKA", "TRIP TO NABOO", "INVASION1", "INVASION1 HIDE",
    "INVASION1 RUN", "THEED ALLEYS", "INVASION1 HIDE2", "INVASION1 ACTION", "INVASION1 THEME", "FARMLANDS ESCAPE1",
    "FARMLANDS MAIN", "MOUNTAIN THEME", "FREE THE HOMESTEAD", "THE SMUGGLER", "ON THE HILL", "MOUNTAIN REPRISE",
    "DARKNESS", "EVIL FORCES", "TRAPPED", "SUSPENSE ACTION", "BATTLE STAPS", "DRAMATIC ACTION", "HUNT FOR REVENGE",
    "MISSION SELECT", "EXTENDED ACTION", "EASY FIGHT", "SADNESS & HOPE", "TENSION", "VICTORY", "THE HANGAR",
    "HIGH MOUNTAINS", "TITLE THEME", "FATES REMIX", "ACTION 1", "ACTION 2", "ACTION 3", "ACTION 4", "ACTION 5",
    "ACTION 6", "ACTION 7", "LIBERATION RUN", "CUTSCENE CHOIR", "MISSION COMPLETE", "MISSION FAILED",
    "JINGLE GAME OVER", "JINGLE POWER UP", "LOGO INTRO", "MAIN TITLE 2", "CELEBRATION", "CREDITS",
});
#define g_GalleryReverb     RE_GLOBAL(0x005314D0, SAL_REVERB)
#define g_GalleryTitle      RE_ARRAY(0x00555ED4, char)
#define g_TextColour        RE_ARRAY(0x0052BD74, u8)
#define g_BackColour    RE_GLOBAL(0x0052BD5C, u32)
#define g_OptionFlags        RE_GLOBAL(0x00543074, u32)
RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);

void __cdecl Gallery_CreateTexts(void)
{
    hal_SetDefaultRenderMode(0);
    hal_Stub_40cfa0();
    BitmapList* list = BitmapList_Create(0x40);
    g_MenuBitmaps = list;
    TextSet_Create(list, COLOUR_SET, 10, 0x20);
    TextSet_Create(g_MenuBitmaps, 5, 3, 0x10);
    TextSet_SetShadow(COLOUR_SET, 0xF8, 8, &g_BackColour, 0xF5);
    TextSet_AddToList(5, 0x14);
    TextSet_AddToList(COLOUR_SET, 0x14);
    TextSet_SetLayout(TEXTSET_CENTRE, 0x200, 0);
    Shadow_CreateMaterials(150.0f);
}
RE_HOOK(0x004C5970, Gallery_CreateTexts);

// The colour of the chosen item, between orange and yellow by the time.
void __fastcall Gallery_Colour(u32* r, u32* g, u32* b, f32 t)
{
    const long double s = (sinl((long double)t * 3.5) + 1.0f) * 0.5f;
    *b = 255;
    *g = 255;
    *r = 255;
    *g = (u32)(s32)((long double)(s32)*g * s * 0.775f + 0.225f);
    *b = (u32)(s32)((long double)(s32)*b * s * 0.968f + 0.032f);
}
RE_HOOK(0x004C5A30, Gallery_Colour);

GalleryMenu* __fastcall Gallery_InitMenu(u8 kind)
{
    GalleryMenu* m = &g_GalleryMenu;
    memset(m, 0, sizeof *m);
    m->kind = m->back = kind;
    for (u32 i = 0; i < 8; i++)
        m->scales[i] = 0.75f;
    m->offsetY = 0x28;
    u8 count = 0;
    if (kind == GALLERY_CONCEPT) {
        m->title = g_GalleryTitle;
        m->back = GALLERY_TIME;
        m->texts[0] = (char*)RE_ADDR(0x005319D0);    // "prev"
        m->ids[0] = GALLERY_ITEM_PREV;
        m->texts[1] = (char*)RE_ADDR(0x005319C8);    // "song"
        m->ids[1] = GALLERY_ITEM_PLAY;
        m->texts[2] = (char*)RE_ADDR(0x005319C0);    // "next"
        m->ids[2] = GALLERY_ITEM_NEXT;
        count = 3;
        m->pos[0][0] = -215;
        m->pos[2][0] = 215;
        m->pos[0][1] = 185;
        m->pos[1][1] = 149;
        m->pos[2][1] = 113;
        m->selected = 2;
    } else if (kind == GALLERY_TIME) {
        m->title = g_GalleryTitle;
        m->texts[0] = Text_Get(0x161, 0);
        m->ids[0] = GALLERY_ITEM_PAGE;
        m->next[0] = GALLERY_CONCEPT;
        m->texts[1] = Text_Get(0x162, 0);
        m->ids[1] = GALLERY_ITEM_SHOW;
        m->texts[2] = Text_Get(0x125, 0);
        m->ids[2] = GALLERY_ITEM_BACK;
        count = 3;
        m->titlePos[1] = 0x11;
        m->pos[2][0] = m->pos[1][0] = m->pos[0][0] = 190;
        m->pos[1][1] = m->pos[0][1] = 70;
        m->pos[2][1] = 87;
    }

    m->count = count;
    m->mask = 0;
    for (u32 i = 0; i < count; i++)
        if (strlen(m->texts[i]) != 0)
            m->mask |= 1u << i;
    // Quirk: a kind without items would never leave this loop.
#ifdef RE_FIXES
    while (m->selected < count && (!(m->mask & (1u << (m->selected & 31))) || m->ids[m->selected] == 0))
        m->selected++;
    if (m->selected >= count)
        m->selected = 0;
#else
    while (!(m->mask & (1u << (m->selected & 31))) || m->ids[m->selected] == 0)
        m->selected++;
#endif

    Gallery_PlaceItems(m, (1u << (count & 31)) - 1, 1);

    const s32 half = count * 0x24 / 2;
    const s32 y = m->titlePos[1] - half;
    TextSet_SetText(COLOUR_SET, (char*)m->title, TITLE_TEXT, (f32)(m->titlePos[0] - 0x100), (f32)(y + m->offsetY - 0x48));
    for (u32 c = 0; c < 3; c++)
        g_TextSets[COLOUR_SET]->texts[TITLE_TEXT].rgba[0][c] = g_TextColour[c];
    HalBitmap* title = &g_TextSets[COLOUR_SET]->texts[TITLE_TEXT];
    title->x = hal_Rounded((long double)title->x * g_MenuScaleX);
    title->y = hal_Rounded((long double)title->y * g_MenuScaleY);
    title->scaleX = hal_Rounded((long double)title->scaleX * g_MenuScaleX);
    title->scaleY = hal_Rounded((long double)title->scaleY * g_MenuScaleY);
    m->titleX = title->x;
    m->titleY = title->y;
    m->glow = 0.0f;
    return m;
}
RE_HOOK(0x004C5080, Gallery_InitMenu);

// Writes the texts of the items given by a mask to their places.
void __fastcall Gallery_PlaceItems(GalleryMenu* m, u32 which, u8 hide)
{
    for (u32 i = 0; i < m->count; i++) {
        if (!(which & (1u << (i & 31))))
            continue;
        const f32 y = (f32)((long double)(i * 0x24) - (long double)(m->count * 0x24) * 0.5f + m->pos[i][1] + m->offsetY);
        TextSet_SetText(COLOUR_SET, m->texts[i], (u16)i, (f32)(m->pos[i][0] - 0x100), y);
        TextSet_SetScale(COLOUR_SET, (u16)i, m->scales[i]);
        if (hide)
            TextSet_SetAlpha(COLOUR_SET, (u16)i, 0);
        const HalBitmap* bm = &g_TextSets[COLOUR_SET]->texts[i];
        m->itemX[i] = bm->x;
        m->itemY[i] = bm->y;
    }
}
RE_HOOK(0x004C54B0, Gallery_PlaceItems);

// Colours the items and, while they appear or go (t below 1), fades them in; with slide they come in from the sides.
void __fastcall Gallery_DrawItems(GalleryMenu* m, u8 moving, f32 t, u8 slide)
{
    const f32 time = hal_Rounded((long double)g_MenuDelta + m->time);
    m->time = time;
    u32 r, g, b;
    Gallery_Colour(&r, &g, &b, time);
    u8 colour[3];
    colour[0] = (u8)((s32)r < 255 ? r : 255);
    colour[1] = (u8)((s32)g < 255 ? g : 255);
    colour[2] = (u8)((s32)b < 255 ? b : 255);

    u8 flip = 0;
    f32 offset = 250.0f;
    const s32 alpha = (s32)((long double)Math_EaseInOut(t) * 255.0f);
    if (slide) {
        HalBitmap* title = &g_TextSets[COLOUR_SET]->texts[TITLE_TEXT];
        const long double v = (long double)Math_EaseInOut(hal_Rounded(1.0f - (long double)t)) * 250.0f;
        offset = 300.0f;
        flip = 1;
        title->x = hal_Rounded(v + m->titleX);
    }

    for (s32 i = 0; i < m->count; i++) {
        if (!(m->mask & (1u << (i & 31))))
            continue;
        const u8* c = i == m->selected ? colour : g_TextColour;
        if (m->ids[i] == 0)
            c = g_TextColour;
        HalBitmap* bm = &g_TextSets[COLOUR_SET]->texts[i];
        bm->rgba[0][0] = c[0];
        bm->rgba[0][1] = c[1];
        bm->rgba[0][2] = c[2];
        if (i == m->selected) {
            bm->shadowDx = (s8)(s32)((long double)m->glow * -4.0f);
            bm->shadowDy = (s8)(s32)((long double)m->glow * 4.0f);
        } else {
            bm->shadowDx = -8;
            bm->shadowDy = 8;
        }
        if (moving) {
            bm->rgba[0][3] = (u8)alpha;
            if (slide) {
                const f32 sign = flip ? -1.0f : 1.0f;
                const long double v = (long double)Math_EaseInOut(hal_Rounded(1.0f - (long double)t)) * sign;
                flip = !flip;
                bm->x = hal_Rounded(v * offset + m->itemX[i]);
                offset = hal_Rounded((long double)offset + 50.0f);
            }
        }
        BitmapList_SetVisible(g_MenuBitmaps, bm, bm->rgba[0][3] > 0);
    }

    if (m->glow < 2.0f || t < 1.0f) {
        const long double glow = (long double)g_MenuDelta * 14.0f + m->glow;
        m->glow = hal_Rounded(glow);
        if (!(glow < 2.0f))
            m->glow = 2.0f;
    }
    TextSet_SetAlpha(COLOUR_SET, TITLE_TEXT, (u8)alpha);
}
RE_HOOK(0x004C5620, Gallery_DrawItems);

// The juke box shows the song's name as its middle item.
void __fastcall Gallery_SetSong(GalleryMenu* m, s32 song)
{
    sprintf(g_SongName, "%s", g_SongNames[song]);
    m->texts[1] = g_SongName;
    Gallery_PlaceItems(m, 7, 0);
}
RE_HOOK(0x004C4E80, Gallery_SetSong);

// Picture -1 is the one shown first.
void __fastcall Gallery_LoadConceptArt(s32 picture)
{
    char name[32];
    sprintf(name, "backdrop/conc%02d", (int)(picture + 1));
    Gallery_LoadPicture(name);
}
RE_HOOK(0x004C4ED0, Gallery_LoadConceptArt);

// Decodes a picture into the tiles the backdrop already has.
void __fastcall Gallery_LoadPicture(const char* name)
{
    u8* pixels = gsys_malloc(0x10000, 0);
    JpegConfig cfg;
    HalMaterial material;
    HalTexInfo texture;
    u8 error;
    memset(&cfg, 0, sizeof cfg);
    memset(&material, 0, sizeof material);
    memset(&texture, 0, sizeof texture);
    cfg.tileW = 0x40;
    cfg.tileH = 0x20;
    cfg.mode = 2;
    material.flags = 1;
    texture.mip[0] = pixels;
    texture.name = material.name;
    texture.width = 0x40;
    texture.height = 0x20;
    texture.mipCount = 1;
    texture.flags = 2;

    JpegDec* jpeg = JpegDec_Create(name, &cfg, &error);
    for (u32 i = 0; i < ART_STRIPS; i++) {
        JpegDec_DecodeStrip(jpeg, pixels, 0);
        hal_MaterialReload(g_GalleryBackdrop->bitmap->tiles[i], &material, &texture, 0);
    }
    JpegDec_Free(jpeg);
    gsys_free(pixels);
}
RE_HOOK(0x004C4F10, Gallery_LoadPicture);

// The picture is there as soon as it was asked for.
u8 __cdecl Gallery_IsPictureReady(void)
{
    return 1;
}
RE_HOOK(0x004C5040, Gallery_IsPictureReady);

BitmapList* __cdecl Gallery_GetBitmaps(void)
{
    return g_MenuBitmaps;
}
RE_HOOK(0x004C5060, Gallery_GetBitmaps);

// The next item from the selected one in a direction, past those that are not there or cannot be chosen (8).
static void Step(GalleryMenu* m, s32 direction)
{
    do {
        if (direction > 0) {
            if (++m->selected == m->count)
                m->selected = 0;
        } else {
            if (--m->selected == 0xFF)
                m->selected = (u8)(m->count - 1);
        }
    } while (!(m->mask & (1u << (m->selected & 31))) || m->ids[m->selected] == 0 || m->ids[m->selected] == 8);
}

static void Select(u32 fx)
{
    sndFXStart((u16)fx, 0x6E, 0x40, 0);
}

void __fastcall Gallery_Run(u32 kind)
{
    const u8 team = kind == GALLERY_TEAM, time = kind == GALLERY_TIME;
    Menu_Open(7, -1, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    hal_SetDefaultRenderMode(0);
    hal_Stub_40cfa0();
    hal_SetBorderColor(0, 0, 0);
    hal_SetBorderFlagA(0);
    hal_SetBorderFlagC(1);
    hal_SetBorderFlagB(0);

    Backdrop* backdrop = Backdrop_Load(team ? "team" : time ? "time" : "conc00", 2, 0x40, 0x20, 0, 0);
    g_GalleryBackdrop = backdrop;
    HalBitmap* bm = backdrop->bitmap;
#ifdef RE_ENHANCEMENTS
    bm->x = (f32)-(screen_LayoutWidth() / 2);
#else
    bm->x = (f32)-((s16)g_AppDescriptor.video.width / 2);
#endif
    bm->y = (f32)-((s16)g_AppDescriptor.video.height / 2);
    bm->scaleX = hal_Rounded((long double)bm->scaleX * g_MenuScaleX);
    bm->scaleY = hal_Rounded((long double)bm->scaleY * g_MenuScaleY);
    bm->flags |= 2;

    Gallery_CreateTexts();
    GalleryMenu* menu = Gallery_InitMenu(GALLERY_TIME);

    u8 quit = 0, leaving = 0;
    f32 fade = 0.0f, items = 0.0f, held = 0.0f, music = 0.0f, before = 0.0f;
    s32 shown = 0;                  // the picture of the show
    u32 show = 0, state = 0, nextKind = 0;
    s32 song = team ? 0x44 : time ? -1 : 0x3E;
    s32 playing = song;
    s32 handle = -1;
    u16 cycles = 3;
    s32 pending = 0;

    if (song >= 0) {
        Sound_Init();
        sndSetReverb(0, &g_GalleryReverb);
        sndVolume(0x6E, 0, 0xFD);
        sndVolume(0x6E, 500, 0xFE);
        Sound_LoadSongGroup((u16)song);
        Audio_LoadSong(song);
        handle = (s32)Sound_SongPlay((u16)song, NULL);
    }

    for (;;) {
        g_MenuDelta = Frontend_GetFrameDelta();
        gsys_PollInput();
        Input_Poll();
        hal_Nop_406990();
        g_MenuView.overlays = NULL;
        g_MenuView.bitmaps = NULL;
        g_MenuView.root = NULL;

        if (team) {
            const long double half = (long double)g_MenuDelta * 0.5f;
            if (!leaving) {
                const long double v = half + fade;
                fade = hal_Rounded(v);
                if (v > 1.0f)
                    fade = 1.0f;
                if (Input_Buttons(0) & 0xD000) {
                    Select(0x59);
                    sndVolume(0, 1000, 0xFD);
                    leaving = 1;
                }
            } else {
                const long double v = fade - half;
                fade = hal_Rounded(v);
                if (v < 0.0f)
                    break;
            }
        } else if (time) {
            const long double d = (long double)g_MenuDelta * 2;
            if (!leaving) {
                const long double v = d + fade;
                fade = hal_Rounded(v);
                if (v > 1.0f) {
                    fade = 1.0f;
                    held = hal_Rounded((long double)g_MenuDelta + held);
                }
                if (held > 2.0f)
                    leaving = 1;
            } else {
                const long double v = fade - d;
                fade = hal_Rounded(v);
                if (v < 0.0f) {
                    fade = 0.0f;
                    if (--cycles == 0)
                        break;
                }
            }
        } else {
            u8 musicOnly = 0, checkInput = 0;
            if (state == 2) {
                const long double v = (long double)items - g_MenuDelta;
                items = hal_Rounded(v);
                if (v < 0.0f)
                    items = 0.0f;
                if (show == 2 || show == 1) {
                    if (fade > 0.0f) {
                        const long double f = (long double)fade - g_MenuDelta;
                        fade = hal_Rounded(f);
                        if (f < 0.0f) {
                            fade = 0.0f;
                            Gallery_LoadConceptArt(show == 2 ? -1 : shown);
                        }
                    }
                    if (Gallery_IsPictureReady() && fade == 0.0f) {
                        if (show == 2) {
                            state = 0;
                        } else {
                            held = 0.0f;
                            show = 0;
                        }
                    }
                } else if (show == 0) {
                    const long double f = (long double)g_MenuDelta + fade;
                    fade = hal_Rounded(f);
                    if (f > 1.0f)
                        fade = 1.0f;
                    const long double h = (long double)g_MenuDelta + held;
                    held = hal_Rounded(h);
                    const u8 over = h > 30.0f;
                    if (over || (Input_Buttons(0) & 0xC00300)) {
                        if (Input_Buttons(0) & 0xC00300)
                            Select(0x5A);
                        if (Input_Buttons(0) & 0x800200) {
                            shown--;
                            if (shown < 0)
                                shown = 0x16;
                        } else if (++shown >= 0x17) {
                            shown = 0;
                        }
                        show = 1;
                    } else if (Input_Buttons(0) & 0x4020) {
                        show = 2;
                    }
                }
            } else if (state == 1) {
                if (leaving) {
                    const long double f = (long double)fade - g_MenuDelta;
                    fade = hal_Rounded(f);
                    if (f < 0.0f)
                        fade = 0.0f;
                }
                const long double v = (long double)items - g_MenuDelta;
                items = hal_Rounded(v);
                if (v < 0.0f) {
                    items = 0.0f;
                    if (leaving)
                        quit = 1;
                    Gallery_InitMenu((u8)nextKind);
                    if (nextKind == GALLERY_CONCEPT)
                        Gallery_SetSong(menu, playing);
                    state = 0;
                }
            } else if (state == 0) {
                if (quit)
                    break;
                if (music > 0.0f) {
                    musicOnly = 1;
                } else {
                    before = items;
                    const long double f = (long double)g_MenuDelta + fade;
                    fade = hal_Rounded(f);
                    if (f > 1.0f)
                        fade = 1.0f;
                    const long double v = (long double)g_MenuDelta + items;
                    items = hal_Rounded(v);
                    if (v > 1.0f) {
                        items = 1.0f;
                        checkInput = 1;
                    } else {
                        checkInput = !(items < 1.0f);
                    }
                }
            }

            if (checkInput) {
                const u8 old = menu->selected;
                if (Input_Buttons(0) & 0x500500)
                    Step(menu, 1);
                if (Input_Buttons(0) & 0xA00A00)
                    Step(menu, -1);
                if (menu->selected != old) {
                    Select(0x5A);
                    menu->glow = 0.0f;
                    menu->time = 0.5f;
                }

                u8 leave = 0, goOn = 0;     // fade out; go to the page nextKind
                if (Input_Buttons(0) & 0x4020) {
                    if (menu->kind == GALLERY_TIME) {
                        leave = 1;
                    } else if (menu->back != menu->kind) {
                        nextKind = menu->back;
                        Select(0x59);
                        state = 1;
                        goto music;
                    }
                }
                if (!leave) {
                    if (!(Input_Buttons(0) & 0x9000))
                        goto music;
                    switch (menu->ids[menu->selected]) {
                    case GALLERY_ITEM_PAGE:
                        nextKind = menu->next[menu->selected];
                        if (nextKind == GALLERY_CONCEPT && !(g_OptionFlags & OPT_SHOWROOM_ART))
                            Select(0x5B);       // not yet unlocked
                        else {
                            Select(0x59);
                            state = 1;
                        }
                        break;
                    case GALLERY_ITEM_BACK:
                        if (menu->kind == GALLERY_TIME)
                            leave = 1;
                        else
                            goOn = 1;
                        break;
                    case GALLERY_ITEM_PREV:
                        Select(0x59);
                        if (--song < 0)
                            song = SONGS - 1;
                        Gallery_SetSong(menu, song);
                        break;
                    case GALLERY_ITEM_NEXT:
                        Select(0x59);
                        if (++song == SONGS)
                            song = 0;
                        Gallery_SetSong(menu, song);
                        break;
                    case GALLERY_ITEM_PLAY:
                        if (music == 0.0f) {
                            sndVolume(0, 1000, 0xFD);
                            Select(0x59);
                            music = 0.001f;
                            pending = song;
                            musicOnly = 1;
                        }
                        break;
                    case GALLERY_ITEM_SHOW:
                        if (g_OptionFlags & OPT_SHOWROOM) {
                            Select(0x59);
                            held = 30.0f;
                            show = 0;
                            shown = -1;
                            state = 2;
                        } else {
                            Select(0x5B);
                        }
                        break;
                    }
                }
                if (leave) {
                    sndVolume(0, 1000, 0xFD);
                    leaving = 1;
                    goOn = 1;
                }
                if (goOn) {
                    Select(0x59);
                    nextKind = menu->back;
                    state = 1;
                }
            } else if (quit && !musicOnly) {
                break;
            }

        music:
            // a new song starts when the old one has faded out
            if (musicOnly || music > 0.0f) {
                const long double v = (long double)g_MenuDelta + music;
                music = hal_Rounded(v);
                if (v > 1.1f) {
                    sndSeqStop((u32)handle);
                    Sound_FreeSong((u16)playing);
                    playing = pending;
                    Sound_LoadSongGroup((u16)playing);
                    Audio_LoadSong(playing);
                    sndVolume(0x7F, 0, 0xFD);
                    handle = (s32)Sound_SongPlay((u16)playing, NULL);
                    music = 0.0f;
                }
            }

            Gallery_DrawItems(menu, items != before, items, 0);
            if (playing == song && menu->selected != 1 && menu->kind == GALLERY_CONCEPT)
                for (u32 i = 0; i < 3; i++)
                    g_TextSets[COLOUR_SET]->texts[1].rgba[0][i] = 0xFF;
            g_MenuView.overlays = BitmapList_Link(Gallery_GetBitmaps(), -1);
        }

        hal_SetBorderFlagA(fade == 0.0f);
        bm = g_GalleryBackdrop->bitmap;
        hal_SetDefaultRenderMode(fade < 1.0f);
        hal_Stub_40cfa0();
        const u8 level = (u8)(s32)((long double)fade * 255.0f);
        bm->rgba[0][0] = bm->rgba[0][1] = bm->rgba[0][2] = level;
        bm->rgba[0][3] = 0xFF;
        bm->next = g_MenuView.bitmaps;
        g_MenuView.bitmaps = bm;
        hal_BeginFrame();
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();
    }

    sndSilence();
    while (!sndIsIdle()) {
    }
    Menu_Close();
}
RE_HOOK(0x004C4120, Gallery_Run);
