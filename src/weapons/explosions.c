// Explosions: their looping sound, the queues of effect slots and the functions that create the objects.
#include "re/hook.h"
#include "main/model.h"
#include "main/random.h"
#include "gsys/gsys.h"
#include "main/hal_helper.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"
#include "weapons/laser.h"

#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)
#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)
#define g_LoopSounds       RE_ARRAY(0x005220B4, LoopSound)
#define g_Debris           RE_GLOBAL(0x0054CCB8, DebrisState* P32)
#define g_LoopSoundBits    RE_GLOBAL(0x0054CCC0, u8)        // which of the two emitters play
#define g_ExplosionCount   RE_GLOBAL(0x0054CE00, u32)
#define g_LoopEmitters     ((SND_EMITTER*)RE_ADDR(0x0054CC18))  // two of 0x4c bytes, the volume at +0x48
#define g_LoopDir          ((const SND_FVECTOR*)RE_ADDR(0x0051B320))
#define g_LoopDirUpdate    ((const SND_FVECTOR*)RE_ADDR(0x0051B330))
#define g_FadingList       RE_GLOBAL(0x005430D0, ObjId)
#define g_LowMemory        RE_GLOBAL(0x00543418, u8)
#define g_IonFrames        RE_ARRAY(0x0054CD24, u16)     // 6
#define g_ExploFrames      RE_ARRAY(0x0054CD70, u16)     // 20
#define g_ExploHiFrames    RE_ARRAY(0x0054CD98, u16)     // 19
#define g_SmokeFrames      RE_ARRAY(0x0054CE04, u16)     // 8
#define g_PuffFrame        RE_GLOBAL(0x0054CE14, u16)
#define g_LaserTextures    RE_ARRAY(0x0054CCB0, u16)     // 4: two per range of slots
#define g_GlowColor        RE_ARRAY(0x0054CD30, u8)      // 16 of 4 bytes
#define g_GlowColor2       RE_ARRAY(0x0054CCE4, u8)      // 16 of 4 bytes
#define g_GlowRamp         RE_ARRAY(0x0054CDC0, u8)      // 16 of 4 bytes

RE_FUNC(0x004556A0, x87_ret, __cdecl, Sfx_GetDistanceUnit, (void));
RE_FUNC(0x0044C840, void*, __fastcall, View_Get, (u32 n));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x004E4DA0, void, __fastcall, Fx_Flash, (const HalVec3* pos, u32 unused, f32 size, f32 time, f32 scale));

// Puts a slot back into the queue for its range.
void __fastcall Debris_FreeSlot(u32 slot)
{
    DebrisState* d = g_Debris;
    if ((s32)slot >= 16) {
        d->bWrite = (d->bWrite + 1) % 16;
        d->ringB[d->bWrite] = (u8)slot;
    } else {
        d->aWrite = (d->aWrite + 1) % 16;
        d->ringA[d->aWrite] = (u8)slot;
    }
}
RE_HOOK(0x004A0880, Debris_FreeSlot);

// Takes a slot, -1 if there is none.
s32 __fastcall Debris_TakeSlot(u8 upper)
{
    DebrisState* d = g_Debris;
    u8* read = upper ? &d->bRead : &d->aRead;
    u8 write = upper ? d->bWrite : d->aWrite;
    if (*read == write)
        return -1;
    s32 slot = upper ? d->ringB[*read] : d->ringA[*read];
    *read = (*read + 1) % 16;
    return slot;
}
RE_HOOK(0x004A0DA0, Debris_TakeSlot);

// Draws what was queued during the frame and empties the queue.
void __cdecl Debris_DrawPending(void)
{
    u8 context[0x294];
    *(void* P32*)(context + 4) = View_Get(0);
    DebrisState* d = g_Debris;
    for (s32 i = 0; i < d->numPending; i++) {
        Debris_Draw((ModelView*)context, d->pending[i], 0);
        d = g_Debris;
    }
    d->numPending = 0;
}
RE_HOOK(0x004A1560, Debris_DrawPending);

// Starts the looping sound on the emitter. Returns the volume it was given.
s32 __fastcall LoopSound_Start(SND_EMITTER* em, const SND_FVECTOR* pos, u32 sound)
{
    const LoopSound* s = &g_LoopSounds[sound];
    f32 maxDistance = (f32)((long double)Sfx_GetDistanceUnit() * s->maxDistance);
    sndAddEmitter(em, pos, g_LoopDir, maxDistance, s->comp, 1, s->fxId, s->maxVol, s->minVol, NULL);
    return s->maxVol;
}
RE_HOOK(0x004A13F0, LoopSound_Start);

