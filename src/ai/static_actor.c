// The static actor table: setting it up from the level, lending model instances, drawing, damage, and the scenery
// sounds.
#include "ai/static_local.h"
#include "craft/players.h"
#include "main/cutscene.h"
#include "main/frame.h"
#include "main/fx_misc.h"
#include "main/glows.h"
#include "main/light_set.h"
#include "main/script.h"
#include "main/sfx.h"
#include "musyx/lib.h"
#include "sound/sound.h"

RE_VAR_DEF(0x005493A8, 4, StaticPool*, g_StaticPool);
RE_VAR_DEF(0x005493A4, 4, StaticBuckets*, g_StaticBuckets);
RE_VAR_DEF(0x00549970, 4, StaticShapeCache*, g_StaticShapes);

// The looping sound of a piece of scenery.
typedef struct ScenerySound {
    SND_EMITTER emitter;        /* +0x00 */
    HalVec3 pos;                /* +0x48 */
    u8 playing;                 /* +0x54 */
    u8 used;                    /* +0x55 */
    u8 unk_56[2];
} ScenerySound;                 /* 0x58 */
RE_LAYOUT32(ScenerySound, 0x58);
RE_VAR(0x005493D8, ScenerySound [16], g_ScenerySounds);
RE_VAR_DEF(0x005493D8, 0x580, ScenerySound [16], g_ScenerySounds);
#define g_ScenerySoundDir   RE_GLOBAL(0x0051AB90, HalVec3)
#define g_WreckSoundDir     RE_GLOBAL(0x0051ABA0, HalVec3)

// The instance slot of an actor that has one, else NULL.
StaticSlot* __fastcall StaticActor_GetSlot(u32 index)
{
    u8 slot = g_StaticActors[index]->unk_49[0];
    return slot != 0 ? &g_StaticPool->slots[slot - 1] : NULL;
}
RE_HOOK(0x00457EA0, StaticActor_GetSlot);

// Gives the actor the least recently drawn instance slot. The list is not touched; drawing does that.
u8 __fastcall StaticActor_TakeSlot(u32 index)
{
    LevelActor* a = g_StaticActors[index];
    u8 next = ((const u8*)&g_StaticPool->lru[STATIC_NUM_SLOTS + 1])[1];
    StaticSlot* slot = &g_StaticPool->slots[next];
    if (slot->actor != 0xffff) {
        ModelInst* inst = slot->inst;
        if (inst->unk_0a != 0)
            ModelGlow_Free(inst);
        Model_FreeInst(inst);
        g_StaticActors[g_StaticPool->slots[next].actor]->unk_49[0] = 0;
        slot = &g_StaticPool->slots[next];
    }
    slot->actor = (u16)index;
    a->unk_49[0] = (u8)(next + 1);
    ModelInst* inst = Model_CreateInst(NULL, g_StaticTable[index].model);
    g_StaticPool->slots[next].inst = inst;
    inst->flags |= INSTF_KEEPSPHERE;
    inst->unk_0e = g_StaticTable[index].room;
    Model_SetColor(inst, a->colour);
    StaticActor_Matrix(g_StaticTable[index].model, a, &inst->nodes[0].node.data->local);
    if (a->type == ACTORTYPE_STATIC)
        StaticActor_Handler08(index, STATICMSG_CREATE, a);
    else if (a->type == ACTORTYPE_CORE_PART)
        StaticActor_Handler2A(index, STATICMSG_CREATE, a);
    ModelGlow_Alloc(inst);
    return 1;
}
RE_HOOK(0x00457C70, StaticActor_TakeSlot);

// Sets up the static actors of the level that was loaded.
void __cdecl StaticActors_Init(void)
{
    if (g_NumStaticActors == 0)
        return;
    g_StaticBuckets = gsys_malloc(sizeof(StaticBuckets) + g_NumStaticActors * 4 * sizeof(u16) + 0xc, 0);
    for (u32 i = 0; i < 4; i++) {
        g_StaticBuckets->list[i] = &g_StaticBuckets->phase + 1 + (g_NumStaticActors + 1) * i;
        g_StaticBuckets->list[i][0] = 0;
        g_StaticBuckets->slot[i] = (u16)i;
    }
    u16* far = g_StaticBuckets->list[g_StaticBuckets->slot[2]] + 1;
    u32 n = 0;
    for (; n < g_NumStaticActors; n++)
        far[n] = (u16)n;
    g_StaticBuckets->list[g_StaticBuckets->slot[2]][0] = (u16)n;
    g_StaticBuckets->phase = 4;

    StaticActor* table = gsys_malloc(g_NumStaticActors * sizeof(StaticActor), 0);
    g_StaticTable = table;
    memset(table, 0, g_NumStaticActors * sizeof(StaticActor));
    StaticActors_InitTable();

    StaticPool* pool = gsys_malloc(sizeof(StaticPool), 0);
    g_StaticPool = pool;
    for (u32 i = 0; i < STATIC_NUM_SLOTS; i++) {
        g_StaticPool->slots[i].actor = 0xffff;
        g_StaticPool->slots[i].inst = NULL;
    }
    StaticSlots_InitList(g_StaticPool->lru, STATIC_NUM_SLOTS, 0);
    if (g_LevelHasRooms)
        StaticRooms_Build();
    if (!g_HasGround)
        StaticTree_Build();
    else
        StaticCells_Build();
    // Actors of the other player in net games are neither drawn nor solid.
    for (u32 i = 0; i < g_NumStaticActors; i++)
        if (g_StaticActors[i]->owner >= 0x80)
            g_StaticTable[i].flags &= 0xfc;
}
RE_HOOK(0x00457EE0, StaticActors_Init);

