// Effects: fire and spray emitters, jets, and the helpers that place effects on an object or a surface.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "camera/camera.h"
#include "craft/players.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/particle.h"
#include "main/random.h"
#include "main/sfx.h"
#include "main/sfx_emitters.h"
#include "weapons/explosions.h"

#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_Gravity          RE_GLOBAL(0x005423F0, f32)
RE_VAR(0x00559B84, u16* P32, g_ParticleTex);
RE_VAR(0x00559B88, u32* P32, g_ParticlePal);
#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)
#define g_HasGround        RE_GLOBAL(0x0054310C, u8)
#define g_WaterLoaded      RE_GLOBAL(0x00559728, u8)
#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)
#define g_ExplosionFrames  RE_ARRAY(0x0054CD70, u16)
RE_VAR(0x0055986C, ModelDef* P32, g_WakeModel);
RE_VAR_DEF(0x0055986C, 4, ModelDef* P32, g_WakeModel);
RE_VAR(0x005598D4, HalObject* P32[6], g_WakeCopies);  // [6]
RE_VAR_DEF(0x005598D4, 0x18, HalObject* P32[6], g_WakeCopies);

RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Height, (void* hit, f32 x, f32 z));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Probe, (void* hit, f32 x, f32 z));
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom,
        (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));
RE_FUNC(0x00459810, void, __fastcall, Model_SetColor, (FxInst* inst, const u8* color));

// A stream of fire that follows its parent. Quirk: the velocity is -seconds, not scaled by the gravity.
ObjId __fastcall Sfx_SpawnFireEmitter(const HalVec3* pos, ObjId parent, f32 amount, f32 size, f32 seconds, f32 limit)
{
    if (parent == 0xFFFF)
        return parent;
    if (!(seconds > 0.0f || seconds < 0.0f))
        seconds = 1.0f;
    double scale = g_LevelHasRooms ? 0.25f : 1.0f;
    ParticleParams p = {0};
    p.radius = 5.0f;
    p.pos = *pos;
    p.vel = (HalVec3){0.0f, hal_Rounded((double)seconds * -1.0f), 0.0f};
    p.dir = (HalVec3){0.0f, 0.0f, 1.0f};
    p.side = (HalVec3){1.0f, 0.0f, 0.0f};
    long double spawn = (long double)amount * 0.1f;
    p.spawnRadius = hal_Rounded(spawn);
    p.rate = hal_Rounded((long double)amount * 4.0f);
    p.life = hal_Rounded(spawn / seconds);
    p.drag = 0.8f;
    p.unk_58 = 1.0f;
    p.frames = g_ExplosionFrames;
    p.numFrames = 0x14;
    p.frameRate = 0x1400;
    p.sizeStart = hal_Rounded(scale * size * 0.014285714f);
    p.sizeEnd = hal_Rounded(scale * size * 0.02f);
    p.maxParticles = (u16)(s32)((double)p.rate * limit);
    p.objFlags = 0x09000000;
    p.flags = PF_TRANSLUCENT | PF_FOLLOW | PF_RANDOM_FLIP;
    ObjId emitter = Particle_CreateEmitter(&p);
    Particle_AttachEmitter(emitter, parent, NULL, 0.0f);
    return emitter;
}
RE_HOOK(0x004D6E30, Sfx_SpawnFireEmitter);

static long double ColumnLength(const f32* m)
{
    long double x = m[0], y = m[3], z = m[6];
    return __builtin_sqrtl(x * x + y * y + z * z);
}

