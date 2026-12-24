// HUD: the handler of the display object. It loads the pictures, keeps the icons, the ammunition and the lives up to
// date, puts the sprites into the view and draws the wipe between two scenes.
#include "re/hook.h"
#include "craft/craft_vars.h"
#include "craft/players.h"
#include "main/score.h"
#include "main/radar.h"
#include "main/object.h"
#include "main/hal_helper.h"
#include "main/random.h"
#include "frontend/menu.h"
#include "gsys/gsys.h"
#include "dx_glue/screen_size.h"
#include "main/frame_step.h"
#include "main/game_flags.h"

#include <stdio.h>
#include <string.h>

#define g_HudValue       RE_GLOBAL(0x005570D0, u32)        // colour of the wipe; alpha set: the wipe closes
#define g_RadarAlpha     RE_GLOBAL(0x005570D4, f32)
#define g_HudList        RE_GLOBAL(0x005430DC, ObjId)      // g_ObjLists[13]
#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_LowMemory      RE_GLOBAL(0x00543418, u8)
RE_VAR(0x00555F3C, u8*, g_PictureBuffer);
RE_VAR(0x00555FE0, Font* [3], g_Fonts);       // [2]
#define g_ScreenWidth    RE_GLOBAL(0x00542D2C, u16)
#define g_ScreenHeight   RE_GLOBAL(0x00542D2E, u16)
RE_VAR(0x00531AD0, const char* [12], g_CraftPictures);  // [12] by craft type
RE_VAR_DATA(0x00531AD0, 0x30, const char* [12], g_CraftPictures,
{
    "ov/ovstap2", "ov/ovstap2", "ov/ovgian2", "ov/ovflash2", "ov/ovstarf2", "ov/ovtfgun2", "ov/ovnpc2",
    "ov/ovnbmbr2", "ov/ovaat2", "ov/ovswsp2", "ov/ovstarf2", "ov/ovsith2",
});
#define g_CraftOffsets   RE_ARRAY(0x00531B00, s8)          // [12][2]
RE_VAR(0x00531B18, const char* [9], g_WeaponPictures);  // [9]
RE_VAR_DATA(0x00531B18, 0x24, const char* [9], g_WeaponPictures,
{
    "ovmiss", "ovcm", "ovtorp", "ovbombs", "ovion", "ovhomer", "ovmissa", "ovabombs", "ovsithw",
});
#define g_WeaponOffsets  RE_ARRAY(0x00531B3C, s8)          // [9][2] with little memory, else
#define g_WeaponColours  RE_ARRAY(0x00531B50, u32)         // rgba

RE_FUNC(0x0042C020, s32, __fastcall, App_GetVideoSize, (s32 which));

enum { SPRITE_SHOWN = 0x2400003 };

// Always 0; the callers take it for "scale the sprite with the screen".
u32 __fastcall Hud_CopyName(char* dst, const char* src, u32 unused)
{
    (void)unused;
    if (src != NULL)
        strcpy(dst, src);
    return 0;
}
RE_HOOK(0x004C76A0, Hud_CopyName);

// The whole number below, except that negative whole numbers stay.
static f32 Floor(f32 v)
{
    s32 i = (s32)v;
    f32 whole = (f32)i;
    if (!(v < whole) && !(v > whole))
        return v;
    return v > 0.0f ? whole : (f32)(i - 1);
}

static CraftVars* PlayerCraft(const Hud* hud)
{
    return hud->player < 2 ? g_PlayerCraft[hud->player] : NULL;
}

static void SetColour(Hud* hud, u32 index, u8 r, u8 g, u8 b)
{
    hud->colors[index][0] = r;
    hud->colors[index][1] = g;
    hud->colors[index][2] = b;
}

static void SetRadarColour(Hud* hud, long double alignment)
{
    memset(hud->colors[5], (u8)(s32)(alignment * 255.0f), 4);
}

