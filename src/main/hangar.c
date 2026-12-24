// The hangars of a level, where the player changes craft.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "ai/ai.h"
#include "craft/craft_vars.h"
#include "craft/players.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/hal_helper.h"
#include "main/hangar.h"
#include "main/hangar_local.h"
#include "main/score.h"
#include "world/l3d.h"
#include "main/game_flags.h"

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)
#define g_Unk_543074        RE_GLOBAL(0x00543074, u32)
#define g_LastLevel         RE_GLOBAL(0x0054309C, u8)
#define g_Medals            ((const u8*)RE_ADDR(0x00543088))
#define g_NumStaticActors   RE_GLOBAL(0x0054C500, u32)
RE_VAR(0x0054C52C, LevelActor**, g_StaticActors);
#define g_StartCraft        RE_ARRAY(0x005216BC, u8)          // [level]
#define g_HangarCraftsA     RE_ARRAY(0x00532D9A, u16)         // [level], a bit per craft
#define g_HangarCraftsB     RE_ARRAY(0x00532D72, u16)
#define g_HangarCraftsC     RE_ARRAY(0x00532DC2, u16)
#define g_HangarStartCraft  RE_ARRAY(0x00532DEC, u8)          // [level]
#define g_CarouselAxis      ((const HalVec3*)RE_ADDR(0x00532E18))
#define g_DefaultFrame      RE_ARRAY(0x00532E40, u32)         // [12]
#define g_Const51C334       RE_GLOBAL(0x0051C334, u32)

RE_VAR_DEF(0x0055B9A8, 0x1350, Hangar [HANGARS], h_Hangars);
RE_VAR_DATA(0x0052B7C0, 0x30, const char* [HANGAR_CRAFTS], g_CraftModelName,
{
    NULL, "bstap", "gian", "fspdr", "nstar", "tfwc", "npc", "nbmbr", "aat", "swspdr", "rstar", "sinf",
});
RE_VAR_DATA(0x0052B7F0, 8, const char* [2], g_CraftModelAlt,
{
    "rcar", "rcar_cnd",
});
RE_VAR_DEF(0x0055B858, 0x3c, HudSprite, h_Arrow1);
RE_VAR_DEF(0x0055CD60, 0x3c, HudSprite, h_Arrow2);
#define h_Count             RE_GLOBAL(0x0055CCFC, u32)
#define h_Current           RE_GLOBAL(0x0055B988, u32)
#define h_Choice            RE_GLOBAL(0x0055B7B8, u8)
#define h_AllCrafts         RE_GLOBAL(0x0055CDE0, u8)
#define h_Slots             ((SavedSettings*)RE_ADDR(0x0055B8C8))      // [12]
#define h_State             RE_GLOBAL(0x00532D70, u32)

RE_FUNC(0x004C7650, u8, __fastcall, Medals_AtLeast, (u8 medal, u8 upTo, const u8* medals));
RE_FUNC(0x00496BD0, void, __fastcall, Parts_SetShared, (HalNode* node, HalLight* lights));
RE_FUNC(0x0042C020, s32, __fastcall, App_GetVideoSize, (s32 which));

// The level actor of a hangar, type 0x23.
typedef struct HangarActor {
    LevelActor head;
    u32 flagRef;                // +80 set while the hangar is open
} HangarActor;
RE_CHECK_LAYOUT(__builtin_offsetof(HangarActor, flagRef) == 0x80, "HangarActor");

// Whether a craft may be flown from where the hangar's actor stands, by the level's rules.
u8 __fastcall Hangar_CraftFits(const void* craftVars, u32 wingman)
{
    u8 level = g_StartLevel;
    if (level == LEVEL_QUEENS_GAMBIT)
        return wingman == 1;
    if (level == LEVEL_CAMP_4_PART2)
        return wingman == 0;
    u32 flags = ((const CraftVars*)craftVars)->unk_120;
    if ((flags & 4) == 4)
        return 1;
    if (level != LEVEL_GLACIAL_GRAVE && level != LEVEL_SANCTUARY && level != LEVEL_BONUS1)
        return 1;
    if (wingman == 1)
        return (flags & 0x100) == 0x100;
    return (flags & 0x100) != 0x100;
}
RE_HOOK(0x004E8F10, Hangar_CraftFits);

u32 __cdecl Hangar_Count(void)
{
    return h_Count;
}
RE_HOOK(0x004E8FB0, Hangar_Count);

