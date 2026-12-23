// AI records: their pages, creation from a level actor and removal; the lists of objects on each path; the script
// messages.
#include <string.h>
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "main/fx_misc.h"
#include "world/l3d.h"
#include "main/frame_step.h"

enum { AI_PAGE_SLOTS = 4, AI_PAGE_SIZE = 0x9f0 };

// Records take 1 to 4 slots of a page.
typedef struct AiPage {
    u8 freeCount;               /* +0x00 */
    u8 slotFree[AI_PAGE_SLOTS]; /* +0x01 */
    u8 unk_05[3];
    struct AiPage* P32 prev;        /* +0x08 */
    struct AiPage* P32 next;        /* +0x0c */
    u8 slots[AI_PAGE_SLOTS][sizeof(AiRec)];
} AiPage;
_Static_assert(sizeof(AiPage) == AI_PAGE_SIZE, "AiPage");

RE_VAR(0x005485FC, AiPage* P32, g_AiFreePages);   // pages with a free slot
RE_VAR_DEF(0x005485FC, 4, AiPage* P32, g_AiFreePages);
RE_VAR(0x00548600, AiPage* P32, g_AiFullPages);
RE_VAR_DEF(0x00548600, 4, AiPage* P32, g_AiFullPages);
RE_VAR(0x005485F4, AiPathUser* P32, g_AiPathUsers);
RE_VAR_DEF(0x005485F4, 4, AiPathUser* P32, g_AiPathUsers);
#define g_AiPathFreeUser    RE_GLOBAL(0x005485F8, u16)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_AiSidePairs       RE_ARRAY(0x00523638, u8)            // pairs of g_ObjLists indices, ended by 0xff
RE_VAR(0x00544914, u8* P32* P32, g_LevelData);

RE_FUNC(0x004E63E0, void, __fastcall, Unk_4E63E0, (const void* actor));
RE_FUNC(0x0043C930, s16, __fastcall, World_FindRoom, (const HalVec3* pos, u16 room));

typedef void (__fastcall *AiInitFn)(GameObj* obj, void* vars, void* param);

void __cdecl AiSys_Init(void)
{
    g_AiFullPages = NULL;
    g_AiFreePages = NULL;
    AiPath_InitUsers();
}
RE_HOOK(0x00448E50, AiSys_Init);

void __cdecl AiSys_Shutdown(void)
{
    while (g_AiFreePages != NULL) {
        AiPage* p = g_AiFreePages;
        g_AiFreePages = p->next;
        gsys_free(p);
    }
    while (g_AiFullPages != NULL) {
        AiPage* p = g_AiFullPages;
        g_AiFullPages = p->next;
        gsys_free(p);
    }
}
RE_HOOK(0x00448E80, AiSys_Shutdown);

// The threat of the player list: how directly and how close (30) an object lies ahead of the camera.
void __cdecl Ai_UpdateThreat(void)
{
    const ObjFrame* cam = *(const ObjFrame* P32*)(g_GameConfig + 0x6c);
    u32 it;
    for (ObjId id = List_First(g_ObjLists[1], &it); id != NODE_NIL; id = List_Next(&it)) {
        GameObj* obj = Obj_Get(id);
        if (obj == NULL || obj->unk_10 == 0)
            continue;
        AiRec* ai = (AiRec*)(uintptr_t)obj->unk_10;
        f32 value = 0.0f;
        HalVec3 d = Ai_Delta(&ai->body.frame.pos, &cam->pos);
        f32 dot = hal_Rounded((long double)d.z * cam->fwd.z + (long double)d.y * cam->fwd.y +
                              (long double)d.x * cam->fwd.x);
        if (dot > 0.0f) {
            f32 len = hal_Rounded(hal_VecNormalize(&d));
            if (len > 0.0f) {
                long double c = (long double)dot / len;
                if (c > 0.95f && !(len >= 30.0f))
                    value = hal_Rounded(c);
            }
        }
        long double delta = (long double)value - ai->threat;
        long double k = ai->threat > value ? 0.1f : 0.025f;
        ai->threat = hal_Rounded(delta * k + ai->threat);
    }
}
RE_HOOK(0x00448EF0, Ai_UpdateThreat);

