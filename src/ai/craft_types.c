// The object handlers of the player craft types and their spray effects. The variables (obj->mem) start with the
// craft's frame and velocity; the flying itself is craft/.
#include "ai/craft_types.h"
#include "main/random.h"
#include "main/sfx.h"
#include "main/death.h"
#include "musyx/lib.h"
#include "sound/sound.h"

#define g_Players           RE_ADDR(0x0054C558)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]     // +0x70 f32 the craft's speed for dust
#define g_Analog            RE_ARRAY(0x0055D888, f32)      // [9]
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_Unk_543074        RE_GLOBAL(0x00543074, u32)
#define g_Type1AnimTime     RE_ARRAY(0x00549AE8, f32)      // by player

RE_FUNC(0x00489A70, void, __thiscall, Players_UpdateCraft, (u32 players, u32 n, f32 dt));
RE_FUNC(0x0048D120, void, __thiscall, Players_CreateObject, (u32 players, u32 n, GameObj* obj));
RE_FUNC(0x0048D700, void, __thiscall, Players_Draw, (u32 players, u32 n, void* view));
RE_FUNC(0x0048BE50, void, __thiscall, Players_Damage, (u32 players, u32 n, void* msg));
RE_FUNC(0x0048D900, void, __fastcall, Craft_FreeVars, (u32 players, u32 unused, u8* vars));
RE_FUNC(0x004308A0, void, __fastcall, Frame_ToMatrix, (HalMatrix* out, const ObjFrame* f, f32 scale));
RE_FUNC(0x0044BED0, u8, __fastcall, Camera_Unk44BED0, (u32 player));
RE_FUNC(0x004A4250, x87_ret, __fastcall, Anim_Get24, (const void* inst));
RE_FUNC(0x004A3D70, void, __thiscall, Anim_Pose, (void* inst, f32 time, f32 next, f32 blend));
RE_FUNC(0x004D9840, void, __fastcall, Fx_Thrust_4D9840,
        (u32 water, ObjId owner, const ObjFrame* frame, f32 speed, f32 yaw, f32 pitch, f32 life, f32 b,
         const HalVec3* dir, f32 size, f32 c, u32 d));
RE_FUNC(0x004DAB60, x87_ret, __fastcall, Fx_SurfaceHeight_4DAB60, (const GameObj* obj, const HalVec3* pos, u8 flag));
// ghidra: off
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height_473270, (void* hit, f32 x, f32 z));
// ghidra: on

enum {
    CRAFTV_VEL = 0x24, CRAFTV_INST = 0x30, CRAFTV_ENGINE = 0x88, CRAFTV_ENGINE2 = 0xd0, CRAFTV_HAS_ENGINE = 0x118,
    CRAFTV_HAS_ENGINE2 = 0x119, CRAFTV_ENGINE2_BEND = 0x11c, CRAFTV_PLAYER = 0x140, CRAFTV_SCALE = 0x30c,
    CRAFTV_TIMERS = 0x434,
};

// The parameters of the exhaust at type 5's third locator.
typedef struct ExhaustParams {
    const HalVec3* P32 pos;         // +00
    ObjId owner;
    u32 colour;                 // +08
    f32 unk_0c;
    f32 unk_10;
    f32 unk_14;
    f32 unk_18;
    f32 unk_1c;
    s32 unk_20;                 // +20 at most 4
    f32 unk_24;
    u32 unk_28;
    u32 unk_2c;
    f32 unk_30;
} ExhaustParams;                   // 0x34

static inline u32 Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

static inline void Engine(u8* vars, u32 emitter, u32 sound)
{
    SND_EMITTER* em = (SND_EMITTER*)(vars + emitter);
    Sfx_MoveEmitter(em, (const HalVec3*)vars, (const HalVec3*)(vars + CRAFTV_VEL), sound);
}

static inline void LoopEngine(u8* vars, u32 sound)
{
    if (vars[CRAFTV_HAS_ENGINE] != 0) {
        Engine(vars, CRAFTV_ENGINE, sound);
        Sfx_BendBySpeed((SND_EMITTER*)(vars + CRAFTV_ENGINE), sound);
    }
}

static inline void PlaceModel(GameObj* obj)
{
    u8* vars = obj->mem;
    ModelInst* inst = obj->inst;
    Frame_ToMatrix(&inst->nodes[0].node.data->local, obj->frame, RE_AT(vars + CRAFTV_SCALE, f32));
}

