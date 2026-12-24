// The engines of the player's craft.
#include <string.h>
#include "re/hook.h"
#include "camera/camera.h"
#include "craft/players.h"
#include "gsys/gsys.h"
#include "main/controller.h"
#include "main/engine_fx.h"
#include "main/random.h"
#include "main/sfx.h"
#include "sound/sound.h"

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_OptionFlags            RE_GLOBAL(0x00543074, u32)         // cheats
#define g_Analog            RE_ARRAY(0x0055D888, f32)
#define k_ForwardAxis       ((const HalVec3*)RE_ADDR(0x00532498))

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));

enum { NOZZLES_PER_GLOW = 5 };

typedef struct EngineTrail {
    CraftVars* craft;               // the player's craft variables
    const EngineSet* set;           // +04
    u32* always;                    // +08 the objects of the trails, 0xffff: none
    u32* boost;                     // +0c
    u8 state;                       // +10 0 off, 1 running, 2 fading
    u8 boosting;                    // +11
    u8 extra;                       // +12 those of level 3 exist
    u8 visible;                     // +13
    u8 want;                        // +14
    u8 applied;                     // +15
    u8 unk_16[2];
    f32 timeLeft;                   // +18
    f32 minSpeed, maxSpeed;         // +1c
} EngineTrail;                      // 0x24
RE_CHECK_LAYOUT32(sizeof(EngineTrail) == 0x24, "EngineTrail");

RE_VAR(0x00558100, EngineTrail [1], g_Trails);
RE_VAR_DEF(0x00558100, 0x24, EngineTrail [1], g_Trails);

// The sets of the craft types, and one without nozzles that a cheat gives type 2.
enum { ENGINE_SETS = 13, ENGINE_SET_NONE = 12, ENGINE_NOZZLES = 22 };

// The set in the original's data, or where pointers are not 32 bits, a copy.
static const EngineSet* EngineSet_Get(u32 index)
{
#if UINTPTR_MAX > 0xffffffffu
    typedef struct EngineNozzleFile {
        u32 locator;
        u8 rest[0x18];              // EngineNozzle from flags on
    } EngineNozzleFile;
    typedef struct EngineSetFile {
        u8 count;
        u8 unk_01[3];
        u32 nozzles;
    } EngineSetFile;
    static EngineSet sets[ENGINE_SETS];
    static EngineNozzle nozzles[ENGINE_NOZZLES];
    if (nozzles[0].locator == NULL) {
        const EngineNozzleFile* n = RE_IMAGE(0x0051B978, EngineNozzleFile);
        for (u32 i = 0; i < ENGINE_NOZZLES; i++) {
            nozzles[i].locator = RE_IMAGE_PTR(n[i].locator);
            memcpy((u8*)&nozzles[i] + offsetof(EngineNozzle, flags), n[i].rest, sizeof n[i].rest);
        }
        const EngineSetFile* s = RE_IMAGE(0x0051BBE0, EngineSetFile);
        for (u32 i = 0; i < ENGINE_SETS; i++) {
            sets[i].count = s[i].count;
            if (s[i].count != 0)
                sets[i].nozzles = &nozzles[(const EngineNozzleFile*)RE_IMAGE_PTR(s[i].nozzles) - n];
        }
    }
    return &sets[index];
#else
    return (const EngineSet*)RE_ADDR(0x0051BBE0) + index;
#endif
}

// How the flames of one craft type follow its speed.
typedef struct FlameParams {
    f32 base, span;                 // length at the cruising speed, and what the top speed adds
    f32 speedUp, slowDown;          // +08 added by acceleration
    f32 grow, shrink;               // +10 per second
    f32 maxAcceleration;            // +18
} FlameParams;                      // 0x1c

typedef struct EngineFlame {
    s16 (* verts)[4];                // the four of the model's object
    s16 original[4][4];             // +04
    s16 centre[3];                  // +24
    u8 unk_2a[2];
    u8 count;                       // +2c
    u8 unk_2d[3];
} EngineFlame;                      // 0x30

