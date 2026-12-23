// Dynamic lights: the lights of one frame, the glowing entries that feed them, and the lighting of models.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/fx_misc.h"
#include "main/light_set.h"
#include "main/frame_step.h"

RE_VAR(0x0055B618, LightSet* P32, g_LightSet);
RE_VAR_DEF(0x0055B618, 4, LightSet* P32, g_LightSet);
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_Terrain           RE_GLOBAL(0x00543120, const u8* P32)
RE_VAR(0x00544914, const u8* P32, g_LevelData);
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)
#define g_GameConfig g_PlayerCraft[0]
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
RE_VAR(0x0054CA94, const u8* P32, g_WeaponLightsPal);
#define g_LevelSun          RE_ARRAY(0x0052BB00, f32)         // [level]
#define g_FlickerFirst      RE_ARRAY(0x0052BBB0, u8)          // [kind]
#define g_BlastFirst        RE_ARRAY(0x0052BBC0, u8)          // [kind]
#define g_Unk532d6c         RE_GLOBAL(0x00532D6C, u8)
#define g_LightMark         RE_GLOBAL(0x00532D6D, u8)
#define g_ShadeScale        RE_GLOBAL(0x00521BBC, f32)
#define g_ShadeBase         RE_ARRAY(0x00521BC0, u8)          // [3]

void __fastcall Terrain_AddLight(const GroundLight* light);
// ghidra: off
RE_FUNC(0x00472FA0, x87_ret, __thiscall, Terrain_Probe, (void* hit, f32 x, f32 z));
// ghidra: on
RE_FUNC(0x0045A8E0, void, __fastcall, Shade_Sample, (u8* shade, const HalVec3* pos, u16 sector));

static f32 Min1(long double v)
{
    return v < 1.0f ? (f32)v : 1.0f;
}

LightSet* __cdecl LightSet_Create(void)
{
    LightSet* set = gsys_malloc(sizeof(LightSet), 0);
    memset(set, 0, sizeof(LightSet));
    for (int i = 0; i < 7; i++)
        ((HalLight*)((u8*)set + 0x450))[i].type = 4;
    set->sentinel.type = 0;
    set->sentinel.color = (HalVec3){ 1.0f, 1.0f, 1.0f };
    set->ambient.type = 0;
    f32 sun = Min1(g_LevelSun[g_StartLevel]);
    set->ambient.color = (HalVec3){ sun, sun, sun };
    set->sun.type = 1;
    set->sun.color = (HalVec3){ 1.0f, 1.0f, 1.0f };
    set->sun.dir = (HalVec3){ 1.0f, 1.0f, 1.0f };
    hal_VecNormalize(&set->sun.dir);
    set->ambient.next = &set->sun;
    set->sun.next = NULL;
    for (u32 i = 0; i < LIGHTSET_ENTRIES; i++) {
        set->entries[i].prev = i != 0 ? &set->entries[(s32)(i - 1)] : NULL;
        set->entries[i].next = i < LIGHTSET_ENTRIES - 1 ? &set->entries[i + 1] : NULL;
    }
    for (int i = 0; i < 30; i++)
        ((HalLight*)((u8*)set + 0x450))[i].type = 4;
    set->numCopies = 0;
    set->freeList = &set->entries[0];
    set->used = NULL;
    g_Unk532d6c = 1;
    g_LightMark = 0xCD;
    return set;
}
RE_HOOK(0x004E4030, LightSet_Create);

