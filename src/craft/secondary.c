// The craft's secondary weapons: setup, reset, ammunition and the palette of their effects. Firing and drawing are in
// secondary_fire.c and secondary_draw.c.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/players.h"
#include "craft/secondary.h"

RE_VAR_DEF(0x0055AEF8, 0x5f0, Secondary [2], g_Secondaries);
#define g_QupaColors    RE_ARRAY(0x00559BC4, u8)            // 8 ramps of 64 RGBA colours
#define g_QupaRampA     RE_ARRAY(0x0055A3C4, u16)           // [64][2]
#define g_QupaRampB     RE_ARRAY(0x0055A4C4, u16)           // [64][2]
#define g_TextureNames  RE_ARRAY(0x00532BF0, u32)           // [10] strings
#define g_OptionFlags    RE_GLOBAL(0x00543074, u32)

RE_FUNC(0x00484A80, void*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));
RE_FUNC(0x00484B50, u16, __fastcall, Texture_LoadResource, (const char* name, void* unused, u32 flags));
RE_FUNC(0x004F6A00, u8, __fastcall, sndRemoveEmitter, (void* emitter));

void __cdecl Secondary_InitPalette(void)
{
    u8* palette = Data_LoadResourceEx("genrc/qupa_pal", 0);
    const u8* row = palette;
    for (int base = 0; base < 0x800; base += 0x100) {
        f32 t = 0.0f;
        for (int i = 0; i < 64; i++) {
            Secondary_SampleRamp(g_QupaColors + base + i * 4, row, t);
            t += 0.23809524f;
        }
        row += 0x40;
    }
    gsys_free(palette);
    for (int i = 0; i < 64; i++) {
        g_QupaRampA[i * 2 + 1] = g_QupaRampA[i * 2] = (u16)(i * 2 + 0x7F);
        g_QupaRampB[i * 2 + 1] = g_QupaRampB[i * 2] = (u16)(0xFF - i * 2);
    }
}
RE_HOOK(0x004E1090, Secondary_InitPalette);

// The colour at a position in a ramp, interpolated; the alpha comes from 0x200 bytes further on.
void __fastcall Secondary_SampleRamp(u8* out, const u8* palette, f32 index)
{
    s32 i = (s32)index;
    s32 frac = (s32)((index - (double)i) * 256.0f);
    const u8* a = palette + i * 4;
    if (frac == 0) {
        out[0] = a[0];
        out[1] = a[1];
        out[2] = a[2];
        out[3] = a[0x200];
        return;
    }
    for (int c = 0; c < 3; c++)
        out[c] = (u8)(a[c] + (((a[c + 4] - a[c]) * frac) >> 8));
    out[3] = (u8)(a[0x200] + (((a[0x204] - a[0x200]) * frac) >> 8));
}
RE_HOOK(0x004E1160, Secondary_SampleRamp);

u8 __fastcall Secondary_IsBusy(u32 unit)
{
    const Secondary* s = &g_Secondaries[unit];
    switch (s->type) {
    case SECONDARY_HOMING_MISSILE:
    case SECONDARY_BOMB:
    case SECONDARY_HOMING_TORPEDO:
    case SECONDARY_LOBBED_BOMB:
        return s->state == SECST_OPENING || s->state == SECST_OPEN;
    }
    return 0;
}
RE_HOOK(0x004E1280, Secondary_IsBusy);

// The charge of a type 1 weapon, 0..1.
x87_ret __fastcall Secondary_GetCharge(u32 unit)
{
    const Secondary* s = &g_Secondaries[unit];
    if (s->type != SECONDARY_CHARGED || s->state == SECST_IDLE)
        return 0.0f;
    x87_ret charge = s->charge * (x87_ret)0.33333334f;
    if (charge > 1.0f)
        charge = 1.0f;
    return charge;
}
RE_HOOK(0x004E1300, Secondary_GetCharge);

static void SetElement(HalBitmap* e, u16* texture)
{
    e->tiles = texture;
    e->rgba[0][0] = 0xFF;
    e->rgba[0][1] = 0xD2;
    e->rgba[0][2] = 0;
}