// Starts a sound of the explosions at a position, in the emitter the state gives. Returns its number, 0xff for none.
u8 __fastcall Explosion_StartLoop(const SND_FVECTOR* pos)
{
    if (g_StartLevel == 0x14)
        return 0xff;
    u8 bits = g_LoopSoundBits;
    u8 slot = 0;
    if (bits & 1) {
        slot = bits & 2 ? 0xff : 1;
        if (slot == 0xff)
            return slot;
    }
    if (!(bits & (1 << slot))) {
        u8* em = (u8*)g_LoopEmitters + slot * 0x4c;
        em[0x48] = (u8)LoopSound_Start((SND_EMITTER*)em, pos, 0x3a);
        g_LoopSoundBits |= 1 << slot;
    }
    return slot;
}
RE_HOOK(0x004A1330, Explosion_StartLoop);

void __fastcall Explosion_StopLoop(u8 slot)
{
    if (slot == 0xff || !(g_LoopSoundBits & (1 << slot)))
        return;
    hwDisableIrq();
    SND_EMITTER* em = (SND_EMITTER*)((u8*)g_LoopEmitters + slot * 0x4c);
    if (sndEmitterIsPlaying(em))
        sndRemoveEmitter(em);
    hwEnableIrq();
    g_LoopSoundBits &= ~(1 << slot);
}
RE_HOOK(0x004A1470, Explosion_StopLoop);

void __fastcall Explosion_MoveLoop(u8 slot, const SND_FVECTOR* pos)
{
    if (slot == 0xff || !(g_LoopSoundBits & (1 << slot)))
        return;
    u8* em = (u8*)g_LoopEmitters + slot * 0x4c;
    sndUpdateEmitter((SND_EMITTER*)em, pos, g_LoopDirUpdate, em[0x48], NULL);
}
RE_HOOK(0x004A14F0, Explosion_MoveLoop);

static inline u32 Spawn(u32 handler, ExplosionParams* p)
{
    return Obj_Create((void*)handler, p, 1, 0xa);
}

void __fastcall Explosion_SpawnSmall(const HalVec3* pos)
{
    ExplosionParams p;
    p.pos = pos;
    p.size = 0.05f;
    p.kind = 0;
    p.unk_14 = 0;
    Spawn(RE_CODE(0x0040161D), &p);
}
RE_HOOK(0x004A1BF0, Explosion_SpawnSmall);

static inline void SpawnSized(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b, u8 kind)
{
    View_Get(0);
    if (flash) {
        if (g_LevelHasRooms)
            Fx_Flash(pos, 0, 40.0f, 20.0f, 1.0f);
        else
            Fx_Flash(pos, 0, 10.0f, 20.0f, 0.7f);
    }
    g_ExplosionCount++;
    ExplosionParams p;
    p.pos = pos;
    if (!g_LevelHasRooms)
        size = (f32)((long double)size * 0.33f);
    p.size = size;
    p.size2 = size;
    p.unk_14 = a;
    p.unk_18 = b;
    p.kind = kind;
    Spawn(RE_CODE(0x0040161D), &p);
}

void __fastcall Explosion_Spawn(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b)
{
    SpawnSized(pos, flash, size, a, b, 0);
}
RE_HOOK(0x004A1C40, Explosion_Spawn);

void __fastcall Explosion_SpawnKind1(const HalVec3* pos, u8 flash, f32 size, u32 a, u32 b)
{
    SpawnSized(pos, flash, size, a, b, 1);
}
RE_HOOK(0x004A1D30, Explosion_SpawnKind1);

void __fastcall Explosion_SpawnDouble(const HalVec3* pos, u32 unk, f32 size)
{
    ExplosionParams p;
    p.pos = pos;
    p.unk_04 = unk;
    p.size = size;
    p.size2 = (f32)((long double)size + size);
    p.kind = 0;
    Spawn(RE_CODE(0x004A1E70), &p);
}
RE_HOOK(0x004A1E20, Explosion_SpawnDouble);

// Returns the object.
u32 __fastcall Explosion_SpawnPair(const HalVec3* pos, u32 unk, f32 size, f32 size2)
{
    ExplosionParams p;
    p.pos = pos;
    p.unk_04 = unk;
    p.size = size;
    p.size2 = size2;
    p.kind = 1;
    return Spawn(RE_CODE(0x004A1E70), &p);
}
RE_HOOK(0x004A2250, Explosion_SpawnPair);