// The messages every type handles the same way.
static inline void Draw(GameObj* obj, void* data)
{
    Players_Draw(g_Players, RE_AT((u8*)obj->mem + CRAFTV_PLAYER, u32), data);
}

static inline void Damage(GameObj* obj, void* data)
{
    Players_Damage(g_Players, RE_AT((u8*)obj->mem + CRAFTV_PLAYER, u32), data);
    Sfx_SurfaceBurst(data);
}

static inline void Create(GameObj* obj, void* data)
{
    u8* vars = RE_AT((u8*)data + 0x6c, u8* P32);
    Players_CreateObject(g_Players, RE_AT(vars + CRAFTV_PLAYER, u32), obj);
}

static inline void ZeroTimers(GameObj* obj, u32 first, u32 count)
{
    u32* timers = (u32*)((u8*)obj->mem + first);
    for (u32 i = 0; i < count; i++)
        timers[i] = 0;
}

static inline long double LevelSpeed(const GameObj* obj)
{
    const HalVec3* v = (const HalVec3*)((const u8*)obj->frame + CRAFTV_VEL);
    return __builtin_sqrtl((long double)v->x * v->x + (long double)v->z * v->z);
}

// Type 5: jets at wk1 and wk2, a glow with smoke and a second smoke trail at wk3, all from the speed.
void __fastcall CraftType5_Effects(GameObj* obj, u8* vars, f32 dt)
{
    static const u8 smoke[4] = { 0xc8, 0xc8, 0xc8, 0xf2 };
    static const u8 glow[4] = { 0xdc, 0xdc, 0xdc, 0x60 };
    char name[4] = "wkX";
    f32* timers = (f32*)(vars + CRAFTV_TIMERS);        // +0 jets, +4 last speed, +8 glow, +c trail
    f32 speed = hal_Rounded(LevelSpeed(obj) * 0.02f);
    f32 jet = speed;
    ModelInst* inst = RE_AT(vars + CRAFTV_INST, ModelInst* P32);
    const HalVec3* vel = (const HalVec3*)((const u8*)obj->frame + CRAFTV_VEL);
    ObjBody body;

    long double t = (long double)timers[0] - dt;
    timers[0] = hal_Rounded(t);
    if (!(t > 0.0f)) {
        timers[0] = 0.05f;
        if (speed < timers[1] || speed > timers[1]) {
            long double d = (long double)speed - timers[1];
            if (!(__builtin_fabsl(d) <= 0.10000000149011612))
                jet = hal_Rounded(d * 0.6f + timers[1]);
            timers[1] = jet;
        }
        for (s32 i = 0; i < 2; i++) {
            name[2] = (char)('1' + i);
            Model_GetLocatorFrame(inst, name, 0, &body.frame, NULL, 0);
            body.frame.fwd = (HalVec3){ -body.frame.fwd.x, -body.frame.fwd.y, -body.frame.fwd.z };
            body.frame.pos.x = hal_Rounded((long double)body.frame.fwd.x * 0.1f + body.frame.pos.x);
            body.frame.pos.y = hal_Rounded((long double)body.frame.fwd.y * 0.1f + body.frame.pos.y);
            body.frame.pos.z = hal_Rounded((long double)body.frame.fwd.z * 0.1f + body.frame.pos.z);
            body.vel = *vel;
            f32 size = hal_Rounded(((long double)Random_Float() * 0.4f + 1.6f) * jet);
            Sfx_SpawnJet(obj->id, &body, -0.1f, Bits(4.0f), Bits(100.0f), size, 0.2f, 0, Bits(1.0f));
        }
    }

    name[2] = '3';
    HalVec3 side;
    t = (long double)timers[2] - dt;
    timers[2] = hal_Rounded(t);
    if (!(t > 0.0f)) {
        timers[2] = 0.04f;
        Model_GetLocatorFrame(inst, name, 0, &body.frame, NULL, 0);
        HalVec3* pos = &body.frame.pos;
        HalVec3* fwd = &body.frame.fwd;
        HalVec3* up = &body.frame.up;
        *fwd = (HalVec3){ -fwd->x, -fwd->y, -fwd->z };
        hal_VecCross(&side, up, fwd);
        long double r = (long double)Random_Float() - 0.5f;
        r += r;
        pos->x = hal_Rounded(side.x * r + pos->x);
        pos->y = hal_Rounded(side.y * r + pos->y);
        pos->z = hal_Rounded(side.z * r + pos->z);
        r = ((long double)Random_Float() - 0.5f) * 0.8f;
        pos->x = hal_Rounded(up->x * r + pos->x);
        pos->y = hal_Rounded(up->y * r + pos->y);
        pos->z = hal_Rounded(up->z * r + pos->z);
        r = 0.6f - (long double)Random_Float() * 0.4f;
        pos->x = hal_Rounded(r * fwd->x + pos->x);
        pos->y = hal_Rounded(r * fwd->y + pos->y);
        pos->z = hal_Rounded(r * fwd->z + pos->z);

        ExhaustParams p;
        p.pos = pos;
        p.owner = obj->id;
        p.colour = *(const u32*)glow;
        p.unk_0c = hal_Rounded(((long double)speed * 0.8f + 0.1f) * 0.8f);
        p.unk_14 = 1.0f;
        p.unk_10 = hal_Rounded(((long double)speed * 6.0f + 14.0f) * 0.8f);
        p.unk_18 = hal_Rounded((speed > 0.6f ? (long double)speed * 0.02f : 0.0L) + 0.05f);
        p.unk_1c = hal_Rounded((long double)speed * 0.2f + 0.4f);
        s32 n = (s32)(((long double)speed + 0.5f) * 0.5f + 2.0f);
        p.unk_20 = n > 4 ? 4 : n;
        p.unk_24 = hal_Rounded((long double)speed + speed + 4.0f);
        p.unk_28 = 0;
        p.unk_2c = 0;
        p.unk_30 = hal_Rounded(-5.0f - (long double)speed * 10.0f);
        Sfx_Spawn_4DA3A0((u32)&p, ((const ModelInst*)obj->inst)->unk_0e);
    }

    t = (long double)timers[3] - dt;
    timers[3] = hal_Rounded(t);
    if (t > 0.0f)
        return;
    timers[3] = 0.001f;
    Model_GetLocatorFrame(inst, name, 0, &body.frame, NULL, 0);
    HalVec3* pos = &body.frame.pos;
    HalVec3* fwd = &body.frame.fwd;
    HalVec3 drift;
    drift.x = hal_Rounded((long double)fwd->x * speed * 10.0f);
    drift.y = hal_Rounded((long double)fwd->y * speed * 10.0f);
    drift.z = hal_Rounded((long double)fwd->z * speed * 10.0f);
    *fwd = (HalVec3){ -fwd->x, -fwd->y, -fwd->z };
    hal_VecCross(&side, &body.frame.up, fwd);
    long double r = (long double)Random_Float() - 0.5f;
    r += r;
    pos->x = hal_Rounded(r * side.x + pos->x);
    pos->y = hal_Rounded(side.y * r + pos->y);
    pos->z = hal_Rounded(side.z * r + pos->z);
    r = 0.6f - (long double)Random_Float() * 0.4f;
    pos->x = hal_Rounded(r * fwd->x + pos->x);
    pos->y = hal_Rounded(r * fwd->y + pos->y);
    pos->z = hal_Rounded(r * fwd->z + pos->z);
    pos->y = hal_Rounded((long double)pos->y + 0.5f);
    long double roll = Random_Float();
    f32 size = hal_Rounded(roll * ((long double)speed * 0.02f) + 0.02f);
    Vapour_Spawn(pos, (const u32*)smoke, 0.004f, hal_Rounded((long double)speed * 10.0f), size, obj->id, &drift);
}
RE_HOOK(0x0045CE20, CraftType5_Effects);

