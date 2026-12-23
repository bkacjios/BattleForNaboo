// The two lights of a craft's model.
#include "re/hook.h"
#include "hal/hal.h"
#include "craft/players.h"
#include "world/ground.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_Cheats         RE_GLOBAL(0x00543074, u32)
#define g_Map            RE_GLOBAL(0x00543120, GroundMap* P32)
#define g_LevelShade     RE_ARRAY(0x0052BB00, f32)            // ambient brightness by level

RE_FUNC(0x00496BD0, void, __fastcall, Parts_SetShared, (HalNode* node, HalLight* lights));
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
    CraftObj* v = p->craft[n]->obj;
    ModelInst* inst = v->inst;
    u8 rgb[4];
    if (g_LevelHasRooms) {
        RoomRecord_AddColours(inst->unk_0e, rgb);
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

    HalLight* ambient = &v->lights[1];
    HalLight* sun = &v->lights[0];
    ambient->type = 0;
    ambient->dir = (HalVec3){ 0.0f, 1.0f, 0.0f };
    ambient->range = 100.0f;
    ambient->pos = (HalVec3){ 0.0f, 0.0f, 0.0f };
    for (s32 i = 0; i < 3; i++)
        (&ambient->color.x)[i] = (f32)((long double)rgb[i] * 0.003921569f);

    sun->type = 1;
    HalVec3* dir = &sun->dir;
    if (g_LevelHasRooms) {
        *dir = (HalVec3){ 1.0f, 1.0f, 1.0f };
    } else if (!g_HasGround) {
        *dir = (HalVec3){ 1.0f, 0.5f, -1.0f };
        hal_VecNormalize(dir);
    } else if (g_StartLevel == 8) {
        *dir = (HalVec3){ 1.0f, 1.0f, 1.0f };
        hal_VecNormalize(dir);
    } else {
        *dir = g_Map->lightDir;
    }
    long double inv = 1.0f / __builtin_sqrtl((long double)dir->x * dir->x + (long double)dir->y * dir->y +
                                             (long double)dir->z * dir->z);
    dir->x = (f32)(inv * dir->x);
    dir->y = (f32)(inv * dir->y);
    dir->z = (f32)(inv * dir->z);
    sun->range = 10000.0f;
    sun->pos = (HalVec3){ -1000.0f, -1000.0f, 0.0f };
    sun->color = (HalVec3){ 1.0f, 1.0f, 1.0f };

    ambient->next = sun;
    Parts_SetShared((HalNode*)inst->nodes, ambient);
    for (s32 i = 0; i < 3; i++)
        v->lights[2 + i].type = 1;
}
RE_HOOK(0x00496D90, Players_SetUpLights);
