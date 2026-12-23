// Small functions of the player craft: range and flag helpers, the voice line and explosion of a destroyed craft and
// two walks over a model's parts.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/model.h"
#include "main/random.h"
#include "craft/players.h"

#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_LoopFlags       RE_GLOBAL(0x00543854, u32)
#define g_LevelData       RE_GLOBAL(0x00544914, u8* P32* P32)
#define g_SkyColour       RE_ARRAY(0x00521BC0, u8)              // [4]

RE_FUNC(0x004A9AD0, void, __fastcall, Speech_Play, (u32 id, u32 priority, f32 delay, u32 arg));
RE_FUNC(0x004A2B40, void, __fastcall, Fx_Explosion_4A2B40,
        (const HalVec3* pos, u32 type, f32 size, f32 a, f32 b, f32 c, s32 d));
RE_FUNC(0x004A2CF0, void, __fastcall, Fx_Burst_4A2CF0,
        (const HalVec3* pos, u32 type, f32 size, u32 room, u32 a, u32 b));
RE_FUNC(0x004D1680, void, __fastcall, Fx_Unk4D1680, (u32 player));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const void* pos, u32 sound));

// The record of a player; any other number gives a null pointer (which the callers then use).
static inline u8* Players_Record(Players* p, u32 n)
{
    return n < 2 ? (u8*)p->craft[n] : NULL;
}

void __fastcall Craft_Clear_48DE60(u8* vars)
{
    RE_AT(vars + 0x118, u32) = 0;
    RE_AT(vars + 0x11c, u32) = 0;
    RE_AT(vars + 0x120, u32) = 0;
}
RE_HOOK(0x0048DE60, Craft_Clear_48DE60);

void __cdecl Craft_Nothing_48DE90(void)
{
}
RE_HOOK(0x0048DE90, Craft_Nothing_48DE90);

// Is player n within 20 of pos?
u8 __thiscall Players_IsNear(Players* p, u32 n, const HalVec3* pos)
{
    const HalVec3* at = *(const HalVec3* P32 const*)(Players_Record(p, n) + 0x6c);
    long double z = (long double)at->z - pos->z, y = (long double)at->y - pos->y, x = (long double)at->x - pos->x;
    return (x * x + y * y) + z * z <= (long double)20.0f * 20.0f;
}
RE_HOOK(0x00492DC0, Players_IsNear);

void __thiscall Players_ClearFlags_493A70(Players* p, u32 n)
{
    RE_AT(Players_Record(p, n) + 0x120, u32) &= 0xfe7fffff;
}
RE_HOOK(0x00493A70, Players_ClearFlags_493A70);

void __stdcall Craft_Nothing_493AB0(u32 unused)
{
}
RE_HOOK(0x00493AB0, Craft_Nothing_493AB0);

void __stdcall Craft_Nothing_4977E0(u32 unused)
{
}
RE_HOOK(0x004977E0, Craft_Nothing_4977E0);

// One of four voice lines, unless the record says 11.
void __thiscall Players_SayRandom_48C1E0(Players* p, u32 n)
{
    if (RE_AT(Players_Record(p, n) + 0x118, u32) == 0xb)
        return;
    s32 r = (s16)Random_Next() % 4;
    if (r > 3)
        r = 3;
    u32 line = r == 0 ? 0x1d5 : r == 1 ? 0x1d8 : r == 2 ? 0x1da : 0x1d9;
    Speech_Play(line, 0x73, 0.0f, 0x10);
}
RE_HOOK(0x0048C1E0, Players_SayRandom_48C1E0);

// The explosion of a craft, sized by its model.
void __fastcall Craft_Explode(u8* craft)
{
    Fx_Unk4D1680(0);
    const f32* sphere = Model_GetBoundingSphere(RE_AT(craft + 0x30, ModelInst* P32));
    HalVec3 pos = { sphere[0], sphere[1], sphere[2] };
    long double k = g_LevelHasRooms ? 0.7f : 0.9f;
    f32 r = hal_Rounded(__builtin_sqrtl((long double)sphere[3]));
    Fx_Explosion_4A2B40(&pos, 0x14, hal_Rounded(r * k), 0.1f, 0.03f, 0.15f, 0x65);
    Sfx_PlayAt(craft, 0x65);
    Fx_Burst_4A2CF0(&pos, 2, hal_Rounded((long double)r * 1.7f), 0xffff, 1, 1);
}
RE_HOOK(0x0048C3E0, Craft_Explode);

// Gives every object of the node tree the same value through its link field and sets it up to be drawn with it.
void __fastcall Parts_SetShared(u8* node, u32 value)
{
    for (; node; node = RE_AT(node, u8* P32)) {
        for (u8* obj = *RE_AT(node + 0xc, u8* P32* P32); obj; obj = RE_AT(obj, u8* P32)) {
            u32 flags2 = RE_AT(obj + 0xc, u32) | 0x800;
            RE_AT(obj + 8, u32) &= 0xffefffff;
            RE_AT(obj + 0xc, u32) = flags2;
            if (g_LoopFlags & 0x2000)
                RE_AT(obj + 0xc, u32) = flags2 | 4;
            RE_AT(obj + 0xc, u32) &= ~1u;
            u32* link = RE_AT(obj + 0x10, u32* P32);
            if (link)
                *link = value;
            else
                RE_AT(obj + 0x10, u32) = value;
        }
        if (RE_AT(node + 8, u8* P32))
            Parts_SetShared(RE_AT(node + 8, u8* P32), value);
    }
}
RE_HOOK(0x00496BD0, Parts_SetShared);

// The light colour of a room: its two colours added, clipped; the sky's outside.
void __fastcall RoomRecord_AddColours(u32 room, u8* rgb)
{
    if (g_LevelHasRooms && (u16)room < RE_AT(*g_LevelData + 0x14, u16)) {
        const u8* rec = (const u8*)g_LevelData[4] + (room & 0xffff) * 0x40;
        for (s32 i = 0; i < 3; i++) {
            s32 sum = rec[8 + i] + rec[5 + i];
            rgb[i] = (u8)(sum > 0xff ? 0xff : sum);
        }
        return;
    }
    rgb[0] = g_SkyColour[0];
    rgb[1] = g_SkyColour[1];
    rgb[2] = g_SkyColour[2];
}
RE_HOOK(0x00496C70, RoomRecord_AddColours);