// A list of bytes next, prev and a tag: 0..count-1 in order, then the head at count and the tail at count + 1.
void __fastcall StaticSlots_InitList(u32* list, s32 count, u16 tag)
{
    for (s32 i = 0; i < count; i++)
        list[i] = (u32)tag << 16 | (u32)(((i * 0x100 - 1) & 0xff00) | ((i + 1) & 0xff));
    list[0] = (list[0] & 0xffff00ff) | (u32)count << 8;
    list[count - 1] = (list[count - 1] & 0xffffff00) | (u32)(count + 1);
    list[count] = 0;
    list[count + 1] = (u32)(count - 1) << 8;
}
RE_HOOK(0x00458100, StaticSlots_InitList);

// Fills the table: bounding spheres, models, light, and whether each actor is solid.
void __cdecl StaticActors_InitTable(void)
{
    StaticActor* s = g_StaticTable;
    for (u32 i = 0; i < g_NumStaticActors; i++, s++) {
        LevelActor* a = g_StaticActors[i];
        a->objId = i | 0x80000000;
        s->flags = STATICF_DRAWN;
        s->condition = 0;
        s->shapes = 0xffff0000;
        Actor_LoadCraftModel(Actor_Model(a));
        s->model = Model_Find(Actor_Model(a));
        if (s->model->skeleton->numNodes == 1 && s->model->skeleton->numObjects == 0)
            s->flags &= ~STATICF_DRAWN;

        HalMatrix m;
        long double scale = *(const f32*)&s->model->unk_3c;
        f32 sz = hal_Rounded(scale * a->scale.z);
        f32 sy = hal_Rounded(scale * a->scale.y);
        f32 sx = hal_Rounded(scale * a->scale.x);
        hal_MtxSetScale(&m, sx, sy, sz);
        hal_MtxRotateX(&m, a->euler.x);
        hal_MtxRotateY(&m, a->euler.y);
        hal_MtxRotateZ(&m, a->euler.z);
        hal_MtxAddTranslation(&m, a->pos.x, a->pos.y, a->pos.z);
        hal_MtxTransformPoint(&m, &s->model->sphereCentre, &s->pos);
        long double r2 = (long double)m.m[7] * m.m[7] + (long double)m.m[4] * m.m[4] + (long double)m.m[1] * m.m[1];
        s->radius2 = hal_Rounded(r2 * s->model->sphereRadius2);
        s->room = 0xffff;

        if (!g_LevelHasRooms) {
            long double k = 255.0f;
            if (g_HasGround) {
                CollideHit ground;
                Static_TerrainHeight(&ground, s->pos.x, s->pos.z);
                const f32* n = &ground.normal.x;
                const f32* light = &g_Map->lightDir.x;
                k = ((long double)n[2] * light[2] + (long double)n[1] * light[1] + (long double)n[0] * light[0]) *
                    255.0f;
                if (!(k >= 0.0f))
                    k = 0.0f;
            }
            u8* colour = a->colour;
            for (s32 c = 0; c < 3; c++) {
                s32 v = (s32)(g_ShadeScale * k + (s32)g_ShadeBase[c]);
                colour[c] = (u8)(v > 0xff ? 0xff : v);
            }
            colour[3] = (u8)(s32)k;
        }

        // Types 6 and 7 are not solid, a 7 only while it has no condition.
        if (a->type != 6 && (a->type != 7 || a->condition.mode != 0))
            s->flags |= STATICF_SOLID;
        if (a->type == ACTORTYPE_STATIC)
            StaticActor_Handler08(i, STATICMSG_CREATE, a);
        else if (a->type == ACTORTYPE_CORE_PART)
            StaticActor_Handler2A(i, STATICMSG_CREATE, a);
    }

    StaticShapeCache* cache = gsys_malloc(sizeof(StaticShapeCache) + 0x40 * (sizeof(u16) + sizeof(ObstacleBox)), 0);
    g_StaticShapes = cache;
    memset(cache, 0, sizeof(StaticShapeCache) + 0x40 * (sizeof(u16) + sizeof(ObstacleBox)));
    g_StaticShapes->capacity = 0x40;
    g_StaticShapes->stamps = (u16*)(g_StaticShapes + 1);
    g_StaticShapes->boxes = (ObstacleBox*)(g_StaticShapes->stamps + g_StaticShapes->capacity);
}
RE_HOOK(0x00458C80, StaticActors_InitTable);