// The size of an object's model box under its matrix's scale, and its middle in the object's frame.
void __fastcall Sfx_GetObjectExtents(ObjId id, HalVec3* size, HalVec3* center)
{
    const u8* inst = (const u8*)Obj_Get(id)->inst;
    const HalMatrix* m = (const HalMatrix*)(inst + 0x24);
    const u8* def = *(const u8* P32 const*)inst;
    const HalVec3* low = (const HalVec3*)(def + 0x68);
    const HalVec3* high = (const HalVec3*)(def + 0x74);
    HalVec3 a, b;
    hal_MtxTransformPoint(m, low, &a);
    hal_MtxTransformPoint(m, high, &b);
    size->x = hal_Rounded(ColumnLength(&m->m[0]) * ((long double)high->x - low->x));
    size->y = hal_Rounded(ColumnLength(&m->m[1]) * ((long double)high->y - low->y));
    size->z = hal_Rounded(ColumnLength(&m->m[2]) * ((long double)high->z - low->z));
    if (center == NULL)
        return;
    center->x = hal_Rounded(((long double)b.x - a.x) * 0.5f + a.x);
    center->y = hal_Rounded(((long double)b.y - a.y) * 0.5f + a.y);
    center->z = hal_Rounded(((long double)b.z - a.z) * 0.5f + a.z);
    HalMatrix frame, inverse;
    Frame_ToMatrix(&frame, Obj_GetFrame(id), 1.0f);
    hal_MtxInverse(&inverse, &frame);
    hal_MtxTransformPoint(&inverse, center, center);
}
RE_HOOK(0x004D7470, Sfx_GetObjectExtents);

static long double RandomAcross(f32 size, f32 spread)
{
    long double r = (long double)Random_Float() - 0.5f;
    r *= (long double)size * spread * 0.5f;
    return r + r;
}

// A random point on the face of the object's box that looks at the camera along a random axis: in the world, and
// (local, may be NULL) in the object's frame.
void __fastcall Sfx_RandomSurfacePointEx(ObjId id, HalVec3* world, HalVec3* local, f32 spread)
{
    const Camera* camera = Camera_Get(0);
    const ObjFrame* frame = Obj_GetFrame(id);
    HalVec3 v;
    v.x = hal_Rounded((double)frame->pos.x - camera->body.frame.pos.x);
    v.y = hal_Rounded((double)frame->pos.y - camera->body.frame.pos.y);
    v.z = hal_Rounded((double)frame->pos.z - camera->body.frame.pos.z);
    long double length = hal_VecLength(&v);
    if (!(length > 0.0L || length < 0.0L)) {
        *world = frame->pos;
        return;
    }
    v.x = hal_Rounded(v.x / length);
    v.y = hal_Rounded(v.y / length);
    v.z = hal_Rounded(v.z / length);
    f32 alongFwd = hal_Rounded(hal_VecDot(&frame->fwd, &v));
    f32 alongUp = hal_Rounded(hal_VecDot(&frame->up, &v));
    HalVec3 p;
    hal_VecCross(&p, &frame->up, &frame->fwd);
    f32 alongSide = hal_Rounded(hal_VecDot(&p, &v));
    HalVec3 center;
    Sfx_GetObjectExtents(id, &v, &center);
    long double z = p.z;    // Quirk: without a face (a negative remainder) the point is the side axis
    switch ((s16)Random_Next() % 3) {
    case 0:
        p.x = hal_Rounded(RandomAcross(v.x, spread));
        p.y = hal_Rounded(RandomAcross(v.y, spread));
        z = (long double)v.z * spread * (alongFwd < 0.0f ? 0.5f : -0.5f);
        break;
    case 1:
        p.x = hal_Rounded(RandomAcross(v.x, spread));
        p.y = hal_Rounded((long double)v.y * spread * (alongUp < 0.0f ? 0.5f : -0.5f));
        z = RandomAcross(v.z, spread);
        break;
    case 2:
        p.x = hal_Rounded((long double)v.x * spread * (alongSide < 0.0f ? 0.5f : -0.5f));
        p.y = hal_Rounded(RandomAcross(v.y, spread));
        z = RandomAcross(v.z, spread);
        break;
    }
    p.x = hal_Rounded((long double)center.x + p.x);
    p.y = hal_Rounded((long double)center.y + p.y);
    p.z = hal_Rounded((long double)center.z + z);
    if (local != NULL)
        *local = p;
    HalMatrix m;
    Frame_ToMatrix(&m, frame, 1.0f);
    hal_MtxTransformPoint(&m, &p, world);
}
RE_HOOK(0x004D83D0, Sfx_RandomSurfacePointEx);