// The walking animation of type 1 follows the stick, by at most 120 frames a second and 4 frames of them a second.
static inline void Type1_Animate(u8* vars, f32 dt)
{
    u32 player = RE_AT(vars + CRAFTV_PLAYER, u32);
    long double step = (long double)g_Analog[1] * -14.0f + 15.0f - g_Type1AnimTime[player];
    long double k = (long double)dt * 4.0f;
    f32 rate = hal_Rounded(k);
    if (!(k < 1.0f))
        rate = 1.0f;
    if (__builtin_fabsl(step) > 120.0)
        step = step > 0.0f ? 120.0f : -120.0f;
    long double t = step * rate + g_Type1AnimTime[player];
    f32 time = !(t < 1.0f) ? hal_Rounded(t) : 1.0f;
    void* inst = RE_AT(vars + CRAFTV_INST, void* P32);
    if (!(Anim_Get24(inst) > time))
        time = hal_Rounded((long double)Anim_Get24(inst) - 0.5f);
    Anim_Pose(inst, time, 0.0f, 0.0f);
    g_Type1AnimTime[player] = time;
}

s32 __fastcall CraftType1_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        g_Type1AnimTime[RE_AT(RE_AT((u8*)data + 0x6c, u8* P32) + CRAFTV_PLAYER, u32)] = 15.0f;
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 1);
        Type1_Animate(vars, dt);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType1_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045B6A0, CraftType1_Handler);