typedef struct EngineGlow {
    u8 unk_00[4];
    ModelInst* inst;                // +04
    ModelObjectName* engines[NOZZLES_PER_GLOW];    // +08 "eng_a" .. "eng_e"
    u8 original[NOZZLES_PER_GLOW][0x80];           // +1c their vertices
    u16 table;                      // +29c of the craft's model
    u16 next;                       // +29e engine to flicker
    struct {
        ModelObjectName* object;    // "glw_a" .. "glw_e"
        EngineFlame flame;
    } glows[NOZZLES_PER_GLOW];      // +2a0
    f32 speed;                      // +3a4 of the last frame
    f32 length;                     // +3a8
    CraftVars* craft;               // +3ac
    f32 cruise, top;                // +3b0
    f32 quiet;                      // +3b8 seconds since the boost
    u8 boosting;                    // +3bc
    u8 unk_3bd[3];
} EngineGlow;                       // 0x3c0
RE_CHECK_LAYOUT32(sizeof(EngineGlow) == 0x3c0, "EngineGlow");
RE_CHECK_LAYOUT32(__builtin_offsetof(EngineGlow, speed) == 0x3a4, "EngineGlow");

static void DeleteTrails(EngineTrail* t)
{
    for (int j = 0; j < 2; j++) {
        for (u8 i = 0; i < t->set->count; i++) {
            u32** ids = j == 0 ? &t->always : &t->boost;
            if ((*ids)[i] != 0xFFFF) {
                Obj_Delete((*ids)[i]);
                (*ids)[i] = 0xFFFF;
            }
        }
    }
}

void __fastcall EngineTrail_Stop(u8 player)
{
    g_Trails[player].state = 0;
    DeleteTrails(&g_Trails[player]);
}
RE_HOOK(0x004D14C0, EngineTrail_Stop);

void __fastcall EngineTrail_Fade(u8 player)
{
    g_Trails[player].state = 2;
    DeleteTrails(&g_Trails[player]);
}
RE_HOOK(0x004D15A0, EngineTrail_Fade);

void __fastcall EngineTrail_Reset(u8 player)
{
    EngineTrail_Stop(player);
    EngineTrail* t = &g_Trails[player];
    t->state = 0;
    t->boosting = 0;
    t->want = 0;
    t->applied = 0;
    t->extra = 0;
}
RE_HOOK(0x004D1680, EngineTrail_Reset);

void __fastcall EngineTrail_Init(CraftVars* craft, u8 player, const EngineSet* set)
{
    EngineTrail* t = &g_Trails[player];
    t->set = set;
    t->craft = craft;
    t->visible = 1;
    t->minSpeed = g_GameConfig->minSpeed;
    t->maxSpeed = g_GameConfig->maxSpeed;
    if (set->count == 0)
        return;
    t->always = gsys_malloc(set->count * sizeof(ObjId), 0);
    t->boost = gsys_malloc(set->count * sizeof(ObjId), 0);
    for (int j = 0; j < 2; j++) {
        u32* ids = j == 0 ? t->always : t->boost;
        for (u8 i = 0; i < t->set->count; i++)
            ids[i] = 0xFFFF;
    }
    EngineTrail_Reset(player);
}
RE_HOOK(0x004D16D0, EngineTrail_Init);

void __fastcall EngineTrail_Free(u8 player)
{
    EngineTrail* t = &g_Trails[player];
    if (t->set->count != 0) {
        EngineTrail_Stop(player);
        gsys_free(t->always);
        gsys_free(t->boost);
    }
}
RE_HOOK(0x004D1800, EngineTrail_Free);

void __fastcall EngineTrail_SetOn(u8 player, u8 on)
{
    g_Trails[player].want = on;
}
RE_HOOK(0x004D1850, EngineTrail_SetOn);