// The flash where a shot hits. damage: the kind at +8, the hit record at +18. type 0: a glow and an explosion; else
// sparks as well, coloured by type 2 or not.
void __fastcall Sfx_DamageEffect(const u8* damage, u32 type)
{
    const u8* hit = *(const u8* P32 const*)(damage + 0x18);
    if (hit == NULL)
        return;
    HalVec3 point;
    Sfx_PointOnRay(hit, NULL, &point, 0.2f);
    u16 kind = *(const u16*)(damage + 8);
    if (kind >= 7 && kind <= 8)
        return;
    long double distance = Sfx_DistanceToView(&point);
    f32 stored = hal_Rounded(distance);
    f32 size = 1.0f;
    if (distance >= 16.0f) {
        long double s = (long double)stored * 0.0625f;
        size = hal_Rounded(s);
        if (s > 6.0f)
            size = 6.0f;
    }
    hit = *(const u8* P32 const*)(damage + 0x18);
    ObjBody body;
    body.frame.pos = point;
    body.frame.fwd.x = -*(const f32*)(hit + 0x10);
    body.frame.fwd.y = -*(const f32*)(hit + 0x14);
    body.frame.fwd.z = -*(const f32*)(hit + 0x18);
    HalVec3 f = body.frame.fwd;
    body.frame.up = (HalVec3){f.y, f.z, f.x};
    if (f.y > 0.0f || f.y < 0.0f)
        body.frame.up.x = -f.y;
    else if (f.z > 0.0f || f.z < 0.0f)
        body.frame.up.y = -f.z;
    else if (f.x > 0.0f || f.x < 0.0f)
        body.frame.up.z = -f.x;
    else
        body.frame.up.x = 1.0f;
    body.vel = (HalVec3){0.0f, 0.0f, 0.0f};
    HalVec3 scale;
    scale.x = hal_Rounded((long double)size + size);
    scale.y = hal_Rounded((long double)size * 4.0f);
    scale.z = scale.x;
    Frame_Orthonormalize(&body.frame);
    if (type == 0) {
        Sfx_SpawnGlow(&body, &scale, 1.0f, size, NULL, 0xFFFF);
        Explosion_Spawn(&body.frame.pos, 1, hal_Rounded((long double)size * 0.015f), 0, 0xFFFFFFFF);
        return;
    }
    u8 color[4] = {0xFF, 0xFF, 0xFF, 0};
    const u8* ramp = (const u8*)RE_ADDR(0x0055A0C4);
    if (type == 2) {
        color[1] = 0xC8;
        color[2] = 0xC8;
        ramp = (const u8*)RE_ADDR(0x00559EC4);
    }
    f32 least = g_StartLevel == 6 ? 1.0f : 0.25f;
    long double wide = (long double)stored * 0.0033333334f;
    f32 reach = hal_Rounded(wide);
    if (wide < least)
        reach = least;
    body.frame.pos = *(const HalVec3*)(*(const u8* P32 const*)(damage + 0x18) + 4);
    Explosion_SpawnPair(&body.frame.pos, (u32)color, hal_Rounded((long double)reach * 0.02f),
                        hal_Rounded((long double)reach * 0.04f));
    Explosion_SpawnDouble(&body.frame.pos, (u32)color, hal_Rounded((long double)reach * 0.005f));
    scale.x = hal_Rounded((long double)reach * 8.0f);
    scale.y = hal_Rounded((long double)reach * 16.0f);
    scale.z = scale.x;
    Sfx_SpawnGlow(&body, &scale, 1.0f, size, ramp, 0xFFFF);
}
RE_HOOK(0x004D8920, Sfx_DamageEffect);

