// HUD: the display object, the health and charge indicators and the pause menu.
#include "re/hook.h"
#include "frontend/queue.h"
#include "frontend/pointer.h"
#include "main/score.h"
#include "main/radar.h"
#include "main/object.h"
#include "main/model.h"
#include "main/frame.h"
#include "main/hal_helper.h"
#include "main/gameloop.h"
#include "craft/craft_vars.h"
#include "craft/players.h"
#include "craft/secondary.h"
#include "musyx/lib.h"
#include "gsys/gsys.h"
#include "dx_glue/screen_size.h"
#include "main/frame_step.h"

#include <math.h>
#include <string.h>

// The upgrades of the player's craft
#define g_ConfigFlags    (((const u8*)&g_Players.upgrades)[0])
#define g_ConfigWord     g_Players.upgrades
#define g_ConfigByte1    (((const u8*)&g_Players.upgrades)[1])
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_LevelFlags     RE_ARRAY(0x00531B94, u8)          // [level][4]
#define g_LevelFlagCount RE_GLOBAL(0x005438CB, u8)
#define g_HudObject      RE_GLOBAL(0x005570BC, u32)
#define g_HudValue       RE_GLOBAL(0x005570D0, u32)
#define g_HudIconKeys    RE_ARRAY(0x00532058, u8)          // pairs (key, ?), ended by 0xff
#define g_HudIcons       RE_ARRAY(0x00557100, u16)         // one per pair
#define g_HealthRampLow  RE_ARRAY(0x00531B74, u8)          // two colours, 8 bytes apart
#define g_HealthRampOver RE_ARRAY(0x00531B5C, u8)
#define g_HealthRamps    RE_ARRAY(0x00531B64, u8)          // from full down, 8 bytes each
#define g_ChargeColours  RE_ARRAY(0x00531B8C, u8)          // empty, full
#define g_Menu0          RE_ARRAY(0x00531BE4, HudMenuItem)
#define g_Menu1          RE_ARRAY(0x00531C34, HudMenuItem)
#define g_Menu2          RE_ARRAY(0x00531C70, HudMenuItem)
#define g_Menu3          RE_ARRAY(0x00531CF0, HudMenuItem)
#define g_MusicItemFlags RE_GLOBAL(0x00531CD6, u16)
#define g_Volumes        RE_ARRAY(0x0054307C, u8)          // [3] effects, music, speech
#define g_OptionFlags    RE_GLOBAL(0x00543074, u32)    // OPT_, more words follow
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)
#define g_LoopMode       RE_GLOBAL(0x00543858, u32)        // LOOPMODE_
#define g_LoopRequests   RE_GLOBAL(0x00543B88, u32)
#define g_PauseSet       RE_GLOBAL(0x00543B6C, u8)
#define g_ObjectiveNew   RE_GLOBAL(0x005438C9, u8)
#define g_ObjectiveHidden RE_GLOBAL(0x005438CA, u8)
#define g_QuitResult     RE_GLOBAL(0x005438C8, u8)
#define g_QuitRequest    RE_GLOBAL(0x0054381E, u8)
#define g_VirtualButtons RE_ARRAY(0x0055DBB8, u16)         // [3]
#define g_LowMemory      RE_GLOBAL(0x00543418, u8)
#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
RE_VAR(0x00555F4C, HudSprite**, g_Texts);   // the printed lines
RE_VAR_DEF(0x00555F4C, 4, HudSprite**, g_Texts);
#define g_ChromePhase    RE_GLOBAL(0x005570B8, f32)
RE_VAR(0x00531D28, HalLight [3], g_MenuLights);     // of the screen; the second one turns
RE_VAR_DATA(0x00531D28, 0xcc, HalLight [3], g_MenuLights,
{
    { .next = &g_MenuLights[1], .type = 1, .dir = { 0.0f, 0.0f, 1.0f }, .color = { 0.25f, 0.25f, 0.25f } },
    { .next = &g_MenuLights[2], .prev = &g_MenuLights[0], .type = 1, .dir = { -0.5f, 0.5f, 4.0f },
      .color = { 1.0f, 1.0f, 1.0f }, .range = 10.0f },
    { .prev = &g_MenuLights[1], .dir = { -0.5f, 0.5f, 4.0f }, .color = { 0.8f, 0.8f, 0.8f }, .range = 10.0f },
});

RE_FUNC(0x0042C020, s32, __fastcall, App_GetVideoSize, (s32 which));
RE_FUNC(0x00480550, u16, __cdecl, Screen_GetWidth, (void));
RE_FUNC(0x0048A4C0, void, __thiscall, Players_ApplyCheats, (void* players, s32 n));
RE_FUNC(0x004AA520, char*, __fastcall, Text_Get, (s32 id, u8 flag));
RE_FUNC(0x004C0F40, void, __fastcall, Text_CreateLines, (u32 count, MenuLine* lines));
RE_FUNC(0x004C0FE0, void, __cdecl, Text_FreeLines, (void));
RE_FUNC(0x004C1020, void, __fastcall, Text_PrintLine, (s32 line, const char* text, f32 scale, s32 length));
RE_FUNC(0x004C1270, HudSprite*, __cdecl, Text_LinkLines, (void));
RE_FUNC(0x004C6A60, void, __cdecl, Save_StoreOptions, (void));
RE_FUNC(0x004C6D70, void, __cdecl, Options_ApplyVolumes, (void));
RE_FUNC(0x004F57F0, void, __fastcall, sndFXAssignVolGroup2FX, (u16 fxId, u8 vGroup));
RE_FUNC(0x0040D8B0, void, __thiscall, hal_SetEnvMapCentre, (const HalVec3* v, f32 s));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));