void __fastcall Hangar_GetLocators(u32 hangar, u32 kind, void** first, void** second)
{
    Hangar* h = &h_Hangars[hangar];
    switch (kind) {
    case 1: case 2: case 3: case 8:
        *first = h->goGroup[0] == 0xFF ? NULL : &h->go[0];
        *second = h->goGroup[1] == 0xFF ? NULL : &h->go[1];
        break;
    case 5: case 9:
        *first = h->waitGroup[0] == 0xFF ? NULL : &h->wait[0];
        *second = h->waitGroup[1] == 0xFF ? NULL : &h->wait[1];
        break;
    }
    // Quirk: whatever the kind, the doors' locators are what is returned in the end
    *first = h->doorGroup[0] == 0xFF ? NULL : &h->door[0];
    *second = h->doorGroup[1] == 0xFF ? NULL : &h->door[1];
}
RE_HOOK(0x004E9010, Hangar_GetLocators);

u8 __cdecl Hangar_GetChoice(void)
{
    return h_Choice;
}
RE_HOOK(0x004E9190, Hangar_GetChoice);

// Whether the flag the hangar's actor waits for is set.
u8 __fastcall Hangar_IsOpen(u32 hangar)
{
    if (hangar >= Hangar_Count())
        return 0;
    const HangarActor* actor = (const HangarActor*)h_Hangars[hangar].actor;
    if (actor == NULL)
        return 0;
    u32 flag = actor->flagRef;
    if (flag == 0 || (flag & 0xFFFF) == 0xFFFF)
        return 0;
    s32 n = (flag & 0xFFFF0000) == 0x20000 ? (s32)(flag & 0x7F) : (s32)(flag & 0x7F) + 0x80;
    if (n == 0)
        return 0;
    u8 set;
    if (n > 0 && n < 0x80)
        set = (RE_ARRAY(0x00543110, u32)[(n >> 5) & 3] & (1u << (n & 31))) != 0;
    else
        set = Ai_IsTwo(n - 0x80);
    return set != 0;
}
RE_HOOK(0x004E91B0, Hangar_IsOpen);

void __cdecl Hangar_AllowAll(void)
{
    h_AllCrafts = 1;
}
RE_HOOK(0x004E9290, Hangar_AllowAll);

// Whether the player has earned the craft (or does not need to any more at this level).
u8 __fastcall Hangar_CraftUnlocked(u32 craft)
{
    if (h_AllCrafts)
        return 1;
    u32 flags = g_Unk_543074;
    if ((flags & OPT_ALL_CRAFT) && craft != 8 /* CRAFT_AAT */ && craft != 11 /* CRAFT_INFILTRATOR */ && craft != 9 /* CRAFT_SWAMP */)
        return 1;
    u8 done = g_LastLevel;
    if (g_StartLevel >= done)
        return 0;
    switch (craft) {
    case 1 /* CRAFT_STAP */:
    case 6 /* CRAFT_CRUISER */:
        return done > 2;
    case 2 /* CRAFT_GIAN */:
        return done > 0xE;
    case 3 /* CRAFT_FLASH */:
        return 1;
    case 4 /* CRAFT_NABOO */:
        return done > 6;
    case 5 /* CRAFT_GUNBOAT */:
        return done > 8;
    case 7 /* CRAFT_BOMBER */:
        return done > 0xD;
    case 8 /* CRAFT_AAT */:
        if (flags & OPT_AAT)
            return 1;
        return Medals_AtLeast(4, 0x13, g_Medals) != 0;
    case 9 /* CRAFT_SWAMP */:
        if (flags & OPT_SWAMP)
            return 1;
        return Medals_AtLeast(4, 0x13, g_Medals) != 0;
    case 11 /* CRAFT_INFILTRATOR */:
        if (flags & OPT_INFILTRATOR)
            return 1;
        return Medals_AtLeast(3, 0x12, g_Medals) != 0;
    }
    return 0;
}
RE_HOOK(0x004E92B0, Hangar_CraftUnlocked);

// Whether the hangars of this level show the craft.
u8 __fastcall Hangar_CraftOffered(u32 craft)
{
    u8 level = g_StartLevel;
    u32 loop = g_LoopFlags;
    u32 bit = 1u << (craft & 31);
    if (level != LEVEL_GLACIAL_GRAVE || (loop & LOOP_HANGAR_START)) {
        if (craft == (u32)g_GameConfig->type)
            return 1;
        if (loop & LOOP_HANGAR_START) {
            if (bit & g_HangarCraftsC[level]) {
                if (Hangar_CraftUnlocked(craft))
                    return 1;
                level = g_StartLevel;
            }
            goto start;
        }
    }
    if (bit & g_HangarCraftsA[level]) {
        if (Hangar_CraftUnlocked(craft))
            return 1;
        level = g_StartLevel;
    }
    if (bit & g_HangarCraftsB[level])
        return 1;
start:
    if (level == LEVEL_GLACIAL_GRAVE && !(g_LoopFlags & LOOP_HANGAR_START))
        return 0;
    return g_StartCraft[level] == craft;
}
RE_HOOK(0x004E93E0, Hangar_CraftOffered);