// The AI record of a new object, with varsSize bytes after it for the object's own variables, which init fills.
u8 __fastcall AiSys_Create(AiRec* P32* out, GameObj* obj, LevelActor* actor, s32 varsSize, void* init, void* param)
{
    AiRec* ai = AiSys_AllocRec(varsSize + (s32)sizeof(AiRec));
    if (ai == NULL)
        return 0;
    *out = ai;
    memset(&ai->flags, 0, 0x9b * 4);
    ai->objId = obj->id;
    ai->actor = actor;
    ai->despawnCount = 10;
    ai->flags = AIF_UNK_2;
    ai->threat = 0.0f;
    obj->frame = &ai->body.frame;
    obj->frame->pos = actor->pos;
    Frame_SetRotation(&ai->body.frame, actor->euler.x, actor->euler.y, actor->euler.z);
    ai->body.vel.z = 0.0f;
    ai->body.vel.y = 0.0f;
    ai->body.vel.x = 0.0f;
    if (actor->flags & 0x100) {
        ai->flags = (ai->flags & ~(u32)(AIF_UNK_2 | AIF_UNK_8)) | AIF_OWN_HEALTH;
        ai->health = Actor_GetValue(actor);
    }
    ai->moveMode2 = 0;
    ai->moveMode = 0;
    ai->moveFlags = 0;
    ai->target.active = 0;
    ai->target.enabled = 0;
    ai->target.unk_16 = 0;
    ai->target.actorId = 0;
    ai->guns[0].callback = NULL;
    ai->guns[1].callback = NULL;
    ai->alert = *((const u8*)actor + 0x48);
    obj->unk_10 = (u32)(uintptr_t)ai;

    const u8* cond = (const u8*)Actor_GetCondition(actor);
    if (cond != NULL) {
        if (*(const s32*)cond != 0 && !(ai->flags & AIF_OWN_HEALTH))
            ai->flags |= AIF_UNK_2 | AIF_UNK_8;
        Ai_SetMode(ai, *(const s32*)(cond + 0x18));
    } else {
        ai->mode = 3;
        ai->flags |= AIF_UNK_2 | AIF_UNK_8;
    }

    void* vars = ai + 1;
    ai->vars = vars;
    if (init != NULL)
        ((AiInitFn)init)(obj, vars, param);

    // Quirk: cond is used unchecked, and both branches do the same.
#ifdef RE_FIXES
    s32 mode = cond != NULL ? *(const s32*)(cond + 0x18) : 3;
#else
    s32 mode = *(const s32*)(cond + 0x18);
#endif
    if (g_StartLevel == 0x13) {
        if (mode == 1)
            ai->flags |= AIF_UNK_20;
        else
            ai->flags &= ~(u32)AIF_UNK_20;
    } else {
        if (mode == 1)
            ai->flags |= AIF_UNK_20;
        else
            ai->flags &= ~(u32)AIF_UNK_20;
    }
    return 1;
}
RE_HOOK(0x00449070, AiSys_Create);

// A record of varsSize bytes in total: the first run of free slots, else in a new page. Quirk: a run is only looked
// for below slot 4 - n, so the last position of a page is never used and a record of 4 slots always gets a new page.
AiRec* __fastcall AiSys_AllocRec(s32 size)
{
    if (g_AiFreePages == NULL) {
        g_AiFreePages = (AiPage*)gsys_malloc(AI_PAGE_SIZE, 0);
        if (g_AiFreePages == NULL)
            return NULL;
        g_AiFreePages->prev = NULL;
        g_AiFreePages->next = NULL;
        g_AiFreePages->freeCount = AI_PAGE_SLOTS;
        for (s32 i = 0; i < AI_PAGE_SLOTS; i++)
            g_AiFreePages->slotFree[i] = 1;
    }

    u32 n = (u32)(size + 0x277) / sizeof(AiRec);
    AiPage* last = NULL;
    AiPage* p = g_AiFreePages;
    s32 slot = 0;
    bool found = false;
    while (p != NULL) {
        if ((s32)p->freeCount >= (s32)n) {
            for (s32 i = 0; i < (s32)(AI_PAGE_SLOTS - n); i++) {
                if (p->slotFree[i] == 0)
                    continue;
                u32 count = 0;
                for (s32 j = i; j < i + (s32)n; j++)
                    if (p->slotFree[j] == 1)
                        count++;
                if (count == n) {
                    slot = i;
                    found = true;
                    break;
                }
            }
        }
        if (found)
            break;
        last = p;
        p = p->next;
    }
    if (!found) {
        p = (AiPage*)gsys_malloc(AI_PAGE_SIZE, 0);
        slot = 0;
        p->freeCount = AI_PAGE_SLOTS;
        *(u32*)p->slotFree = 0x01010101;
        p->next = NULL;
        p->prev = last;
        last->next = p;
    }

    for (s32 i = slot; i < slot + (s32)n; i++)
        p->slotFree[i] = 0;
    p->freeCount -= (u8)n;
    if (p->freeCount == 0) {
        if (p->prev != NULL)
            p->prev->next = p->next;
        if (p->next != NULL)
            p->next->prev = p->prev;
        if (p == g_AiFreePages)
            g_AiFreePages = g_AiFreePages->next;
        p->prev = NULL;
        if (g_AiFullPages != NULL) {
            p->next = g_AiFullPages;
            g_AiFullPages->prev = p;
        } else {
            p->next = NULL;
        }
        g_AiFullPages = p;
    }

    AiRec* ai = (AiRec*)p->slots[slot];
    ai->slot = (u8)slot;
    ai->page = p;
    ai->slotCount = (u8)n;
    return ai;
}
RE_HOOK(0x004492A0, AiSys_AllocRec);