static void PlaceCraftIcon(Hud* hud, u32 scaled)
{
#ifdef RE_ENHANCEMENTS
    f32 sx = (f32)((long double)screen_LayoutWidth() * 0.0025f);
#else
    f32 sx = (f32)((long double)g_ScreenWidth * 0.0025f);
#endif
    f32 sy = (f32)((long double)g_ScreenHeight * 0.002232143f);
    HudSprite* icon = &hud->sprites[2];
    Hud_SetSprite(hud, 2, &hud->craftIcon, NULL, 0.0f, 0.0f, 0.7f, scaled);
    icon->flags |= SPRITE_SHOWN;
    icon->x = (f32)((long double)g_CraftOffsets[hud->craftType * 2] * sx + hud->sprites[11].x);
    icon->y = (f32)((long double)g_CraftOffsets[hud->craftType * 2 + 1] * sy + hud->sprites[11].y);
    icon->x = Floor(icon->x);
    icon->y = Floor(icon->y);
}

static void PlaceWeaponIcon(Hud* hud, u32 scaled)
{
    HudSprite* icon = &hud->sprites[4];
    Hud_SetSprite(hud, 4, &hud->weaponIcon, NULL, -97.0f, -194.0f, 0.44f, scaled);
    icon->flags |= SPRITE_SHOWN;
    memcpy(hud->colors[4], &g_WeaponColours[hud->weaponColour], 4);
    f32 x = Floor(icon->x);
    icon->y = Floor(icon->y) + 1.0f;
    icon->x = (f32)g_WeaponOffsets[hud->weaponIconIndex * 2 + (g_LowMemory ? 0 : 1)] + x;
}

static void LoadHalo(Hud* hud, u32 which, const char* name, f32 x)
{
    Hud_SetSprite(hud, 11 + which, &hud->halos[which], NULL, x, -200.0f, 1.0f, 0);
    hud->halos[which] = Texture_LoadResource(name, NULL, 0);
    hud->sprites[11 + which].flags |= SPRITE_SHOWN;
    SetColour(hud, 11 + which, 0x1f, 0xa5, 0x0c);
}