// Loads the model of a craft on the carousel and fits it into its place.
void __fastcall Hangar_LoadCraft(Hangar* h, HangarCraft* c)
{
    const char* name;
    u32 craft = c->craft;
    if ((g_Unk_543074 & OPT_CAR) && craft == 2 /* CRAFT_GIAN */)
        name = g_StartLevel == LEVEL_HUTTS_RETREAT ? g_CraftModelAlt[1] : g_CraftModelAlt[0];
    else
        name = g_CraftModelName[craft];
    Actor_LoadCraftModel(name);
    craft = c->craft;
    if ((g_Unk_543074 & OPT_CAR) && craft == 2 /* CRAFT_GIAN */)
        name = g_StartLevel == LEVEL_HUTTS_RETREAT ? g_CraftModelAlt[1] : g_CraftModelAlt[0];
    else
        name = g_CraftModelName[craft];
    ModelInst* inst = Model_CreateInst(name, NULL);
    c->inst = inst;
    long double s = (long double)*(const f32*)&inst->def->unk_3c * 0.008f;
    c->scale = (f32)s;
    s *= 3.0f / (sqrtl(inst->def->sphereRadius2) * s);
    c->scale = (f32)s;
    if (c->craft == 1)
        c->scale = (f32)(s * 0.8f);
    c->height = (f32)((long double)inst->def->drawScale * c->scale);
    Parts_SetShared(&inst->nodes[0].node, &h->ambient);
    HalQuat q;
    hal_QuatFromAxisIndex(&q, 1, c->angle);
    hal_QuatRotateVector(&q, g_CarouselAxis, &c->pos);
    f32 k = c->scale;
    HalVec3 centre = c->inst->def->sphereCentre;
    centre.x = (f32)((long double)centre.x * k);
    centre.y = (f32)((long double)centre.y * k);
    long double z = (long double)centre.z * k;
    c->pos.x = c->pos.x - centre.x;
    c->pos.y = c->pos.y - centre.y;
    c->pos.z = (f32)((long double)c->pos.z - z);
}
RE_HOOK(0x004E94F0, Hangar_LoadCraft);

// Fills the carousel: the craft of choice first, then the others the level offers.
void __fastcall Hangar_SetUpCarousel(Hangar* h)
{
    u32 k = 1, saved = 0;
    h->numCrafts = 0;
    h->ambient.type = 0;
    h->ambient.color.x = RE_GLOBAL(0x0051C330, f32);
    h->ambient.color.y = RE_GLOBAL(0x0051C330, f32);
    h->ambient.color.z = RE_GLOBAL(0x0051C330, f32);
    HalLight* light = &h->light;
    light->type = 1;
    light->dir = (HalVec3){ 1.0f, 1.0f, -1.0f };
    long double len = sqrtl((long double)light->dir.x * light->dir.x + (long double)light->dir.y * light->dir.y +
                            (long double)light->dir.z * light->dir.z);
    long double inv = 1.0f / len;
    light->dir.x = (f32)(inv * light->dir.x);
    light->dir.y = (f32)(inv * light->dir.y);
    light->dir.z = (f32)(inv * light->dir.z);
    light->range = 10000.0f;
    *(u32*)&light->color.x = g_Const51C334;
    *(u32*)&light->color.y = g_Const51C334;
    *(u32*)&light->color.z = g_Const51C334;
    h->ambient.next = light;
    light->next = NULL;
    if (!(g_LoopFlags & LOOP_HANGAR_START)) {
        HalMatrix m;
        HalVec3 dir;
        Frame_ToMatrix(&m, &h->frame, 1.0f);
        hal_MtxTransformPoint(&m, &light->dir, &dir);
        dir.y = dir.y * -1.0f;
        light->dir = dir;
    }
    u8 chosen = (g_LoopFlags & LOOP_HANGAR_START) ? (u8)g_GameConfig->type : g_HangarStartCraft[g_StartLevel];
    for (u32 craft = 1; craft < HANGAR_CRAFTS; craft++) {
        if (!Hangar_CraftOffered(craft))
            continue;
        u32 first = craft == chosen;
        if (first) {
            saved = k;
            k = 0;
        }
        HangarCraft* c = &h->crafts[k];
        c->craft = craft;
        if (k == 0) {
            c->angle = 0.0f;
            Hangar_LoadCraft(h, c);
        } else {
            c->unk_20 = 0;
            c->inst = NULL;
        }
        h->numCrafts++;
        if (first)
            k = saved;
        else
            k++;
    }
    if (h->numCrafts > 0) {
        f32 step = (f32)(360.0f / (long double)h->numCrafts);
        long double angle = 0.0f;
        for (u32 i = 0; i < h->numCrafts; i++) {
            h->crafts[i].angle = (f32)angle;
            angle += step;
        }
    }
    h->ready = 1;
}
RE_HOOK(0x004E96A0, Hangar_SetUpCarousel);

