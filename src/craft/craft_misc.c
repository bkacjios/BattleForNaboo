// Small functions of the player craft: range and flag helpers, the voice line and explosion of a destroyed craft and
// two walks over a model's parts.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/model.h"
#include "main/random.h"
#include "main/room.h"
#include "craft/players.h"

#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_LoopFlags       RE_GLOBAL(0x00543854, u32)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);
#define g_ShadeBase       RE_ARRAY(0x00521BC0, u8)              // [4]

RE_FUNC(0x004A9AD0, void, __fastcall, Speech_Play, (u32 id, u32 priority, f32 delay, u32 arg));
RE_FUNC(0x004A2B40, void, __fastcall, Explosion_SpawnSeries,
        (const HalVec3* pos, u32 type, f32 size, f32 a, f32 b, f32 c, s32 d));
RE_FUNC(0x004A2CF0, void, __fastcall, Fx_Explode,
        (const HalVec3* pos, u32 type, f32 size, u32 room, u32 a, u32 b));
RE_FUNC(0x004D1680, void, __fastcall, EngineTrail_Reset, (u32 player));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const void* pos, u32 sound));

// The record of a player; any other number gives a null pointer (which the callers then use).
static inline CraftVars* Players_Record(Players* p, u32 n)
{
    return n < 2 ? p->craft[n] : NULL;
}

void __fastcall CraftVars_Construct(CraftVars* c)
{
    c->craftType = CRAFT_NONE;
    c->tune = NULL;
    c->statusFlags = 0;
}
RE_HOOK(0x0048DE60, CraftVars_Construct);

void __cdecl Craft_Nothing_48DE90(void)
{
}
RE_HOOK(0x0048DE90, Craft_Nothing_48DE90);

// Is player n within 20 of pos?
u8 __thiscall Players_IsNear(Players* p, u32 n, const HalVec3* pos)
{
    const HalVec3* at = &Players_Record(p, n)->obj->body.frame.pos;
    long double z = (long double)at->z - pos->z, y = (long double)at->y - pos->y, x = (long double)at->x - pos->x;
    return (x * x + y * y) + z * z <= (long double)20.0f * 20.0f;
}
RE_HOOK(0x00492DC0, Players_IsNear);

void __thiscall Players_LeaveHangar(Players* p, u32 n)
{
    Players_Record(p, n)->statusFlags &= ~(CRAFTST_IN_HANGAR | CRAFTST_CHANGES_CRAFT);
}
RE_HOOK(0x00493A70, Players_LeaveHangar);

void __stdcall Craft_Nothing_493AB0(u32 unused)
{
}
RE_HOOK(0x00493AB0, Craft_Nothing_493AB0);

void __stdcall Craft_Nothing_4977E0(u32 unused)
{
}
RE_HOOK(0x004977E0, Craft_Nothing_4977E0);

// One of four voice lines, unless the record says 11.
void __thiscall Players_SayDeathLine(Players* p, u32 n)
{
    if (Players_Record(p, n)->craftType == CRAFT_INFILTRATOR)
        return;
    s32 r = (s16)Random_Next() % 4;
    if (r > 3)
        r = 3;
    u32 line = r == 0 ? 0x1d5 : r == 1 ? 0x1d8 : r == 2 ? 0x1da : 0x1d9;
    Speech_Play(line, 0x73, 0.0f, 0x10);
}
RE_HOOK(0x0048C1E0, Players_SayDeathLine);

// The explosion of a craft, sized by its model.
void __fastcall Craft_Explode(CraftObj* v)
{
    EngineTrail_Reset(0);
    const f32* sphere = Model_GetBoundingSphere(v->inst);
    HalVec3 pos = { sphere[0], sphere[1], sphere[2] };
    long double k = g_LevelHasRooms ? 0.7f : 0.9f;
    f32 r = hal_Rounded(__builtin_sqrtl((long double)sphere[3]));
    Explosion_SpawnSeries(&pos, 0x14, hal_Rounded(r * k), 0.1f, 0.03f, 0.15f, 0x65);
    Sfx_PlayAt(v, 0x65);
    Fx_Explode(&pos, 2, hal_Rounded((long double)r * 1.7f), 0xffff, 1, 1);
}
RE_HOOK(0x0048C3E0, Craft_Explode);

// Gives every object of the node tree the same lights, after the first of its own, and sets it up to be drawn with them.
void __fastcall Parts_SetShared(HalNode* node, HalLight* lights)
{
    for (; node; node = node->next) {
        for (HalObject* obj = node->data->objects; obj; obj = obj->next) {
            u32 flags2 = obj->renderFlags | 0x800;
            obj->flags &= 0xffefffff;
            obj->renderFlags = flags2;
            if (g_LoopFlags & 0x2000)
                obj->renderFlags = flags2 | 4;
            obj->renderFlags &= ~1u;
            HalLight* own = obj->lights;
            if (own)
                own->next = lights;
            else
                obj->lights = lights;
        }
        if (node->children)
            Parts_SetShared(node->children, lights);
    }
}
RE_HOOK(0x00496BD0, Parts_SetShared);

// The light colour of a room: its two colours added, clipped; the sky's outside.
void __fastcall RoomRecord_AddColours(u32 room, u8* rgb)
{
    if (g_LevelHasRooms && (u16)room < g_LevelData->header->numRooms) {
        const RoomDef* rec = &g_LevelData->rooms[room & 0xffff];
        for (s32 i = 0; i < 3; i++) {
            s32 sum = rec->addColour[i] + rec->colour[i];
            rgb[i] = (u8)(sum > 0xff ? 0xff : sum);
        }
        return;
    }
    rgb[0] = g_ShadeBase[0];
    rgb[1] = g_ShadeBase[1];
    rgb[2] = g_ShadeBase[2];
}
RE_HOOK(0x00496C70, RoomRecord_AddColours);