// Removes the object's record: its path entry, the spawner's counter. A record to requeue leaves its actor where the
// object was, with the path progress. Returns 1.
u8 __fastcall AiSys_Remove(AiRec* P32* rec)
{
    AiRec* ai = *rec;
    Ai_ClearTarget(ai);
    if (ai->moveMode == 1 || ai->moveMode2 == 1)
        AiPath_RemoveUser(*(AiPathDef* P32*)((u8*)ai + 0x78), ai);
    if (!(ai->flags & AIF_OWN_HEALTH) && ai->actor != NULL)
        ai->actor->objId = 0xffff;
    if ((ai->flags & AIF_OWN_HEALTH) && ai->spawner != NULL) {
        u32 ref = *(const u32*)((const u8*)ai->spawner + 0x30);
        if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0)
            g_LevelCounters[ref & 0x7f]--;
    }

    if (ai->flags & AIF_UNK_2) {
        LevelActor* actor = ai->actor;
        actor->pos = ai->body.frame.pos;
        if (ai->moveMode == 1) {
            AiPathBlock* block = (AiPathBlock*)Actor_GetBlock4822E0(actor);
            if (block != NULL) {
                u8* m = (u8*)ai;
                const AiPathDef* path = *(const AiPathDef* P32*)(m + 0x78);
                block->pathId = path->id;
                block->start = hal_Rounded((long double)*(const f32*)(m + 0x84) /
                                           (*(const f32* P32*)(m + 0x28))[*(const s32*)(m + 0x24) - 3]);
                if (m[0xd8] == 0) {
                    if (m[0x98] != 0)
                        *(f32*)(m + 0x80) = *(const f32*)(m + 0x8c);
                    long double k = g_LevelHasRooms ? 1.0f : 0.1f;
                    block->speed = hal_Rounded(k * *(const f32*)(m + 0x80));
                }
            }
        }
        if (!(ai->actor->flags & 0x800))
            Spawn_AddToGrid(ai->actor);
    } else if (!(ai->flags & AIF_OWN_HEALTH)) {
        if (ai->actor != NULL)
            ai->actor->flags |= 0x400;
    }
    AiSys_FreeRec(*rec);
    return 1;
}
RE_HOOK(0x00449480, AiSys_Remove);

void __fastcall AiSys_FreeRec(AiRec* ai)
{
    AiPage* p = (AiPage*)ai->page;
    u32 n = ai->slotCount;
    if (p->freeCount + n == AI_PAGE_SLOTS) {
        AiPage* P32* head = p->freeCount != 0 ? &g_AiFreePages : &g_AiFullPages;
        if (p->prev != NULL)
            p->prev->next = p->next;
        if (p->next != NULL)
            p->next->prev = p->prev;
        if (p == *head)
            *head = (*head)->next;
        gsys_free(p);
        return;
    }
    bool wasFull = p->freeCount == 0;
    for (u32 i = 0; i < n; i++)
        p->slotFree[ai->slot + i] = 1;
    p->freeCount += ai->slotCount;
    if (!wasFull)
        return;
    if (p->prev != NULL)
        p->prev->next = p->next;
    if (p->next != NULL)
        p->next->prev = p->prev;
    if (p == g_AiFullPages)
        g_AiFullPages = g_AiFullPages->next;
    p->prev = NULL;
    if (g_AiFreePages != NULL) {
        p->next = g_AiFreePages;
        g_AiFreePages->prev = p;
        g_AiFreePages = p;
    } else {
        g_AiFreePages = p;
        p->next = NULL;
    }
}
RE_HOOK(0x00449650, AiSys_FreeRec);