// Takes the records that are in view and makes lights of the first six, lights on the ground of the first twenty.
// Returns the lights for the view.
HalLight* __fastcall LightSet_Update(LightSet* set, const ModelView* view)
{
    LightSeen seen[LIGHTSET_RECORDS];
    s32 n = 0;
    for (s32 i = 0; i < set->count; i++) {
        LightRecord* r = &set->records[i];
        if (LightRecord_InView(r, &seen[n], view)) {
            seen[n].unk_06 = 1;
            seen[n].index = (s8)i;
            n++;
        } else {
            r->state->culled = 1;
            r->state->unk_02 = 0;
        }
    }
    if (g_HasGround) {
        s32 m = n >= 20 ? 20 : n;
        for (s32 j = 0; j < m; j++) {
            const LightRecord* r = &set->records[seen[j].index];
            GroundLight* g = &set->ground[j];
            g->pos = r->pos;
            g->radius = (f32)((long double)r->range * 5.0f * r->ground);
            g->rgb[0] = r->rgb[0];
            g->rgb[1] = r->rgb[1];
            g->rgb[2] = r->rgb[2];
            Terrain_AddLight(g);
        }
    }
    if (n >= 7)
        n = 6;
    set->more = NULL;
    if (n == 0) {
        set->sentinel.next = NULL;
    } else {
        for (s32 j = 0; j < n; j++) {
            const LightRecord* r = &set->records[seen[j].index];
            HalLight* l = &set->near[j];
            l->next = l + 1;
            l->pos = r->pos;
            l->range = r->range;
            l->color.x = Min1((long double)r->rgb[0] * 0.003921569f);
            l->color.y = Min1((long double)r->rgb[1] * 0.003921569f);
            l->color.z = Min1((long double)r->rgb[2] * 0.003921569f);
        }
        set->sentinel.next = &set->near[0];
        set->near[n - 1].next = NULL;
        if (n > 4) {
            set->near[3].next = NULL;
            set->more = &set->near[4];
        }
    }
    set->numNear = (u16)n;
    return &set->sentinel;
}
RE_HOOK(0x004E4250, LightSet_Update);

void __fastcall LightSet_Add(LightSet* set, LightState* state, const HalVec3* pos, f32 range, const u8* rgb, f32 ground)
{
    long double r = range;
    if (g_StartLevel == 0x14)
        r *= 5.0f;
    s32 n = set->count;
    if (n < LIGHTSET_RECORDS) {
        LightRecord* rec = &set->records[n];
        rec->pos = *pos;
        rec->rgb[0] = rgb[0];
        rec->rgb[1] = rgb[1];
        rec->rgb[2] = rgb[2];
        rec->state = state;
        rec->range = (f32)r;
        state->mark = g_LightMark;
        rec->ground = ground;
        set->count++;
    }
}
RE_HOOK(0x004E45B0, LightSet_Add);

// Whether any light of the frame reaches the sprite.
u8 __fastcall LightSet_Touches(const HalSprite* sprite)
{
    const LightSet* set = g_LightSet;
    s32 n = set->count;
    if (n <= 0)
        return 0;
    const u8* s = (const u8*)sprite;
    f32 x = hal_Rounded((long double)*(const s16*)(s + 0x24) * 0.00390625f);
    f32 y = hal_Rounded((long double)*(const s16*)(s + 0x26) * 0.00390625f);
    f32 z = hal_Rounded((long double)*(const s16*)(s + 0x28) * 0.00390625f);
    long double radius = (long double)*(const s16*)(s + 0x22) * 0.005859375f;
    f32 r2 = hal_Rounded(radius * radius);
    const u8* ground = *(const u8* P32 const*)g_LevelData;
    for (s32 i = 0; i < n; i++) {
        const LightRecord* r = &set->records[i];
        long double lx = (long double)r->pos.x * (double)0.1f + *(const f32*)(ground + 0x40);
        f32 ly = hal_Rounded((long double)r->pos.z * (double)0.1f + *(const f32*)(ground + 0x44));
        f32 lz = hal_Rounded(*(const f32*)(ground + 0x48) - (long double)r->pos.y * (double)0.1f);
        long double dx = x - lx, dy = (long double)y - ly, dz = (long double)z - lz;
        if ((long double)r->range * r->range + r2 > dz * dz + dy * dy + dx * dx)
            return 1;
    }
    return 0;
}
RE_HOOK(0x004E4650, LightSet_Touches);

static int Behind(const f32* plane, const HalVec3* p, f32 range)
{
    long double d = (long double)p->z * plane[2] + (long double)p->y * plane[1] + (long double)p->x * plane[0];
    return d + plane[3] + range < 0.0f;
}