static void AddVector(HalVec3* to, const HalVec3* v)
{
    to->x = hal_Rounded((long double)to->x + v->x);
    to->y = hal_Rounded((long double)to->y + v->y);
    to->z = hal_Rounded((long double)to->z + v->z);
}

static void RotateStream(ObjBody* body, const HalQuat* q)
{
    HalVec3* fwd = &body->frame.fwd;
    HalVec3* up = &body->frame.up;
    hal_QuatRotateVector(q, fwd, fwd);
    hal_QuatRotateVector(q, up, up);
}

static void SnapStream(const GameObj* obj, ObjBody* body, f32 snap)
{
    if (snap > 0.0f || snap < 0.0f) {
        long double h = Sfx_SurfaceHeight(obj, &body->frame.pos, 1);
        body->frame.pos.y = hal_Rounded((h - body->frame.pos.y) * snap + body->frame.pos.y);
    }
}

static void JetCreate(GameObj* obj, const JetParams* p)
{
    JetFx* fx = gsys_malloc(sizeof(JetFx), 0);
    obj->mem = fx;
    Model_InitSimpleInst(g_WakeModel, (ModelInst*)&fx->instA);
    fx->instA.obj.flags = (fx->instA.obj.flags & 0xF93FFFFF) | 0x09110000;
    Model_InitSimpleInst(g_WakeModel, (ModelInst*)&fx->instB);
    fx->instB.obj.flags = (fx->instB.obj.flags & 0xF93FFFFF) | 0x09110000;
    fx->a = *p->body;
    if (p->offset != NULL)
        AddVector(&fx->a.frame.pos, p->offset);
    HalVec3 side;
    hal_VecCross(&side, &fx->a.frame.up, &fx->a.frame.fwd);
    fx->a.frame.pos.x = hal_Rounded(fx->a.frame.pos.x - (long double)side.x * p->spread);
    fx->a.frame.pos.y = hal_Rounded(fx->a.frame.pos.y - (long double)side.y * p->spread);
    fx->a.frame.pos.z = hal_Rounded(fx->a.frame.pos.z - (long double)side.z * p->spread);
    HalQuat q1, q2, q3;
    hal_QuatFromUnitAxisAngle(&q1, &side, p->roll);
    hal_QuatFromUnitAxisAngle(&q2, &fx->a.frame.fwd, -p->pitch);
    hal_QuatMul(&q2, &q1, &q3);
    q2 = q3;
    hal_QuatFromUnitAxisAngle(&q3, &fx->a.frame.up, -p->yaw);
    hal_QuatMul(&q3, &q2, &q1);
    RotateStream(&fx->a, &q1);
    SnapStream(obj, &fx->a, p->snap);
    fx->b = *p->body;
    if (p->offset != NULL)
        AddVector(&fx->b.frame.pos, p->offset);
    fx->b.frame.pos.x = hal_Rounded((long double)side.x * p->spread + fx->b.frame.pos.x);
    fx->b.frame.pos.y = hal_Rounded((long double)side.y * p->spread + fx->b.frame.pos.y);
    fx->b.frame.pos.z = hal_Rounded((long double)side.z * p->spread + fx->b.frame.pos.z);
    hal_QuatFromUnitAxisAngle(&q1, &side, p->roll);
    hal_QuatFromUnitAxisAngle(&q2, &fx->b.frame.fwd, p->pitch);
    hal_QuatMul(&q2, &q1, &q3);
    q2 = q3;
    hal_QuatFromUnitAxisAngle(&q3, &fx->b.frame.up, p->yaw);
    hal_QuatMul(&q3, &q2, &q1);
    RotateStream(&fx->b, &q1);
    SnapStream(obj, &fx->b, p->snap);
    fx->kind = p->kind;
    if (p->color != NULL) {
        fx->color[0] = p->color[0];
        fx->color[1] = p->color[1];
        fx->color[2] = p->color[2];
    } else {
        fx->color[2] = 0xFF;
        fx->color[1] = 0xFF;
        fx->color[0] = 0xFF;
    }
    fx->color[3] = 0xFF;
    const u8* def = *(const u8* P32 const*)&fx->instA;
    fx->scale.x = 0.6f;
    fx->scale.y = 0.6f;
    fx->grow.x = 1.2f;
    fx->grow.y = 1.2f;
    fx->radius = hal_Rounded((long double)*(const f32*)(def + 0x50) * 1.5f);
    fx->scale.z = hal_Rounded((long double)p->length * 0.6f);
    fx->time = 0.0f;
    fx->grow.z = hal_Rounded((long double)p->length + p->length);
    fx->rate = p->rate;
    List_Insert(g_FadingList, obj);
}

