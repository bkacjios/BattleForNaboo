// Which level actors exist: those near the viewer.
//
// L3d_Load leaves the records of the actor table waiting, either in the cell of a grid laid over the level or, when
// their condition says so, in a list that is watched wherever they are. Spawn_Update creates the objects of the records
// in range whose condition holds. An object that goes out of range puts its record back (Actor_Despawn,
// Actor_Requeue). Static actors are never in the lists; a flag byte per object hides and shows them.
#include "world/l3d_local.h"
#include "world/l3d.h"

#include <string.h>

RE_VAR_DEF(0x0054C504, 4, SpawnGrid* P32, g_SpawnGrid);
RE_VAR_DEF(0x0054C528, 4, SpawnNode* P32, g_SpawnNodes);

RE_FUNC(0x0042F6C0, ObjId, __fastcall, List_Insert, (ObjId list, void* obj));
RE_FUNC(0x00431B60, u8*, __fastcall, Model_CreateInst, (const char* name, u32 flags));
RE_FUNC(0x00432430, void, __fastcall, Model_Unk_432430, (u8* inst));
RE_FUNC(0x00432D10, void, __fastcall, Model_Draw_432D10, (void* view, u8* inst, u32 a, f32 scale, u32 b));
RE_FUNC(0x0044C840, const HalVec3*, __fastcall, World_Unk_44C840, (u32 player));

#define g_SceneryList_5430D0 RE_GLOBAL(0x005430D0, ObjId)

// Takes a node off the free list. Quirk: no check for an empty list.
static u16 Node_Alloc(void)
{
    u16 n = g_SpawnFreeHead;
    u16 next = g_SpawnNodes[n].next;
    g_SpawnFreeHead = next;
    if (next != 0xffff)
        g_SpawnNodes[next].prev = 0xffff;
    return n;
}

static void Node_Push(u16* head, u16 n, LevelActor* actor)
{
    g_SpawnNodes[n].next = *head;
    if (*head != 0xffff)
        g_SpawnNodes[*head].prev = n;
    *head = n;
    g_SpawnNodes[n].prev = 0xffff;
    g_SpawnNodes[n].actor = actor;
}

static void Node_Unlink(u16* head, u16 n)
{
    u16 prev = g_SpawnNodes[n].prev;
    if (prev != 0xffff)
        g_SpawnNodes[prev].next = g_SpawnNodes[n].next;
    else
        *head = g_SpawnNodes[n].next;
    u16 next = g_SpawnNodes[n].next;
    if (next != 0xffff)
        g_SpawnNodes[next].prev = g_SpawnNodes[n].prev;
}

// Quirk: only Spawn_Update links the old head of the free list back to the node; Actor_Despawn does not.
static void Node_Free(u16 n, bool linkBack)
{
    if (linkBack && g_SpawnFreeHead != 0xffff)
        g_SpawnNodes[g_SpawnFreeHead].prev = n;
    g_SpawnNodes[n].next = g_SpawnFreeHead;
    g_SpawnNodes[n].prev = 0xffff;
    g_SpawnFreeHead = n;
}

static s32 ClampCell(s32 i, u16 size)
{
    if (i < 0)
        return 0;
    return i < size ? i : size - 1;
}

static s32 Cell(long double offset, f32 cellsPerUnit, u16 size)
{
    return ClampCell((s32)(offset * cellsPerUnit), size);
}

void __fastcall Spawn_AddToGrid(LevelActor* actor)
{
    SpawnGrid* g = g_SpawnGrid;
    if (actor->flags & ACTOR_WAITING)
        return;
    actor->flags |= ACTOR_WAITING;
    s32 x = (s32)(((long double)actor->pos.x - g->minX) * g->cellsPerUnit);
    s32 z = (s32)(((long double)actor->pos.z - g->minZ) * g->cellsPerUnit);
    x = ClampCell(x, g->width);
    z = ClampCell(z, g->height);
    s32 cell = g->width * z + x;
    u16 n = Node_Alloc();
    Node_Push(&g->cells[cell], n, actor);
    g_SpawnWaiting++;
}
RE_HOOK(0x00482D20, Spawn_AddToGrid);