u8 __fastcall LightRecord_InView(const LightRecord* r, LightSeen* seen, const ModelView* view)
{
    const ModelCamera* cam = view->camera;
    HalVec3 p = r->pos;
    f32 range = r->range;
    if (Behind(cam->planes[4], &p, range))
        return 0;
    const f32* n = cam->planes[4];
    long double d = ((long double)cam->pos.z - p.z) * n[2] + ((long double)cam->pos.x - p.x) * n[0] +
                    ((long double)cam->pos.y - p.y) * n[1];
    if (d + range < 0.0f)
        return 0;
    if (Behind(cam->planes[3], &p, range) || Behind(cam->planes[1], &p, range) || Behind(cam->planes[0], &p, range) ||
        Behind(cam->planes[2], &p, range))
        return 0;
    seen->inView = 1;
    long double dz = (long double)p.z - cam->pos.z;
    long double dy = (long double)p.y - cam->pos.y;
    long double dx = (long double)p.x - cam->pos.x;
    seen->dist2 = (f32)(dx * dx + dy * dy + dz * dz);
    return 1;
}
RE_HOOK(0x004E47B0, LightRecord_InView);

LightEntry* __cdecl LightSet_AllocEntry(void)
{
    LightSet* set = g_LightSet;
    LightEntry* e = set->freeList;
    if (e != NULL) {
        set->freeList = e->next;
        if (g_LightSet->freeList != NULL)
            g_LightSet->freeList->prev = NULL;
    }
    return e;
}
RE_HOOK(0x004E49D0, LightSet_AllocEntry);

static LightEntry* NewEntry(const HalVec3* pos, u32 flags)
{
    LightEntry* e = LightSet_AllocEntry();
    if (e != NULL) {
        e->flags = flags;
        e->pos = *pos;
    }
    return e;
}

static void LinkEntry(LightEntry* e)
{
    Unk_4E4590_Clear(&e->state.culled);
    e->state.unk_02 = 0xFF;
    e->state.unk_03 = 1;
    e->state.mark = g_LightMark;
    Unk_4E4A20_Link((u8*)e);
}

static u8 AddColoured(const HalVec3* pos, const u32* rgb, f32 range, u32 owner, u32 flags, f32 ground)
{
    LightEntry* e = NewEntry(pos, flags);
    if (e == NULL)
        return 0;
    *(u32*)e->colour.rgb = *rgb;
    e->range = range;
    e->owner = owner;
    e->ground = ground;
    e->bright = g_LevelHasRooms ? 0.3f : 1.0f;
    LinkEntry(e);
    return 1;
}

u8 __fastcall LightSet_AddSteady(const HalVec3* pos, const u32* rgb, f32 range, u32 owner, u32 flags, f32 ground)
{
    return AddColoured(pos, rgb, range, owner, (flags & ~0xFF) | (u8)(flags | LIGHTE_USED), ground);
}
RE_HOOK(0x004E4AF0, LightSet_AddSteady);

u8 __fastcall LightSet_AddAttached(const HalVec3* pos, const u32* rgb, f32 range, u32 owner, u32 flags, f32 ground)
{
    return AddColoured(pos, rgb, range, owner, flags | LIGHTE_USED | LIGHTE_OWNED, ground);
}
RE_HOOK(0x004E4E80, LightSet_AddAttached);

static void Animate(LightEntry* e, u8 first, u8 end, f32 frame, f32 speed, f32 ground, f32 bright)
{
    e->colour.palette = g_WeaponLightsPal;
    e->first = first;
    e->end = end;
    e->frame = frame;
    e->speed = speed;
    e->ground = ground;
    e->bright = bright;
}

u8 __fastcall LightSet_AddFlicker(const HalVec3* pos, u32 kind, f32 range, f32 speed, u32 owner, u32 flags,
                                  f32 ground)
{
    LightEntry* e = NewEntry(pos, flags | LIGHTE_USED | LIGHTE_ANIM);
    if (e == NULL)
        return 0;
    u8 first = g_FlickerFirst[kind];
    e->range = range;
    e->owner = owner;
    Animate(e, first, (u8)(first + 0x10), (f32)first, speed, ground, g_LevelHasRooms ? 0.1f : 1.0f);
    LinkEntry(e);
    return 1;
}
RE_HOOK(0x004E4BC0, LightSet_AddFlicker);

u8 __fastcall LightSet_AddBlast(const HalVec3* pos, u32 kind, f32 range, f32 speed, u32 flags, f32 ground)
{
    LightEntry* e = NewEntry(pos, flags | LIGHTE_USED | LIGHTE_ANIM);
    if (e == NULL)
        return 0;
    u8 first = g_BlastFirst[kind];
    e->owner = 0xFFFF;
    e->range = range;
    Animate(e, first, (u8)(first + 0x10), (f32)first, speed, ground, g_LevelHasRooms ? 0.1f : 1.0f);
    LinkEntry(e);
    return 1;
}
RE_HOOK(0x004E4CB0, LightSet_AddBlast);