// Type 2 has its own engine sound where g_Unk_543074 has bit 19, and raises no spray there.

s32 __fastcall CraftType2_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        if (vars[CRAFTV_HAS_ENGINE] != 0) {
            u32 sound = g_Unk_543074 & 0x80000 ? 0x22 : 8;
            Engine(vars, CRAFTV_ENGINE, sound);
            Sfx_BendBySpeed((SND_EMITTER*)(vars + CRAFTV_ENGINE), sound);
        }
        PlaceModel(obj);
        if (!(g_Unk_543074 & 0x80000) && Camera_Unk44BED0(0))
            CraftType2_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045BEE0, CraftType2_Handler);

s32 __fastcall CraftType3_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 7);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType3_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045BB50, CraftType3_Handler);

s32 __fastcall CraftType4_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 0x1c);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType4_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045C2A0, CraftType4_Handler);

s32 __fastcall CraftType5_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, CRAFTV_TIMERS, 4);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 9);
        if (vars[CRAFTV_HAS_ENGINE2] != 0) {
            hwDisableIrq();
            Engine(vars, CRAFTV_ENGINE2, 0x30);
            Sfx_UpdateBySpeed((SND_EMITTER*)(vars + CRAFTV_ENGINE2), 0x30, 0, 0x7f,
                              (f32*)(vars + CRAFTV_ENGINE2_BEND), dt);
            hwEnableIrq();
        }
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType5_Effects(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045CC10, CraftType5_Handler);

s32 __fastcall CraftType6_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 0x20);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType6_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045C5D0, CraftType6_Handler);

s32 __fastcall CraftType7_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 0x1b);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType7_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045C8F0, CraftType7_Handler);

s32 __fastcall CraftType8_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 0);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType8_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045D500, CraftType8_Handler);

s32 __fastcall CraftType9_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, CRAFTV_TIMERS, 2);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        if (vars[CRAFTV_HAS_ENGINE] != 0) {
            hwDisableIrq();
            Engine(vars, CRAFTV_ENGINE, 0x26);
            Sfx_BendBySpeed((SND_EMITTER*)(vars + CRAFTV_ENGINE), 0x26);
            hwEnableIrq();
        }
        if (vars[CRAFTV_HAS_ENGINE2] != 0) {
            Engine(vars, CRAFTV_ENGINE2, 0x31);
            Sfx_UpdateBySpeed((SND_EMITTER*)(vars + CRAFTV_ENGINE2), 0x31, 0, 0x7f,
                              (f32*)(vars + CRAFTV_ENGINE2_BEND), dt);
        }
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType9_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045D890, CraftType9_Handler);

// Type 10 bends its engine by the speed and the climb; no spray, and no splash where it is hit.

s32 __fastcall CraftType10_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        const HalVec3* v = (const HalVec3*)(vars + CRAFTV_VEL);
        long double speed = __builtin_sqrtl((long double)v->x * v->x + (long double)v->y * v->y +
                                            (long double)v->z * v->z);
        s32 k = (s32)((speed - 20.0f) * -0.02f);
        s32 bend = (2 - k) * 0x1000;
        bend -= (s32)((long double)RE_AT(vars + 0x10, f32) * 4096.0f);
        bend = bend < 0 ? 0 : bend > 0x3fff ? 0x3fff : bend;
        Sfx_Bend((SND_EMITTER*)(vars + CRAFTV_ENGINE), (u16)bend);
        PlaceModel(obj);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Players_Damage(g_Players, RE_AT(vars + CRAFTV_PLAYER, u32), data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045DC70, CraftType10_Handler);