// Sets the range of the level, builds the grid over the actors and puts every one of them in its place.
void __cdecl Spawn_Init(void)
{
    g_SpawnWaiting = 0;
    g_SpawnedCount = 0;
    g_SpawnRange = g_LevelHasRooms ? 80.0f : 800.0f;
    if (g_StartLevel == 0x10)
        g_SpawnRange = 1300.0f;
    else if (g_StartLevel == 6)
        g_SpawnRange = 1200.0f;
    else if (g_StartLevel == 0xd)
        g_SpawnRange = 600.0f;
    g_SpawnRangeSq_54C4B0 = g_SpawnRange * g_SpawnRange;
    long double far = (long double)g_SpawnRange * 1.2f;
    f32 farStored = F32(far);
    g_SpawnFar_54C4FC = farStored;
    g_SpawnFarSq = (f32)(far * farStored);

    LevelFile* f = g_Level;
    f32 minX = f->actors[0]->pos.x, maxX = minX;
    f32 minZ = f->actors[0]->pos.z;
    f32 maxZ = minZ;
    for (u32 i = 1; i < f->numActors; i++) {
        const HalVec3* p = &f->actors[i]->pos;
        if (!(p->x >= minX))
            minX = p->x;
        else if (p->x > maxX)
            maxX = p->x;
        if (!(p->z >= minZ))
            minZ = p->z;
        else if (!(maxZ >= p->z))
            maxZ = p->z;
    }

    // About 5000 cells.
    long double dz = (long double)maxZ - minZ;
    long double dx = (long double)maxX - minX;
    long double area = dx * dz;
    u32 w = 1, h = 1;
    f32 scale = 0.0f;
    if (!(area < 10.0f)) {
        scale = F32(__builtin_sqrtl(5000.0f / area));
        w = (s32)(dx * scale);
        h = (s32)(dz * scale);
    }
    u32 cellBytes = (w & 0xffff) * (h & 0xffff) * 2;
    SpawnGrid* g = gsys_malloc(cellBytes + 0x18, 0);
    g_SpawnGrid = g;
    g->width = (u16)w;
    g->height = (u16)h;
    g->minX = minX;
    g->maxX = maxX;
    g->minZ = minZ;
    g->maxZ = maxZ;
    g->cellsPerUnit = scale;
    memset(g->cells, 0xff, cellBytes);

    u32 count = f->numActors;
    g_SpawnNodes = gsys_malloc(count * sizeof(SpawnNode), 0);
    for (u32 i = 0; i < g_Level->numActors; i++) {
        g_SpawnNodes[i].prev = (u16)(i - 1);
        g_SpawnNodes[i].next = (u16)(i + 1);
        g_SpawnNodes[i].actor = NULL;
    }
    if (g_Level->numActors > 0)
        g_SpawnNodes[(s32)(g_Level->numActors - 1)].next = 0xffff;
    g_SpawnNodes[0].prev = 0xffff;     // the original writes this even with no actors
    g_SpawnFreeHead = 0;
    g_SpawnWatchHead = 0xffff;

    for (u32 i = 0; i < g_Level->numActors; i++) {
        LevelActor* a = g_Level->actors[i];
        if (a->flags & ACTOR_NO_SPAWN)
            continue;
        ActorCondition* c = Actor_GetCondition(a);
        if (c != NULL && c->mode == 0) {
            u16 n = Node_Alloc();
            u16 head = g_SpawnWatchHead;
            Node_Push(&head, n, g_Level->actors[i]);
            g_SpawnWatchHead = head;
            g_SpawnNodes[n].actor->flags |= ACTOR_WAITING;
        } else {
            Spawn_AddToGrid(g_Level->actors[i]);
        }
    }
}
RE_HOOK(0x00482E60, Spawn_Init);

// Sends message 6 (load what this type needs) to the handler of each actor type, until one of a type answers non-zero.
void __cdecl Spawn_LoadTypes(void)
{
    struct {
        u32 done[2];            // one bit per type
        u32 scratch[24];        // passed to the handler; also the further words of done
    } buf;
    memset(&buf, 0, sizeof(buf));
    u32* done = (u32*)&buf;

    for (u32 i = 0; i < g_Level->numActors; i++) {
        LevelActor* a = g_Level->actors[i];
        u32 type = a->type;
        if (done[type >> 5] & 1u << (type & 0x1f))
            continue;
        ActorHandlerFn handler = Actor_GetHandler(a, NULL, NULL);
        if (handler != NULL && handler(buf.scratch, 6, a) != 0)
            done[a->type >> 5] |= 1u << (a->type & 0x1f);
    }
    for (u32 i = 0; i < g_NumStaticActors; i++) {
        LevelActor* a = g_StaticActors[i];
        u32 type = a->type;
        if (done[type >> 5] & 1u << (type & 0x1f))
            continue;
        ActorHandlerFn handler = Actor_GetHandler(a, NULL, NULL);
        // Static actors get their index instead of the buffer.
        if (handler != NULL && handler((void*)i, 6, a) != 0)
            done[a->type >> 5] |= 1u << (a->type & 0x1f);
    }
}
RE_HOOK(0x004832C0, Spawn_LoadTypes);