// Runs the actor's script for its destruction.
void __fastcall Ai_Destroyed(AiRec* ai)
{
    if (ai != NULL && ai->actor != NULL) {
        LevelActor* actor = ai->actor;
        const u8* cond = (const u8*)Actor_GetCondition(actor);
        if (cond != NULL && *(const u32*)(cond + 0x10) != 0)
            Script_Run_43F420((const u8*)actor + *(const u32*)(cond + 0x10), 0, actor, NULL);
    }
    ai->flags &= ~(u32)AIF_UNK_2;
    Obj_SetFlag40(Obj_Get(ai->objId));
    if (Unk_4E63A0_InSet((u32)(uintptr_t)ai->actor))
        Unk_4E63E0(ai->actor);
}
RE_HOOK(0x00449780, Ai_Destroyed);

// Finds the room the object's model is in.
void __fastcall Ai_UpdateRoom(AiRec* ai)
{
    if (!g_LevelHasRooms)
        return;
    GameObj* obj = Obj_Get(ai->objId);
    if (obj == NULL || obj->inst == NULL)
        return;
    u8* inst = (u8*)obj->inst;
    HalVec3 v;
    hal_MtxRotateVector((const HalMatrix*)(inst + 0x24), (const HalVec3*)(*(const u8* P32*)inst + 0x58), &v);
    const u8* level = *g_LevelData;
    HalVec3 p;
    p.x = hal_Rounded(((long double)v.x + ai->body.frame.pos.x) * 0.1f + *(const f32*)(level + 0x40));
    p.y = hal_Rounded(((long double)v.z + ai->body.frame.pos.z) * 0.1f + *(const f32*)(level + 0x44));
    p.z = hal_Rounded(*(const f32*)(level + 0x48) - ((long double)v.y + ai->body.frame.pos.y) * 0.1f);
    *(u16*)(inst + 0xe) = (u16)World_FindRoom(&p, 0xffff);
}
RE_HOOK(0x00449810, Ai_UpdateRoom);

void __fastcall Ai_DeleteIfMarked(AiRec* ai)
{
    if (ai->flags & AIF_UNK_4)
        Obj_Delete(ai->objId);
}
RE_HOOK(0x004498F0, Ai_DeleteIfMarked);

// Returns 0 when the object has been far from the players for 10 calls (with AIF_UNK_8), or is marked with AIF_UNK_4.
u8 __fastcall Ai_CheckDespawn(AiRec* ai)
{
    if (ai->flags & AIF_UNK_8) {
        if (!Spawn_IsNear(&ai->body.frame.pos)) {
#ifdef RE_ENHANCEMENTS
            ai->despawnCount = ai->despawnCount > g_FrameTicks ? ai->despawnCount - g_FrameTicks : 0;
            if (ai->despawnCount == 0)
#else
            if (--ai->despawnCount == 0)
#endif
                return 0;
        } else {
            ai->despawnCount = 10;
        }
    }
    return (~ai->flags >> 2) & 1;
}
RE_HOOK(0x00449920, Ai_CheckDespawn);

// A spawner record: up to 5 actor ids at +0x34, a counter reference at +0x30, a script offset at +0x2c, the ids in
// use as bits at +0x24.
void __fastcall AiSpawner_Destroy(void* spawner)
{
    u8* s = (u8*)spawner;
    u32 bits = 0;
    for (s32 i = 0; i < 5; i++) {
        u32 id = *(const u32*)(s + 0x34 + i * 4);
        if (id != 0 && (id & 0xffff) != 0xffff) {
            L3d_GetById((u16)id)->flags |= 0x104;
            bits |= 1u << i;
        }
    }
    *(u32*)(s + 0x24) = bits;
    if (bits != 0 && *(const u32*)(s + 0x2c) != 0)
        Ai_QueueScript(s + *(const u32*)(s + 0x2c), 0, s);
}
RE_HOOK(0x00449970, AiSpawner_Destroy);