void __cdecl StaticActors_Nop(void)
{
}
RE_HOOK(0x00459730, StaticActors_Nop);

// Writes alpha and the translucent state into every object of an instance.
static inline void SetObjectsAlpha(ModelInst* inst, u8 alpha)
{
    u32 set = 0x11, keep = ~1u;
    if (alpha == 0xff) {
        set = 1;
        keep = ~0x11u;
    }
    u32 n = inst->def->skeleton->numNodes;
    for (u32 i = 0; i < n; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            ((u8*)&o->unk_14)[3] = alpha;
            o->renderFlags = (o->renderFlags & keep) | set;
        }
    }
}

// Fades in by at most 0x30 a call, out at once.
void __fastcall Model_SetAlpha(ModelInst* inst, u8 alpha)
{
    u8 old = inst->alpha;
    if (alpha == old)
        return;
    if (alpha > old && alpha - old > 0x30)
        alpha = (u8)(old + 0x30);
    inst->alpha = alpha;
    SetObjectsAlpha(inst, alpha);
}
RE_HOOK(0x00459750, Model_SetAlpha);

// The same with a colour, whose alpha rises by at most 0x40 and is written back to it.
void __fastcall Model_SetColor(ModelInst* inst, u8* color)
{
    u8 old = inst->alpha;
    if (color[3] > old && color[3] - old > 0x40)
        color[3] = (u8)(old + 0x40);
    inst->alpha = color[3];
    u32 set = 0x11, keep = ~1u;
    if (color[3] == 0xff) {
        set = 1;
        keep = ~0x11u;
    }
    u32 n = inst->def->skeleton->numNodes;
    for (u32 i = 0; i < n; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            o->renderFlags = (o->renderFlags & keep) | set;
            o->unk_14 = *(const u32*)color;
        }
    }
}
RE_HOOK(0x00459810, Model_SetColor);

static inline void DrawSlot(ModelView* views, StaticSlot* slot, u32 mask)
{
    Model_Link(views, slot->inst, mask, 3);
    ModelInst* inst = slot->inst;
    if (inst->unk_0a != 0)
        ModelGlow_Draw(views, inst);
}

static inline void DrawUpdate(ModelView* views, u32 index, const LevelActor* a)
{
    if (a->type == ACTORTYPE_STATIC)
        StaticActor_Handler08(index, STATICMSG_DRAW, views);
    else if (a->type == ACTORTYPE_CORE_PART)
        StaticActor_Handler2A(index, STATICMSG_DRAW, views);
}