// Returns the type.
u8 __fastcall Secondary_Init(u8 unit, u8 type, u8 ammo, u8 upgraded, u8 loadTextures)
{
    Secondary* s = &g_Secondaries[unit];
    s->type = type;
    s->ammoShown = ammo;
    s->ammo = ammo;
    s->upgraded = upgraded;
    s->showSights = (g_OptionFlags >> 4) & 1;
    s->fireOnRelease = 0;
    s->target = 0xFFFF;
    if (loadTextures != 0) {
        for (int i = 0; i < 10; i++)
            s->textures[i] = Texture_LoadResource(RE_IMAGE_PTR(g_TextureNames[i]), NULL, 0x20000000);
    }

    HalBitmap* e = s->hud;
    e[0].cols = 1;
    e[0].rows = 1;
    e[0].tiles = &s->textures[0];
    e[0].depth = 0.0f;
    e[0].flags = 3;
    e[1] = e[0];
    e[1].tiles = &s->textures[1];
    e[8] = e[0];
    SetElement(&e[8], &s->textures[8]);
    e[9] = e[8];
    e[2].rgba[0][1] = 0xD2;
    e[9].tiles = &s->textures[9];
    e[2].tiles = &s->textures[2];
    e[2].cols = 1;
    e[2].rows = 1;
    e[2].depth = 0.0f;
    e[2].flags = 3;
    e[2].rgba[0][0] = 0xFF;
    e[2].rgba[0][2] = 0;
    for (int i = 0; i < 5; i++) {
        HalBitmap* f = &e[3 + i];
        f->cols = 1;
        f->rows = 1;
        f->depth = 0.0f;
        f->flags = 3;
        f->rgba[0][0] = 0xFF;
        f->rgba[0][1] = 0;
        f->rgba[0][2] = 0;
        f->rgba[0][3] = 0xBE;
        f->tiles = &s->textures[3 + i];
    }
    Secondary_Reset(s);
    for (int i = 0; i < 2; i++)
        g_Secondaries[i].emitterOn = 0;
    return s->type;
}
RE_HOOK(0x004E1370, Secondary_Init);

void __fastcall Secondary_Reset(Secondary* s)
{
    switch (s->type) {
    case SECONDARY_CHARGED:
    case SECONDARY_MISSILE:
    case SECONDARY_TORPEDO:
        break;
    case SECONDARY_HOMING_MISSILE:
    case SECONDARY_HOMING_TORPEDO:
        s->locked = 0;
        s->tapped = 0;
        break;
    case SECONDARY_BOMB:
    case SECONDARY_LOBBED_BOMB:
        s->tapped = 1;
        s->locked = 0;
        break;
    default:
        s->locked = 0;
        break;
    }
    s->state = SECST_IDLE;
    s->alphaScale = 1.0f;
}
RE_HOOK(0x004E1570, Secondary_Reset);

// The unit's ammunition and upgrade, from the game's configuration.
// Quirk: only the upgrades of unit 0 are looked up; the original passes the number of any other unit on in their place.
void __fastcall Secondary_InitFromConfig(u8 unit, u32 loadTextures)
{
    u8 upgraded = unit;
    if (unit == 0) {
        switch (g_GameConfig->secondaryType) {
        case SECONDARY_MISSILE:
        case SECONDARY_HOMING_MISSILE: upgraded = (g_Players.upgrades >> UPGRADE_MISSILES) & 1; break;
        case SECONDARY_BOMB: upgraded = (g_Players.upgrades >> UPGRADE_BOMBS) & 1; break;
        case SECONDARY_TORPEDO:
        case SECONDARY_HOMING_TORPEDO: upgraded = (g_Players.upgrades >> UPGRADE_TORPEDOES) & 1; break;
        }
    }
    const CraftObj* v = g_GameConfig->obj;
    Secondary_Init(unit, (u8)g_GameConfig->secondaryType, (u8)v->ammo, upgraded, (u8)loadTextures);
}
RE_HOOK(0x004E1630, Secondary_InitFromConfig);

// Silences and resets both units.
void __cdecl Secondary_StopAll(void)
{
    for (int i = 0; i < 2; i++) {
        Secondary* s = &g_Secondaries[i];
        if (s->emitterOn != 0) {
            sndRemoveEmitter(&s->emitter);
            s->emitterOn = 0;
        }
        Secondary_Reset(s);
    }
}
RE_HOOK(0x004E1700, Secondary_StopAll);

void __cdecl Secondary_ResetAll(void)
{
    for (int i = 0; i < 2; i++)
        Secondary_Reset(&g_Secondaries[i]);
}
RE_HOOK(0x004E1750, Secondary_ResetAll);

void __cdecl Secondary_LatchAmmo(void)
{
    for (int i = 0; i < 2; i++)
        g_Secondaries[i].ammoShown = g_Secondaries[i].ammo;
}
RE_HOOK(0x004E1780, Secondary_LatchAmmo);

// The colour of the lock indicator; the alpha falls with level and is scaled.
void __fastcall Secondary_LockColor(u8* color, u8 level, u8 locked, u8 fading, u8 lockedFading, f32 scale)
{
    if (locked != 0) {
        if (lockedFading != 0) {
            color[0] = 0x56;
            color[1] = 0x91;
            color[2] = 0xFB;
            color[3] = (u8)(s32)((1.0 - (s32)level * (double)0.005f) * 200.0f);
        } else {
            color[0] = 0x56;
            color[1] = 0x91;
            color[2] = 0xFB;
            if (fading != 0)
                color[3] = (u8)(s32)((1.0 - (s32)level * (double)0.005263158f) * 200.0f);
            else
                color[3] = 0xC8;
        }
    }
    color[3] = (u8)(s32)((s32)color[3] * (double)scale);
}
RE_HOOK(0x004E3850, Secondary_LockColor);

void __cdecl Secondary_RemoveEmitters(void)
{
    for (int i = 0; i < 2; i++) {
        if (g_Secondaries[i].emitterOn != 0)
            sndRemoveEmitter(&g_Secondaries[i].emitter);
    }
}
RE_HOOK(0x004E3930, Secondary_RemoveEmitters);
