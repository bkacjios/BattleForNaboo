// Effects: the spawn functions that pack their arguments into an object's parameters, and small helpers. The effect
// handlers themselves are still the original ones.
#include "re/hook.h"
#include "main/sfx.h"

#define g_Unk_54310c RE_GLOBAL(0x0054310C, u8)

RE_FUNC(0x0042FE60, u32, __fastcall, Obj_Create, (void* handler, void* params, u16 flags, u8 priority));
RE_FUNC(0x0042FB70, s32, __fastcall, msg_SendToList, (u32 list, s32 msg, void* data));
RE_FUNC(0x0044C840, const HalVec3*, __fastcall, Unk_44C840, (u32 camera));
RE_FUNC(0x004D31B0, u32, __fastcall, Sfx_SpawnExplosionFlash,
        (u32 type, const HalVec3* pos, u32 parent, const u8* color, f32 a, f32 b, f32 c, f32 d));
RE_FUNC(0x004D3310, u32, __fastcall, Sfx_SpawnFlash, (u32 a, u32 b, u32 c, f32 d, u32 e, u32 f));
RE_FUNC(0x004D83D0, u32, __fastcall, Sfx_RandomSurfacePointEx, (u32 a, u32 b, u32 c, u32 d));
RE_FUNC(0x004A2250, void, __fastcall, Sfx_Unk_4A2250, (u32 obj, u32 b, f32 c, f32 d));
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (u32 a, f32 x, f32 z));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (u32 a, f32 x, f32 z));

typedef struct SfxParams6 {
    u32 a, b, c, d, e;
    u16 f;
} SfxParams6;               // 0x18

u32 __fastcall Sfx_SpawnDebris(u32 a, u32 b, u32 c, u32 d, u32 e, u16 f)
{
    SfxParams6 params = {a, b, e, c, d, f};
    return Obj_Create((void*)RE_CODE(0x004D22B0), &params, 1, 15);
}
RE_HOOK(0x004D2240, Sfx_SpawnDebris);

u32 __fastcall Sfx_SpawnShockwave(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 params[6] = {b, c, a, d, e, f};
    return Obj_Create((void*)RE_CODE(0x004D2E20), params, 2, 15);
}
RE_HOOK(0x004D2DB0, Sfx_SpawnShockwave);

u32 __fastcall Sfx_SpawnFlashDefault(u32 a, u32 b, u32 c, u32 d, u32 e)
{
    return Sfx_SpawnFlash(a, b, c, 0.0001f, d, e);
}
RE_HOOK(0x004D3470, Sfx_SpawnFlashDefault);

void __fastcall Sfx_SendMsg9(u32 id)
{
    if (id != 0xFFFF)
        msg_SendToList(id, 9, NULL);
}
RE_HOOK(0x004D4520, Sfx_SendMsg9);

x87_ret __fastcall Sfx_DistanceToView(const HalVec3* pos)
{
    const HalVec3* view = Unk_44C840(0);
    HalVec3 d;
    d.x = (f32)((double)pos->x - view->x);
    d.y = (f32)((double)pos->y - view->y);
    d.z = (f32)((double)pos->z - view->z);
    return hal_VecLength(&d);
}
RE_HOOK(0x004D7080, Sfx_DistanceToView);

void __fastcall Sfx_SpawnBurningWreck(u32 obj, const HalVec3* pos, f32 size, u8 smoke)
{
    if (obj != 0)
        Sfx_Unk_4A2250(obj, 0, size, (f32)((double)size + size));
    if (smoke != 0) {
        struct {
            f32 unk_0;      // 0.6
            f32 size;
            const HalVec3* pos;
        } params = {0.6f, size, pos};
        Obj_Create((void*)RE_CODE(0x004D76A0), &params, 4, 10);
    }
}
RE_HOOK(0x004D7620, Sfx_SpawnBurningWreck);

void __thiscall Sfx_SpawnBigExplosion(const HalVec3* pos, f32 size)
{
    u8 color[4] = {0xE7, 0xFA, 0xFF, 0xFF};
    f32 wide = (f32)((double)size * 0.7f);
    Sfx_SpawnExplosionFlash(3, pos, 0, color, (f32)((double)size * 0.1f), wide, wide, (f32)((double)size * 0.37f));
    Sfx_SpawnExplosionFlash(1, pos, 0, color, (f32)((double)size * 0.15f), (f32)((double)size * 1.5f),
                            (f32)((double)size * 0.5f), wide);
    if (g_Unk_54310c != 0)
        Terrain_Height(0, pos->x, pos->z);
}
RE_HOOK(0x004D7DC0, Sfx_SpawnBigExplosion);