// Draws the static actors in view, at most 0x71. dt is not used.
void __fastcall StaticActors_Draw(ModelView* views, f32 dt)
{
    (void)dt;
    if (g_NumStaticActors == 0)
        return;
    u16 phase = g_StaticBuckets->phase;
    StaticActors_Sort(phase == 4 ? 2 : (phase & 1) ? 1 : 0, &views[0].camera->pos);
    g_StaticBuckets->phase = (u16)((g_StaticBuckets->phase + 1) % 5);
    u32 drawn = 0;

    if (g_LevelHasRooms) {
        const u16* room = g_VisibleRooms;
        g_SweepStamp++;
        u16 stamp = (u16)g_SweepStamp32;
        u16* visited = g_SweepVisited;
        for (; *room != 0xffff; room++) {
            const u16* lists = g_RoomLists;
            u16 offset = lists[*room];
            if (offset == 0xffff)
                continue;
            for (const u16* p = lists + offset; *p != 0xffff; p++) {
                u32 index = *p;
                if (visited[index] == stamp)
                    continue;
                visited[index] = stamp;
                StaticActor* s = &g_StaticTable[index];
                if (!(s->flags & STATICF_DRAWN) || StaticActor_Gone(s->condition))
                    continue;
                u32 mask = Model_SphereVisibleViews(views, &s->pos, hal_Rounded(__builtin_sqrtl(s->radius2)));
                if (mask == 0)
                    continue;
                LevelActor* a = g_StaticActors[index];
                if (a->unk_49[0] == 0 && !StaticActor_TakeSlot(index))
                    continue;
                StaticSlots_Touch(g_StaticPool->lru, a->unk_49[0] - 1, STATIC_NUM_SLOTS);
                u8* colour = a->colour;
                colour[3] = 0xff;
                StaticSlot* slot = &g_StaticPool->slots[a->unk_49[0] - 1];
                Model_SetColor(slot->inst, colour);
                Model_UpdateLights(slot->inst, 0);
                if (s->flags & STATICF_UPDATE)
                    DrawUpdate(views, index, a);
                DrawSlot(views, slot, mask);
                if (++drawn > 0x70)
                    return;
            }
            if (drawn > 0x70)
                return;
        }
        return;
    }

    HalVec3 eye = views[0].camera->pos;
    f32 near = 160000.0f, far = 250000.0f;
    if (!g_HasGround) {
        near = 10080159744.0f;   // 0x501634c2
        far = 10100249600.0f;    // 0x50168165
    }
    const u16* p = g_StaticBuckets->list[g_StaticBuckets->slot[0]];
    s32 left = *p++;
#ifdef RE_FIXES
    u32 touched = 0;
#endif
    for (; left > 0; left--, p++) {
        u32 index = *p;
        StaticActor* s = &g_StaticTable[index];
        if (!(s->flags & STATICF_DRAWN))
            continue;
        u32 mask = Model_SphereVisibleViews(views, &s->pos, hal_Rounded(__builtin_sqrtl(s->radius2)));
        if (mask == 0)
            continue;
        LevelActor* a = g_StaticActors[index];
#ifdef RE_FIXES
        // Quirk: actors in view but too far away take a slot and do not count as drawn. With more in view than there are
        // slots, the original frees instances that this frame is going to draw.
        if (a->unk_49[0] == 0 && touched >= STATIC_NUM_SLOTS)
            continue;
        touched++;
#endif
        if (a->unk_49[0] == 0 && !StaticActor_TakeSlot(*p))
            continue;
        StaticSlots_Touch(g_StaticPool->lru, a->unk_49[0] - 1, STATIC_NUM_SLOTS);
        StaticSlot* slot = &g_StaticPool->slots[a->unk_49[0] - 1];
        u16 sound = *(const u16*)&a->unk_49[1];
        if (StaticActor_Gone(s->condition)) {
            if (s->model->scrollSet == 2)
                StaticActor_Sound(sound, 0);
            continue;
        }
        if (s->model->scrollSet == 2)
            StaticActor_Sound(sound, 1);

        long double x = (long double)eye.x - s->pos.x;
        long double y = (long double)eye.y - s->pos.y;
        long double z = (long double)eye.z - s->pos.z;
        f32 dist2 = hal_Rounded(z * z + (x * x + y * y));
        if (g_HasGround) {
            near = a->range[3];
            far = a->range[4];
        }
        if (!(dist2 <= far))
            continue;
        u8 alpha = 0xff;
        if (dist2 >= near)
            alpha = (u8)(0xff - (s32)(((long double)dist2 - near) * 255.0f / ((long double)far - near)));
        u8* colour = a->colour;
        if (colour[3] != alpha) {
            colour[3] = alpha;
            Model_SetColor(slot->inst, colour);
        }
        Model_UpdateLights(slot->inst, 0);

        s32 numLods = s->model->numLods;
        if (numLods > 0) {
            s32 lod = 0;
            while (lod < numLods && !(a->range[lod] > dist2))
                lod++;
            if (lod != slot->inst->lod) {
                slot->inst->lod = (u8)lod;
                Model_SetLod(slot->inst, lod);
            }
        }
        if (s->flags & STATICF_UPDATE)
            DrawUpdate(views, index, a);
        DrawSlot(views, slot, mask);
        if (++drawn > 0x70)
            return;
    }
}
RE_HOOK(0x004598D0, StaticActors_Draw);

// Moves a slot behind the head of the list.
void __fastcall StaticSlots_Touch(u32* list, u32 index, u32 head)
{
    u32 node = list[index];
    u32 next = node & 0xff, prev = node >> 8 & 0xff;
    list[next] = (list[next] & 0xffff00ff) | prev << 8;
    list[prev] = (list[prev] & 0xffffff00) | next;
    u32 first = list[head];
    list[head] = index;
    list[index] = (node & 0xffff0000) | head << 8 | first;
    list[first] = (list[first] & 0xffff00ff) | index << 8;
}
RE_HOOK(0x00459FE0, StaticSlots_Touch);

