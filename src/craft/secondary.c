// The craft's secondary weapons: setup, reset, ammunition and the palette of their effects. Firing and drawing are in
// secondary_fire.c and secondary_draw.c.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "craft/secondary.h"

#define g_Secondaries   RE_ARRAY(0x0055AEF8, Secondary)     // [2]
#define g_QupaColors    RE_ARRAY(0x00559BC4, u8)            // 8 ramps of 64 RGBA colours
#define g_QupaRampA     RE_ARRAY(0x0055A3C4, u16)           // [64][2]
#define g_QupaRampB     RE_ARRAY(0x0055A4C4, u16)           // [64][2]
#define g_TextureNames  RE_ARRAY(0x00532BF0, const char* P32)   // [10]
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]
#define g_ConfigFlags   RE_GLOBAL(0x0054C694, u8)
#define g_Unk_543074    RE_GLOBAL(0x00543074, u32)

RE_FUNC(0x00484A80, void*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));
RE_FUNC(0x00484B50, u16, __fastcall, Texture_LoadResource, (const char* name, u32 unused, u32 flags));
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
    case 3:
    case 4:
    case 8:
    case 10:
        return s->state == 1 || s->state == 2;
    }
    return 0;
}
RE_HOOK(0x004E1280, Secondary_IsBusy);

// The charge of a type 1 weapon, 0..1.
x87_ret __fastcall Secondary_GetCharge(u32 unit)
{
    const Secondary* s = &g_Secondaries[unit];
    if (s->type != 1 || s->state == 0)
        return 0.0f;
    x87_ret charge = s->charge * (x87_ret)0.33333334f;
    if (charge > 1.0f)
        charge = 1.0f;
    return charge;
}
RE_HOOK(0x004E1300, Secondary_GetCharge);

static void SetElement(HudElement* e, u16* texture)
{
    e->texture = texture;
    e->color[0] = 0xFF;
    e->color[1] = 0xD2;
    e->color[2] = 0;
}

// Returns the type.
u8 __fastcall Secondary_Init(u8 unit, u8 type, u8 ammo, u8 upgraded, u8 loadTextures)
{
    Secondary* s = &g_Secondaries[unit];
    s->type = type;
    s->ammoShown = ammo;
    s->ammo = ammo;
    s->upgraded = upgraded;
    s->unk_005 = (g_Unk_543074 >> 4) & 1;
    s->unk_006 = 0;
    s->target = 0xFFFF;
    if (loadTextures != 0) {
        for (int i = 0; i < 10; i++)
            s->textures[i] = Texture_LoadResource(g_TextureNames[i], 0, 0x20000000);
    }

    HudElement* e = s->hud;
    e[0].unk_04 = 1;
    e[0].unk_06 = 1;
    e[0].texture = &s->textures[0];
    e[0].unk_1c = 0;
    e[0].unk_10 = 3;
    e[1] = e[0];
    e[1].texture = &s->textures[1];
    e[8] = e[0];
    SetElement(&e[8], &s->textures[8]);
    e[9] = e[8];
    e[2].color[1] = 0xD2;
    e[9].texture = &s->textures[9];
    e[2].texture = &s->textures[2];
    e[2].unk_04 = 1;
    e[2].unk_06 = 1;
    e[2].unk_1c = 0;
    e[2].unk_10 = 3;
    e[2].color[0] = 0xFF;
    e[2].color[2] = 0;
    for (int i = 0; i < 5; i++) {
        HudElement* f = &e[3 + i];
        f->unk_04 = 1;
        f->unk_06 = 1;
        f->unk_1c = 0;
        f->unk_10 = 3;
        f->color[0] = 0xFF;
        f->color[1] = 0;
        f->color[2] = 0;
        f->color[3] = 0xBE;
        f->texture = &s->textures[3 + i];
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
    case 1:
    case 2:
    case 5:
        break;
    case 3:
    case 8:
        s->locked = 0;
        s->unk_289 = 0;
        break;
    case 4:
    case 10:
        s->unk_289 = 1;
        s->locked = 0;
        break;
    default:
        s->locked = 0;
        break;
    }
    s->state = 0;
    s->unk_024 = 1.0f;
}
RE_HOOK(0x004E1570, Secondary_Reset);

// The unit's ammunition and upgrade, from the game's configuration.
// Quirk: only the upgrades of unit 0 are looked up; the original passes the number of any other unit on in their place.
void __fastcall Secondary_InitFromConfig(u8 unit, u32 loadTextures)
{
    u8 upgraded = unit;
    if (unit == 0) {
        switch (*(const s32*)(g_GameConfig + 0x110)) {
        case 2:
        case 3: upgraded = (g_ConfigFlags >> 2) & 1; break;
        case 4: upgraded = (g_ConfigFlags >> 4) & 1; break;
        case 5:
        case 8: upgraded = (g_ConfigFlags >> 3) & 1; break;
        }
    }
    const u8* craft = *(const u8* P32 const*)(g_GameConfig + 0x6C);
    Secondary_Init(unit, g_GameConfig[0x110], craft[0x150], upgraded, (u8)loadTextures);
}
RE_HOOK(0x004E1630, Secondary_InitFromConfig);

// Silences and resets both units.
void __cdecl Secondary_StopAll(void)
{
    for (int i = 0; i < 2; i++) {
        Secondary* s = &g_Secondaries[i];
        if (s->emitterOn != 0) {
            sndRemoveEmitter(s->emitter);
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
            sndRemoveEmitter(g_Secondaries[i].emitter);
    }
}
RE_HOOK(0x004E3930, Secondary_RemoveEmitters);