// Spawns the spawner's actor `which` (counted over all 5 entries; negative: a random one). Returns 0 if it cannot.
u8 __fastcall AiSpawner_Spawn(void* spawner, s32 which)
{
    u8* s = (u8*)spawner;
    LevelActor* P32 actors[5];
    s32 n = 0;
    s32 i;
    bool found = false;
    for (i = 0; i < 5; i++) {
        u32 id = *(const u32*)(s + 0x34 + i * 4);
        if (id == 0 || (id & 0xffff) == 0xffff)
            continue;
        actors[n] = L3d_GetById((u16)id);
        if (i == which) {
            found = true;
            break;
        }
        n++;
    }
    s32 pick;
    if (found && n < 5) {
        pick = n;
    } else {
        if (which < 0) {
#ifdef RE_FIXES
            if (n == 0)
                return 0;
#endif
            if (n <= 1)
                pick = 0;   // Quirk: with no actor at all this is an unset pointer
            else
                pick = (s16)Random_Next() % n;
        } else {
            pick = i;
        }
        if (pick >= 5)
            return 0;
    }
    LevelActor* actor = actors[pick];
    const ActorCondition* cond = Actor_GetCondition(actor);
    if (cond != NULL && cond->mode != 0 && !Spawn_IsNear(&actor->pos))
        return 0;
    if (!Actor_CheckCondition(actor))
        return 0;
    ObjId id = Actor_Spawn(actor);
    if (id == NODE_NIL)
        return 0;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL)
        return 0;
    ((AiRec*)(uintptr_t)obj->unk_10)->spawner = spawner;
    u32 ref = *(const u32*)(s + 0x30);
    if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0)
        g_LevelCounters[ref & 0x7f]++;
    return 1;
}
RE_HOOK(0x00449A00, AiSpawner_Spawn);

// Sends the object message 7: a command byte, its argument and the script's command (droidekas read it).
static void Ai_SendCommand(ObjId id, u8 cmd, u8 arg, const u8* script)
{
    struct {
        u8 cmd, arg, unk_02[2];
        const u8* P32 script;           // +04
    } data = {cmd, arg, {0, 0}, script};
    msg_SendToList(id, 7, &data);
}

static AiRec* Ai_OfObject(ObjId id)
{
    GameObj* obj = Obj_Get(id);
    return obj != NULL ? (AiRec*)(uintptr_t)obj->unk_10 : NULL;
}

// A script message to an object: msg[0] the type, the argument from msg + 4.
void __fastcall Ai_HandleMessage(ObjId id, const u8* msg)
{
    AiRec* ai;
    switch (msg[0]) {
    case 41:
        if (msg[4] <= 2)
            Ai_SendCommand(id, 0, msg[4], msg);
        return;
    case 40:
        ai = Ai_OfObject(id);
        if (ai != NULL)
            Ai_SetAlert(ai, msg[4]);
        return;
    case 38:
        if (Obj_Get(id) == NULL)
            return;
        ai = Ai_OfObject(id);
        if (ai != NULL)
            ai->flags &= ~(u32)AIF_UNK_2;
        Obj_Delete(id);
        return;
    case 33:
        ai = Ai_OfObject(id);
        if (ai == NULL)
            return;
        if (msg[6] != 0)
            Ai_SetFixedTarget(ai, -1, 0);
        else
            Ai_SetFixedTarget(ai, *(const u16*)(msg + 4), 0);
        return;
    case 36: {
        // Changes sides: the object moves to the paired list and to the list of its new mode.
        GameObj* obj = Obj_Get(id);
        if (obj == NULL)
            return;
        s32 i = 0;
        for (; g_AiSidePairs[i] != 0xff; i += 2) {
            if (List_Remove(g_ObjLists[g_AiSidePairs[i]], obj)) {
                List_Insert(g_ObjLists[g_AiSidePairs[i + 1]], obj);
                break;
            }
            if (List_Remove(g_ObjLists[g_AiSidePairs[i + 1]], obj)) {
                List_Insert(g_ObjLists[g_AiSidePairs[i]], obj);
                break;
            }
        }
        if (g_AiSidePairs[i] == 0xff)
            return;
        if (List_Remove(g_ObjLists[18], obj) || List_Remove(g_ObjLists[19], obj) ||
            List_Remove(g_ObjLists[20], obj)) {
            if (msg[4] == 0)
                List_Insert(g_ObjLists[19], obj);
            else if (msg[4] == 1)
                List_Insert(g_ObjLists[18], obj);
            else if (msg[4] == 2)
                List_Insert(g_ObjLists[20], obj);
        }
        ai = (AiRec*)(uintptr_t)obj->unk_10;
        if (ai != NULL)
            Ai_SetMode(ai, msg[4]);
        return;
    }
    case 32:
        ai = Ai_OfObject(id);
        if (ai != NULL)
            Ai_UpdateGun(ai, msg[4] != 0, 10.0f, 0);
        return;
    case 17:
        ai = Ai_OfObject(id);
        if (ai != NULL && ai->moveMode == 1) {
            f32 speed = *(const f32*)(msg + 4);
            if (msg[0xc] == 0)
                speed = hal_Rounded((long double)speed * *(const f32*)((const u8*)ai + 0x80) * 0.01f);
            AiMove_SetSpeed(ai, 0, speed, *(const f32*)(msg + 8));
        }
        return;
    case 16:
        ai = Ai_OfObject(id);
        if (ai != NULL && ai->moveMode == 1) {
            f32 value = *(const f32*)(msg + 4);
            if (!g_LevelHasRooms)
                value = hal_Rounded((long double)value * 10.0f);
            AiMove_SetHeight(ai, value);
        }
        return;
    case 15:
        ai = Ai_OfObject(id);
        if (ai != NULL && ai->moveMode == 1) {
            LevelActor* a = L3d_GetById(*(const u16*)(msg + 4));
            if (a != NULL)
                *(LevelActor* P32*)((u8*)ai + 0x7c) = a;
        }
        return;
    default:
        // Quirk: the argument byte is not set.
        Ai_SendCommand(id, 2, 0, msg);
        return;
    }
}
RE_HOOK(0x00449B70, Ai_HandleMessage);