// Sorts the actors of one list by the distance from the eye: inside the own range, up to 300 units beyond, or further.
void __fastcall StaticActors_Sort(u32 which, const HalVec3* eye)
{
    StaticBuckets* b = g_StaticBuckets;
    u16 from = b->slot[which];
    u16 spare = b->slot[3];
    const u16* src = b->list[from];
    s32 count = *src++;
    b->slot[which] = spare;
    b->slot[3] = from;
    b->list[from][0] = 0;
    u16* head[3];
    u16 n[3];
    u16* out[3];
    for (s32 i = 0; i < 3; i++) {
        head[i] = b->list[b->slot[i]];
        n[i] = head[i][0];
        out[i] = head[i] + 1 + n[i];
    }
    for (; count > 0; count--, src++) {
        u16 index = *src;
        const LevelActor* a = g_StaticActors[index];
        long double x = (long double)a->pos.x - eye->x;
        long double y = (long double)a->pos.y - eye->y;
        long double z = (long double)a->pos.z - eye->z;
        long double d = (x * x + y * y) + z * z - a->range[4];
        s32 to = !(d > 0.0f) ? 0 : d < 90000.0f ? 1 : 2;
        *out[to]++ = index;
        n[to]++;
    }
    for (s32 i = 0; i < 3; i++)
        b->list[b->slot[i]][0] = n[i];
}
RE_HOOK(0x0045A060, StaticActors_Sort);

// Damage to the static actor that a damage message's hit names.
void __fastcall StaticActor_DamageFromHit(DamageMsg* msg)
{
    const CollideHit* hit = msg->hit;
    StaticActor_Damage(hit->room | 0x80000000, msg);
}
RE_HOOK(0x0045A240, StaticActor_DamageFromHit);

void __fastcall StaticActor_Damage(u32 id, DamageMsg* msg)
{
    if (!(id & 0x80000000))
        return;
    u32 index = id & 0xffff;
    if (index >= g_NumStaticActors)
        return;
    if (!(g_StaticTable[index].flags & STATICF_DAMAGE)) {
        Fx_Damage_4D8920(msg, 0);
        return;
    }
    const LevelActor* a = g_StaticActors[index];
    if (a->type == ACTORTYPE_STATIC)
        StaticActor_Handler08(index, STATICMSG_DAMAGE, msg);
    else if (a->type == ACTORTYPE_CORE_PART)
        StaticActor_Handler2A(index, STATICMSG_DAMAGE, msg);
}
RE_HOOK(0x0045A270, StaticActor_Damage);

// Quirk: index == g_NumStaticActors passes here and in StaticActor_Get.
StaticActor* __fastcall StaticActor_GetRecord(u32 id)
{
#ifdef RE_FIXES
    if (!(id & 0x80000000) || (id & 0xffff) >= g_NumStaticActors)
        return NULL;
    return &g_StaticTable[id & 0xffff];
#else
    if (!(id & 0x80000000) || (id & 0xffff) > g_NumStaticActors)
        return NULL;
    return &g_StaticTable[id & 0xffff];
#endif
}
RE_HOOK(0x0045A300, StaticActor_GetRecord);

LevelActor* __fastcall StaticActor_Get(u32 id)
{
#ifdef RE_FIXES
    if (!(id & 0x80000000) || (id & 0xffff) >= g_NumStaticActors)
        return NULL;
    return g_StaticActors[id & 0xffff];
#else
    if (!(id & 0x80000000) || (id & 0xffff) > g_NumStaticActors)
        return NULL;
    return g_StaticActors[id & 0xffff];
#endif
}
RE_HOOK(0x0045A340, StaticActor_Get);

void __fastcall StaticActor_GetPos(u32 id, ObjFrame* out)
{
    u32 index = id & 0xffff;
    HalMatrix m;
    StaticActor_Matrix(g_StaticTable[index].model, g_StaticActors[index], &m);
    Frame_FromMatrix(out, &m);
}
RE_HOOK(0x0045A380, StaticActor_GetPos);

// The id of the first solid actor from index on, 0xffff when there is none; *next gets the id to go on from.
static inline u32 NextSolid(u32 index, u32* next)
{
    for (u32 n = g_NumStaticActors; index < n; index++) {
        if (g_StaticTable[index].flags & STATICF_SOLID) {
            *next = (index + 1) | 0x80000000;
            return index | 0x80000000;
        }
    }
    return 0xffff;
}

u32 __fastcall StaticActor_First(u32* next)
{
    return NextSolid(0, next);
}
RE_HOOK(0x0045A4A0, StaticActor_First);

u32 __fastcall StaticActor_Next(u32* next)
{
    u32 id = *next;
    if (!(id & 0x80000000))
        return 0xffff;
    return NextSolid(id & 0xffff, next);
}
RE_HOOK(0x0045A4F0, StaticActor_Next);