u32 __fastcall Sfx_SpawnSprite(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 i, f32 frames)
{
    struct {
        u32 a, c, d;
        f32 step;           // 1 / frames
        u32 e, f, g, h, i, b;
    } params = {a, c, d, 0.0f, e, f, g, h, i, b};
    params.step = (f32)(1.0 / (frames > 0.0f ? (double)frames : 1.0));
    return Obj_Create((void*)RE_CODE(0x004D7F70), &params, 1, 100);
}
RE_HOOK(0x004D7EB0, Sfx_SpawnSprite);

static u32 Bits(f32 value)
{
    union {
        f32 f;
        u32 u;
    } v = {value};
    return v.u;
}

u32 __fastcall Sfx_SpawnSpriteDefault(u32 a, u32 b, u32 c, u32 d, f32 frames)
{
    return Sfx_SpawnSprite(a, b, c, d, 0x3FAAAAAB, Bits(1.0f), Bits(1.0f), Bits(3.0f), Bits(0.5f), frames);
}
RE_HOOK(0x004D8300, Sfx_SpawnSpriteDefault);

// The point at t along an object's direction, or the given point without an object.
void __fastcall Sfx_PointOnRay(const u8* obj, const HalVec3* fallback, HalVec3* out, f32 t)
{
    if (obj != NULL) {
        const f32* ray = (const f32*)obj;
        out->x = (f32)((double)t * ray[4] + ray[1]);
        out->y = (f32)((double)t * ray[5] + ray[2]);
        out->z = (f32)((double)t * ray[6] + ray[3]);
    } else {
        *out = *fallback;
    }
}
RE_HOOK(0x004D8340, Sfx_PointOnRay);

u32 __fastcall Sfx_RandomSurfacePoint(u32 a, u32 b, u32 c)
{
    return Sfx_RandomSurfacePointEx(a, b, 0, c);
}
RE_HOOK(0x004D83B0, Sfx_RandomSurfacePoint);

// As Sfx_RandomSurfacePoint with the point written to a local and dropped.
u32 __fastcall Sfx_RandomSurfacePointLocal(u32 a, u32 b, u32 c)
{
    u32 point[3];
    return Sfx_RandomSurfacePointEx(a, (u32)point, b, c);
}
RE_HOOK(0x004D8720, Sfx_RandomSurfacePointLocal);

u32 __fastcall Sfx_Spawn_4DA3A0(u32 a, u16 b)
{
    struct {
        u32 a;
        u16 b;
    } params = {a, b};
    return Obj_Create((void*)RE_CODE(0x004DA3A0), &params, 4, 100);
}
RE_HOOK(0x004DA360, Sfx_Spawn_4DA3A0);

u32 __fastcall Sfx_Spawn_4DB630(u32 a, u32 b, u32 c, u32 d, u32 e)
{
    SfxParams6 params = {a, b, e, c, d, 0xFFFF};
    return Obj_Create((void*)RE_CODE(0x004DB630), &params, 1, 15);
}
RE_HOOK(0x004DB5C0, Sfx_Spawn_4DB630);

u32 __fastcall Sfx_Spawn_4DBA10(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 params[6] = {c, a, b, d, e, f};
    return Obj_Create((void*)RE_CODE(0x004DBA10), params, 1, 100);
}
RE_HOOK(0x004DB9A0, Sfx_Spawn_4DBA10);

x87_ret __thiscall Sfx_GroundHeight(u8 alternate, f32 x, f32 z)
{
    if (alternate != 0)
        return Terrain_Height2(0, x, z);
    return Terrain_Height(0, x, z);
}
RE_HOOK(0x004DAC60, Sfx_GroundHeight);

s32 __fastcall Sfx_ClassOfKind(u32 kind)
{
    switch (kind) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        return 1;
    case 7:
    case 8:
        return 3;
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
        return 2;
    }
    return 0;
}
RE_HOOK(0x004DACA0, Sfx_ClassOfKind);