void __thiscall Hud_ScaleSprite(HudSprite* sprite, f32 scale)
{
    f32 x = (f32)((double)scale * sprite->x);
    sprite->scaleY = scale;
    sprite->scaleX = scale;
    sprite->x = x;
    sprite->y = (f32)((double)scale * sprite->y);
}
RE_HOOK(0x004CA1F0, Hud_ScaleSprite);

// Copies a sprite one pixel down and to the right, in black, and draws it after the original.
u8 __fastcall Hud_AddShadow(HudSprite* sprite, HudSprite* shadow, u32 unused)
{
    *shadow = *sprite;
    sprite->next = shadow;
    shadow->color[2] = 0;
    shadow->color[1] = 0;
    shadow->color[0] = 0;
    shadow->x = (f32)((double)shadow->x + 1.0f);
    shadow->y = (f32)((double)shadow->y + 1.0f);
    return 0;
}
RE_HOOK(0x004CA230, Hud_AddShadow);

void __cdecl Hud_Create(void)
{
    u8 count = 0;
    for (int i = 0; i < 4; i++) {
        if (g_LevelFlags[g_StartLevel * 4 + i] != 0)
            count++;
    }
    g_LevelFlagCount = count;
    g_HudObject = Obj_Create((void*)RE_CODE(0x0040201D), NULL, 4, 100);
    Hud_Reset();
}
RE_HOOK(0x004CB750, Hud_Create);

void __cdecl Hud_Reset(void)
{
    msg_SendToList(g_HudObject, HUDMSG_SHOW_LIVES, NULL);
    Radar_Reset();
}
RE_HOOK(0x004CB7A0, Hud_Reset);

void __thiscall Hud_SetValue(const u32* value, u32 param)
{
    g_HudValue = *value;
    msg_SendToList(g_HudObject, HUDMSG_WIPE, &param);
}
RE_HOOK(0x004CB7D0, Hud_SetValue);

// The player's craft's health as a fraction of full health.
x87_ret __fastcall Hud_GetHealth(u32 player)
{
    const CraftVars* craft = player < 2 ? g_PlayerCraft[player] : NULL;
    f32 health = craft->obj->shield;
    if (!(health > 0.0f))
        return 0.0f;
    x87_ret full = g_PlayerCraft[0]->maxShield;
    if ((g_ConfigFlags >> 1) & 1)
        full *= (x87_ret)0.9090909f;
    return (x87_ret)health / full;
}
RE_HOOK(0x004CB800, Hud_GetHealth);

u16 __fastcall Hud_FindIcon(u32 key)
{
    u32 at = 0;
    while (g_HudIconKeys[at] != 0xFF && g_HudIconKeys[at] != key)
        at += 2;
    if (g_HudIconKeys[at] != 0xFF)
        return g_HudIcons[at >> 1];
    return 0;
}
RE_HOOK(0x004CB890, Hud_FindIcon);

// ---- the in-game display ----

// Fills one of the display's sprites. x and y are in a 320 by 448 screen unless flags has 2, scale unless it has 1.
void __fastcall Hud_SetSprite(Hud* hud, u32 index, u16* indices, s16 (*verts)[2], f32 x, f32 y, f32 scale, u32 flags)
{
    HudSprite* s = &hud->sprites[index];
    f32 sx = (f32)((long double)App_GetVideoSize(0) * 0.003125f);
    long double sy = (long double)App_GetVideoSize(1) * 0.002232143f;
    s->next = NULL;
    s->rows = 1;
    s->count = 1;
    s->indices = indices;
    s->verts = verts;
    s->flags = verts != NULL ? 0x10 : 0;
    f32 px = (s16)(s32)x;
    s->x = px;
    f32 py = (s16)(s32)y;
    s->depth = 0;
    s->scaleY = scale;
    s->y = py;
    s->scaleX = scale;
    if (!(flags & 1)) {
        s->scaleX = (f32)((long double)sx * scale);
        s->scaleY = (f32)(sy * scale);
    }
    if (!(flags & 2)) {
        s->x = (f32)((long double)px * sx);
        s->y = (f32)((long double)py * sy);
    }
#ifdef RE_ENHANCEMENTS
    if (px != 0.0f)                         // wide screens: the left part to the left edge, the radar to the right one
        s->x += (f32)(px < 0.0f ? -screen_SideWidth() : screen_SideWidth());
#endif
    memset(hud->colors[index], 0xFF, 4);
}
RE_HOOK(0x004C8E90, Hud_SetSprite);

// Colours the health indicator: a ramp from the health, pulsing when low and flashing white after a hit.
void __thiscall Hud_UpdateHealth(Hud* hud, f32 dt)
{
    long double exact = Hud_GetHealth(hud->player);
    f32 health = hal_Rounded(exact);
    long double k;
    const u8* ramp;
    if (exact < 0.25f) {
        k = (0.25f - (long double)health) * 4.0f;
        ramp = g_HealthRampLow;
    } else if (health > 1.0f) {
        k = ((long double)health - 1.0f) * 9.999998f;
        if (!(k < 1.0f))
            k = 1.0f;
        hud->health = health;
        k = 1.0f - k;
        ramp = g_HealthRampOver;
    } else {
        long double t = (1.0f - (long double)health) * 4.0f;
        s32 i = (s32)t;
        ramp = g_HealthRamps + i * 8;
        k = t - i;
    }
    if (hud->health > health)
        hud->healthFlash = 1.0f;
    hud->health = health;

    u8* colour = hud->colors[2];
    for (s32 i = 0; i < 3; i++)
        colour[i] = (u8)(s32)((long double)(ramp[8 + i] - ramp[i]) * k + ramp[i]);
    colour[3] = 200;
    if (health < 0.25f) {
        long double pulse = (__builtin_cosl((long double)hud->healthPhase * 6.2831854820251465) + 1.0f) * 100.0f;
        colour[3] = (u8)(s32)pulse;
        hud->healthPhase = (f32)((k + k + 1.0f) * dt + hud->healthPhase);
    }
    if (hud->healthFlash > 0.0f) {
        long double x = (long double)hud->healthFlash * 12.566370964050293;
        long double s = (__builtin_sinl(x - 1.5707963705062866) + 1.0f) * 0.5f;
        for (s32 i = 0; i < 3; i++)
            colour[i] = (u8)(colour[i] + (u8)(s32)((255 - colour[i]) * s));
        colour[3] = (u8)(s32)((__builtin_cosl(x) + 1.0f) * colour[3] * 0.5f);
        long double left = (long double)hud->healthFlash - dt;
        hud->healthFlash = (f32)left;
        if (left < 0.0f)
            hud->healthFlash = 0.0f;
    }
    memcpy(hud->colors[8], colour, 4);
}
RE_HOOK(0x004C9000, Hud_UpdateHealth);

