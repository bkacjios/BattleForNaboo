// Fireworks: the spark table, the colour ramps, the spark and burst objects and the show of the last level.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/dsphere.h"
#include "main/fireworks.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/sfx.h"
#include "main/sfx_local.h"
#include "sound/sound.h"
#include "main/random.h"
#include "main/object.h"
#include "main/frame_step.h"

#include <string.h>

RE_VAR(0x005598F0, FireworkSparks* P32, g_Sparks);
RE_VAR_DEF(0x005598F0, 4, FireworkSparks* P32, g_Sparks);
#define g_AppUnk_543418 RE_GLOBAL(0x00543418, u8)
#define g_Fireworks     RE_GLOBAL(0x00559740, FireworkState)
#define g_Unk_559718    RE_GLOBAL(0x00559718, u32)
#define g_SlotTimes     RE_ARRAY(0x005597D0, f32)       // 6 slots of 0x14 bytes
#define g_EntryInit     RE_ARRAY(0x0051C060, f32)       // [15] times
#define g_EntryPitch    RE_ARRAY(0x0051C09C, f32)       // [15]
#define g_EntryYaw      RE_ARRAY(0x0051C0D8, f32)       // [15]
#define g_DsphereDefs   RE_ARRAY(0x0051BD40, DsphereDef)
#define g_SparkGroups   RE_GLOBAL(0x00532AB0, u32)      // groups of 32 sparks, by the detail level
#define g_DetailLevel   RE_GLOBAL(0x00542FB4, u8)
#define g_FadingList    RE_GLOBAL(0x005430D0, ObjId)
RE_VAR(0x00559B84, u16* P32, g_ParticleTex);
RE_VAR(0x00559724, u8* P32, g_BurstQuads);

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject * obj));
RE_FUNC(0x00484A80, void*, __fastcall, Data_LoadResourceEx, (const char* name, u32 memFlags));

static f32 RandomByte(void)
{
    return (f32)(s32)(Random_Next() & 0xFF);
}

// The colour ramp of the sparks and 32 random directions. Returns 0 without memory, or if g_AppUnk_543418 is set.
u8 __cdecl Fireworks_InitSparks(void)
{
    if (g_AppUnk_543418 != 0) {
        g_Sparks = NULL;
        return 0;
    }
    g_Sparks = gsys_malloc(sizeof(FireworkSparks), 0);
    if (g_Sparks == NULL)
        return 0;
    for (int i = 0; i < 64; i++) {
        g_Sparks->ramp[i][1] = (u16)(0x6000 - i * 0x82);
        g_Sparks->ramp[i][0] = g_Sparks->ramp[i][1];
    }
    for (int i = 0; i < 32; i++) {
        HalVec3 v;
        v.x = (f32)((s32)(Random_Next() & 0xFF) * (double)0.0039f - 0.5);
        v.y = 0.0f;
        v.z = (f32)((s32)(Random_Next() & 0xFF) * (double)0.0039f - 0.5);
        hal_VecNormalize(&v);
        v.x = (f32)((double)RandomByte() * 0.0039f * v.x * 0.7f);
        v.y = (f32)((double)RandomByte() * 0.0039f * -0.25f);
        v.z = (f32)((double)RandomByte() * 0.0039f * v.z * 0.7f);
        g_Sparks->dir[i][0] = (s16)(s32)(v.x * 4096.0f);
        g_Sparks->dir[i][1] = (s16)(s32)(v.y * 4096.0f);
        g_Sparks->dir[i][2] = (s16)(s32)(v.z * 4096.0f);
        g_Sparks->drift[i][0] = 0;
        g_Sparks->drift[i][1] = (s16)(s32)((i * (double)0.03125f - 0.4f) * 4096.0f);
        g_Sparks->drift[i][2] = 0;
    }
    g_Sparks->count = 0;
    return 1;
}
RE_HOOK(0x004DC190, Fireworks_InitSparks);

void __cdecl Fireworks_FreeSparks(void)
{
    if (g_Sparks != NULL) {
        gsys_free(g_Sparks);
        g_Sparks = NULL;
    }
}
RE_HOOK(0x004DC410, Fireworks_FreeSparks);