// Two cones side by side that widen, lengthen and fade: thrust and spray.
s32 __fastcall Sfx_JetHandler(GameObj* obj, s32 msg, void* data)
{
    JetFx* fx = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        JetCreate(obj, data);
        break;
    case MSG_UPDATE: {
        f32 dt = *(const f32*)data;
        long double t = (long double)dt * fx->rate + fx->time;
        fx->time = hal_Rounded(t);
        if (t >= 1.0f) {
            Obj_Delete(obj->id);
            break;
        }
        fx->color[3] = (u8)(s32)(255.0f - t * 255.0f);
        Model_SetColor(&fx->instA, fx->color);
        Model_SetColor(&fx->instB, fx->color);
        s32 i = (s32)((long double)fx->time * 6.0f);
        if (i >= 5)
            i = 5;
        fx->instA.obj.source = g_WakeCopies[i];
        fx->instB.obj.source = g_WakeCopies[i];
        fx->scale.x = hal_Rounded((long double)dt * fx->grow.x * fx->rate + fx->scale.x);
        fx->scale.y = hal_Rounded((long double)dt * fx->grow.y * fx->rate + fx->scale.y);
        fx->scale.z = hal_Rounded((long double)dt * fx->grow.z * fx->rate + fx->scale.z);
        long double rise = (long double)dt * 0.2f;
        fx->a.frame.pos.y = hal_Rounded(rise + fx->a.frame.pos.y);
        fx->b.frame.pos.y = hal_Rounded(rise + fx->b.frame.pos.y);
        break;
    }
    case MSG_4:
        if (fx->kind != 2) {
            Frame_ToMatrixScaled(&fx->instA.matrix, &fx->a.frame, &fx->scale);
            Model_Draw((ModelView*)data, (ModelInst*)&fx->instA, &fx->a.frame.pos, fx->radius, 3);
        }
        if (fx->kind != 1) {
            Frame_ToMatrixScaled(&fx->instB.matrix, &fx->b.frame, &fx->scale);
            Model_Draw((ModelView*)data, (ModelInst*)&fx->instB, &fx->b.frame.pos, fx->radius, 3);
        }
        break;
    }
    return 1;
}
RE_HOOK(0x004D8E10, Sfx_JetHandler);