// Colours the indicator of the charging secondary weapon.
void __fastcall Hud_UpdateCharge(Hud* hud)
{
    CraftVars* config = g_GameConfig;
    if (config != NULL && config->secondaryType == 1) {
        long double charge = Secondary_GetCharge(0);
        for (s32 i = 0; i < 3; i++) {
            s32 from = g_ChargeColours[i], to = g_ChargeColours[4 + i];
            hud->colors[4][i] = (u8)(s32)((long double)(to - from) * charge + from);
        }
        memcpy(hud->colors[9], hud->colors[4], 4);
    }
}
RE_HOOK(0x004C93C0, Hud_UpdateCharge);

// Picks the weapon pictures that go with the player's craft and upgrades.
void __fastcall Hud_ChooseCraftIcons(Hud* hud)
{
    CraftVars* config = g_GameConfig;
    u8 a = 0, b = 0;
    switch (config->secondaryType) {
    case 1:
        a = 4;
        break;
    case 2:
        if (g_ConfigFlags & 4) {
            a = 6;
            b = 1;
        }
        break;
    case 3:
    case 8:
        a = 5;
        b = 2;
        break;
    case 4:
    case 10:
        b = (g_ConfigFlags >> 4) & 1;
        a = b ? 7 : 3;
        break;
    case 5: {
        u16 flags = g_ConfigWord;
        a = (flags >> 7) & 1 ? 5 : 2;
        if (flags & 8)
            b = 1;
        else
            b = (u8)(((flags >> 7) & 1) << 1);
        break;
    }
    case 7:
        a = 1;
        b = g_ConfigByte1 & 1;
        break;
    case 9:
        a = 1;
        b = 2;
        break;
    }
    if (config != NULL && config->craftType == 0xB)
        a = 8;
    hud->weaponIconIndex = a;
    hud->weaponColour = b;
}
RE_HOOK(0x004C94D0, Hud_ChooseCraftIcons);

// ---- the pause menu ----

// 0 up, 1 down, 2 left, 3 right, 4 start, 5 back, 6 accept: held on any device.
u8 __fastcall Hud_Button(u32 player, u32 which)
{
    static const u32 masks[HUDKEYS] = { 0x200800, 0x100400, 0x800200, 0x400100, 0x4000, 0x1000, 0x8000 };
    (void)player;
    u32 buttons = Input_ReadDevices(0);
    return which < HUDKEYS && (buttons & masks[which]) != 0;
}
RE_HOOK(0x004C95F0, Hud_Button);

static const HudMenuItem* MenuPage(u32 page)
{
    return page == 0 ? g_Menu0 : page == 1 ? g_Menu1 : page == 2 ? g_Menu2 : g_Menu3;
}

static bool ObjectiveShown(const HudMenuItem* item);

static void MenuSound(u16 fx, u8 vol)
{
    sndFXStart(fx, vol, 0x40, 0);
}

static void OpenMenu(Hud* hud)
{
    g_ChromePhase = 0.0f;
    hud->lines = gsys_malloc(16 * sizeof(MenuLine), 0);
    for (s32 i = 0; i < 16; i++) {
        MenuLine* l = &hud->lines[i];
        l->font = 0;
        l->x = 0.0f;
        l->y = 0.0f;
        l->scaleY = 1.0f;
        l->scaleX = 1.0f;
        memset(l->rgba, 0xFF, 4);
        l->shadow = 0;
        l->shadowDx = 8;
        l->shadowDy = 0x10;
        l->shadowRgba[0] = 0;
        l->shadowRgba[1] = 0;
        l->shadowRgba[2] = 0;
        l->shadowRgba[3] = 0xFF;
        l->spacing = 1;
        l->lineSpacing = 0;
        l->flags = 0x12;
    }
    Text_CreateLines(16, hud->lines);
    hud->state = HUD_OPENING;
    hud->open = 0.0f;
    hud->spin = 0.0f;
    hud->selected = 0;
    hud->page = 0;
    hud->held = 1;
    hud->cheatTimer = 0;
    hud->blink = 0.0f;
    hud->unk_7fc = 0.0f;
    hud->repeat = 0.0f;
    hud->unk_804 = 0.0f;
    hud->screen = Model_CreateInst("ps", NULL);
    hud->overlay = Model_CreateInst("ps_over", NULL);
    hud->chrome = Model_GetObject(hud->screen, "chrome", NULL);
    sndFXAssignVolGroup2FX(0x59, 10);
    sndFXAssignVolGroup2FX(0x5A, 10);
    sndVolume(0x7F, 0, 10);
    hud->unk_808 = 8.0f;
    hud->unk_7f0 = 0;
    Input_ClearQueue();
    for (s32 i = 0; i < 3; i++) {
        hud->savedButtons[i] = g_VirtualButtons[i];
        g_VirtualButtons[i] = 0;
    }
}