u8 __fastcall EngineTrail_IsOn(u8 player)
{
    return g_Trails[player].applied;
}
RE_HOOK(0x004D1880, EngineTrail_IsOn);

x87_ret __fastcall EngineTrail_TimeLeft(u8 player)
{
    return g_Trails[player].timeLeft;
}
RE_HOOK(0x004D18B0, EngineTrail_TimeLeft);

static void DeleteWith(EngineTrail* t, u32* ids, u8 flag)
{
    for (u8 i = 0; i < t->set->count; i++) {
        if ((t->set->nozzles[i].flags & flag) && ids[i] != 0xFFFF) {
            Sfx_ReleaseTrail(ids[i]);
            ids[i] = 0xFFFF;
        }
    }
}

static ObjId CraftId(const EngineTrail* t)
{
    return t->craft->obj->id;
}

// The trails of the boost (flag 2) and of level 3 (flag 4).
static void CreateWide(EngineTrail* t, u8 flag, const u32* colour, u8 visible)
{
    for (u8 i = 0; i < t->set->count; i++) {
        const EngineNozzle* n = &t->set->nozzles[i];
        if ((n->flags & flag) && visible) {
            s16 count = (u8)(s32)((long double)n->count * 3.0f);
            f32 width = (f32)((long double)n->width * 0.008f);
            t->boost[i] = Sfx_SpawnLocatorTrail(CraftId(t), count, *(const u32*)&width, n->locator, 0, colour, 1);
        }
    }
}

void __thiscall EngineTrail_Update(u8 player, f32 dt)
{
    u8 coloured = !(g_StartLevel == 1 || g_StartLevel == 6 || g_StartLevel == 15 || g_StartLevel == 16);
    u8 visible = Camera_ShowsCraft(0);
    EngineTrail* t = &g_Trails[player];
    if (t->set->count != 0) {
        u8 kill = 0;
        if (t->state == 1) {
            if (t->timeLeft != 0.0f) {
                long double left = (long double)t->timeLeft - dt;
                t->timeLeft = (f32)left;
                if (!(left > 0.0f)) {
                    t->want = 0;
                    kill = 1;
                }
            }
            if (kill || t->want != t->applied) {
                DeleteWith(t, t->always, 1);
                t->applied = 0;
                t->state = 0;
            }
        } else if (t->state == 0 && t->want) {
            for (u8 i = 0; i < t->set->count; i++) {
                const EngineNozzle* n = &t->set->nozzles[i];
                if (!(n->flags & 1))
                    continue;
                *(u32*)&t->timeLeft = *(const u32*)&n->seconds;
                if ((coloured || (n->flags & 0xF0)) && visible) {
                    s16 count = (u8)(s32)n->length;
                    t->always[i] = Sfx_SpawnLocatorTrail(CraftId(t), count, n->life, n->locator, 0,
                                                         (const u32*)RE_ADDR(0x0051BC50) + (n->flags >> 4), 1);
                }
            }
            t->state = 1;
            t->applied = t->want;
        }
        if (coloured) {
            f32 speed = t->craft->obj->speed;
            long double top = t->maxSpeed;
            u8 boost = 0;
            switch (t->craft->craftType) {
            case 1:
            case 4:
                boost = top * 0.75f < speed;
                break;
            case 3:
                boost = top * RE_GLOBAL(0x0051BCFC, f32) < speed;       // 0.81
                break;
            case 6:
            case 11:
                boost = top * RE_GLOBAL(0x0051BD00, f32) < speed;       // 0.85
                break;
            case 7:
                boost = top * 0.95f < speed;
                break;
            }
            if (boost) {
                if (!t->boosting) {
                    CreateWide(t, 2, (const u32*)RE_ADDR(0x0051BC48), visible);
                    t->boosting = 1;
                }
            } else if (t->boosting) {
                DeleteWith(t, t->boost, 2);
                t->boosting = 0;
            }
            if (g_StartLevel == 3 && !t->extra) {
                CreateWide(t, 4, (const u32*)RE_ADDR(0x0051BC4C), visible);
                t->extra = 1;
            }
        }
    }
    if (t->visible) {
        if (!visible)
            EngineTrail_Reset(player);
    }
    t->visible = visible;
}
RE_HOOK(0x004D18E0, EngineTrail_Update);

