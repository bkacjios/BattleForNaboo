// The two lights of a craft's model.
#include "re/hook.h"
#include "hal/hal.h"
#include "craft/players.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_Cheats         RE_GLOBAL(0x00543074, u32)
#define g_Map            RE_GLOBAL(0x00543120, u8* P32)           // GroundMap, the light direction at +0x34
#define g_LevelShade     RE_ARRAY(0x0052BB00, f32)            // ambient brightness by level

RE_FUNC(0x00496BD0, void, __fastcall, Parts_SetShared, (u8* node, u32 value));
RE_FUNC(0x00496C70, void, __fastcall, RoomRecord_AddColours, (u32 room, u8* rgb));

void __thiscall Players_SetUpLights(Players* p, u32 n);

static u8 Light_Clamp(long double v)
{
    if (v > 255.0f)
        v = 255.0f;
    return (u8)(s32)v;
}

// Builds the ambient and the directional light of player n's craft and hands them to its model.
void __thiscall Players_SetUpLights(Players* p, u32 n)
{
    u8* v = *(u8* P32*)((u8*)p->craft[n] + 0x6c);
    u8* inst = RE_AT(v + 0x30, u8* P32);
    u8 rgb[4];
    if (g_LevelHasRooms) {
        RoomRecord_AddColours(RE_AT(inst + 0xe, u16), rgb);
    } else {
        u8 shade = 0x40;
        if (g_HasGround)
            shade = (u8)(s32)((long double)g_LevelShade[g_StartLevel] * 255.0f);
        rgb[0] = rgb[1] = rgb[2] = shade;
    }
    if (g_Cheats & 0x1000) {
        u32 red = rgb[0];
        rgb[1] = Light_Clamp((long double)(s32)red * 0.50612247f);
        rgb[2] = Light_Clamp((long double)(s32)red * 1.0040816f);
    }

    u8* ambient = v + 0x1bc;
    u8* sun = v + 0x178;
    ambient[8] = 0;
    RE_AT(ambient + 0x18, HalVec3) = (HalVec3){ 0.0f, 1.0f, 0.0f };
    RE_AT(ambient + 0x30, f32) = 100.0f;
    RE_AT(ambient + 0xc, HalVec3) = (HalVec3){ 0.0f, 0.0f, 0.0f };
    for (s32 i = 0; i < 3; i++)
        RE_AT(ambient + 0x24 + i * 4, f32) = (f32)((long double)rgb[i] * 0.003921569f);

    sun[8] = 1;
    HalVec3* dir = (HalVec3*)(sun + 0x18);
    if (g_LevelHasRooms) {
        *dir = (HalVec3){ 1.0f, 1.0f, 1.0f };
    } else if (!g_HasGround) {
        *dir = (HalVec3){ 1.0f, 0.5f, -1.0f };
        hal_VecNormalize(dir);
    } else if (g_StartLevel == 8) {
        *dir = (HalVec3){ 1.0f, 1.0f, 1.0f };
        hal_VecNormalize(dir);
    } else {
        *dir = *(const HalVec3*)(g_Map + 0x34);
    }
    long double inv = 1.0f / __builtin_sqrtl((long double)dir->x * dir->x + (long double)dir->y * dir->y +
                                             (long double)dir->z * dir->z);
    dir->x = (f32)(inv * dir->x);
    dir->y = (f32)(inv * dir->y);
    dir->z = (f32)(inv * dir->z);
    RE_AT(sun + 0x30, f32) = 10000.0f;
    RE_AT(sun + 0xc, HalVec3) = (HalVec3){ -1000.0f, -1000.0f, 0.0f };
    RE_AT(sun + 0x24, HalVec3) = (HalVec3){ 1.0f, 1.0f, 1.0f };

    RE_AT(ambient, u8* P32) = sun;
    Parts_SetShared(inst + 0x10, (u32)ambient);
    for (s32 i = 0; i < 3; i++)
        v[0x208 + i * 0x44] = 1;
}
RE_HOOK(0x00496D90, Players_SetUpLights);