static void CloseMenu(Hud* hud)
{
    hud->state = HUD_CLOSED;
    g_LoopRequests |= LOOPEV_UNPAUSE;
    gsys_free(hud->lines);
    hud->lines = NULL;
    Text_FreeLines();
    Model_FreeInst(hud->screen);
    hud->screen = NULL;
    Model_FreeInst(hud->overlay);
    hud->overlay = NULL;
    hud->unk_414 = 0;
    hud->chrome = NULL;
    sndFXAssignVolGroup2FX(0x59, 0xFE);
    sndFXAssignVolGroup2FX(0x5A, 0xFE);
    for (s32 i = 0; i < 3; i++)
        g_VirtualButtons[i] = hud->savedButtons[i];
}

// The accept button on an item.
static void MenuAccept(Hud* hud, const HudMenuItem* item, s32* selectable)
{
    u16 flags = item->flags;
    if (flags & HUDITEM_SUBMENU) {
        // Keep the selection on the item of the new page that leads back here.
        s32 n = 0;
        for (const HudMenuItem* it = MenuPage(item->arg); it->flags != 0xFFFF; it++) {
            if (it->flags & HUDITEM_SELECTABLE) {
                n++;
                if ((it->flags & HUDITEM_SUBMENU) && it->arg == hud->page)
                    break;
            }
        }
        hud->page = (u8)item->arg;
        hud->selected = (s16)(n - 1);
        *selectable = n; // Quirk: the rest of this frame counts the new page's items up to here
        MenuSound(0x59, 0x7F);
        hud->unk_808 = 8.0f;
        hud->unk_7f0 = 0;
        return;
    }
    if (flags & HUDITEM_QUIT) {
        g_QuitResult = 0;
        g_QuitRequest = 1;
        GameLoop_RequestEnd(0);
        hud->state = HUD_CLOSING;
    } else if (flags & HUDITEM_OPTION) {
        s32 bit = (s16)item->arg;
        (&g_OptionFlags)[bit >> 5] ^= 1u << (bit & 0x1F);
        hud->cheatTimer = 3;
    } else if (flags & HUDITEM_LOOPFLAG) {
        g_LoopFlags ^= 1u << ((u8)item->arg & 0x1F);
        hud->cheatTimer = 3;
    } else if (flags & HUDITEM_RESUME) {
        hud->state = HUD_CLOSING;
    }
    MenuSound(0x59, 0x7F);
}

#ifdef RE_ENHANCEMENTS
#define g_Mouse          RE_GLOBAL(0x00542F58, GsysMouseState)

// Whether the pointer is over a text or bar of the page, where it was last drawn.
static bool PointerOver(const HudSprite* sprite)
{
    f32 x, y;
    if (sprite->count == 0 || !pointer_Pixels(&x, &y))
        return false;
    s32 left = 0x7fff, right = -0x8000, top = 0x7fff, bottom = -0x8000;
    for (u32 i = 0; i < sprite->count; i++) {
        const s16* v = sprite->verts[i];
        left = v[0] < left ? v[0] : left;
        right = v[0] > right ? v[0] : right;
        top = v[1] < top ? v[1] : top;
        bottom = v[1] > bottom ? v[1] : bottom;
    }
    return x >= sprite->x + (left - 8) * sprite->scaleX && x < sprite->x + (right + 20) * sprite->scaleX &&
           y >= sprite->y + (top - 1) * sprite->scaleY && y < sprite->y + (bottom + 16) * sprite->scaleY;
}

// Pointing at an item selects it, and the button drags a volume. A click beside all items does nothing.
static void PointAtItems(Hud* hud)
{
    static s32 dragged = -1;                // volume
    const bool moved = pointer_Ask() != 0;
    const bool down = g_Mouse.valid == 1 && (g_Mouse.buttons & 1);
    const bool clicked = down && !hud->held;
    if (!down)
        dragged = -1;
    s32 over = -1, selectable = 0, n = 0;
    for (const HudMenuItem* it = MenuPage(hud->page); it->flags != 0xFFFF; it++) {
        if ((it->flags & HUDITEM_SPACE) || ((it->flags & HUDITEM_OBJECTIVE) && !ObjectiveShown(it)))
            continue;
        const HudSprite* sprite = g_Texts[n++];
        if (it->flags & HUDITEM_SELECTABLE) {
            if (over < 0 && PointerOver(sprite))
                over = selectable;
            selectable++;
        } else if ((it->flags & HUDITEM_BAR) && it->arg != 0) {
            // the frame of a volume bar: one letter's 16 pixels made as wide as the bar
            const f32 width = sprite->scaleX * 16.0f, top = sprite->y + sprite->verts[0][1] * sprite->scaleY;
            f32 x, y;
            if (sprite->count == 0 || !pointer_Pixels(&x, &y))
                continue;
            if (x >= sprite->x - 8.0f && x < sprite->x + width + 8.0f && y >= top - 4.0f && y < top + 20.0f) {
                over = selectable - 1;
                if (clicked)
                    dragged = it->text;
            }
            if (dragged == it->text && width > 0.0f) {
                const f32 at = (x - sprite->x) * 127.0f / width;
                g_Volumes[dragged] = (u8)(at < 0.0f ? 0.0f : at > 127.0f ? 127.0f : at + 0.5f);
                hud->cheatTimer = 3;
                Options_ApplyVolumes();
            }
        }
    }
    if (over >= 0 && (clicked || (moved && !down)) && over != hud->selected) {
        hud->selected = (s16)over;
        hud->blink = 0.25f;
        MenuSound(0x5A, 0x80);
    }
    if (clicked && (over < 0 || dragged >= 0))
        hud->held = 1;                      // until the button is let go
}
#endif