s32 __fastcall CraftType11_Handler(GameObj* obj, s32 msg, void* data)
{
    u8* vars = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Create(obj, data);
        ZeroTimers(obj, 0x43c, 6);
        break;
    case MSG_DESTROY:
        Craft_FreeVars(g_Players, 0, vars);
        break;
    case 3: {
        f32 dt = *(const f32*)data;
        Players_UpdateCraft(g_Players, 0, dt);
        LoopEngine(vars, 0xa);
        PlaceModel(obj);
        if (Camera_Unk44BED0(0))
            CraftType11_Spray(obj, obj->mem, dt);
        break;
    }
    case 4:
        Draw(obj, data);
        break;
    case 5:
        Damage(obj, data);
        break;
    }
    return 1;
}
RE_HOOK(0x0045DE30, CraftType11_Handler);

// The body of a spray at a locator of the craft's model: the locator's place and up, moving with the craft.
static inline void LocatorBody(GameObj* obj, u8* vars, const char* name, ObjBody* body)
{
    Model_GetLocatorFrame(RE_AT(vars + CRAFTV_INST, ModelInst* P32), name, 0, &body->frame, NULL, 0);
    body->vel = *(const HalVec3*)((const u8*)obj->frame + CRAFTV_VEL);
    body->frame.fwd = body->vel;
}

// Water under the locators `name` + 'a'..: spray where the surface is closer than `reach`, and each locator half
// way to it.
static inline void WaterSpray(GameObj* obj, u8* vars, f32 dt, char* name, s32 count, f32 reach, f32 width)
{
    f32* timers = (f32*)(vars + 0x43c);
    for (s32 i = 0; i < count; i++) {
        ObjBody body;
        name[4] = (char)('a' + i);
        LocatorBody(obj, vars, name, &body);
        long double d = (long double)Fx_SurfaceHeight_4DAB60(obj, &body.frame.pos, 0) - body.frame.pos.y;
        body.frame.pos.y = hal_Rounded(d * 0.5f + body.frame.pos.y);
        long double t = (long double)timers[i] - dt;
        timers[i] = hal_Rounded(t);
        if (!(t > 0.0f))
            timers[i] = 0.0f;
        if (!(d >= reach)) {
            Sfx_SpawnWaterJet(obj->id, &body, 0, 0, 0, 1.0f, 1.0f, 0, Bits(width), Bits(1.0f));
            timers[i] = hal_Rounded((long double)Random_Float() * 0.13333334f);
        }
    }
}

static inline u8 Slow(const GameObj* obj)
{
    return (long double)*(const f32*)(g_GameConfig + 0x70) + 2.0f > LevelSpeed(obj);
}

void __fastcall CraftType1_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    char name[6] = "air_X";
    if (Slow(obj))
        return;
    f32 reach = 0.1f, width = 0.02f;
    if (g_HasGround) {
        reach = 0.53f;
        width = 0.03f;
    }
    WaterSpray(obj, vars, dt, name, 3, reach, width);
}
RE_HOOK(0x0045B970, CraftType1_Spray);

void __fastcall CraftType2_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    char name[6] = "dst_X";
    if (Slow(obj))
        return;
    f32 reach = 0.5f, width = 0.02f;
    if (g_HasGround) {
        reach = 1.6f;
        width = 0.025f;
    }
    WaterSpray(obj, vars, dt, name, 2, reach, width);
}
RE_HOOK(0x0045C0C0, CraftType2_Spray);

void __fastcall CraftType3_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    char name[6] = "dst_X";
    if (!(LevelSpeed(obj) >= 1.0f))
        return;
    f32 reach = 0.553f, width = 0.02f;
    if (g_HasGround) {
        reach = 1.6f;
        width = 0.025f;
    }
    WaterSpray(obj, vars, dt, name, 3, reach, width);
}
RE_HOOK(0x0045BD00, CraftType3_Spray);

void __fastcall CraftType8_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    char name[6] = "dst_X";
    if (Slow(obj))
        return;
    f32 reach = 0.553f, width = 0.02f;
    if (g_HasGround) {
        reach = 1.92f;
        width = 0.04f;
    }
    WaterSpray(obj, vars, dt, name, 3, reach, width);
}
RE_HOOK(0x0045D6B0, CraftType8_Spray);