static void Create(GameObj* obj)
{
    char name[20];
    HalMatrix* mtx;
    Hud* hud = gsys_malloc(sizeof(Hud), 0);
    obj->mem = hud;
    hud->player = 0;
    hud->radarAlignment = 1.0f;

    Hud_SetSprite(hud, 0, &hud->wipeIndex, NULL, 0.0f, 0.0f, 1.0f, 0);
    hud->sprites[0].flags |= SPRITE_SHOWN;
    g_HudValue = 0;
    hud->wipe = 0.0f;
    hud->wipeSpeed = 0.0f;

    // The radar.
    Hud_CopyName(name, "ov/ovradar2", 0);
    Texture_LoadSet(name, NULL, hud->radarTiles, 0, 0, NULL);
    HudSprite* s = &hud->sprites[6];
    Hud_SetSprite(hud, 6, hud->radarTiles, NULL, 76.0f, -200.0f, 1.0f, 0);
    s->x = (f32)(s32)(s->x >= 0.0f ? s->x + 0.5 : s->x - 0.5);
    s->flags |= SPRITE_SHOWN;
    SetColour(hud, 6, 0xa0, 0xbf, 0xf3);
    hud->colors[6][3] = 0xff;

    s = &hud->sprites[7];
    Hud_SetSprite(hud, 7, &hud->playerId, NULL, 106.0f, -136.0f, 1.0f, 0);
    hud->playerId = Texture_LoadResource("ov/ov_player_id", NULL, 0);
    s->flags |= SPRITE_SHOWN;
    s->scaleY += s->scaleY;
    SetColour(hud, 7, 0x1f, 0xa5, 0x0c);

    Hud_SetSprite(hud, 5, &hud->radarHalo, NULL, 92.0f, -197.0f, 1.0f, 0);
    hud->radarHalo = Texture_LoadResource("ov/ovradarhalo", NULL, 0);
    hud->sprites[5].flags |= SPRITE_SHOWN;
    SetRadarColour(hud, hud->radarAlignment);

    LoadHalo(hud, 0, "ov/ovih1", -132.0f);
    LoadHalo(hud, 1, "ov/ovih2", -100.0f);
    LoadHalo(hud, 2, "ov/ovih3", -100.0f);
    hud->radar = Radar_Load(&hud->radarNode, &mtx);

    // The craft.
    hud->pictureBuffer = gsys_malloc(0x2000, 0);
    g_PictureBuffer = hud->pictureBuffer;
    hud->pictures[0] = 0xffff;
    hud->pictures[1] = 0xffff;
    hud->pictures[2] = 0xffff;
    g_PictureTiles = hud->pictures;
    hud->craftType = PlayerCraft(hud)->craftType;
    strcpy(name, g_CraftPictures[hud->craftType]);
    u32 scaled = Hud_CopyName(name, NULL, 0) != 0;
    Menu_LoadTextureSet(name, 1, 1, 0, 0, 0x800);
    hud->craftIcon = g_PictureTiles[0];
    PlaceCraftIcon(hud, scaled);
    if (g_LowMemory)
        hud->sprites[2].x += 1.0f;

    // Lives and ammunition.
    scaled = Hud_CopyName(name, "ov/ovsecfont", 0) != 0;
    Texture_LoadSet(name, "ovsecfont", hud->digits, 0, 0, NULL);
    Hud_SetSprite(hud, 1, hud->digits, NULL, -120.0f, -178.0f, 0.5f, scaled);
    hud->sprites[1].flags |= SPRITE_SHOWN;
    hud->colors[1][3] = 100;
    Hud_SetSprite(hud, 3, hud->ammoDigits, NULL, -93.84f, -152.32f - (f32)(s32)scaled, 0.5f, scaled);
    hud->sprites[3].flags |= SPRITE_SHOWN;
    SetColour(hud, 3, 0xf0, 0xf0, 0xf0);
    hud->unk_38c[0] = 0;
    hud->unk_38c[2] = 8;
    hud->unk_38c[3] = 0;
    hud->unk_38c[1] = 0;

    // The secondary weapon.
    Hud_ChooseCraftIcons(hud);
    sprintf(name, "ov/%s", g_WeaponPictures[hud->weaponIconIndex]);
    scaled = Hud_CopyName(name, NULL, 0) != 0;
    u32 tile = hud->weaponIconIndex == 5 ? 2 : 1;
    Menu_LoadTextureSet(name, 1, 1, tile, tile, 0x800);
    hud->weaponIcon = g_PictureTiles[tile];
    PlaceWeaponIcon(hud, scaled);

    hud->livesTime = 0;
    hud->healthPhase = 0.0f;
    hud->unk_3fc = 1.0f;
    Actor_LoadCraftModel("ps");
    Actor_LoadCraftModel("ps_over");
    hud->screen = NULL;
    hud->overlay = NULL;
    hud->unk_414 = 0;
    hud->chrome = NULL;
    Menu_LoadFonts(0, 1, g_LowMemory == 0);
    hud->lines = NULL;
    hud->state = 0;
    hud->barIndex = Texture_LoadResource("ov/ov_wb", NULL, 0);
    hud->wipeIndex = Texture_LoadResource("ov/ov_wp", NULL, 0);
    g_RadarAlpha = 1.0f;
    List_Insert(g_HudList, obj);
    hud->player = 0;
}

static void Destroy(Hud* hud)
{
    if (hud->screen != NULL)
        Model_FreeInst(hud->screen);
    hud->screen = NULL;
    if (hud->overlay != NULL)
        Model_FreeInst(hud->overlay);
    hud->overlay = NULL;
    hud->unk_414 = 0;
    hud->chrome = NULL;
    gsys_free(hud->radar);
    if (g_Fonts[0] != NULL)
        gsys_free(g_Fonts[0]);
    g_Fonts[0] = NULL;
    if (g_Fonts[1] != NULL)
        gsys_free(g_Fonts[1]);
    g_Fonts[1] = NULL;
    if (hud->pictureBuffer != NULL) {
        gsys_free(hud->pictureBuffer);
        hud->pictureBuffer = NULL;
    }
}