u32 __fastcall Fireworks_Spawn(const HalVec3* pos, u32 a, u32 b, u32 c, u32 d)
{
    if (g_Sparks == NULL)
        return 0xFFFF;
    FireworkParams params = {*pos, a, d, b, c};  // owner, lift, width, height
    u32 id = Obj_Create((void*)RE_CODE(0x004DC4D0), &params, 4, 10);
    g_Sparks->count++;
    return id;
}
RE_HOOK(0x004DC440, Fireworks_Spawn);

void __cdecl Fireworks_SendMsg2000(void)
{
    msg_SendToList(0, 0x2000, NULL);
}
RE_HOOK(0x004DCA70, Fireworks_SendMsg2000);

// Loads the colour ramps from "firework_PAL". The alpha of every ramp is the red of the first one.
void __cdecl Fireworks_Init(void)
{
    memset(&g_Fireworks, 0, sizeof(FireworkState));
    g_Fireworks.ramps = gsys_malloc(0x1000, 0);
    g_Fireworks.period = 5.0f;
    u8* palette = Data_LoadResourceEx("firework_PAL", 0);
    const u8* row = palette;
    for (int base = 0; base < 0x1000; base += 0x100) {
        f32 t = 0.0f;
        for (int i = 0; i < 64; i++) {
            Fireworks_SampleRamp(g_Fireworks.ramps + base + i * 4, row, t);
            t += 0.23809524f;
        }
        for (int i = 0; i < 64; i++)
            g_Fireworks.ramps[base + i * 4 + 3] = g_Fireworks.ramps[i * 4];
        row += 0x40;
    }
    gsys_free(palette);
    g_Fireworks.time = -4.0f;
    for (int i = 0; i < 15; i++) {
        g_Fireworks.entries[i].time = g_EntryInit[i];
        g_Fireworks.entries[i].kind = 0;
    }
    g_Fireworks.loaded = 1;
    Fireworks_ClearSlots();
}
RE_HOOK(0x004DCBB0, Fireworks_Init);

void __cdecl Fireworks_ClearSlots(void)
{
    g_Unk_559718 = 0;
    for (int i = 0; i < 6; i++)
        g_SlotTimes[i * 5] = -1.0f;
}
RE_HOOK(0x004DCCE0, Fireworks_ClearSlots);

// The RGB colour at a position in a ramp of RGBA entries, interpolated.
void __fastcall Fireworks_SampleRamp(u8* out, const u8* palette, f32 index)
{
    s32 i = (s32)index;
    s32 frac = (s32)((index - (double)i) * 256.0f);
    const u8* a = palette + i * 4;
    if (frac == 0) {
        out[0] = a[0];
        out[1] = a[1];
        out[2] = a[2];
        return;
    }
    for (int c = 0; c < 3; c++)
        out[c] = (u8)(a[c] + (((a[c + 4] - a[c]) * frac) >> 8));
}
RE_HOOK(0x004DCD10, Fireworks_SampleRamp);

void __cdecl Fireworks_Free(void)
{
    g_Fireworks.loaded = 0;
    gsys_free(g_Fireworks.ramps);
}
RE_HOOK(0x004DCDF0, Fireworks_Free);

u32 __fastcall Fireworks_SpawnBurst(u32 a, const HalVec3* pos, u32 b, u32 c, u32 d, u32 e)
{
    FireworkBurstParams params = {a, e, *pos, b, d, 5.0f, c, e};
    return Obj_Create((void*)RE_CODE(0x004DCEA0), &params, 4, 10);
}
RE_HOOK(0x004DCE20, Fireworks_SpawnBurst);

// ---- the spark fountains ----

typedef struct SparkPrim {
    u32 type;               // 0x4663
    u16 material;
    u16 points;
    f32 unk_08, unk_0c;
    u8 color[4];            // +10
    const u8* P32 colors;       // +14
    const FireworkSparks* P32 sparks;
    u16 unk_1c, unk_1e;
    f32 width, height;      // +20
    QupaGroup* P32 groups;      // +28
    f32 dt;                 // +2c
    u8 unk_30[0x18];
    u16 unk_48, unk_4a, unk_4c, unk_4e;
    s16 unk_50, unk_52, unk_54, unk_56;
} SparkPrim;

typedef struct SparkFx {
    FxLink link;
    SparkPrim prim;         // +94
    u8 unk_ec[8];
    ObjBody body;           // +f4
    QupaGroup* P32 groups;      // +124
    u8* P32 ages;               // +128
    f32 width, height;      // +12c
    u32 owner;              // +134
    u8 age;                 // +138 0 while the sparks keep coming, then counts up
} SparkFx;                  // 0x13c