u8 __fastcall LightSet_AddFlash(const HalVec3* pos, u32 flags, f32 range, f32 speed, f32 ground)
{
    LightEntry* e = NewEntry(pos, flags | LIGHTE_USED | LIGHTE_ANIM);
    if (e == NULL)
        return 0;
    e->owner = 0xFFFF;
    e->range = range;
    Animate(e, 0, 0x10, 0.0f, speed, ground, g_LevelHasRooms ? 0.3f : 1.0f);
    LinkEntry(e);
    return 1;
}
RE_HOOK(0x004E4DA0, LightSet_AddFlash);

void __fastcall LightSet_Remove(LightEntry* e)
{
    e->flags = 0;
    if (e->prev != NULL)
        e->prev->next = e->next;
    else
        g_LightSet->used = e->next;
    if (e->next != NULL)
        e->next->prev = e->prev;
    if (g_LightSet->freeList != NULL)
        g_LightSet->freeList->prev = e;
    e->next = g_LightSet->freeList;
    g_LightSet->freeList = e;
    g_LightSet->numEntries--;
}
RE_HOOK(0x004E4F50, LightSet_Remove);

void __fastcall LightSet_RemoveOwned(u32 owner)
{
    for (LightEntry* e = g_LightSet->used; e != NULL; e = e->next) {
        if ((e->flags & LIGHTE_USED) && (e->flags & LIGHTE_OWNED) && e->owner == owner) {
            LightSet_Remove(e);
            return;
        }
    }
}
RE_HOOK(0x004E4FE0, LightSet_RemoveOwned);

// Moves and colours the entries, and adds each as a light of this frame.
void __stdcall LightSet_Animate(f32 dt)
{
    if (g_LightSet == NULL || g_LightSet->numEntries == 0)
        return;
    g_LightSet->numCopies = 0;
    LightEntry* e = g_LightSet->used;
    while (e != NULL) {
        LightEntry* next = e->next;
        u8 dead = 0;
        u32 flags = e->flags;
#ifdef RE_FIXES
        if (!(flags & LIGHTE_USED)) {
            e = next;
            continue;
        }
#else
        if (!(flags & LIGHTE_USED))
            continue;   // Quirk: would never end; every entry in the list is used
#endif
        if (!(flags & LIGHTE_OWNED) && e->owner != 0xFFFF) {
            GameObj* obj = Obj_Get(e->owner);
            if (obj != NULL) {
                e->pos = obj->frame->pos;
            } else if (!(e->flags & LIGHTE_ANIM)) {
                dead = 1;
            } else {
                flags = e->flags;
                e->owner = 0xFFFF;
                e->flags = flags & ~(u32)LIGHTE_LOOP;
            }
        }
        u8 rgb[4];
        if (e->flags & LIGHTE_ANIM) {
            long double step = (long double)dt * e->speed;
            if (!(step > 1.0f))
                step = 1.0f;
            long double t = step + e->frame;
            e->frame = (f32)t;
            u32 frame = (u32)(s64)t;
            if (frame >= e->end) {
                if (!(e->flags & LIGHTE_LOOP)) {
                    LightSet_Remove(e);
                    e = next;
                    continue;
                }
                long double back = (long double)e->frame - frame + (s32)e->first;
                e->frame = (f32)back;
                frame = (u32)(s64)back;
            }
            const u8* c = e->colour.palette + frame * 4;
            for (int i = 0; i < 3; i++)
                rgb[i] = (u8)(s32)((long double)c[i] * e->bright);
        } else {
            for (int i = 0; i < 3; i++)
                rgb[i] = (u8)(s32)((long double)e->colour.rgb[i] * e->bright);
        }
        LightSet_Add(g_LightSet, &e->state, &e->pos, e->range, rgb, e->ground);
        if (dead || (e->flags & LIGHTE_ONCE))
            LightSet_Remove(e);
        e = next;
    }
}
RE_HOOK(0x004E5020, LightSet_Animate);