// A short-lived upward spray of particles that follows an object. colors NULL: the particle palette.
ObjId __fastcall Sfx_SpawnSprayEmitter(ObjId owner, const ObjBody* body, const HalVec3* offset, f32 size, f32 rate,
                                       const u32* colors, f32 unused)
{
    (void)unused;
    double scale = g_LevelHasRooms ? 0.25f : 1.0f;
    ParticleParams p = {0};
    p.radius = 5.0f;
    p.pos = body->frame.pos;
    p.vel = (HalVec3){0.0f, hal_Rounded((double)rate * -2.0f), 0.0f};
    p.dir = (HalVec3){0.0f, 0.0f, 1.0f};
    p.side = (HalVec3){1.0f, 0.0f, 0.0f};
    p.spawnRadius = hal_Rounded((double)g_Gravity * 0.06f);
    p.spreadDir = 30;
    p.spreadSide = 30;
    p.rate = 20.0f;
    p.life = 0.2f;
    p.drag = 0.05f;
    p.unk_58 = 1.0f;
    p.frames = g_ParticleTex + 14;
    p.colors = colors != NULL ? (u32*)colors : g_ParticlePal;
    p.numFrames = 1;
    p.numColors = 16;
    p.sizeStart = hal_Rounded(scale * size * 0.5f);
    p.sizeEnd = hal_Rounded(scale * size * 1.5f);
    p.maxParticles = 5;
    p.objFlags = 0x09000000;
    p.flags = PF_TRANSLUCENT | PF_FOLLOW;
    ObjId emitter = Particle_CreateEmitter(&p);
    if (owner != 0xFFFF)
        Particle_AttachEmitter(emitter, owner, offset, 0.0f);
    return emitter;
}
RE_HOOK(0x004D9620, Sfx_SpawnSprayEmitter);

// A thruster over the surface below: a jet (length above 0) and spray. water selects the colours.
void __fastcall Sfx_SpawnThrust(u32 water, ObjId owner, const ObjBody* body, f32 speed, f32 yaw, f32 pitch, f32 length,
                                f32 seconds, const HalVec3* offset, f32 size, f32 unused, u32 unused2)
{
    (void)unused2;
    if (!g_WaterLoaded)
        return;
    const u8* ramp = water == 0 ? (const u8*)RE_ADDR(0x0054CDC0) : NULL;
    if (length > 0.0f) {
        JetParams p;
        p.body = body;
        p.offset = offset;
        p.color = ramp;
        p.unk_0c = ramp;
        p.spread = hal_Rounded((long double)speed * 0.5f);
        p.length = length;
        p.yaw = yaw;
        p.pitch = pitch;
        p.roll = -5.0f;
        p.rate = hal_Rounded(1.0f / (long double)seconds);
        p.size = size;
        p.unk_2c = 0.3f;
        p.owner = owner;
        p.snap = 0.5f;
        p.kind = 0;
        Obj_Create((void*)(uintptr_t)RE_CODE(0x00402964), &p, 4, 0xF);
    }
    Sfx_SpawnSprayEmitter(owner, body, NULL, size, hal_Rounded(1.0f / (long double)seconds), (const u32*)ramp, unused);
}
RE_HOOK(0x004D9840, Sfx_SpawnThrust);

// The height of the ground or water under a point near the object: the terrain (probe: its other function), else
// the floor of the point's room, else the point's own height.
x87_ret __fastcall Sfx_SurfaceHeight(const GameObj* obj, const HalVec3* pos, u8 probe)
{
    if (g_HasGround) {
        if (probe != 0)
            return Terrain_Probe(NULL, pos->x, pos->z);
        return Terrain_Height(NULL, pos->x, pos->z);
    }
    if (!g_LevelHasRooms || obj->frame == NULL)
        return pos->y;
    const u8* inst = (const u8*)obj->inst;
    if ((const HalVec3*)obj->frame == pos)
        return Ground_Height(pos, inst != NULL ? *(const u16*)(inst + 0xe) : 0xFFFF, NULL);
#ifdef RE_FIXES
    if (inst == NULL)
        return Ground_Height(pos, 0xFFFF, NULL);
#endif
    // Quirk: no test for a missing model. The room found is written over the low half of the probe argument.
    u16 room = probe;
    World_TrackRoom(*(const u16*)(inst + 0xe), &obj->frame->pos, pos, &room, 0, 0, 1);
    return Ground_Height(pos, room, NULL);
}
RE_HOOK(0x004DAB60, Sfx_SurfaceHeight);

x87_ret __fastcall Sfx_SurfaceHeightAt(const GameObj* obj, u8 probe)
{
    return Sfx_SurfaceHeight(obj, &obj->frame->pos, probe);
}
RE_HOOK(0x004DAC40, Sfx_SurfaceHeightAt);