void __fastcall Explosion_SpawnOther(const HalVec3* pos, u32 b, u32 a, u32 c)
{
    struct { const HalVec3* P32 pos; u32 a, b, c; } p = { pos, a, b, c };
    Obj_Create((void*)RE_CODE(0x004A22F0), &p, 1, 0xa);
}
RE_HOOK(0x004A22A0, Explosion_SpawnOther);

// The variables of the three kinds of effect object below: a sprite and its state.
typedef struct ExplosionVars {
    HalSprite sprite;           /* +0x00 */
    HalVec3 pos;                /* +0x2c */
    f32 frame;                  /* +0x38 */
    f32 age;                    /* +0x3c */
    f32 alpha;                  /* +0x40 */
    f32 size;                   /* +0x44 */
    f32 growth;                 /* +0x48 per second */
    u8 kind;                    /* +0x4c of the ring: 1 = of smoke */
    u8 flash;                   /* +0x4d lights the view up */
    u8 unk_4e[2];
    f32 wait;                   /* +0x50 seconds until it shows */
    u32 sound;                  /* +0x54 played then, -1 = none */
} ExplosionVars;                /* 0x58 */

// Creation record of a puff of smoke.
typedef struct PuffParams {
    const HalVec3* P32 pos;
    f32 size;                   /* +0x04 */
    const u8* P32 color;            /* +0x08 four bytes */
    f32 wait;                   /* +0x0c */
} PuffParams;

// Data of MSG_DRAW as the puff reads it.
typedef struct PuffDrawContext {
    ModelView views;
    u8 unk_148[0x148];
    f32 seconds;                /* +0x290 */
} PuffDrawContext;

static inline f32 RandomSize(f32 base)
{
    s32 r = (s16)(Random_Next() & 0xff);
    return hal_Rounded(((long double)r * 0.003921569f + 2.5f) * base);
}

static inline void Effect_Link(ExplosionVars* v, ModelView* view)
{
    v->sprite.pos[0] = (s16)(s32)(((long double)v->pos.x - view->camera->pos.x) * 16.0f);
    v->sprite.pos[1] = (s16)(s32)(((long double)v->pos.y - view->camera->pos.y) * 16.0f);
    v->sprite.pos[2] = (s16)(s32)(((long double)v->pos.z - view->camera->pos.z) * 16.0f);
    v->sprite.next = (HalSprite*)view->lists[48];
    view->lists[48] = (HalNode*)&v->sprite;
}