// The colour a model takes from where it stands: the room's light, or the sun on the ground below.
void __fastcall Light_RoomColour(const u8* room, u8* rgb, const HalVec3* pos)
{
    if (!g_LevelHasRooms) {
        long double shade = 255.0f;
        if (g_HasGround && pos != NULL) {
            struct {
                u8 unk_00[0x10];
                HalVec3 normal;
                u8 unk_1c[0x18];
            } hit;                                  // a WorldHit
            Terrain_Probe(&hit, pos->x, pos->z);
            const f32* sun = (const f32*)(g_Terrain + 0x34);
            shade = ((long double)hit.normal.z * sun[2] + (long double)hit.normal.y * sun[1] +
                     (long double)hit.normal.x * sun[0]) * 255.0f;
            if (shade < 0.0f)
                shade = 0.0f;
        }
        for (int i = 0; i < 3; i++) {
            u32 v = (u32)(s64)((long double)g_ShadeScale * shade + (s32)g_ShadeBase[i]);
            rgb[i] = v > 0xFF ? 0xFF : (u8)v;
        }
    } else if (room == NULL) {
        const LightSet* set = g_LightSet;
        rgb[0] = (u8)(s32)((long double)set->ambient.color.x * 255.0f);
        rgb[1] = (u8)(s32)((long double)set->ambient.color.y * 255.0f);
        rgb[2] = (u8)(s32)((long double)set->ambient.color.z * 255.0f);
    } else {
        for (int i = 0; i < 3; i++) {
            s32 v = room[8 + i] + room[5 + i] + 0x20;
            rgb[i] = v >= 0xFF ? 0xFF : (u8)v;
        }
    }
}
RE_HOOK(0x004E5280, Light_RoomColour);

// Moves a model's colour toward that of its surroundings, at `dt` of the range per call; 0 = at once. Returns whether
// its objects changed.
u8 __fastcall Model_UpdateColour(ModelInst* inst, u8* rgb, f32 dt, const HalVec3* pos, u8* shade)
{
    if (dt != 0.0f && !g_LevelHasRooms) {
        if (shade != NULL) {
            rgb[0] = shade[0x44];
            rgb[1] = shade[0x45];
            rgb[2] = shade[0x46];
        }
        return 0;
    }
    u8 col[3];
    if (inst->def->flags & MODELF_NORMALS) {
        col[0] = col[1] = col[2] = 0xFF;
    } else if (shade != NULL && pos != NULL) {
        Shade_Sample(shade, pos, 0xFFFF);
        col[0] = shade[0x44];
        col[1] = shade[0x45];
        col[2] = shade[0x46];
    } else {
        const u8* room = NULL;
        if (g_LevelHasRooms) {
            u16 r = inst->unk_0e;
            const u8* level = *(const u8* P32 const*)g_LevelData;
            if (r < *(const u16*)(level + 0x14))
                room = *(const u8* P32 const*)(g_LevelData + 0x10) + r * 0x40;
        }
        Light_RoomColour(room, col, pos);
        if (shade != NULL) {
            shade[0x44] = col[0];
            shade[0x45] = col[1];
            shade[0x46] = col[2];
        }
    }
    if (dt > 0.0f) {
        u8 cur[3] = { rgb[0], rgb[1], rgb[2] };
        u8 changed = 0;
        for (int i = 0; i < 3; i++) {
            if (col[i] == cur[i])
                continue;
#ifdef RE_ENHANCEMENTS
            long double step = Frame_Count((s32)(255.0f / FRAME_RATE), dt * FRAME_RATE);
#else
            long double step = (long double)dt * 255.0f;
#endif
            f32 d = fabsf((f32)(col[i] - cur[i]));
            if (!(step <= d))
                step = d;
            if (col[i] < cur[i])
                step *= -1.0f;
            cur[i] = (u8)(cur[i] + (u8)(s32)step);
            changed = 1;
        }
        if (!changed)
            return 0;
        col[0] = cur[0];
        col[1] = cur[1];
        col[2] = cur[2];
    }
    rgb[0] = col[0];
    rgb[1] = col[1];
    rgb[2] = col[2];
    u32 n = inst->def->skeleton->numNodes;
    for (u32 i = 0; i < n; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            ((u8*)&o->unk_14)[0] = col[0];
            ((u8*)&o->unk_14)[1] = col[1];
            ((u8*)&o->unk_14)[2] = col[2];
        }
    }
    return 1;
}
RE_HOOK(0x004E54F0, Model_UpdateColour);