_Static_assert(__builtin_offsetof(SparkFx, body) == 0xf4 && sizeof(SparkFx) == 0x13c, "sparks");

static void SparkCreate(GameObj* obj, const FireworkParams* p)
{
    if (g_DetailLevel == 2)
        g_SparkGroups = 0x80;
    else
        g_SparkGroups = g_DetailLevel ? 0x60 : 0x40;
    SparkFx* fx = gsys_malloc(sizeof(SparkFx), 0);
    obj->mem = fx;
    memset(fx, 0, sizeof(*fx));
    fx->groups = gsys_malloc(g_SparkGroups * sizeof(QupaGroup), 0);
    memset(fx->groups, 0, g_SparkGroups * sizeof(QupaGroup));
    fx->ages = gsys_malloc(g_SparkGroups << 8, 0);
    memset(fx->ages, 0, g_SparkGroups << 8);
    obj->frame = &fx->body.frame;
    fx->body.frame.fwd = (HalVec3){0.0f, 0.0f, 1.0f};
    fx->body.frame.up = (HalVec3){0.0f, 1.0f, 0.0f};
    fx->body.frame.pos.x = p->pos.x;
    fx->body.frame.pos.y = hal_Rounded((long double)*(const f32*)&p->lift + p->pos.y);
    fx->body.frame.pos.z = p->pos.z;
    fx->link.unk_0c = &fx->link.object;
    fx->link.obj.flags = 0x320200;
    fx->link.object = &fx->link.obj;
    SparkPrim* prim = &fx->prim;
    fx->link.obj.prims = (void*)prim;
    prim->type = 0x4663;
    prim->material = g_ParticleTex[14];
    prim->points = (u16)(g_SparkGroups << 5);
    prim->unk_0c = 0.01f;
    prim->unk_08 = 0.01f;
    memset(prim->color, 0xFF, 4);
    prim->colors = (const u8*)RE_ADDR(0x00559FC4);
    prim->sparks = g_Sparks;
    prim->unk_1c = 0x40;
    prim->unk_1e = 0x40;
    prim->width = 127.0f;
    prim->height = 169.33334f;
    prim->groups = fx->groups;
    prim->unk_4a = 0x1F;
    prim->unk_48 = 0x1FF;
    prim->unk_4c = 0x1FF;
    prim->unk_52 = -20;
    prim->unk_50 = -256;
    prim->unk_54 = -256;
    for (s32 i = 0; i < (s32)g_SparkGroups; i++) {
        QupaGroup* g = &fx->groups[i];
        g->alive = 0xFFFFFFFF;
        g->velocities = g_Sparks->dir;
        g->extra = g_Sparks->drift;
        g->ages = fx->ages + i * 0x100;
        g->next = g + 1;
        for (int j = 0; j < 32; j++) {
            *(s16*)&g->particles[j * 8] = (s16)((Random_Next() & 0x1FF) - 0xFF);
            *(s16*)&g->particles[j * 8 + 4] = (s16)((Random_Next() & 0x1FF) - 0xFF);
            long double r = (s16)(Random_Next() & 0xFF);
            *(u16*)(fx->ages + i * 0x100 + j * 8 + 2) = (u16)(s32)(4096.0f / (r * 0.0039f + 0.9f));
        }
    }
    fx->groups[(s32)(g_SparkGroups - 1)].next = NULL;
    fx->age = 0;
    fx->owner = p->owner;
    fx->width = *(const f32*)&p->width;
    fx->height = *(const f32*)&p->height;
    hal_ClearObjectViewFlags(&fx->link.obj);
    List_Insert(g_FadingList, obj);
}