// Within range of the spawn centre in x and z. Always true in net games.
u8 __fastcall Spawn_IsNear(const HalVec3* pos)
{
    if (g_Unk_5430FC)
        return 1;
    long double dx = (long double)pos->x - g_SpawnCenter.x;
    long double dz = (long double)pos->z - g_SpawnCenter.z;
    return !(dz * dz + dx * dx > g_SpawnFarSq);
}
RE_HOOK(0x00483D10, Spawn_IsNear);

static bool Spawn_Allowed(const LevelActor* actor)
{
    return g_Unk_5430FC || actor->owner < 0x80;
}

// Creates the objects of the waiting records: in the cells around the viewer, then in the watch list.
void __cdecl Spawn_Update(void)
{
    SpawnGrid* g = g_SpawnGrid;
    g_SpawnCenter = *(g_Unk_5430FC ? World_Unk_44C840(0) : *(const HalVec3* P32*)(g_GameConfig + 0x6c));

    s32 x0 = Cell((long double)g_SpawnCenter.x - g_SpawnRange - g->minX, g->cellsPerUnit, g->width);
    s32 x1 = Cell((long double)g_SpawnRange + g_SpawnCenter.x - g->minX, g->cellsPerUnit, g->width);
    s32 z0 = Cell((long double)g_SpawnCenter.z - g_SpawnRange - g->minZ, g->cellsPerUnit, g->height);
    s32 z1 = Cell((long double)g_SpawnRange + g_SpawnCenter.z - g->minZ, g->cellsPerUnit, g->height);

    for (s32 z = z0; z <= z1; z++) {
        u16* cell = &g->cells[g->width * z + x0];
        for (s32 x = x0; x <= x1; x++, cell++) {
            u32 next;
            for (u32 n = *cell; n != 0xffff; n = next) {
                next = g_SpawnNodes[n].next;
                if (!g_Unk_5430FC && g_SpawnNodes[n].actor->owner >= 0x80)
                    continue;
                if (!Spawn_IsNear(&g_SpawnNodes[n].actor->pos))
                    continue;
                if (!Actor_CheckCondition(g_SpawnNodes[n].actor))
                    continue;
                g_SpawnNodes[n].actor->flags &= ~ACTOR_WAITING;
                Node_Unlink(cell, (u16)n);
                Node_Free((u16)n, true);
                Actor_Spawn(g_SpawnNodes[n].actor);
                g_SpawnedCount++;
                g_SpawnWaiting--;
            }
        }
    }

    u32 next;
    for (u32 n = g_SpawnWatchHead; n != 0xffff; n = next) {
        next = g_SpawnNodes[n].next;
        if (!g_Unk_5430FC && g_SpawnNodes[n].actor->owner >= 0x80)
            continue;
        if (!Actor_CheckCondition(g_SpawnNodes[n].actor))
            continue;
        g_SpawnNodes[n].actor->flags &= ~ACTOR_WAITING;
        u16 head = g_SpawnWatchHead;
        Node_Unlink(&head, (u16)n);
        g_SpawnWatchHead = head;
        Node_Free((u16)n, true);
        Actor_Spawn(g_SpawnNodes[n].actor);
    }
}
RE_HOOK(0x00483420, Spawn_Update);

// Removes the object of an actor and takes its record out of the lists, or hides a static one. Returns 0 when nothing
// was found.
u8 __fastcall Actor_Despawn(LevelActor* actor)
{
    SpawnGrid* g = g_SpawnGrid;
    if (actor->state != 0)
        return 0;
    actor->flags |= ACTOR_DESPAWNED;
    if (actor->objId != ACTOR_NONE && !(actor->objId & 0x80000000) && Obj_Get(actor->objId) != NULL) {
        Obj_Delete(actor->objId);
        g_SpawnedCount--;
        g_SpawnWaiting++;
    }

    if (actor->flags & ACTOR_STATIC) {
        if (actor->objId == ACTOR_NONE)
            return 0;
        g_StaticTable[(actor->objId & 0xffff) * 0x1c + 0x16] &= 0xfc;
        return 1;
    }

    ActorCondition* c = Actor_GetCondition(actor);
    if (c != NULL && c->mode == 0) {
        for (u32 n = g_SpawnWatchHead; n != 0xffff; n = g_SpawnNodes[n].next) {
            if (g_SpawnNodes[n].actor == actor) {
                g_SpawnNodes[n].actor->flags &= ~ACTOR_WAITING;
                u16 head = g_SpawnWatchHead;
                Node_Unlink(&head, (u16)n);
                g_SpawnWatchHead = head;
                Node_Free((u16)n, false);
                return 1;
            }
        }
    }
    for (s32 cell = g->height * g->width - 1; cell >= 0; cell--) {
        for (u32 n = g->cells[cell]; n != 0xffff; n = g_SpawnNodes[n].next) {
            if (g_SpawnNodes[n].actor == actor) {
                g_SpawnNodes[n].actor->flags &= ~ACTOR_WAITING;
                Node_Unlink(&g->cells[cell], (u16)n);
                Node_Free((u16)n, false);
                return 1;
            }
        }
    }
    return 0;
}
RE_HOOK(0x004838B0, Actor_Despawn);