// Switches a model between the lights of its objects and a flat colour.
void __fastcall Model_SetLit(ModelInst* inst, u8 lit)
{
    if (inst->def->flags & MODELF_NORMALS)
        return;
    u32 set = lit ? 5 : 0x809;
    u32 keepFlags = lit ? 0xFFEFFFFF : 0xFFFFFFFF;
    u32 keepRender = lit ? 0xFFFFF7F7 : 0xFFFFFFFB;
    s32 n = inst->def->skeleton->numNodes;
    for (s32 i = 0; i < n; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            o->flags &= keepFlags;
            o->renderFlags = (o->renderFlags & keepRender) | set;
        }
    }
}
RE_HOOK(0x004E5860, Model_SetLit);

static void CopyLights(const HalLight* l, const f32* sphere, HalLight* P32* head, u32* used)
{
    for (; l != NULL; l = l->next) {
        LightSet* set = g_LightSet;
        u32 n = set->numCopies;
        if (n >= LIGHTSET_COPIES || *used >= 3)
            return;
        long double dx = (long double)sphere[0] - l->pos.x;
        long double dy = (long double)sphere[1] - l->pos.y;
        long double dz = (long double)sphere[2] - l->pos.z;
        if ((long double)l->range * l->range + sphere[3] < dz * dz + dy * dy + dx * dx)
            continue;
        set->numCopies = n + 1;
        HalLight* c = &set->copies[n];
        (*used)++;
        *c = *l;
        c->next = *head;
        *head = c;
    }
}

// Gives the objects of a model up to three of the lights in view that reach it, and the level's two.
u8 __fastcall Model_AttachLights(ModelInst* inst)
{
    const f32* s = Model_GetBoundingSphere(inst);
    f32 sphere[4] = { s[0], s[1], s[2], s[3] };
    LightSet* set = g_LightSet;
    HalLight* P32 head = &set->ambient;
    u32 used = 0;
    if (set->sentinel.next != NULL && set->numCopies < LIGHTSET_COPIES) {
        CopyLights(set->sentinel.next, sphere, &head, &used);
        CopyLights(g_LightSet->more, sphere, &head, &used);
    }
    s32 n = inst->def->skeleton->numNodes;
    for (s32 i = 0; i < n; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            o->lights = head;
            o->renderFlags = (o->renderFlags & ~8u) | 0x804;
        }
    }
    return 1;
}
RE_HOOK(0x004E5900, Model_AttachLights);

static const HalObject* FirstObject(const ModelInst* inst)
{
    s32 n = inst->def->skeleton->numNodes;
    for (s32 i = 0; i < n; i++) {
        if (inst->nodes[i].draw.objects != NULL)
            return inst->nodes[i].draw.objects;
    }
    return NULL;
}

// Lights a model if an entry reaches it, else colours it flat. Returns whether one does.
u8 __fastcall Model_UpdateLights(ModelInst* inst, u8 force)
{
    if (inst->def->flags & MODELF_NORMALS) {
        Model_AttachLights(inst);
        return 1;
    }
    if (g_LightSet != NULL && g_LightSet->numEntries != 0) {
        const f32* s = Model_GetBoundingSphere(inst);
        f32 sphere[4] = { s[0], s[1], s[2], s[3] };
        u8 found = 0;
        for (u32 i = 0; i < LIGHTSET_ENTRIES; i++) {
            const LightEntry* e = &g_LightSet->entries[i];
            if (!(e->flags & LIGHTE_USED))
                continue;
            long double dx = (long double)sphere[0] - e->pos.x;
            long double dy = (long double)sphere[1] - e->pos.y;
            long double dz = (long double)sphere[2] - e->pos.z;
            if ((long double)e->range * e->range + sphere[3] < dz * dz + dy * dy + dx * dx)
                continue;
            found = 1;
            break;
        }
        const HalObject* o = FirstObject(inst);
        u8 flat = o != NULL ? (o->renderFlags >> 11) & 1 : 0;
        if (found) {
            if (flat || force)
                Model_SetLit(inst, 1);
        } else if (!flat || force) {
            Model_SetLit(inst, 0);
        }
        return found;
    }
    const HalObject* o = FirstObject(inst);
    if (o == NULL || !((o->renderFlags >> 11) & 1) || force)
        Model_SetLit(inst, 0);
    return 0;
}
RE_HOOK(0x004E5B30, Model_UpdateLights);