// The fire ball of an explosion: twenty pictures in a second, after an optional wait.
s32 __fastcall Explosion_Handler(GameObj* obj, s32 msg, void* data)
{
    ExplosionVars* v = obj->mem;
    switch ((u16)msg) {
    case 1: {
        const ExplosionParams* p = data;
        v->sprite.flags = 0x100;
        v->sprite.flags |= (u16)(Random_Next() & 0x1c00);
        v->sprite.width = v->sprite.height = RandomSize(p->size);
        v->pos = *p->pos;
        v->frame = 0.0f;
        v->wait = RE_AT(&p->unk_14, f32);
        v->sound = p->unk_18;
        v->flash = p->kind != 0;
        List_Insert(g_FadingList, obj);
        break;
    }
    case 3: {
        f32 dt = *(const f32*)data;
        long double wait = (long double)v->wait - dt;
        v->wait = hal_Rounded(wait);
        if (wait > 0.0f)
            break;
        v->wait = 0.0f;
        if (v->sound != 0xffffffff) {
            Sfx_PlayAt(&v->pos, v->sound);
            v->sound = 0xffffffff;
        }
        long double frame = (long double)dt * 20.0f + v->frame;
        v->frame = hal_Rounded(frame);
        if ((s32)frame >= 20)
            Obj_Delete(obj->id);
        break;
    }
    case 4: {
        if (v->wait > 0.0f)
            break;
        ModelView* view = data;
        if (!Model_SphereVisibleViews(view, &v->pos, 1.0f))
            break;
        v->sprite.material = g_ExploFrames[(s32)v->frame];
        if (!g_LowMemory || g_StartLevel == 0x14) {
            s32 i = (s32)v->frame;
            if (i < 19 && (long double)v->frame - i > 0.5f)
                v->sprite.material = g_ExploHiFrames[i];
        }
        Effect_Link(v, view);
        if (v->flash)
            RE_AT((u8*)view + 0xb0, u32) |= 0x60000;
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004A1930, Explosion_Handler);

// The growing ring or ball that goes with an explosion, of smoke or of ions.
s32 __fastcall ExplosionRing_Handler(GameObj* obj, s32 msg, void* data)
{
    ExplosionVars* v = obj->mem;
    switch ((u16)msg) {
    case 1: {
        const ExplosionParams* p = data;
        v->sprite.flags = 0x300;
        v->sprite.flags |= (u16)(Random_Next() & 0x1c00);
        v->sprite.rgba = 0xffffffff;
        v->alpha = 255.0f;
        v->kind = p->kind;
        v->sprite.material = v->kind == 1 ? g_SmokeFrames[0] : g_IonFrames[0];
        v->size = RandomSize(p->size);
        s32 r = (s16)(Random_Next() & 0xff);
        v->growth = hal_Rounded(((long double)r * 0.003921569f + 2.5f) * p->size2 - v->size);
        v->sprite.width = v->sprite.height = v->size;
        const u8* color = (const u8*)p->unk_04;
        if (color != NULL) {
            ((u8*)&v->sprite.rgba)[0] = color[0];
            ((u8*)&v->sprite.rgba)[1] = color[1];
            ((u8*)&v->sprite.rgba)[2] = color[2];
        }
        v->pos = *p->pos;
        v->frame = 0.0f;
        v->age = 0.0f;
        List_Insert(g_FadingList, obj);
        break;
    }
    case 3: {
        f32 dt = *(const f32*)data;
        long double age = (long double)v->age + dt;
        v->age = hal_Rounded(age);
        if (v->kind != 1) {
            v->frame = hal_Rounded((long double)dt * 120.0f + v->frame);
            v->sprite.width = v->sprite.height = v->size = hal_Rounded((long double)v->growth * dt + v->size);
            if (v->age < 0.5f)
                break;
            long double alpha = (long double)v->alpha - (long double)dt * 512.0f;
            v->alpha = hal_Rounded(alpha);
            if (alpha > 0.0f)
                ((u8*)&v->sprite.rgba)[3] = (u8)(s32)alpha;
            else
                Obj_Delete(obj->id);
        } else {
            v->frame = hal_Rounded(age * 16.0f);
            v->alpha = hal_Rounded(255.0f - (long double)v->age * 510.0f);
            long double grow = (long double)v->growth * dt;
            v->sprite.width = v->sprite.height = v->size = hal_Rounded(grow + grow + v->size);
            if (v->age > 0.5f)
                Obj_Delete(obj->id);
            else
                ((u8*)&v->sprite.rgba)[3] = (u8)(s32)v->alpha;
        }
        break;
    }
    case 4: {
        ModelView* view = data;
        if (!Model_SphereVisibleViews(view, &v->pos, 1.0f))
            break;
        v->sprite.material = v->kind == 1 ? g_SmokeFrames[(s32)v->frame % 8] : g_IonFrames[(s32)v->frame % 6];
        Effect_Link(v, view);
        break;
    }
    case 8:
        v->pos = *(const HalVec3*)data;
        break;
    }
    return 1;
}
RE_HOOK(0x004A1E70, ExplosionRing_Handler);

// A puff of smoke that spreads, rises and fades.
s32 __fastcall Puff_Handler(GameObj* obj, s32 msg, void* data)
{
    ExplosionVars* v = obj->mem;
    switch ((u16)msg) {
    case 1: {
        const PuffParams* p = data;
        v->sprite.flags = 0x300;
        v->sprite.flags |= (u16)(Random_Next() & 0x1c00);
        v->sprite.angle = 0.0f;
        ((u8*)&v->sprite.rgba)[0] = p->color[0];
        ((u8*)&v->sprite.rgba)[1] = p->color[1];
        ((u8*)&v->sprite.rgba)[2] = p->color[2];
        v->alpha = (f32)p->color[3];
        ((u8*)&v->sprite.rgba)[3] = p->color[3];
        v->sprite.material = g_PuffFrame;
        v->sprite.width = v->sprite.height = RandomSize(p->size);
        v->pos = *p->pos;
        v->frame = 0.0f;
        v->age = 0.0f;
        v->wait = p->wait;
        List_Insert(g_FadingList, obj);
        break;
    }
    case 3: {
        f32 dt = *(const f32*)data;
        long double wait = (long double)v->wait - dt;
        v->wait = hal_Rounded(wait);
        if (wait > 0.0f)
            break;
        v->age = hal_Rounded((long double)dt + v->age);
        v->alpha = hal_Rounded((long double)v->alpha - (long double)dt * 512.0f);
        v->sprite.width = hal_Rounded(((long double)dt * 2.0f + 1.0f) * v->sprite.width);
        v->sprite.height = hal_Rounded(((long double)dt * 2.0f + 1.0f) * v->sprite.height);
        v->pos.y = hal_Rounded((long double)v->pos.y - (long double)dt * 10.0f);
        if (v->alpha > 0.0f)
            ((u8*)&v->sprite.rgba)[3] = (u8)(s32)v->alpha;
        else
            Obj_Delete(obj->id);
        break;
    }
    case 4: {
        // Quirk: the wait also runs down while it is drawn.
        PuffDrawContext* context = data;
        long double wait = (long double)v->wait - context->seconds;
        v->wait = hal_Rounded(wait);
        if (wait > 0.0f)
            break;
        if (!Model_SphereVisibleViews(&context->views, &v->pos, 1.0f))
            break;
        v->sprite.material = g_PuffFrame;
        Effect_Link(v, &context->views);
        break;
    }
    }
    return 1;
}
RE_HOOK(0x004A22F0, Puff_Handler);

// One quad of a bolt as the renderer draws it.
typedef struct BoltQuad {
    u32 flags;
    u32 mode;
    u32 texture;                /* in the upper half */
    u16 vertex[4];
    u16 unk_14[3];
    u16 uv[4];
    u16 unk_22;
    u8 rgba[4];
} BoltQuad;                     /* 0x28 */

typedef struct BoltRecord {
    HalNode node;
    HalNodeData data;           /* +0x10 */
    HalObject object;           /* +0x44 */
    struct { u8 unk_00[8]; BoltQuad* P32 quads; u32 count; } mesh;  /* +0x94 */
    BoltQuad quad[2];           /* +0xa4 */
    s16 vertex[6][4];           /* +0xf4 */
} BoltRecord;                   /* 0x124 */
_Static_assert(sizeof(BoltRecord) == 0x124, "BoltRecord");

// Loads the textures of the laser bolts and sets up the 32 records they are drawn with.
void __cdecl Explosions_Init(void)
{
    Texture_LoadSet((const char*)RE_ADDR(0x0052BC6C), NULL, g_LaserTextures, 0, 0, NULL);
    g_Debris = gsys_malloc(0x2528, 0);
    __builtin_memset(g_Debris, 0, 0x2528);
    BoltRecord* r = (BoltRecord*)g_Debris;
    for (s32 i = 0; i < 32; i++, r++) {
        r->node.data = &r->data;
        r->data.objects = &r->object;
        r->object.flags = 0x100108;
        r->object.renderFlags = 0x11;
        r->object.unk_14 = 0xffffffff;
        r->object.prims = &r->mesh;
        r->object.verts = r->vertex;
        r->object.numVerts = 6;
        r->mesh.quads = r->quad;
        r->mesh.count = 2;
        for (s32 k = 0; k < 2; k++) {
            BoltQuad* q = &r->quad[k];
            q->flags = 0x8e;
            q->mode = 0x0a0c9005;
            q->texture = 0;
            q->vertex[0] = k * 2;
            q->vertex[1] = k * 2 + 1;
            q->vertex[2] = k * 2 + 3;
            q->vertex[3] = k * 2 + 2;
            q->unk_14[0] = q->unk_14[1] = q->unk_14[2] = 0;
            q->uv[0] = q->uv[1] = q->uv[2] = q->uv[3] = 0x1000;
            q->unk_22 = 0;
            q->rgba[0] = q->rgba[1] = q->rgba[2] = 0xff;
            q->rgba[3] = 0x7f;
        }
        const u16* texture = i < 16 ? g_LaserTextures : g_LaserTextures + 2;
        r->quad[0].texture = (u32)texture[0] << 16;
        r->quad[1].texture = (u32)texture[1] << 16;
        if (i < 16)
            g_Debris->ringA[i] = (u8)i;
        else
            g_Debris->ringB[i - 16] = (u8)i;
    }
    g_Debris->aRead = 0;
    g_Debris->aWrite = 15;
    g_Debris->bRead = 0;
    g_Debris->bWrite = 15;
    g_Debris->numPending = 0;
}
RE_HOOK(0x004A15F0, Explosions_Init);

static inline u8 Ramp(u8 from, u8 to, s32 i)
{
    long double v = (long double)(to - from) * (f32)i * 0.0625f + from;
    if (!(v < 255.0f))
        return 255;
    return v > 0.0f ? (u8)(s32)v : 0;
}

// The pictures of the explosions and three colour tables of the level, taken from the dust palette.
void __cdecl Explosion_LoadTextures(void)
{
    g_ExplosionCount = 0;
    Texture_LoadSet((const char*)RE_ADDR(0x0052BCF8), (const char*)RE_ADDR(0x0052BD08), g_ExploFrames, 0, 0, NULL);
    Texture_LoadSet((const char*)RE_ADDR(0x0052BCDC), (const char*)RE_ADDR(0x0052BCEC), g_ExploHiFrames, 0, 0, NULL);
    s32 share = g_LowMemory && (g_LevelHasRooms || g_StartLevel == 0x14) ? 8 : 0;
    Texture_LoadSet((const char*)RE_ADDR(0x0052BCC0), (const char*)RE_ADDR(0x0052BCD0), g_IonFrames, 0, share, NULL);
    share = g_LowMemory && (g_LevelHasRooms || g_StartLevel == 0x14) ? 8 : 0;
    Texture_LoadSet((const char*)RE_ADDR(0x0052BCA4), (const char*)RE_ADDR(0x0052BCB4), g_SmokeFrames, 0, share, NULL);
    Texture_LoadSet((const char*)RE_ADDR(0x0052BC88), (const char*)RE_ADDR(0x0052BC98), &g_PuffFrame, 0, 0, NULL);

    u8* palette = Data_LoadResourceEx((const char*)RE_ADDR(0x0052BC7C), 0);
    for (s32 i = 0; i < 16; i++) {
        const u8* level = palette + g_StartLevel * 4;
        u8 alpha = (u8)(0xff - (i << 4));
        for (s32 k = 0; k < 3; k++) {
            g_GlowColor[i * 4 + k] = level[k - 4];
            g_GlowColor2[i * 4 + k] = level[0x7c + k];
        }
        g_GlowColor[i * 4 + 3] = alpha;
        g_GlowColor2[i * 4 + 3] = alpha;
        g_GlowRamp[i * 4] = Ramp(level[0xfc], level[0x1fc], i);
        g_GlowRamp[i * 4 + 1] = Ramp(level[0xfd], level[0x1fd], i);
        g_GlowRamp[i * 4 + 2] = Ramp(level[0xfe], level[0x1fe], i);
        g_GlowRamp[i * 4 + 3] = Ramp(level[0x17c], level[0x27c], i);
    }
    gsys_free(palette);
}
RE_HOOK(0x004A25C0, Explosion_LoadTextures);

static inline s32 RandomByte(void)
{
    return (s16)(Random_Next() & 0xff);
}

static inline f32 ClusterSize(f32 range, f32 base)
{
    return hal_Rounded(((long double)RandomByte() * range * 0.00390625f + base) * 0.5f);
}

static inline f32 Scattered(f32 at, f32 spread)
{
    s32 r = RandomByte();
    return hal_Rounded(((long double)spread - (long double)r * spread * 0.0078125f) + at);
}

// Several explosions at once about a point.
void __fastcall Explosion_SpawnCluster(const HalVec3* pos, u32 count, f32 spread, f32 range, f32 base)
{
    for (u32 i = 0; i < count; i++) {
        f32 size = ClusterSize(range, base);
        HalVec3 at;
        at.x = Scattered(pos->x, spread);
        at.y = Scattered(pos->y, spread);
        at.z = Scattered(pos->z, spread);
        Explosion_Spawn(&at, i == 0, size, 0, 0xffffffff);
    }
}
RE_HOOK(0x004A29C0, Explosion_SpawnCluster);

// The same one after another, each with a sound.
void __fastcall Explosion_SpawnSeries(const HalVec3* pos, u32 count, f32 spread, f32 range, f32 base, f32 step,
                                      u32 sound)
{
    f32 wait = 0.0f;
    for (u32 i = 0; i < count; i++) {
        f32 size = ClusterSize(range, base);
        HalVec3 at;
        at.x = Scattered(pos->x, spread);
        at.y = Scattered(pos->y, spread);
        at.z = Scattered(pos->z, spread);
        Explosion_Spawn(&at, i == 0, size, RE_AT(&wait, u32), sound);
        wait = hal_Rounded((long double)wait + step);
    }
}
RE_HOOK(0x004A2B40, Explosion_SpawnSeries);