// The reverse of Actor_Despawn: the record waits again, a static actor shows again.
u8 __fastcall Actor_Requeue(LevelActor* actor)
{
    if (actor->state != 0 || (actor->flags & ACTOR_UNK_400) || !(actor->flags & ACTOR_DESPAWNED))
        return 0;
    actor->flags &= ~ACTOR_DESPAWNED;

    if (actor->flags & ACTOR_STATIC) {
        u8 set = g_Unk_5430FC && !g_Unk_55B718 ? actor->owner >= 0x80 : actor->owner < 0x80;
        if (actor->objId != ACTOR_NONE && set)
            g_StaticTable[(actor->objId & 0xffff) * 0x1c + 0x16] |= 3;
        return 1;
    }

    ActorCondition* c = Actor_GetCondition(actor);
    if (c != NULL && c->mode == 0) {
        u16 n = Node_Alloc();
        u16 head = g_SpawnWatchHead;
        Node_Push(&head, n, actor);
        g_SpawnWatchHead = head;
        actor->flags |= ACTOR_WAITING;
    } else {
        Spawn_AddToGrid(actor);
    }
    return 1;
}
RE_HOOK(0x00483B80, Actor_Requeue);

// The memory of a scenery object: a model standing still.
typedef struct SceneryVars {
    u8* P32 inst;                   // +0x00
    LevelActor* P32 actor;          // +0x04
    HalVec3 pos;                // +0x08
} SceneryVars;

// Handler of the actors that are only a model.
u32 __fastcall Actor_SceneryHandler(void* obj, u32 msg, LevelActor* actor)
{
    SceneryVars* v = *(SceneryVars* P32*)((u8*)obj + 4);
    switch ((u16)msg) {
    case 1: {                   // create
        u8* inst = Model_CreateInst(actor->model, 0);
        v->inst = inst;
        if (inst == NULL) {
            Obj_Delete(*(ObjId*)((u8*)obj + 0x14));
            return 0;
        }
        inst[8] |= 0x20;
        v->pos = actor->pos;
        hal_MtxSetScale((HalMatrix*)(*(u8* P32*)(v->inst + 0x1c) + 4), actor->scale.x, actor->scale.y, actor->scale.z);
        hal_MtxRotateX((HalMatrix*)(*(u8* P32*)(v->inst + 0x1c) + 4), actor->euler.x);
        hal_MtxRotateY((HalMatrix*)(*(u8* P32*)(v->inst + 0x1c) + 4), actor->euler.y);
        hal_MtxRotateZ((HalMatrix*)(*(u8* P32*)(v->inst + 0x1c) + 4), actor->euler.z);
        hal_MtxAddTranslation((HalMatrix*)(*(u8* P32*)(v->inst + 0x1c) + 4), v->pos.x, v->pos.y, v->pos.z);
        *(HalVec3* P32*)((u8*)obj + 8) = &v->pos;
        *(u8* P32*)((u8*)obj + 0xc) = v->inst;
        List_Insert(g_SceneryList_5430D0, obj);
        v->actor = actor;
        break;
    }
    case 2:                     // destroy
        if (v->inst != NULL)
            Model_Unk_432430(v->inst);
        break;
    case 4:                     // draw; data is the view
        Model_Draw_432D10(actor, v->inst, 0, 0.5f, 3);
        break;
    }
    return 1;
}
RE_HOOK(0x00483D80, Actor_SceneryHandler);

// Writes the objects of an actor to out; type 0x1a is a group of up to 20 ids, nested at most four deep. Returns the
// new count.
s32 __fastcall Actor_CollectObjects(ObjId* out, s32 max, LevelActor* actor, s32 count)
{
    if (actor->type != 0x1a) {
        if (actor->objId != ACTOR_NONE)
            out[count++] = actor->objId;
        return count;
    }
    const u32* ids = (const u32*)((u8*)actor + 0x64);
    for (s32 i = 0; i < 20; i++) {
        if (ids[i] == 0)
            continue;
        LevelActor* child = g_Level->byId[ids[i] - 1];
        if (child->objId == ACTOR_NONE)
            continue;
        if (child->type == 0x1a) {
            if (++g_GroupDepth < 5)
                count = Actor_CollectObjects(out, max, child, count);
            g_GroupDepth--;
        } else {
            out[count++] = child->objId;
        }
        if (count >= max)
            break;
    }
    return count;
}
RE_HOOK(0x00483EF0, Actor_CollectObjects);

void __cdecl L3d_Nop_483FC0(void)
{
}
RE_HOOK(0x00483FC0, L3d_Nop_483FC0);