// The thrusters' effect on the ground below, while it is closer than `reach`. Quirk: types 6 and 7 do not ask for a
// ground map.
static inline void ThrustDust(GameObj* obj, u8* vars, f32 dt, f32 reach, f32 scale, f32 speed, f32 nearLife,
                              f32 farLife)
{
    u8 ground[0x34];            // a WorldHit
    const ObjFrame* frame = obj->frame;
#ifdef RE_FIXES
    if (!g_HasGround)
        return;
#endif
    long double d = (long double)Terrain_Height_473270(ground, frame->pos.x, frame->pos.z) - frame->pos.y;
    f32* timer = (f32*)(vars + 0x43c);
    long double t = (long double)*timer - dt;
    *timer = hal_Rounded(t);
    if (t > 0.0f)
        return;
    *timer = 0.0f;
    if (d >= reach)
        return;
    HalVec3 dir;
    dir.x = hal_Rounded((long double)frame->fwd.x * scale);
    dir.y = hal_Rounded((long double)frame->fwd.y * scale);
    dir.z = hal_Rounded((long double)frame->fwd.z * scale);
    f32 life = !(d >= 5.0f) ? nearLife : farLife;
    f32 size = hal_Rounded((long double)Random_Float() * 0.005 + 0.02500000037252903);
    Fx_Thrust_4D9840(*(const u16*)ground == 3, obj->id, frame, speed, 0.0f, 90.0f, life, 0.8f, &dir, size, 1.0f, 0);
    *timer = hal_Rounded((long double)Random_Float() * 0.13333334f);
}

void __fastcall CraftType4_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (g_HasGround)
        ThrustDust(obj, vars, dt, 7.0f, 3.0f, 4.6f, 2.0f, 0.0f);
}
RE_HOOK(0x0045C450, CraftType4_Spray);

void __fastcall CraftType6_Spray(GameObj* obj, u8* vars, f32 dt)
{
    ThrustDust(obj, vars, dt, 7.0f, 4.0f, 4.2f, 2.0f, 0.0f);
}
RE_HOOK(0x0045C780, CraftType6_Spray);

void __fastcall CraftType7_Spray(GameObj* obj, u8* vars, f32 dt)
{
    ThrustDust(obj, vars, dt, 7.0f, 3.0f, 4.6f, 2.0f, 0.0f);
}
RE_HOOK(0x0045CAA0, CraftType7_Spray);

void __fastcall CraftType11_Spray(GameObj* obj, u8* vars, f32 dt)
{
    if (g_HasGround)
        ThrustDust(obj, vars, dt, 9.0f, 3.0f, 4.6f, 2.0f, 2.0f);
}
RE_HOOK(0x0045DFE0, CraftType11_Spray);

// Two jets at the locators wk_a and wk_b, larger with the speed, which follows at 0.6 of a jump over 0.1.
void __fastcall CraftType9_Spray(GameObj* obj, u8* vars, f32 dt)
{
    f32* timer = (f32*)(vars + CRAFTV_TIMERS);
    f32* last = (f32*)(vars + CRAFTV_TIMERS + 4);
    long double t = (long double)*timer - dt;
    *timer = hal_Rounded(t);
    if (t > 0.0f)
        return;
    char name[5] = "wk_X";
    *timer = 0.05f;
    long double v = LevelSpeed(obj) * 0.01f;
    f32 speed = hal_Rounded(v);
    if (v < *last || v > *last) {
        long double d = (long double)speed - *last;
        if (!(__builtin_fabsl(d) <= 0.10000000149011612))
            speed = hal_Rounded(d * 0.6f + *last);
        *last = speed;
    }
    for (s32 i = 0; i < 2; i++) {
        ObjBody body;
        name[3] = (char)('a' + i);
        Model_GetLocatorFrame(RE_AT(vars + CRAFTV_INST, ModelInst* P32), name, 0, &body.frame, NULL, 0);
        body.frame.pos.x = hal_Rounded((long double)body.frame.fwd.x * 0.1f + body.frame.pos.x);
        body.frame.pos.y = hal_Rounded((long double)body.frame.fwd.y * 0.1f + body.frame.pos.y);
        body.frame.pos.z = hal_Rounded((long double)body.frame.fwd.z * 0.1f + body.frame.pos.z);
        body.vel = *(const HalVec3*)((const u8*)obj->frame + CRAFTV_VEL);
        f32 size = hal_Rounded(((long double)Random_Float() * 0.4f + 1.6f) * speed);
        Sfx_SpawnJet(obj->id, &body, -0.1f, Bits(4.0f), Bits(100.0f), size, 0.2f, 0, Bits(1.0f));
    }
}
RE_HOOK(0x0045DA90, CraftType9_Spray);