// The player may have changed craft or weapon.
static void UpdateIcons(Hud* hud)
{
    char name[20];
    s32 type = PlayerCraft(hud)->craftType;
    if (hud->craftType != type) {
        hud->craftType = type;
        strcpy(name, g_CraftPictures[type]);
        u32 scaled = Hud_CopyName(name, NULL, 0) != 0;
        Menu_LoadTextureSet(name, 0, 1, 0, 0, 0x800);
        hud->craftIcon = hud->pictures[0];
        PlaceCraftIcon(hud, scaled);
    }

    Hud now;
    Hud_ChooseCraftIcons(&now);
    if (now.weaponColour != hud->weaponColour) {
        hud->weaponColour = now.weaponColour;
        memcpy(hud->colors[4], &g_WeaponColours[hud->weaponColour], 4);
    }
    if (now.weaponIconIndex != hud->weaponIconIndex) {
        hud->weaponIconIndex = now.weaponIconIndex;
        sprintf(name, "ov/%s", g_WeaponPictures[hud->weaponIconIndex]);
        u32 scaled = Hud_CopyName(name, NULL, 0) != 0;
        u32 tile = hud->weaponIconIndex == 5 ? 2 : 1;
        Menu_LoadTextureSet(name, hud->pictures[tile] == 0xffff, 1, tile, tile, 0x800);
        hud->weaponIcon = hud->pictures[tile];
        PlaceWeaponIcon(hud, scaled);
    }
}

// The lives come up one second into the level or after a loss, stay five seconds and go.
static void UpdateLives(Hud* hud, u32 ticks)
{
    u8* alpha = &hud->colors[1][3];
    if (hud->livesTime == 0xffff)
        return;
    hud->livesTime += ticks;
    if (hud->livesTime < 0x100) {
        *alpha = 0;
    } else if (hud->livesTime < 0x180) {
        *alpha = (u8)((hud->livesTime - 0x100) * 255 / 128);
    } else {
        hud->livesTime += ticks;    // Quirk: runs twice as fast from here on
        if (hud->livesTime < 0x680) {
            *alpha = 0xff;
        } else if (hud->livesTime < 0x780) {
            *alpha = (u8)((0x780 - hud->livesTime) * 255 / 256);
        } else {
            *alpha = 0;
            hud->livesTime = 0xffff;
        }
    }
}

static void UpdateAmmo(Hud* hud)
{
    s32 ammo = (s32)PlayerCraft(hud)->obj->ammo;
    if (ammo > 99)
        ammo = 99;
    hud->ammoDigits[0] = hud->digits[ammo / 10];
    hud->ammoDigits[1] = hud->digits[ammo % 10];
    HudSprite* s = &hud->sprites[3];
    s->indices = &hud->ammoDigits[ammo < 10 ? 1 : 0];
    s->count = ammo >= 10 ? 2 : 1;
    s->x = (f32)((long double)App_GetVideoSize(0) * (s->count == 1 ? -0.29325f : -0.30574998f));
#ifdef RE_ENHANCEMENTS
    s->x -= (f32)screen_SideWidth();
#endif
}

static void Update(Hud* hud, const f32* dt)
{
#ifdef RE_ENHANCEMENTS
    u32 ticks = (u32)Frame_Count(8, *dt * FRAME_RATE);
#else
    u32 ticks = (u32)(s32)(*dt * 256.0f);
#endif
    if (!g_InCutscene) {
        UpdateIcons(hud);

        // The display fades while either flag is set.
        long double step = (long double)*dt + *dt;
        if (g_LoopFlags & (LOOP_DISPLAYS_OFF | LOOP_NO_HUD)) {
            g_RadarAlpha = (f32)(g_RadarAlpha - step);
            if (!(g_RadarAlpha >= 0.0f))
                g_RadarAlpha = 0.0f;
        } else {
            g_RadarAlpha = (f32)(g_RadarAlpha + step);
            if (g_RadarAlpha > 1.0f)
                g_RadarAlpha = 1.0f;
        }

        UpdateLives(hud, ticks);
        Hud_UpdateHealth(hud, *dt);
        Hud_UpdateCharge(hud);
        if (hud->radarHalo != 0) {
            long double alignment = Radar_GetAlignment(hud->radar);
            hud->radarAlignment = (f32)alignment;
            SetRadarColour(hud, alignment);
        }
        Hud_UpdateMenu(hud, *dt);
        UpdateAmmo(hud);
        Radar_UpdateTimers(hud->radar, *dt);
    }

    if (hud->wipe > 0.0f) {
        long double left = hud->wipe - (long double)hud->wipeSpeed * *dt;
        hud->wipe = (f32)left;
        // A closing wipe never ends: the screen stays covered.
        if (!(left > 0.0f))
            hud->wipe = g_HudValue >> 24 ? 0.001f : 0.0f;
    }
}