void __fastcall Hangar_Add(LevelActor* actor)
{
    u32 n = h_Count;
    h_Count = n + 1;
    Hangar* h = &h_Hangars[n];
    if (actor != NULL) {
        const HalVec3* rot = &actor->euler;
        Frame_SetRotation(&h->frame, rot->x, rot->y, rot->z);
        h->frame.pos = actor->pos;
        h->velocity.z = 0.0f;
        h->velocity.y = 0.0f;
        h->velocity.x = 0.0f;
        h->actor = actor;
        h->inst = NULL;
    } else {
        h->actor = NULL;
        for (int i = 0; i < 12; i++)
            ((u32*)h)[i] = g_DefaultFrame[i];
        h->inst = NULL;
        Hangar_LoadPreview();
    }
    for (int i = 0; i < HANGAR_CRAFTS; i++) {
        h->crafts[i].inst = NULL;
        h->crafts[i].craft = 0;
        h->crafts[i].pos = (HalVec3){ 0.0f, 0.0f, 0.0f };
    }
    h->numCrafts = 0;
    h->flags |= 1;
    h->spin = 0.0f;
    h->current = h->next = 0;
}
RE_HOOK(0x004E99C0, Hangar_Add);

void __cdecl Hangar_Clear(void)
{
    memset(h_Hangars, 0, HANGARS * sizeof(Hangar));
    h_Count = 0;
    h_Current = 0;
    h_AllCrafts = 0;
    for (int i = 0; i < 12; i++) {
        h_Slots[i].used = 0;
        h_Slots[i].unk_34 = 0;
        h_Slots[i].unk_150 = 0;
    }
    h_State = 1;
}
RE_HOOK(0x004E9AB0, Hangar_Clear);