// The two lights of the player's craft, and up to three from the lights in view.
void __stdcall Craft_UpdateLighting(f32 dt)
{
    LightSet* set = g_LightSet;
    u8* craft = *(u8* P32*)(g_GameConfig + 0x6C);
    const u8* room = NULL;
    if (g_LevelHasRooms) {
        u16 r = *(const u16*)(*(const u8* P32 const*)(craft + 0x30) + 0xE);
        const u8* level = *(const u8* P32 const*)g_LevelData;
        if (r < *(const u16*)(level + 0x14))
            room = *(const u8* P32 const*)(g_LevelData + 0x10) + r * 0x40;
    }
    HalVec3 pos = *(const HalVec3*)craft;
    if (g_LevelHasRooms && room != NULL) {
        const f32* in = (const f32*)(craft + 0x16C);
        for (int i = 0; i < 3; i++) {
            long double v = (long double)in[i] * 0.8f;
            ((f32*)(craft + 0x1E0))[i] = Min1(v);
        }
        for (int i = 0; i < 3; i++)
            ((f32*)(craft + 0x19C))[i] = Min1(in[i]);
        if (g_LevelHasRooms) {
            HalVec3 dir;
            if (room[1] & 4) {
                dir.x = hal_Rounded((long double)*(const s16*)(room + 0x30) * 0.00390625f - pos.x);
                dir.y = hal_Rounded((long double)hal_Rounded((long double)*(const s16*)(room + 0x32) * 0.00390625f) -
                                    pos.y);
                dir.z = hal_Rounded((long double)hal_Rounded((long double)*(const s16*)(room + 0x34) * 0.00390625f) -
                                    pos.z);
            } else {
                dir.x = hal_Rounded((long double)*(const s16*)(room + 0x24) * 0.00390625f - pos.x);
                dir.y = 0.0f;
                dir.z = hal_Rounded((long double)hal_Rounded((long double)*(const s16*)(room + 0x26) * 0.00390625f) -
                                    pos.z);
                hal_VecNormalize(&dir);
                dir.y = -1.0f;
            }
            hal_VecNormalize(&dir);
            f32* smooth = (f32*)(craft + 0x190);
            long double dx = (long double)dir.x - smooth[0];
            f32 dy = hal_Rounded((long double)dir.y - smooth[1]);
            f32 dz = hal_Rounded((long double)dir.z - smooth[2]);
            long double k = (long double)dt * 1.5f;
            f32 kf = hal_Rounded(k);
            dx = k * dx;
            dy = hal_Rounded((long double)kf * dy);
            dz = hal_Rounded((long double)kf * dz);
            smooth[0] = (f32)(dx + smooth[0]);
            smooth[1] = (f32)((long double)dy + smooth[1]);
            smooth[2] = (f32)((long double)dz + smooth[2]);
        }
    }

    u32 used = 0;
    HalLight* lights = (HalLight*)(craft + 0x200);
    f32 best = 0.0f;
    for (u32 i = 0; i < set->numNear; i++) {
        const HalLight* src = &set->near[i];
        HalVec3 dir;
        dir.x = src->pos.x - pos.x;
        dir.y = src->pos.y - pos.y;
        dir.z = hal_Rounded((long double)src->pos.z - pos.z);
        dir.x = dir.x * -1.0f;
        dir.y = dir.y * -1.0f;
        dir.z = dir.z * -1.0f;
        long double far = hal_VecNormalize(&dir) * 0.02f;
        f32 f = hal_Rounded(far);
        if (far > 0.8)
            continue;
        long double k = f < 0.25f ? 1.0f : 1.0f - ((long double)f - 0.25f) * 1.8181818f;
        if (g_LevelHasRooms)
            k += k;
        if (k > best)
            best = (f32)k;
        HalLight* l = &lights[used];
        l->next = l + 1;
        l->dir = dir;
        l->color.x = Min1(k * src->color.x);
        l->color.y = Min1(k * src->color.y);
        l->color.z = Min1(k * src->color.z);
        if (++used >= 3)
            break;
    }
    *(HalLight* P32*)(craft + 0x178) = used != 0 ? lights : NULL;
    if (used != 0)
        lights[(s32)(used - 1)].next = NULL;
}
RE_HOOK(0x004E5D30, Craft_UpdateLighting);