// The boxes of the actor's model in the world, from the cache.
u32 __fastcall StaticActor_GetBoxes(u32 index, const ObstacleBox** out)
{
    StaticActor* s = &g_StaticTable[index];
    StaticShapeCache* cache = g_StaticShapes;
    u16* stamps = cache->stamps;
    u32 slot = s->shapes & 0xff;
    if ((u16)(s->shapes >> 16) == stamps[slot]) {
        *out = &cache->boxes[slot];
        return (u8)(s->shapes >> 8);
    }

    const ModelShape* shapes = s->model->shapes;
    s32 n = 0;
    while (shapes[n].type != 0xff)
        n++;
    u32 start = cache->used;
    if ((s32)(start + n) > (s32)cache->capacity)
        start = 0;
#ifdef RE_FIXES
    cache->used = start;
#endif
    s->shapes = (u32)(stamps[start] + 1) << 16 | (u32)n << 8 | start;
    // Quirk: after a wrap `used` keeps growing, so from then on every model goes to the start.
    g_StaticShapes->used += (u16)n;
    *out = &g_StaticShapes->boxes[start];

    HalMatrix m;
    StaticActor_Matrix(s->model, g_StaticActors[index], &m);
    s32 count = 0;
    ObstacleBox* box = &g_StaticShapes->boxes[start];
    for (const ModelShape* shape = s->model->shapes; shape->type != 0xff; shape++, box++, count++) {
        g_StaticShapes->stamps[start + count]++;
        HalVec3 centre;
        centre.x = hal_Rounded(((long double)shape->max.x + shape->min.x) * 0.5f);
        centre.y = hal_Rounded(((long double)shape->max.y + shape->min.y) * 0.5f);
        centre.z = hal_Rounded(((long double)shape->max.z + shape->min.z) * 0.5f);
        hal_MtxTransformPoint(&m, &centre, &box->center);
        const f32* min = &shape->min.x;
        const f32* max = &shape->max.x;
        f32* half = &box->half.x;
        for (s32 a = 0; a < 3; a++) {
            box->axis[a] = (HalVec3){ m.m[a], m.m[3 + a], m.m[6 + a] };
            long double len = hal_VecNormalize(&box->axis[a]);
            half[a] = hal_Rounded(((long double)max[a] - min[a]) * len * 0.5f);
        }
    }
    return count;
}
RE_HOOK(0x0045A570, StaticActor_GetBoxes);

static inline void ShadeColour(u8* colour, long double k)
{
    for (s32 c = 0; c < 3; c++) {
        s32 v = (s32)(g_ShadeScale * k + (s32)g_ShadeBase[c]);
        colour[c] = (u8)(v > 0xff ? 0xff : v);
    }
}

// The light of a static actor, into its bytes +0x44..+0x47: from the room's colours, or from the slope of the ground.
void __fastcall StaticActor_Shade(LevelActor* actor, const HalVec3* pos, u16 room)
{
    u8* colour = actor->colour;
    if (g_LevelHasRooms) {
        if (room >= g_LevelData->header->numRooms) {
            colour[0] = g_ShadeBase[0];
            colour[1] = g_ShadeBase[1];
            colour[2] = g_ShadeBase[2];
        } else {
            const u8* r = (const u8*)&g_LevelData->rooms[room];   // two colours, at +5 and +8
            for (s32 c = 0; c < 3; c++) {
                s32 v = (r[8 + c] + r[5 + c] + 0x20) * g_ShadeBase[c] / 255;
                colour[c] = (u8)(v > 0xff ? 0xff : v);
            }
        }
        colour[3] = 0xff;
        return;
    }
    long double k = 255.0f;
    if (g_HasGround) {
        CollideHit ground;
        Static_TerrainHeight(&ground, pos->x, pos->z);
        const f32* n = &ground.normal.x;
        const f32* light = &g_Map->lightDir.x;
        k = ((long double)n[2] * light[2] + (long double)n[1] * light[1] + (long double)n[0] * light[0]) * 255.0f;
        if (!(k >= 0.0f))
            k = 0.0f;
    }
    ShadeColour(colour, k);
}
RE_HOOK(0x0045A8E0, StaticActor_Shade);

void __cdecl ScenerySound_InitAll(void)
{
    for (s32 i = 0; i < 16; i++)
        g_ScenerySounds[i].used = 0;
}
RE_HOOK(0x0045AB80, ScenerySound_InitAll);

void __cdecl ScenerySound_FreeAll(void)
{
    ScenerySound* s = g_ScenerySounds;
    for (s32 i = 0; i < 16; i++, s++) {
        if (s->used == 0)
            continue;
        if (s->playing != 0) {
            sndRemoveEmitter(&s->emitter);
            s->playing = 0;
        }
        s->used = 0;
    }
}
RE_HOOK(0x0045ABB0, ScenerySound_FreeAll);

// Starts or stops the sound `handle` (1..16), with its start and stop sounds.
void __fastcall StaticActor_Sound(u16 handle, u8 on)
{
    if (handle == 0)
        return;
    ScenerySound* s = &g_ScenerySounds[handle - 1];
    if (on == s->playing)
        return;
    if (on) {
        Sfx_AddEmitter(&s->emitter, &s->pos, &g_ScenerySoundDir, 0x2c);
        Sfx_PlayAt(&s->pos, 0x37);
    } else {
        sndRemoveEmitter(&s->emitter);
        Sfx_PlayAt(&s->pos, 0x38);
    }
    s->playing = on;
}
RE_HOOK(0x0045ABF0, StaticActor_Sound);