// A fountain of sparks. It stops when its owner is gone or on message 0x2000, and ends three updates later.
s32 __fastcall Fireworks_SparkHandler(GameObj* obj, s32 msg, void* data)
{
    SparkFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        SparkCreate(obj, data);
        break;
    case MSG_DESTROY:
        g_Sparks->count--;
        gsys_free(fx->groups);
        gsys_free(fx->ages);
        break;
    case MSG_UPDATE:
        if (fx->age != 0) {
            if (fx->age++ == 3) {
                Obj_Delete(obj->id);
                break;
            }
        } else if (fx->owner != 0xFFFF && Obj_Get(fx->owner) == NULL) {
            fx->age = 1;
            fx->owner = 0xFFFF;
        }
        fx->prim.dt = *(const f32*)data;
        break;
    case MSG_4:
        if (fx->age == 0) {
            FxView* view = data;
            HalVec3 scale = {fx->width, fx->height, fx->width};
            Frame_ToMatrixScaled(&fx->link.matrix, &fx->body.frame, &scale);
            fx->link.next = view->instances;
            view->instances = &fx->link;
        }
        break;
    case 0x2000:
        fx->age = 1;
        break;
    }
    return 1;
}
RE_HOOK(0x004DC4D0, Fireworks_SparkHandler);

// ---- the bursts ----

typedef struct BurstFx {
    FxLink link;
    GlowPrim prim;          // +94
    ObjBody body;           // +f4
    HalVec3 scale;          // +124
    HalVec3 gravity;        // +130 zero
    f32 time;               // +13c 0 to 1
    f32 rate;               // +140
    f32 cull;               // +144
    const u32* P32 colors;      // +148
} BurstFx;                  // 0x14c

_Static_assert(__builtin_offsetof(BurstFx, body) == 0xf4 && sizeof(BurstFx) == 0x14c, "burst");

static void BurstCreate(GameObj* obj, const FireworkBurstParams* p)
{
    BurstFx* fx = gsys_malloc(sizeof(BurstFx), 0);
    obj->mem = fx;
    memset(fx, 0, sizeof(*fx));
    fx->link.unk_0c = &fx->link.object;
    fx->link.obj.flags = 0x320200;
    fx->link.object = &fx->link.obj;
    fx->link.obj.prims = (void*)&fx->prim;
    fx->prim.next = NULL;
    fx->link.obj.verts = g_BurstQuads;
    fx->prim.unk_06 = 0x100;
    fx->prim.unk_1c = 4;
    fx->prim.unk_1e = 4;
    fx->prim.material = g_ParticleTex[15];
    fx->prim.uv = g_BurstQuads + 0x800;
    memset(fx->prim.color, 0xFF, 4);
    fx->prim.unk_18 = g_BurstQuads + 0x804;
    fx->scale = p->scale;
    fx->body = *(const ObjBody*)(uintptr_t)p->body;
    fx->time = 0.0f;
    fx->rate = hal_Rounded(1.0f / (long double)*(const f32*)&p->seconds);
    f32 cull = fx->scale.y > fx->scale.z || fx->scale.y != fx->scale.y ? fx->scale.y : fx->scale.z;
    if (fx->scale.x > cull)
        cull = fx->scale.x;
    fx->cull = cull;
    fx->colors = (const u32*)(uintptr_t)p->colors2;
    fx->prim.size1 = p->unk_1c;
    fx->prim.size0 = p->unk_1c;
    fx->prim.unk_20 = *(const f32*)&p->size;
    fx->prim.unk_24 = hal_Rounded((long double)*(const f32*)&p->size * 1.3333334f);
    List_Insert(g_FadingList, obj);
}