// Moves the far end of a flame back by a random amount: the vertices whose z is within 4 of the first one's.
void __fastcall EngineGlow_Jitter(s16 (*dst)[4], const s16 (*src)[4], u32 range)
{
    s16 z = src[0][2];
    u32 k = 0;
    do {
        dst[k][2] = (s16)(z - (s16)((s32)(s16)Random_Next() % (s32)(u16)range));
        k++;
        z = src[k][2];
    } while (z - src[0][2] < 4);
}
RE_HOOK(0x004D0890, EngineGlow_Jitter);

// The flicker of each craft model, in the original's data.
typedef struct EngineFlicker {
    u32 model;                      // address of its name; the list ends at 0, with the sizes for any other model
    u16 sizes[2];                   // +04 idle, fast
} EngineFlicker;
RE_LAYOUT(EngineFlicker, 8);

#define k_Flickers          RE_IMAGE(0x005322C8, EngineFlicker)

static s16 (*VertsOf(const ModelObjectName* o))[4]
{
    return o->object->verts;
}

EngineGlow* __fastcall EngineGlow_Create(ModelInst* inst, s32 player)
{
    if (player > 0)
        return NULL;
    EngineGlow* g = gsys_malloc(sizeof *g, 0);
    memset(g, 0, sizeof *g);
    g->inst = inst;
    u32 table = 0;
    while (k_Flickers[table].model != 0 && strcmp(inst->def->name, RE_IMAGE_PTR(k_Flickers[table].model)) != 0)
        table++;
    g->table = (u16)table;
    HalObject* own;
    ModelObjectName* o = Model_GetObject(inst, (const char*)RE_ADDR(0x00532014), NULL);      // "chrome"
    if (o != NULL)
        o->object->flags |= HALOBJ_CACHE;
    o = Model_GetObject(inst, (const char*)RE_ADDR(0x00532544), NULL);                       // "wnd_a"
    if (o != NULL)
        o->object->flags |= HALOBJ_CACHE;
    for (u32 i = 0; i < NOZZLES_PER_GLOW; i++) {
        char name[16];
        crt_sprintf(name, (const char*)RE_ADDR(0x0053253C), 'a' + i);        // "eng_%c"
        o = Model_GetObject(inst, name, &own);
        g->engines[i] = o;
        if (o != NULL) {
            if (o->object->flags & HALOBJ_CACHED)
                hal_UncacheObject(o->object);
            g->engines[i]->object->flags |= HALOBJ_UNLIT | HALOBJ_CACHE | 0x100;
            hal_MemCopy(g->original[i], VertsOf(g->engines[i]), 0x80);
            own->flags |= HALOBJ_UNLIT;
        }
        crt_sprintf(name, (const char*)RE_ADDR(0x00532534), 'a' + i);        // "glw_%c"
        o = Model_GetObject(inst, name, &own);
        g->glows[i].object = o;
        if (o != NULL) {
            EngineFlame* f = &g->glows[i].flame;
            if (o->object->flags & HALOBJ_CACHED)
                hal_UncacheObject(o->object);
            g->glows[i].object->object->flags |= HALOBJ_UNLIT | HALOBJ_CACHE | 0x100;
            s16 (*verts)[4] = VertsOf(g->glows[i].object);
            f->count = 4;
            hal_MemCopy(f->original, verts, 0x20);
            f->verts = verts;
            for (int c = 0; c < 3; c++)
                f->centre[c] = (s16)((verts[0][c] + verts[1][c] + verts[2][c] + verts[3][c]) >> 2);
            own->flags |= HALOBJ_UNLIT;
            own->lights = NULL;
        }
    }
    CraftVars* craft = (u32)player < 2 ? g_PlayerCraft[player] : NULL;
    g->craft = craft;
    g->speed = craft->obj->speed;
    g->length = 1.0f;
    g->cruise = g_GameConfig->minSpeed;
    g->top = g_GameConfig->maxSpeed;
    u32 type = craft->craftType;
    const EngineSet* set;
    if (type == 2)
        set = EngineSet_Get((g_OptionFlags & 0x80000) ? ENGINE_SET_NONE : 2);
    else
        set = EngineSet_Get(type);
    EngineTrail_Init(craft, 0, set);
    g->boosting = 0;
    g->quiet = 0.5f;
    return g;
}
RE_HOOK(0x004D0910, EngineGlow_Create);