// One node per actor of the level, chained into a free list; every path starts without users.
void __cdecl AiPath_InitUsers(void)
{
    g_AiPathUsers = (AiPathUser*)gsys_malloc(g_Level->numActors * sizeof(AiPathUser), 0);
    u32 i;
    for (i = 0; i < g_Level->numActors; i++) {
        g_AiPathUsers[i].prev = (u16)(i - 1);
        g_AiPathUsers[i].next = (u16)(i + 1);
        g_AiPathUsers[i].objId = 0xffff;
    }
    g_AiPathUsers[0].prev = 0xffff;
    g_AiPathUsers[(s32)(i - 1)].next = 0xffff;
    g_AiPathFreeUser = 0;
    for (i = 0; i < g_Level->numPaths; i++)
        ((AiPathDef*)g_Level->paths[i])->users = 0xffff;
}
RE_HOOK(0x00448120, AiPath_InitUsers);

void __fastcall AiPath_AddUser(AiPathDef* path, AiRec* ai)
{
    u32 node = g_AiPathFreeUser;
    AiPathUser* users = g_AiPathUsers;
    g_AiPathFreeUser = users[node].next;
    if (g_AiPathFreeUser != 0xffff)
        users[g_AiPathFreeUser].prev = 0xffff;
    users[node].next = (u16)path->users;
    if (users[node].next != 0xffff)
        users[users[node].next].prev = (u16)node;
    path->users = node;
    users[node].prev = 0xffff;
    users[node].objId = ai->objId;
}
RE_HOOK(0x004481F0, AiPath_AddUser);

void __fastcall AiPath_RemoveUser(AiPathDef* path, AiRec* ai)
{
    u32 node = path->users;
    if (node == 0xffff)
        return;
    AiPathUser* users = g_AiPathUsers;
    while (users[node].objId != ai->objId) {
        node = users[node].next;
        if (node == 0xffff)
            return;
    }
    if (users[node].prev == 0xffff)
        path->users = users[node].next;
    else
        users[users[node].prev].next = users[node].next;
    if (users[node].next != 0xffff)
        users[users[node].next].prev = users[node].prev;
    users[node].next = g_AiPathFreeUser;
    if (g_AiPathFreeUser != 0xffff)
        users[g_AiPathFreeUser].prev = (u16)node;
    users[node].prev = 0xffff;
    users[node].objId = 0xffff;
    g_AiPathFreeUser = (u16)node;
}
RE_HOOK(0x004482B0, AiPath_RemoveUser);