static void Link(HalView* view, HudSprite* sprite)
{
    sprite->next = (HudSprite*)view->overlays;
    view->overlays = (struct HalBitmap*)sprite;
}

static void DrawWipe(HalView* view, Hud* hud)
{
    HudSprite* s = &hud->sprites[0];
    memcpy(s->color, &g_HudValue, 4);
    s->alpha = 0xff;
    s->y = (f32)-(view->height / 2);
    long double part = g_HudValue >> 24 ? 1.0L - hud->wipe : (long double)hud->wipe;
    long double x = view->width / 2 - view->width * part;
    s->x = (f32)x;
    s->indices = x > 1 - view->width / 2 ? &hud->wipeIndex : &hud->barIndex;
    s->scaleX = (f32)((long double)view->width * 0.071428575f);
    s->scaleY = (f32)((long double)view->height * 0.33333334f);
    Link(view, s);
    if (g_StartLevel == LEVEL_INTRO) {
        // Here it is a fade.
        s->indices = &hud->barIndex;
        s->x = (f32)-(view->width / 2);
        s->alpha = (u8)(s32)((1.0L - hud->wipe) * 255.0f);
    }
}

static void Draw(Hud* hud, ModelView* views)
{
    HalView* view = views->view;
    if (!g_InCutscene) {
        Radar_Update(hud->radar);
#ifdef RE_ENHANCEMENTS
        // To the right edge like its frame. The view is view->height high at tan(fov / 2) * depth to each side.
        HalMatrix* at = &hud->radarNode->data->local;
        const long double half = (long double)view->fovDeg * 0.008726646f;
        at->t.x += (f32)(2.0L * screen_SideWidth() / view->height * at->t.z * __builtin_sinl(half) / __builtin_cosl(half));
#endif
        if (!(g_LoopFlags & (LOOP_DISPLAYS_OFF | LOOP_NO_HUD)) || g_RadarAlpha > 0.0f) {
            hud->radarNode->next = views->lists[5];
            views->lists[5] = hud->radarNode;
            for (int i = 13; i >= 0; i--) {
                if (i == 0 || (i >= 8 && i <= 10))
                    continue;
                if (i == 1 && hud->livesTime == 0xffff)
                    continue;
                if (i == 3 && hud->weaponIconIndex == 4)    // no limited weapon
                    continue;
                HudSprite* s = &hud->sprites[i];
                memcpy(s->color, hud->colors[i], 3);
                s->alpha = (u8)(s32)((long double)hud->colors[i][3] * g_RadarAlpha);
                Link(view, s);
            }
        }
    }
    if (hud->state != 0)
        Hud_Draw(views, hud);
    if (hud->wipe > 0.0f)
        DrawWipe(view, hud);
}

s32 __fastcall Hud_Handler(GameObj* obj, u16 event, void* data)
{
    Hud* hud = obj->mem;
    switch (event) {
    case MSG_CREATE:
        Create(obj);
        break;
    case MSG_DESTROY:
        Destroy(hud);
        break;
    case MSG_UPDATE:
        Update(hud, data);
        break;
    case MSG_DRAW:
        Draw(hud, data);
        break;
    case HUDMSG_WIPE:       // start a wipe
        hud->wipe = 1.0f;
        hud->wipeSpeed = *(const f32*)data;
        hud->wipeBit = Random_Next() & 1;
        break;
    case HUDMSG_SHOW_LIVES: // show the lives
        hud->sprites[1].indices = &hud->digits[g_PlayerLives];
        hud->livesTime = 0;
        hud->healthPhase = 0.0f;
        hud->healthFlash = 0.0f;
        hud->health = 0.0f;
        break;
    }
    return 1;
}
RE_HOOK(0x004C76F0, Hud_Handler);