// Opens the menu when the game pauses, moves in it and closes it.
void __thiscall Hud_UpdateMenu(Hud* hud, f32 dt)
{
    if (hud->state == HUD_CLOSED) {
        if (g_LoopMode != LOOPMODE_PAUSED)
            return;
        OpenMenu(hud);
    }
    hud->spin = (f32)((long double)dt * 0.7853982f + hud->spin);

    if (hud->state == HUD_OPENING) {
        long double open = (long double)dt + dt + hud->open;
        hud->open = (f32)open;
        if (!(open < 1.0f)) {
            hud->state = HUD_OPEN;
            hud->open = 1.0f;
        }
        return;
    }
    if (hud->state == HUD_CLOSING) {
        long double open = hud->open - ((long double)dt + dt);
        hud->open = (f32)open;
        if (!(open > 0.0f))
            CloseMenu(hud);
        if (g_PauseSet != 0 && (g_LoopFlags & LOOP_NO_HUD) && hud->open < 0.0f)
            g_LoopFlags &= ~LOOP_NO_HUD;
        return;
    }
    if (hud->state != HUD_OPEN)
        return;

#ifdef RE_ENHANCEMENTS
    PointAtItems(hud);
#endif
    const HudMenuItem* item = MenuPage(hud->page);
    if (hud->page == 0 && hud->cheatTimer > 0) {
#ifdef RE_ENHANCEMENTS
        hud->cheatTimer = hud->cheatTimer > g_FrameTicks ? hud->cheatTimer - g_FrameTicks : 0;
        if (hud->cheatTimer == 0)
#else
        if (--hud->cheatTimer == 0)
#endif
            Save_StoreOptions();
    }
    s32 selectable = 0;
    if (item->flags != 0xFFFF) {
        for (const HudMenuItem* it = item; it->flags != 0xFFFF; it++) {
            if (it->flags & HUDITEM_SELECTABLE) {
                if (selectable == hud->selected)
                    item = it;
                selectable++;
            }
        }
    }
    hud->blink = (f32)((long double)dt + hud->blink);
    hud->unk_7fc = (f32)((long double)dt * 0.75f + hud->unk_7fc);
    hud->repeat = (f32)((long double)hud->repeat - dt);
    hud->unk_804 = (f32)((long double)hud->unk_804 - dt);

    if ((Hud_Button(hud->player, HUDKEY_START) || Hud_Button(hud->player, HUDKEY_CANCEL)) && hud->page == 0) {
        if (!hud->held) {
            hud->held = 1;
            hud->state = HUD_CLOSING;
            MenuSound(0x59, 0x7F);
        }
    } else if ((Hud_Button(hud->player, HUDKEY_CANCEL) || Hud_Button(hud->player, HUDKEY_START)) && hud->page != 0 && !hud->held) {
        hud->held = 1;
        hud->page = 0;
        hud->selected = 0;
        selectable = 1;
        hud->unk_808 = 8.0f;
        hud->unk_7f0 = 0;
    } else if (Hud_Button(hud->player, HUDKEY_CONFIRM)) {
        if (!hud->held) {
            hud->held = 1;
            MenuAccept(hud, item, &selectable);
        }
    } else {
        hud->held = 0;
    }

    if (item->flags & HUDITEM_VOLUME) {
        u32 which = item->arg == 0 ? 0 : item->arg == 1 ? 1 : 2;
        f32 volume = g_Volumes[which];
        long double step = (long double)dt * 32.0f;
        f32 amount = hal_Rounded(step);
        if (step < 1.0f)
            amount = 1.0f;
        long double v = 0.0f;
        bool changed = false;
        if (Hud_Button(hud->player, HUDKEY_LEFT)) {
            v = (long double)volume - amount;
            if (v < 0.0f)
                v = 0.0f;
            changed = true;
        } else if (Hud_Button(hud->player, HUDKEY_RIGHT)) {
            v = (long double)amount + volume;
            if (v > 127.0f)
                v = 127.0f;
            changed = true;
        }
        if (changed) {
            g_Volumes[which] = (u8)(s32)v;
            hud->cheatTimer = 3;
            Options_ApplyVolumes();
        }
    }

    bool up = Hud_Button(hud->player, HUDKEY_UP) || (item->text == 0x46 && Hud_Button(hud->player, HUDKEY_LEFT));
    if (up) {
        if (!(hud->repeat > 0.0f)) {
            hud->selected--;
            hud->repeat = 0.5f;
            hud->blink = 0.25f;
            if (hud->selected < 0)
                hud->selected = (s16)(selectable - 1);
            MenuSound(0x5A, 0x80);
        }
    } else if (Hud_Button(hud->player, HUDKEY_DOWN) || (item->text == 0x45 && Hud_Button(hud->player, HUDKEY_RIGHT))) {
        if (!(hud->repeat > 0.0f)) {
            hud->selected++;
            hud->repeat = 0.5f;
            hud->blink = 0.25f;
            if (hud->selected >= selectable)
                hud->selected = 0;
            MenuSound(0x5A, 0x80);
        }
    } else {
        hud->repeat = 0.0f;
    }

    if (g_OptionFlags & OPT_DISPLAYS)
        g_LoopFlags &= ~LOOP_DISPLAYS_OFF;
    else
        g_LoopFlags |= LOOP_DISPLAYS_OFF;
    Players_ApplyCheats(&g_Players, 0);
    if (g_LoopMode != LOOPMODE_PAUSED)
        hud->state = HUD_CLOSING;
}
RE_HOOK(0x004C9700, Hud_UpdateMenu);

// ---- drawing the pause menu ----