// A free sound's handle, 0 when all 16 are taken.
u32 __cdecl ScenerySound_Alloc(void)
{
    for (u32 i = 0; i < 16; i++) {
        if (g_ScenerySounds[i].used == 0) {
            g_ScenerySounds[i].used = 1;
            return i + 1;
        }
    }
    return 0;
}
RE_HOOK(0x0045B620, ScenerySound_Alloc);

void* __fastcall ScenerySound_Get(u16 handle)
{
    return handle != 0 ? &g_ScenerySounds[handle - 1] : NULL;
}
RE_HOOK(0x0045B670, ScenerySound_Get);

// Takes a wreck's model away.
static inline void HideWreck(StaticActor* s, const LevelActor* a, ModelInst* inst)
{
    s->flags &= 0xe0;
    if (Model_ShowShadow(inst)) {
        s->flags |= STATICF_DRAWN;
        if (((const SceneryActor*)a)->keepSolid != 0)
            s->flags |= STATICF_SOLID;
        ModelGlow_Free(inst);
    }
}

// The destructible scenery (actor type 8): create, draw while a wreck, damage, load.
u32 __fastcall StaticActor_Handler08(u32 index, u16 msg, void* data)
{
    StaticActor* s = &g_StaticTable[index];
    LevelActor* a = g_StaticActors[index];
    const SceneryActor* f = (const SceneryActor*)a;
    switch (msg) {
    case STATICMSG_CREATE: {
        s->flags |= STATICF_DAMAGE;
        u32 ref = ((const SceneryActor*)data)->flagRef;
        u32 condition = 0;
        if (ref != 0 && (ref & 0xffff) != 0xffff)
            condition = (ref & 0xffff0000) == 0x20000 ? (ref & 0x7f) : (ref & 0x7f) + 0x80;
        s->condition = (u8)condition;
        if (a->flags & ACTOR_WRECKED) {
            s->flags &= 0xe0;
            u8 slot = a->unk_49[0];
            if (slot != 0) {
                ModelInst* inst = g_StaticPool->slots[slot - 1].inst;
                if (Model_ShowShadow(inst)) {
                    s->flags |= STATICF_DRAWN;
                    if (f->keepSolid != 0)
                        s->flags |= STATICF_SOLID;
                    ModelGlow_Free(inst);
                }
            }
        }
        // Scenery with a turning texture hums while it stands.
        if (s->model->scrollSet != 2 || s->condition == 0)
            return 1;
        u8 on = !StaticActor_Gone(s->condition);
        u16 handle = *(const u16*)&a->unk_49[1];
        ScenerySound* sound;
        if (handle == 0) {
            u32 h = ScenerySound_Alloc();
            *(u16*)&a->unk_49[1] = (u16)h;
            sound = ScenerySound_Get((u16)h);
            if (sound == NULL)
                return 1;
            sound->playing = !on;
        } else {
            sound = ScenerySound_Get(handle);
            if (sound == NULL)
                return 1;
        }
        sound->pos = a->pos;
        if (sound->playing == on)
            return 1;
        if (on)
            Sfx_AddEmitter(&sound->emitter, &sound->pos, &g_WreckSoundDir, 0x2c);
        else
            sndRemoveEmitter(&sound->emitter);
        sound->playing = on;
        return 1;
    }
    case STATICMSG_DRAW: {
        StaticSlot* slot = &g_StaticPool->slots[a->unk_49[0] - 1];
        long double left = (long double)slot->timer - ((const DrawMsg*)data)->dt;
        slot->timer = hal_Rounded(left);
        if (left > 0.0f)
            return 1;
        HideWreck(s, a, slot->inst);
        return 1;
    }
    case STATICMSG_DAMAGE: {
        DamageMsg* damage = data;
        if (a->value <= 0)
            return 1;
        const ModelDef* def = s->model;
        const f32* min = &def->boxLow.x;
        const f32* max = &def->boxHigh.x;
        long double k = *(const f32*)&def->unk_3c;
        const f32* scale = &a->scale.x;
        f32 sizes[3];
        for (s32 i = 0; i < 3; i++) {
            long double v = __builtin_fabsl((long double)max[i] - min[i]) * scale[i] * k;
            sizes[i] = hal_Rounded(v);
            if (!(v >= 1e-05f))
                sizes[i] = 1e-05f;
        }
        f32 volume = hal_Rounded((long double)sizes[2] * sizes[1] * sizes[0] * 0.001f);
        Fx_Damage_4D8920(damage, def->scrollSet);
        a->value -= damage->damage;
        if (a->value <= 0) {
            s->flags &= ~STATICF_DAMAGE;
            u8 slot = a->unk_49[0];
            if (slot != 0) {
                g_StaticPool->slots[slot - 1].timer = 0.3f;
                s->flags |= STATICF_UPDATE;
            }
            a->flags |= ACTOR_WRECKED;
            if (f->head.condition.script != 0)
                Script_Run((ScriptBlock*)((u8*)a + f->head.condition.script), 0, a, NULL);
            if (f->keepSolid == 0)
                s->flags &= ~STATICF_SOLID;
            if (f->explosion != 3) {
                StaticActor_Explode(&s->pos, &a->pos, hal_Rounded(__builtin_sqrtl(s->radius2)), volume,
                                    (const HalVec3*)sizes, f->explosion, a);
            } else {
                // By a player: the upper bytes of the flag are the message's address, which nobody looks at.
                u32 by = damage->ownerId;
                const u32* players = g_PlayerObjIds;
                u32 flag = (u32)(uintptr_t)damage & 0xffffff00;
                if (by != 0xffff && (by == players[0] || by == players[1]))
                    flag |= 1;
                Fx_Explosion_4A2CF0(&s->pos, (u8)f->explosion, hal_Rounded(__builtin_sqrtl(s->radius2)), s->room,
                                    flag, 0);
            }
            switch (f->explosion) {
            case 0:
                Sfx_PlayAt(&s->pos, 0x32);
                break;
            case 1:
                Sfx_PlayAt(&s->pos, 0x31);
                break;
            case 2:
                Sfx_PlayAt(&s->pos, 0x30);
                break;
            case 3:
                Sfx_PlayAt(&s->pos, 0x7b);
                break;
            }
            if (Unk_4E63A0_InSet(a))
                Cutscene_StartIntro(a);
        }
        if (s->model->scrollSet == 2)
            damage->sound = 0x72;
        return 1;
    }
    case STATICMSG_LOAD:
        Actor_LoadCraftModel(Actor_Model(data));
        break;
    }
    return 0;
}
RE_HOOK(0x0045AC90, StaticActor_Handler08);