// Stretches the flames with the speed and turns them a little with the craft.
void __fastcall EngineGlow_Stretch(EngineGlow* g, const HalVec3* velocity, f32 dt)
{
    u32 type = g->craft->craftType;
    const FlameParams* p;
    if (type == 2)
        p = (const FlameParams*)((g_OptionFlags & 0x80000) ? RE_ADDR(0x00532478) : RE_ADDR(0x00532360));
    else
        p = (const FlameParams*)(RE_ADDR(0x00532328) + type * 0x1C);
    long double len = hal_VecLength(velocity);
    f32 speed = (f32)len;
    long double want = (len - g->cruise) * p->span / ((long double)g->top - g->cruise) + p->base;
    if (g->speed < speed) {
        long double a = ((long double)speed - g->speed) / dt;
        if (a > p->maxAcceleration)
            a = p->maxAcceleration;
        want += (long double)p->speedUp / p->maxAcceleration * a;
    } else if (g->speed > speed) {
        long double a = ((long double)g->speed - speed) / dt;
        if (a > p->maxAcceleration)
            a = p->maxAcceleration;
        want -= (long double)p->slowDown / p->maxAcceleration * a;
    }
    if (want > g->length) {
        long double v = (long double)dt * p->grow + g->length;
        g->length = (f32)v;
        if (v > want)
            g->length = (f32)want;
    } else {
        long double v = (long double)g->length - (long double)dt * p->shrink;
        g->length = (f32)v;
        if (!(v >= want))
            g->length = (f32)want;
    }
    for (int i = 0; i < NOZZLES_PER_GLOW; i++) {
        if (g->glows[i].object == NULL)
            continue;
        EngineFlame* f = &g->glows[i].flame;
        f32 scale = g->length < RE_GLOBAL(0x0051BCF8, f32) ? g->length : RE_GLOBAL(0x0051BCF8, f32);   // 2.2
        HalVec3 corner[4];
        for (int k = 0; k < 4; k++) {
            corner[k].x = (f32)((long double)(f->original[k][0] - f->centre[0]) * scale);
            corner[k].y = (f32)((long double)(f->original[k][1] - f->centre[1]) * scale);
            corner[k].z = (f32)((long double)(f->original[k][2] - f->centre[2]) * scale);
        }
        f32 angle = 0.0f;
        if (g->craft->craftType != 0xB) {
            const HalVec3* up = &g->craft->obj->body.frame.up;
            angle = (f32)((long double)hal_VecDot(k_ForwardAxis, up) * 90.0f);
        }
        HalVec3 axis, out;
        HalQuat q;
        hal_VecCross(&axis, &corner[0], &corner[1]);
        hal_QuatFromAxisAngle(&q, &axis, angle);
        for (int k = 0; k < 4; k++) {
            hal_QuatRotateVector(&q, &corner[k], &out);
            f->verts[k][0] = (s16)((s16)(s32)out.x + f->centre[0]);
            f->verts[k][1] = (s16)((s16)(s32)out.y + f->centre[1]);
            f->verts[k][2] = (s16)((s16)(s32)out.z + f->centre[2]);
        }
    }
    g->speed = speed;
}
RE_HOOK(0x004D10D0, EngineGlow_Stretch);