// Breaks an objective into lines of about 34 characters, indenting the ones after the first. Returns whether it did.
static bool WrapObjective(char* text)
{
    bool wrapped = false;
    s32 column = 0;
    for (s32 i = 2; text[i] != 0; i++, column++) {
        if (column > 0x22 && i > 0) {
            s32 space = i;
            while (space > 0 && text[space] != ' ')
                space--;
            if (space > 0) {
                s32 end = space;
                while (text[end] != 0)
                    end++;
                for (; end > space; end--)
                    text[end + 3] = text[end];
                text[space] = '\n';
                text[space + 1] = ' ';
                text[space + 2] = ' ';
                text[space + 3] = ' ';
                i += 3;
                wrapped = true;
                column = i - (space + 3);
            } else {
                column = space;
            }
        }
    }
    return wrapped;
}

static bool ObjectiveShown(const HudMenuItem* item)
{
    s32 i = item->text;
    return g_LevelFlags[g_StartLevel * 4 + i] != 0 && !(g_ObjectiveHidden & (1u << (i & 0x1F)));
}

typedef struct MenuLayout {
    f32 scale;          // of the 400 wide screen
    f32 fontHeight;
    s32 sliderWidth;
    s32 bottom;         // under the last objective
    s32 width;          // of the widest line
    s32 y;
    s32 top;
} MenuLayout;

// Prints the items of the page, one below the other.
static void PrintItems(Hud* hud, MenuLayout* m, long double sy)
{
    const HudMenuItem* item = MenuPage(hud->page);
    if (item->flags == 0xFFFF)
        return;
    s32 step = (s32)(sy + sy + m->fontHeight);
    s32 selectable = 0;
    s32 n = 0;
    char text[0x80];
    for (; item->flags != 0xFFFF; item++, n++) {
        if (m->sliderWidth == 0)
            m->sliderWidth = (s32)((long double)m->scale * 100.0f);
        u8 colour[4] = { 0xE1, 0xAF, 0x00, 0xFF };
        MenuLine* line = &hud->lines[n];
        memcpy(line->rgba, colour, 4);
        HudSprite* sprite = g_Texts[n];
        u16 flags = item->flags;
        if (flags & HUDITEM_DIM) {
            colour[0] = 0xA0;
            colour[1] = 0x7D;
            colour[2] = 0x00;
        }
        if (flags & HUDITEM_WHITE) {
            colour[0] = 0xFF;
            colour[1] = 0xFF;
            colour[2] = 0xFF;
        }
        if (flags & HUDITEM_SELECTABLE) {
            if (hud->selected == selectable) {
                u8 glow = (u8)(s32)(__builtin_sinl((long double)hud->blink * 6.2831854820251465) * -40.0f);
                colour[0] -= glow;
                colour[1] -= glow;
            }
            selectable++;
        }
        memcpy(line->rgba, colour, 4);

        if (flags & HUDITEM_OBJECTIVE) {
            if (!ObjectiveShown(item)) {
                n--;
                continue;
            }
            u8 id = g_LevelFlags[g_StartLevel * 4 + item->text];
            crt_sprintf(text, "- %s", Text_Get(id, 0));
            bool wrapped = WrapObjective(text);
            line->y = (f32)m->y;
            Text_PrintLine(n, text, 1.0f, -1);
            memcpy(sprite->color, colour, 3);
            sprite->alpha = colour[3];
            if (g_ObjectiveNew & (1u << ((u8)item->text & 0x1F))) {
                sprite->color[0] = 0x46;
                sprite->color[1] = 0xE1;
                sprite->color[2] = 0x46;
            }
            for (s32 i = 0; i < sprite->count; i++) {
                long double w = (long double)(sprite->verts[i][0] + 0x10) * sprite->scaleX;
                if (m->width < w)
                    m->width = (s32)w;
            }
            m->bottom = m->y + step;
            if (wrapped) {
                s32 half = line->lineSpacing / 2;
                m->bottom += half + step + 2;
                m->y += half + step + 2;
            }
        } else if (flags & HUDITEM_SPACE) {
            m->y += item->text * step / 2;
            n--;
            continue;
        } else if (flags & (HUDITEM_LOOPFLAG | HUDITEM_OPTION)) {
            u32 on = 1;
            if (flags & HUDITEM_OPTION) {
                s32 bit = (s16)item->arg;
                on = ((&g_OptionFlags)[bit >> 5] & (1u << (bit & 0x1F))) != 0;
            } else if (flags & HUDITEM_LOOPFLAG) {
                on = (1u << ((u8)item->arg & 0x1F)) & g_LoopFlags;
            }
            if (flags & HUDITEM_INVERT)
                on = on == 0;
            crt_sprintf(text, "%s  A", Text_Get(item->text, 0));
            Text_PrintLine(n, text, 1.0f, -1);
            s32 w = sprite->verts[sprite->count - 1][0] + 0x20;
            if (m->width < w)
                m->width = w;
            char* value = Text_Get(on ? 0x3F : 0x40, 0);
            char* label = Text_Get(item->text, 0);
            crt_sprintf(text, "%s\n%sAAA", label, value);
            line->y = (f32)m->y;
            Text_PrintLine(n, text, 1.0f, -1);
            sprite->count -= 2;
        } else if (flags & HUDITEM_HELP) {
            char* second = Text_Get(0x4C, 0);
            char* first = Text_Get(0x4B, 0);
            crt_sprintf(text, "%sAA\nA%sAA", first, second);
            line->y = (f32)m->y;
            Text_PrintLine(n, text, 1.0f, -1);
            sprite->count -= 2;
            m->y -= step;
        } else if (flags & HUDITEM_BAR) {
            line->y = (f32)m->y;
            line->shadow = 0;
            crt_sprintf(text, "O");
            Text_PrintLine(n, text, 1.0f, -1);
            sprite->y = (f32)(((long double)m->fontHeight - (long double)sprite->scaleY * 10.0f) * 0.5f + sprite->y);
            sprite->indices[0] = hud->barIndex;
            if (item->arg == 0) {
                u8 volume = g_Volumes[item->text == 0 ? 0 : item->text == 1 ? 1 : 2];
                sprite->alpha = 0xFF;
                long double sx = (long double)m->sliderWidth * volume * 0.000492126f;
                sprite->scaleX = (f32)sx;
                if (sx < 0.01f) {
                    sprite->scaleX = 1.0f;
                    sprite->alpha = 0;
                }
                sprite->scaleY = (f32)((long double)sprite->scaleY * 0.8f);
                sprite->flags |= 1;
                sprite->x = (f32)-(m->sliderWidth / 2);
            } else {
                long double down = g_LowMemory ? (long double)m->fontHeight * 0.5f
                                               : (long double)sprite->scaleY + sprite->scaleY;
                sprite->y = (f32)(down + sprite->y);
                sprite->flags |= 1;
                sprite->scaleY = 1.0f;
                sprite->color[2] = 0;
                sprite->color[1] = 0;
                sprite->color[0] = 0;
                sprite->scaleX = (f32)(((long double)m->sliderWidth + 2.0f) * 0.0625f);
                sprite->alpha = 0x7F;
                sprite->x = (f32)-((m->sliderWidth + 2) / 2);
                m->y -= step;
            }
        } else {
            crt_sprintf(text, "%sA\nA", Text_Get(item->text, 0));
            Text_PrintLine(n, text, 1.0f, -1);
            sprite->count -= 2;
            if (item->text == 0x45) {
                sprite->x = (f32)(Screen_GetWidth() * -50 / 320);
            } else if (item->text == 0x46) {
                sprite->x = (f32)(Screen_GetWidth() * 50 / 320 - sprite->verts[sprite->count][0]);
            } else {
                sprite->x = (f32)((long double)sprite->verts[sprite->count][0] * sprite->scaleX * -0.5f);
            }
            sprite->y = (f32)m->y;
        }
        m->y += step;
    }
}