static inline s32 Clamp(s32 v, s32 low, s32 high)
{
    return v <= low ? low : v >= high ? high : v;
}

// The explosion of destroyed scenery: debris, a shockwave for large ones and fire.
void __fastcall StaticActor_Explode(const HalVec3* pos, const HalVec3* origin, f32 size, f32 volume,
                                    const HalVec3* sizes, u32 kind, LevelActor* actor)
{
    (void)kind;
    if (volume > 3.0f)
        volume = 3.0f;
    s32 n = Clamp((s32)((long double)volume * 12.0f), 2, 12);
    s32 m = Clamp((s32)((long double)volume * 18.0f), 4, 22);
    long double v = (long double)volume * 0.03f;
    f32 low = hal_Rounded(v);
    if (!(v > 0.02f))
        low = 0.02f;
    else if (!(low < 0.06f))
        low = 0.06f;
    v = (long double)volume * 0.06f;
    f32 high = hal_Rounded(v);
    if (!(v > 0.04f))
        high = 0.04f;
    else if (!(high < 0.1f))
        high = 0.1f;
    Sfx_Unk_4DA8E0(pos, n, hal_Rounded((long double)size * 0.9f), m, low, high);

    if (volume > 1.0f) {
        SfxTransform t;
        HalVec3 mid;
        mid.x = hal_Rounded(((long double)pos->x + origin->x) * 0.5f);
        mid.y = hal_Rounded(((long double)pos->y + origin->y) * 0.5f);
        mid.z = hal_Rounded(((long double)pos->z + origin->z) * 0.5f);
        Frame_SetRotation(&t.frame, actor->euler.x, actor->euler.y, actor->euler.z);
        t.scale = *sizes;
        t.frame.pos = mid;
        Sfx_SpawnShockwave(0x8002, &t, NULL, 0.6f, 0.82f, 0.8f);
    }

    if (volume > 1.8f)
        volume = 1.8f;
    if (g_LevelHasRooms)
        volume = hal_Rounded((long double)volume * 4.0f);
    s32 sparks = Clamp((s32)((long double)volume * 8.0f), 3, 14);
    s32 count = Clamp((s32)((long double)volume * 16.0f), 5, 22);
    f32 range = hal_Rounded((long double)volume * 1.6f);
    f32 start = hal_Rounded((long double)volume * 0.6f);
    long double life = (long double)volume * 10.0f;
    if (!(life > 8.0f))
        volume = 8.0f;
    else if (life < 20.0f)
        volume = hal_Rounded(life);
    else
        volume = 20.0f;
    Sfx_Unk_4DAA00(origin, sparks, hal_Rounded((long double)size * 0.6f), count, 5.0f, 2.0f, range, start, 1.0f, 1.0f,
                   volume, hal_Rounded((long double)volume * 0.1f), 5, 0x32, 0xffff);
}
RE_HOOK(0x0045B230, StaticActor_Explode);