// The size of the flicker for a speed.
static u32 FlickerSize(EngineGlow* g, const HalVec3* velocity)
{
    const u16* sizes = k_Flickers[g->table].sizes;
    if (g_LoopFlags & 0x1000) {
        if (g_LoopFlags & 0x2000)
            return (u16)(s32)((long double)sizes[1] * 4.0f);
        return sizes[0];
    }
    f32 speed = (f32)hal_VecLength(velocity);
    f32 cruise = g_GameConfig->minSpeed;
    f32 mid = g_GameConfig->cruiseSpeed;
    f32 top = g_GameConfig->maxSpeed;
    if (speed < cruise)
        return sizes[0];
    if (speed > top)
        return sizes[1];
    if (speed < mid) {
        long double t = ((long double)speed - cruise) / ((long double)mid - cruise);
        return (u16)(sizes[0] - (s32)(t * (s32)(sizes[1] - sizes[0]) * -0.5f));
    }
    long double t = ((long double)speed - mid) / ((long double)top - mid);
    s32 span = sizes[1] - sizes[0];
    s16 c = (s16)(s32)(t * span * -0.5f);
    return (u16)(span / 2 - c + sizes[0]);
}

void __fastcall EngineGlow_Update(EngineGlow* g, const HalVec3* velocity, f32 dt)
{
    if (g == NULL)
        return;
    u32 size = FlickerSize(g, velocity);
    for (int pass = 0; pass < 2; pass++) {
        u32 i = g->next % NOZZLES_PER_GLOW;
        for (int tries = NOZZLES_PER_GLOW; tries > 0 && g->engines[i] == NULL; tries--)
            i = (i + 1) % NOZZLES_PER_GLOW;
        if (g->engines[i] != NULL)
            EngineGlow_Jitter(VertsOf(g->engines[i]), (const s16 (*)[4])g->original[i], size);
        g->next = (u16)(i + 1);
    }
    if ((g_LoopFlags & 0x1000) || g_GameConfig == NULL || (g_GameConfig->statusFlags & 0x800000) == 0x800000)
        return;
    u8 engaged = Ctrl_IsActionPressed(0, 0xC) != 0;
    if (!engaged && g_Analog[2] > 0.1f) {
        long double x = (long double)g_Analog[2] - 0.1f;
        engaged = x > 1.0f || x != 0.0f;
    }
    if (engaged) {
        if (!g->boosting) {
            EngineTrail_SetOn(0, 1);
            if (!(g->quiet < 0.5f)) {
                u32 type = g->craft->craftType;
                g->quiet = 0.0f;
                u32 sound = type >= 1 && type <= 3 ? 0x60 : type == 9 ? 0x5F : 0x5E;
                Sfx_PlayAt(&g->craft->obj->body.frame.pos, sound);
            }
            g->boosting = 1;
        }
    } else {
        g->quiet = dt + g->quiet;
        g->boosting = 0;
    }
    EngineTrail_Update(0, dt);
    EngineGlow_Stretch(g, velocity, dt);
}
RE_HOOK(0x004D0CC0, EngineGlow_Update);

void __fastcall EngineGlow_Free(EngineGlow* g)
{
    if (g == NULL)
        return;
    for (int i = 0; i < NOZZLES_PER_GLOW; i++) {
        if (g->engines[i] != NULL)
            EngineGlow_Jitter(VertsOf(g->engines[i]), (const s16 (*)[4])g->original[i], 1);
        if (g->glows[i].object != NULL)
            hal_MemCopy(VertsOf(g->glows[i].object), g->glows[i].flame.original, 0x20);
    }
    EngineTrail_Free(0);
    gsys_free(g);
}
RE_HOOK(0x004D1430, EngineGlow_Free);