// Lines up the values, sliders and objectives, then centres everything.
static s32 PlaceItems(Hud* hud, MenuLayout* m, s32 height, f32 margin)
{
    const HudMenuItem* item = MenuPage(hud->page);
    s32 n = 0;
    for (; item->flags != 0xFFFF; item++, n++) {
        HudSprite* sprite = g_Texts[n];
        u16 flags = item->flags;
        if (flags & HUDITEM_SPACE) {
            n--;
            continue;
        }
        if (flags & HUDITEM_OBJECTIVE) {
            if (!ObjectiveShown(item)) {
                n--;
                continue;
            }
            sprite->x = (f32)-(m->width / 2);
        } else if (flags & (HUDITEM_LOOPFLAG | HUDITEM_OPTION)) {
            // Move the value, the last word, to the common right edge on the first line.
            sprite->count--;
            s32 last = sprite->count;
            s16 (*v)[2] = sprite->verts;
            s32 i = last;
            while (i >= 0 && !(v[last][1] > v[i][1]))
                i--;
            for (i++; i < sprite->count; i++) {
                v[i][0] += (s16)((u16)m->width - (u16)v[sprite->count][0]);
                v[i][1] = v[0][1];
            }
            sprite->x = (f32)((long double)-(m->width / 2) * sprite->scaleX);
        } else if (flags & HUDITEM_HELP) {
            s16 (*v)[2] = sprite->verts;
            s32 i = 0;
            if (sprite->count > 0)
                while (!(v[0][1] < v[i][1]))
                    if (++i >= sprite->count)
                        break;
            sprite->indices[i] = 0xFFFF;
            sprite->indices[i - 1] = 0xFFFF;
            sprite->indices[i - 2] = 0xFFFF;
            sprite->x = (f32)((long double)-(m->sliderWidth / 2) - (long double)v[i - 1][0] * sprite->scaleX);
            s32 off = (s32)((long double)m->sliderWidth / m->scale + v[i - 1][0]);
            if (g_LowMemory)
                off = (s32)((long double)off * 1.3f);
            for (; i < sprite->count; i++) {
                v[i][0] += (s16)off;
                v[i][1] = v[0][1];
            }
        }

        if (m->bottom > 0) {
            if (m->bottom > sprite->y) {
                sprite->y = (f32)((long double)m->top + sprite->y);
            } else {
                long double over = (long double)sprite->y - m->bottom;
                sprite->y = (f32)over;
                long double k = g_LevelHasRooms ? 0.75f : 0.78f;
                sprite->y = (f32)((long double)(height / 2) - k * margin - m->y + over);
            }
        } else {
            sprite->y = (f32)((long double)-(m->y / 2) + sprite->y);
        }
        f32 x = sprite->x;
        sprite->x = (f32)(x >= 0.0f ? (s32)((long double)x + 0.5) : (s32)((long double)x - 0.5));
    }
    return n;
}