// Sizes the arrows of the hangar's screen to the resolution and loads their textures.
void __cdecl Hangar_LoadArrows(void)
{
    u8 low = g_LowMemory;
    u32 big = 0;
    if (!low) {
        RE_GLOBAL(0x00532F38, f32) = 40.0f;
        big = 1;
    } else {
        RE_GLOBAL(0x00532F38, f32) = 16.0f;
    }
    f32 s = (f32)((long double)g_ScreenHeight * 0.002232143f);
    RE_GLOBAL(0x00532E70, u32) = big;
    RE_GLOBAL(0x00532E84, u32) = RE_GLOBAL(0x0052BD80, u32);
    RE_GLOBAL(0x00532E98, u32) = big;
    RE_GLOBAL(0x00532E8A, u16) = 4;
    RE_GLOBAL(0x00532E8C, u16) = 8;
    RE_GLOBAL(0x00532EB2, u16) = 4;
    RE_GLOBAL(0x00532EB4, u16) = 8;
    RE_GLOBAL(0x00532E78, f32) = (f32)((long double)s * -124.0f);
    long double t = (long double)40.0f / RE_GLOBAL(0x00532F38, f32) * s;
    f32 t8 = (f32)(t * 0.8f);
    RE_GLOBAL(0x00532E80, f32) = t8;
    RE_GLOBAL(0x00532E7C, f32) = t8;
    RE_GLOBAL(0x00532EA0, f32) = (f32)((long double)s * 102.0f);
    f32 t7 = (f32)(t * 0.7f);
    RE_GLOBAL(0x00532EA8, f32) = t7;
    RE_GLOBAL(0x00532EA4, f32) = t7;
    long double a = (long double)s * 124.0f;
    long double b = (long double)s * 4.0f;
    for (s32 i = 0; i < 3; i++) {
        MenuLine* line = &((MenuLine*)RE_ADDR(0x00532E70))[2 + i];
        line->font = 0;
        long double f = low ? 1.7f : 1.0f;
        line->scaleX = (f32)(f * s * 0.8f);
        long double g = (long double)(low ? 1.2f : 1.0f) * s * 0.8f;
        line->scaleY = (f32)g;
        line->y = (f32)((g * 16.0f + b) * i + a + b);
        line->shadowDx = 4;
        line->shadowDy = 8;
    }
    h_ArrowRightTile = Texture_LoadResource("theeds/arrowf", "arrowf", 0);
    h_ArrowLeftLitTile = Texture_LoadResource("theeds/arrowhif", "arrowhif", 0);
    h_ArrowTile = Texture_LoadResource("theeds/arrow", "arrow", 0);
    h_ArrowLitTile = Texture_LoadResource("theeds/arrowhi", "arrowhi", 0);
    f32 sx = (f32)((long double)App_GetVideoSize(0) * 0.0025f);
    long double sy = (long double)App_GetVideoSize(1) * 0.002232143f;
    f32 syf = (f32)sy;
    h_Arrow1.flags = 0x2400003;
    h_Arrow2.flags = 0x2400003;
    h_Arrow1.next = &h_Arrow2;
    h_Arrow1.count = 1;
    h_Arrow1.unk_06 = 1;
    h_Arrow1.scaleX = sx;
    h_Arrow1.indices = &h_ArrowTile;
    h_Arrow1.unk_1c = 0;
    h_Arrow1.scaleY = syf;
    h_Arrow1.verts = NULL;
    h_Arrow1.x = 0.0f;
    *(u32*)h_Arrow1.color = 0xFFFFFFFF;
    h_Arrow2.next = NULL;
    h_Arrow1.y = (f32)((long double)h_Arrow1.y * sy);
    long double r = (long double)40.0f / RE_GLOBAL(0x00532F38, f32);
    h_Arrow2.count = 1;
    h_Arrow2.unk_06 = 1;
    h_Arrow2.indices = &h_ArrowRightTile;
    h_Arrow2.unk_1c = 0;
    h_Arrow2.verts = NULL;
    h_Arrow2.scaleY = syf;
    h_Arrow2.x = 0.0f;
    f32 y = (f32)((long double)RE_GLOBAL(0x00532EA0, f32) - r * s * RE_GLOBAL(0x00532F38, f32) * 0.7f);
    h_Arrow2.scaleX = sx;
    h_Arrow2.y = (f32)((long double)y * sy);
    *(u32*)h_Arrow2.color = 0xFFFFFFFF;
}
RE_HOOK(0x004E9B20, Hangar_LoadArrows);

void __cdecl Hangar_Nop9F20(void)
{
}
RE_HOOK(0x004E9F20, Hangar_Nop9F20);

// Reads a pair of locators of the hangar's model.
static void ReadLocator(ModelInst* inst, const char* name, u8* group, ObjBody* place)
{
    s32 g;
    if (Model_CountLocators(inst, name, &g)) {
        *group = (u8)g;
        Model_GetLocatorFrameEx(inst, NULL, 0, &g, &place->frame, NULL, 0);
    } else {
        *group = 0xFF;
    }
}

// Once the level is loaded: a record for every hangar actor, and the places its models give.
void __cdecl Hangar_InitAll(void)
{
    ModelInst* made = NULL;
    for (u32 i = 0; i < g_NumStaticActors; i++) {
        LevelActor* actor = g_StaticActors[i];
        if (actor->type == 0x23)
            Hangar_Add(actor);
    }
    for (u32 i = 0; i < h_Count; i++) {
        Hangar* h = &h_Hangars[i];
        if (h->inst == NULL) {
            made = Model_CreateInst(Actor_Model(h->actor), NULL);
            const LevelActor* actor = h->actor;
            h->inst = made;
            Frame_ToMatrix(&made->nodes[0].draw.local, &h->frame,
                           (f32)((long double)*(const f32*)&made->def->unk_3c * actor->scale.x));
        }
        ReadLocator(h->inst, "enta1", &h->doorGroup[0], &h->door[0]);
        ReadLocator(h->inst, "enta2", &h->doorGroup[1], &h->door[1]);
        ReadLocator(h->inst, "entg1", &h->goGroup[0], &h->go[0]);
        ReadLocator(h->inst, "entg2", &h->goGroup[1], &h->go[1]);
        ReadLocator(h->inst, "entw1", &h->waitGroup[0], &h->wait[0]);
        ReadLocator(h->inst, "entw2", &h->waitGroup[1], &h->wait[1]);
        if (made != NULL) {
            Model_FreeInst(made);
            made = NULL;
            h->inst = NULL;
        }
    }
}
RE_HOOK(0x004E9F40, Hangar_InitAll);