// A ball of quads that grows from the middle and changes colour.
s32 __fastcall Fireworks_BurstHandler(GameObj* obj, s32 msg, void* data)
{
    BurstFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        BurstCreate(obj, data);
        break;
    case MSG_UPDATE: {
        const f32* dt = data;
        long double t = (long double)fx->rate * *dt + fx->time;
        fx->time = hal_Rounded(t);
        if (t >= 1.0f) {
            Obj_Delete(obj->id);
            break;
        }
        HalVec3* pos = &fx->body.frame.pos;
        HalVec3* vel = &fx->body.vel;
        pos->x = hal_Rounded((long double)*dt * vel->x + pos->x);
        pos->y = hal_Rounded((long double)*dt * vel->y + pos->y);
        pos->z = hal_Rounded((long double)*dt * vel->z + pos->z);
        vel->x = hal_Rounded((long double)*dt * fx->gravity.x + vel->x);
        vel->y = hal_Rounded((long double)*dt * fx->gravity.y + vel->y);
        vel->z = hal_Rounded((long double)*dt * fx->gravity.z + vel->z);
        break;
    }
    case MSG_4: {
        FxView* view = data;
        long double s = __builtin_sinl((long double)fx->time * 1.5707963705062866);
        HalVec3 scale = {hal_Rounded(s * fx->scale.x), hal_Rounded(s * fx->scale.y), hal_Rounded(s * fx->scale.z)};
        if (!Model_SphereVisibleViews((ModelView*)view, &fx->body.frame.pos, hal_Rounded(s * fx->cull)))
            break;
        Frame_ToMatrixScaled(&fx->link.matrix, &fx->body.frame, &scale);
        fx->link.next = view->instances;
        view->instances = &fx->link;
        *(u32*)fx->prim.color = fx->colors[-(s32)((long double)fx->time * -64.0f)];
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004DCEA0, Fireworks_BurstHandler);

// ---- the show ----

// A burst 200 units from the camera: its heading turned by pitch about the camera's side and yaw about the vertical.
static void PlaceBurst(const ObjBody* camera, HalVec3* heading, f32 pitch, f32 yaw, ObjBody* body)
{
    HalVec3 axis;
    hal_VecCross(&axis, &camera->frame.up, &camera->frame.fwd);
    HalQuat q1, q2, q3;
    hal_QuatFromUnitAxisAngle(&q1, &axis, pitch);
    axis = (HalVec3){0.0f, 1.0f, 0.0f};
    hal_QuatFromUnitAxisAngle(&q2, &axis, yaw);
    hal_QuatMul(&q2, &q1, &q3);
    hal_QuatRotateVector(&q3, heading, heading);
    heading->x = hal_Rounded((long double)heading->x * 200.0f);
    heading->y = hal_Rounded((long double)heading->y * 200.0f);
    heading->z = hal_Rounded((long double)heading->z * 200.0f);
    heading->x = hal_Rounded((long double)heading->x + camera->frame.pos.x);
    heading->y = hal_Rounded((long double)heading->y + camera->frame.pos.y);
    heading->z = hal_Rounded((long double)heading->z + camera->frame.pos.z);
    *body = *camera;
    body->frame.pos = *heading;
    body->vel = (HalVec3){0.0f, 0.0f, 0.0f};
    HalVec3 around;
    Sfx_RandomUnitVector(&around);
    Frame_Rotate(&body->frame, &around, hal_Rounded(((long double)Random_Float() - 0.5f) * 180.0f), 0);
}

// The camera's heading over the ground, and the angle in degrees between it and where the camera looks.
static f32 FlatHeading(const ObjBody* camera, HalVec3* flat)
{
    *flat = (HalVec3){camera->frame.fwd.x, 0.0f, camera->frame.fwd.z};
    hal_VecNormalize(flat);
    f32 dot = hal_Rounded(hal_VecDot(flat, &camera->frame.fwd));
    return hal_Rounded((long double)Math_Acos(dot) * 57.29578f);
}

static void RandomBurst(const ObjBody* camera)
{
    HalVec3 flat;
    f32 look = FlatHeading(camera, &flat);
    f32 pitch = hal_Rounded(((long double)Random_Float() - 0.5f) * 20.0f + look + 6.0f);
    f32 yaw = hal_Rounded(((long double)Random_Float() - 0.5f) * 60.0f);
    ObjBody body;
    PlaceBurst(camera, &flat, pitch, yaw, &body);
    f32 across = hal_Rounded((long double)Random_Float() * 10.0f + 6.0f);
    HalVec3 scale = {across, across, across};
    HalVec3 unused = {0.0f, hal_Rounded((long double)Random_Float() - 0.5f), 0.0f};
    u8* ramp = g_Fireworks.ramps + ((((s16)Random_Next() % 15) + 1) << 8);
    long double r = Random_Float();
    f32 size = hal_Rounded(r + r + 2.0f);
    f32 seconds = hal_Rounded((long double)Random_Float() + 0.6f);
    Fireworks_SpawnBurst((u32)&body, &scale, *(const u32*)&seconds, (u32)&unused, *(const u32*)&size, (u32)ramp);
    Sfx_PlayAt(&body.frame.pos, 0x2A);
}

// Called every frame in the last level: random bursts, the fifteen planned ones and the dsphere's sounds.
void __fastcall Fireworks_UpdateShow(const UpdateMsg* msg)
{
    if (!g_Fireworks.loaded)
        return;
    const ObjBody* camera = (const ObjBody*)msg->cameras[0];
    if (g_Fireworks.time >= 36.0f) {
        // the random bursts are over
    } else {
        long double timer = (long double)g_Fireworks.timer - msg->dt;
        g_Fireworks.timer = hal_Rounded(timer);
        if (!(timer > 0.0f)) {
            do {
                g_Fireworks.timer = hal_Rounded((long double)g_Fireworks.period * 0.05f + g_Fireworks.timer);
#ifdef RE_ENHANCEMENTS
                long double period = g_Fireworks.period - 0.2f / FRAME_RATE;    // per burst, not per frame
#else
                long double period = g_Fireworks.period - (long double)msg->dt * 0.2f;
#endif
                g_Fireworks.period = hal_Rounded(period);
                if (!(period >= 1.0f))
                    g_Fireworks.period = 1.0f;
                RandomBurst(camera);
            } while (!(g_Fireworks.timer > 0.0f));
        }
    }
    f32 seconds = 0.0f, size = 0.0f;    // Quirk: kept from the burst before for a kind above 5 (none is)
    u8 ramp = 0;
    for (u32 i = 0; i < 15; i++) {
        u8 kind = g_Fireworks.entries[i].kind;
        if (kind == 0xFF || g_Fireworks.entries[i].time > g_Fireworks.time)
            continue;
        switch (kind) {
        case 0:
        case 1:
            seconds = 3.0f;
            size = 24.0f;
            g_Fireworks.entries[i].kind = kind + 1;
            g_Fireworks.entries[i].time = hal_Rounded((long double)g_Fireworks.entries[i].time + 0.4f);
            ramp = 5;
            break;
        case 2:
            seconds = 1.9f;
            size = 48.0f;
            ramp = 0;
            if (i == 0) {
                g_Fireworks.entries[0].time = hal_Rounded((long double)g_Fireworks.entries[0].time + 0.3f);
                g_Fireworks.entries[0].kind++;
            } else {
                g_Fireworks.entries[i].kind = 0xFF;
            }
            break;
        case 3:
        case 4:
            seconds = 0.8f;
            size = 50.0f;
            g_Fireworks.entries[i].kind = kind + 1;
            g_Fireworks.entries[i].time = hal_Rounded((long double)g_Fireworks.entries[i].time + 0.2f);
            ramp = 2;
            break;
        case 5:
            seconds = 0.5f;
            size = 70.0f;
            ramp = 3;
            g_Fireworks.entries[i].kind = 0xFF;
            break;
        }
        if (i == 0) {
            size = hal_Rounded((long double)size * 1.8f);
            ramp = 4;
        }
        HalVec3 flat;
        FlatHeading(camera, &flat);     // the angle is not used here
        f32 pitch = g_EntryPitch[i];
        f32 yaw = g_EntryYaw[i];
        if (i != 0)
            pitch = hal_Rounded((long double)pitch + 10.0f);
        ObjBody body;
        PlaceBurst(camera, &flat, pitch, yaw, &body);
        HalVec3 unused = {0.0f, 0.15f, 0.0f};
        HalVec3 scale = {size, size, size};
        u32 colors = (u32)(g_Fireworks.ramps + (ramp << 8));
        f32 quad = 4.5f;
        u32 sound = 0x2C;
        if (i != 0) {
            quad = hal_Rounded((long double)Random_Float() + 3.0f);
            sound = 0x2B;
        }
        Fireworks_SpawnBurst((u32)&body, &scale, *(const u32*)&seconds, (u32)&unused, *(const u32*)&quad, colors);
        Sfx_PlayAt(&body.frame.pos, sound);
    }
    u32 hit = g_Unk_559718;
    if (!((long double)g_Fireworks.time + 4.0f < g_DsphereDefs[hit].time)) {
        do {
            // The sphere's hit keeps the record that was passed.
            const DsphereDef* passed = &g_DsphereDefs[hit];
            g_Unk_559718 = ++hit;
            Dsphere_AddHit((u32)passed);
            hit = g_Unk_559718;
        } while (!((long double)g_Fireworks.time + 4.0f < g_DsphereDefs[hit].time));
    }
    Dsphere_UpdateSounds(msg->dt);
    g_Fireworks.time = hal_Rounded((long double)g_Fireworks.time + msg->dt);
}
RE_HOOK(0x004DD2B0, Fireworks_UpdateShow);