// The screen behind the menu, which swings in, and its shiny part.
static void DrawScreen(ModelView* views, Hud* hud)
{
    bool rooms = g_LevelHasRooms != 0;
    f32 size = hal_Rounded(rooms ? 0.055675616f : 0.032136f); // computed with at run time, as the original does
    f32 wide = hal_Rounded((long double)size * 1.1f);
    long double q = hal_Rounded(rooms ? 0.030000001f : 0.02f);
    if (!rooms)
        wide = (f32)((long double)wide * 1.02f);
    long double c = (__builtin_cosl((long double)hud->open * 3.1415927410125732) + 1.0f) * 0.5f;
    f32 offset = hal_Rounded((-1.0f - q) * c + q);
    f32 angle = hal_Rounded(c * 180.0f);

    HalVec3* dir = &g_MenuLights[1].dir;
    dir->x = (f32)__builtin_sinl(hud->spin);
    dir->z = 0.0f;
    dir->y = (f32)__builtin_cosl(hud->spin);
    hal_VecNormalize(dir);

    ModelInst* models[2] = { hud->screen, hud->overlay };
    ObjFrame frame;
    HalQuat turn;
    for (s32 i = 0; i < 2; i++) {
        ModelInst* inst = models[i];
        HalMatrix* mtx = &inst->nodes[0].draw.local;
        f32 radius;
        memcpy(&radius, &inst->def->scale, 4);
        f32 s = hal_Rounded((long double)size * radius * 0.01f);
        hal_MtxSetScale(mtx, (f32)((long double)wide * radius * 0.01f), s, s);
        if (i == 0 && Model_GetLocatorFrame(inst, "p", 0, &frame, NULL, 0) == 0)
            Frame_FromMatrix(&frame, mtx);
        hal_MtxAddTranslation(mtx, frame.pos.x, frame.pos.y, frame.pos.z);
        if (i == 0)
            hal_QuatFromAxisAngle(&turn, &frame.fwd, angle);
        hal_MtxMulQuat(mtx, &turn);
        hal_MtxAddTranslation(mtx, -frame.pos.x, -frame.pos.y, -frame.pos.z);
        hal_MtxRotateX(mtx, 90.0f);
        hal_MtxAddTranslation(mtx, offset, 0.0f, 1.0f);
    }
    Model_Link(views, hud->screen, 1, 5);
    Model_Link(views, hud->overlay, 1, 5);
    for (s32 i = 0; i < 2; i++) {
        ModelInst* inst = models[i];
        for (s32 n = 0; n < inst->def->skeleton->numNodes; n++) {
            for (HalObject* o = inst->nodes[n].draw.objects; o != NULL; o = o->next) {
                o->renderFlags = 0x800;
                o->lights = &g_MenuLights[0];
            }
        }
    }
    if (hud->chrome != NULL) {
        g_ChromePhase = (f32)((long double)g_ChromePhase + ((const DrawMsg*)views)->dt);
        hud->chrome->object->lights = &g_MenuLights[0];
        long double t = (long double)g_ChromePhase * 0.800000011920929;
#ifdef RE_FIXES
        static HalVec3 env;
#else
        HalVec3 env; // Quirk: the renderer keeps the pointer past the end of this call
#endif
        env.x = (f32)(__builtin_sinl(t) * 0.0625f);
        env.y = (f32)(__builtin_cosl(t) * 0.0625f);
        env.z = (f32)(__builtin_sinl((long double)g_ChromePhase * 1.100000023841858) * 0.0625f);
        hal_SetEnvMapCentre(&env, 1.0f);
    }
}

// Draws the pause menu into the views while it is up.
void __fastcall Hud_Draw(ModelView* views, Hud* hud)
{
    f32 wide = g_LowMemory ? 0.7f : 1.0f;
    f32 tall = g_LowMemory ? 0.5f : 1.0f;
    MenuLayout m;
    memset(&m, 0, sizeof(m));
    m.scale = (f32)((long double)App_GetVideoSize(0) * wide * 0.0025f);
    long double sy = (long double)App_GetVideoSize(1) * tall * 0.002232143f;
    long double font = sy * 16.0f;
    m.fontHeight = (f32)font;
    if (g_Volumes[2] == 0)
        g_MusicItemFlags = (g_MusicItemFlags & 0x1FFE) | 0x4000;
    else
        g_MusicItemFlags = (g_MusicItemFlags & 0x1FFE) | 0x4001;

    u16 indent = (u16)(s32)((long double)m.scale * 8.0f);
    u16 lineHeight = (u16)(s32)font;
    for (s32 i = 0; i < 16; i++) {
        MenuLine* l = &hud->lines[i];
        l->font = 0;
        l->x = 0.0f;
        l->y = 0.0f;
        l->scaleX = m.scale;
        l->scaleY = (f32)sy;
        memset(l->rgba, 0xFF, 4);
        l->shadow = 0;
        l->shadowDx = indent;
        l->shadowDy = lineHeight;
        l->shadowRgba[0] = 0;
        l->shadowRgba[1] = 0;
        l->shadowRgba[2] = 0;
        l->shadowRgba[3] = 0xFF;
        l->spacing = 1;
        l->lineSpacing = (s8)0xFB;
        l->flags = 0x1A;
        g_Texts[i]->count = 0;
    }
    PrintItems(hud, &m, sy);

    s32 height = views->view->height;
    f32 margin = hal_Rounded((long double)height * 0.25641024f);
    if (hud->page == 0 && m.bottom == 0)
        m.bottom = (s32)hud->firstPageHeight;
    if (m.bottom > 0) {
        m.y -= m.bottom;
        m.top = (s32)-((long double)(height / 2) - margin);
    } else {
        long double limit = (long double)height - ((long double)margin + margin);
        if (m.y > limit)
            m.y = (s32)limit;
    }

    if (PlaceItems(hud, &m, height, margin) > 0 && hud->state == HUD_OPEN) {
        g_Texts[0]->next = NULL;
        HudSprite* head = Text_LinkLines();
        HudSprite* tail = head;
        while (tail->next != NULL)
            tail = tail->next;
        tail->next = (HudSprite*)views->view->overlays;
        views->view->overlays = (HalBitmap*)head;
    }
    DrawScreen(views, hud);
}
RE_HOOK(0x004CA280, Hud_Draw);
