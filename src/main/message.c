// Game object system: object pool, lists and message delivery.
//
// A list is a chain of nodes, named by the id of its head node. Freed nodes keep their links until Node_FreePending, once
// per frame, so a walk over a list survives the deletion of its members. Deleting an object while a message is being
// delivered to it only marks it; the last unlock deletes it.
#include "re/hook.h"
#include "re/junk.h"
#include "gsys/gsys.h"
#include "main/model.h"
#include "main/object.h"

RE_VAR(0x00543C5C, u16* P32, g_NewObjs);   // nodes of the objects created in this frame
RE_VAR_DEF(0x00543C5C, 4, u16* P32, g_NewObjs);
RE_VAR(0x00543C60, GameObj* P32* P32, g_ObjFreeStack);
RE_VAR_DEF(0x00543C60, 4, GameObj* P32* P32, g_ObjFreeStack);
RE_VAR(0x00543C64, ObjMemPage* P32, g_ObjPagesLarge);
RE_VAR_DEF(0x00543C64, 4, ObjMemPage* P32, g_ObjPagesLarge);
#define g_ObjFreeTop       RE_GLOBAL(0x00543C68, s32)
#define g_NodeFreeHead     RE_GLOBAL(0x00543C6C, u16)
#define g_NewObjCount      RE_GLOBAL(0x00543C6E, u16)
RE_VAR(0x00543C70, GameObj* P32, g_ObjPool);
RE_VAR_DEF(0x00543C70, 4, GameObj* P32, g_ObjPool);
#define g_NodeFreeTail     RE_GLOBAL(0x00543C74, u16)
RE_VAR(0x00543C78, u16* P32, g_NodesPending);   // freed, not yet back in the free list
RE_VAR_DEF(0x00543C78, 4, u16* P32, g_NodesPending);
#define g_NodesPendingCount RE_GLOBAL(0x00543C7C, u16)
RE_VAR(0x00543C80, ObjNode* P32, g_NodesPool);
RE_VAR_DEF(0x00543C80, 4, ObjNode* P32, g_NodesPool);
RE_VAR(0x00543C84, ObjMemPage* P32, g_ObjPagesSmall);
RE_VAR_DEF(0x00543C84, 4, ObjMemPage* P32, g_ObjPagesSmall);
#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)          // levels 1, 15, 18 and 21

// Moves *room along the way between two points.
RE_FUNC(0x004A8F90, u8, __fastcall, World_TrackRoom, (u16 room, const HalVec3* from, const HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags));

enum { NODE_INDEX = 0x7ff };

static inline ObjNode* Node(u32 index) { return &g_NodesPool[index]; }
static inline ObjId NodeId(u32 index) { return (u32)Node(index)->generation << 16 | index; }
static inline bool IdValid(ObjId id) { return Node(id & NODE_INDEX)->generation == (u16)(id >> 16); }

// Takes the node out of use. Its links stay until Node_FreePending.
static void Node_Free(u32 index)
{
    g_NodesPending[g_NodesPendingCount] = (u16)index;
    g_NodesPendingCount++;
    Node(index)->generation = (Node(index)->generation + 1) & 0x7fff;
#ifdef RE_FIXES
    if (index == NUM_NODES - 1 && Node(index)->generation == 0)
        Node(index)->generation = 1;
#endif
    Node(index)->obj = NULL;
}

void __cdecl Node_InitPool(void)
{
    g_NodesPool = (ObjNode*)gsys_malloc(NUM_NODES * sizeof(ObjNode), 0);
    g_NodesPending = (u16*)gsys_malloc(NUM_NODES * sizeof(u16), 0);
    g_NewObjs = (u16*)gsys_malloc(NUM_OBJS * sizeof(u16), 0);
    for (int i = 0; i < NUM_NODES; i++) {
        Node(i)->obj = NULL;
        Node(i)->prev = (u16)(i - 1);
        Node(i)->next = (u16)(i + 1);
        Node(i)->generation = 0;
    }
    Node(NUM_NODES - 1)->next = NODE_NIL;
#ifdef RE_FIXES
    // NODE_NIL names the last node in its generation 0: "no object" would find whatever object gets that node.
    Node(NUM_NODES - 1)->generation = 1;
#endif
    // 0 and 1: head and end of the list of all objects. 2: a list of its own.
    Node(0)->prev = NODE_NIL;
    Node(0)->next = 1;
    Node(1)->prev = 0;
    Node(1)->next = NODE_NIL;
    Node(2)->next = NODE_NIL;
    Node(2)->prev = NODE_NIL;
    Node(3)->prev = NODE_NIL;
    g_NodesPendingCount = 0;
    g_NewObjCount = 0;
    g_NodeFreeHead = 3;
    g_NodeFreeTail = NUM_NODES - 1;
}
RE_HOOK(0x0042F470, Node_InitPool);

void __cdecl Node_ShutdownPool(void)
{
    gsys_free(g_NewObjs);
    g_NewObjs = NULL;
    gsys_free(g_NodesPending);
    g_NodesPending = NULL;
    gsys_free(g_NodesPool);
    g_NodesPool = NULL;
}
RE_HOOK(0x0042F5B0, Node_ShutdownPool);

#ifdef RE_FIXES
// The last free node stays: Node_FreePending adds behind it.
static bool NodeLeft(void)
{
    return Node(g_NodeFreeHead)->next != NODE_NIL;
}
#endif

// A new empty list: a lone head node. Deleting the owner, if any, frees it.
// Quirk: here and in List_Insert nothing checks whether a node is left.
ObjId __fastcall List_Create(GameObj* owner)
{
    if (owner != NULL && owner->numGroups >= MAX_OBJ_GROUPS)
        return NODE_NIL;
#ifdef RE_FIXES
    if (!NodeLeft())
        return NODE_NIL;
#endif
    u16 node = g_NodeFreeHead;
    ObjId id = NodeId(node);
    g_NodeFreeHead = Node(node)->next;
    Node(node)->prev = NODE_NIL;
    Node(node)->next = NODE_NIL;
    Node(node)->obj = NULL;
    if (owner != NULL) {
        owner->groups[owner->numGroups] = id;
        owner->numGroups++;
    }
    return id;
}
RE_HOOK(0x0042F620, List_Create);

// Links obj into the list, behind the members of higher priority. Returns the id of the new node.
ObjId __fastcall List_Insert(ObjId list, GameObj* obj)
{
    if (!IdValid(list))
        return NODE_NIL;
    u8 priority = 0;
    if (obj != NULL) {
        if (obj->numGroups >= MAX_OBJ_GROUPS)
            return NODE_NIL;
        priority = obj->priority;
    }
#ifdef RE_FIXES
    if (!NodeLeft())
        return NODE_NIL;
#endif
    u16 node = g_NodeFreeHead;
    ObjId id = NodeId(node);
    g_NodeFreeHead = Node(node)->next;
    Node(g_NodeFreeHead)->prev = NODE_NIL;

    u16 after = list & NODE_INDEX;
    for (u16 cur = after; cur != NODE_NIL; cur = Node(cur)->next) {
        if (Node(cur)->obj != NULL) {
            if (Node(cur)->obj->priority <= priority)
                break;
            after = cur;
        }
    }
    Node(node)->next = Node(after)->next;
    if (Node(node)->next != NODE_NIL)
        Node(Node(node)->next)->prev = node;
    Node(node)->prev = after;
    Node(after)->next = node;
    Node(node)->obj = obj;
    if (obj != NULL) {
        obj->groups[obj->numGroups] = id;
        obj->numGroups++;
    }
    return id;
}
RE_HOOK(0x0042F6C0, List_Insert);

// Returns 0 if obj is not in the list.
u8 __fastcall List_Remove(ObjId list, GameObj* obj)
{
    u16 node = list & NODE_INDEX;
    while (Node(node)->obj != obj) {
        node = Node(node)->next;
        if (node == NODE_NIL)
            return 0;
    }
    ObjId id = NodeId(node);
    s32 i = obj->numGroups - 1;
    while (i >= 0 && obj->groups[i] != id)
        i--;
    if (i < 0)
        return 0;
    obj->numGroups--;
    for (; i < obj->numGroups; i++)
        obj->groups[i] = obj->groups[i + 1];
    Node_Free(node);
    return 1;
}
RE_HOOK(0x0042F890, List_Remove);

// Unlinks the freed nodes and puts them at the end of the free list.
void __cdecl Node_FreePending(void)
{
    for (s32 i = g_NodesPendingCount - 1; i >= 0; i--) {
        u16 node = g_NodesPending[i];
        if (Node(node)->next != NODE_NIL)
            Node(Node(node)->next)->prev = Node(node)->prev;
        if (Node(node)->prev != NODE_NIL)
            Node(Node(node)->prev)->next = Node(node)->next;
        Node(node)->prev = g_NodeFreeTail;
        Node(g_NodeFreeTail)->next = node;
        g_NodeFreeTail = node;
        Node(node)->next = NODE_NIL;
    }
    g_NodesPendingCount = 0;
}
RE_HOOK(0x0042F9D0, Node_FreePending);

// The first update of the objects created in this frame, including those created meanwhile.
void __fastcall Obj_UpdateNew(f32* seconds)
{
    for (u16 i = 0; i < g_NewObjCount; i++) {
        GameObj* obj = Node(g_NewObjs[i])->obj;
        if (obj != NULL) {
            obj->flags &= ~OBJF_NEW;
            msg_SendToList(obj->id, MSG_UPDATE, seconds);
        }
    }
    g_NewObjCount = 0;
}
RE_HOOK(0x0042FAF0, Obj_UpdateNew);

// Delivers msg to all objects from the node `list` on. A handler that returns 0 stops the broadcast.
// Returns 0 if the id is no longer valid.
s32 __fastcall msg_SendToList(ObjId list, s32 msg, void* data)
{
    if (!IdValid(list))
        return 0;
    u32 skip = msg == MSG_UPDATE ? OBJF_DELETED | OBJF_NEW : OBJF_DELETED;
    if (msg == MSG_4)
        skip |= OBJF_NO_MSG4;
    for (u16 node = list & NODE_INDEX, next; node != NODE_NIL; node = next) {
        next = Node(node)->next;
        GameObj* obj = Node(node)->obj;
        if (obj == NULL)
            continue;
        obj->lock++;
        if ((obj->flags & skip) == 0 && ((ObjHandlerFn)obj->handler)(obj, msg, data) == 0)
            next = NODE_NIL;
        obj->lock--;
        if (obj->lock == 0 && (obj->flags & OBJF_DELETED) != 0)
            Obj_Delete(NodeId(node));
    }
    return 1;
}
RE_HOOK(0x0042FB70, msg_SendToList);

void __cdecl Obj_InitPool(void)
{
    g_ObjPool = (GameObj*)gsys_malloc(NUM_OBJS * sizeof(GameObj), 0);
    g_ObjFreeStack = (GameObj* P32*)gsys_malloc(NUM_OBJS * sizeof(GameObj* P32), 0);
    for (int i = 0; i < NUM_OBJS; i++)
        g_ObjFreeStack[i] = &g_ObjPool[i];
    g_ObjFreeTop = NUM_OBJS - 1;
    g_ObjPagesLarge = NULL;
    g_ObjPagesSmall = NULL;
}
RE_HOOK(0x0042FCA0, Obj_InitPool);

static void FreePages(ObjMemPage* P32* head)
{
    while (*head != NULL) {
        ObjMemPage* page = *head;
        *head = page->next;
        gsys_free(page);
    }
}

void __cdecl Obj_ShutdownPool(void)
{
    while (g_ObjFreeTop < NUM_OBJS - 1)
        Obj_DeleteUnlocked();
    FreePages(&g_ObjPagesSmall);
    FreePages(&g_ObjPagesLarge);
    gsys_free(g_ObjFreeStack);
    gsys_free(g_ObjPool);
    g_ObjFreeStack = NULL;
    g_ObjPool = NULL;
}
RE_HOOK(0x0042FD30, Obj_ShutdownPool);

// Deletes every object to which no message is being delivered, lowest priority first.
void __cdecl Obj_DeleteUnlocked(void)
{
    for (u16 node = Node(1)->prev; node != NODE_NIL; node = Node(node)->prev) {
        GameObj* obj = Node(node)->obj;
        if (obj != NULL && obj->lock == 0)
            Obj_Delete(NodeId(node));
    }
}
RE_HOOK(0x0042FDF0, Obj_DeleteUnlocked);

// Creates an object and sends it MSG_CREATE with params. If the pool is empty, an object of low priority is given up.
// Quirk: if none can be given up, it reads in front of the free stack.
ObjId __fastcall Obj_Create(void* handler, void* params, u16 flags, u8 priority)
{
    if (g_ObjFreeTop < 0)
        Obj_DeleteLowestPriority();
#ifdef RE_FIXES
    if (g_ObjFreeTop < 0 || !NodeLeft())
        return NODE_NIL;
#endif
    GameObj* obj = g_ObjFreeStack[g_ObjFreeTop];
    g_ObjFreeTop--;
    obj->mem = NULL;
    obj->frame = NULL;
    obj->inst = NULL;
    obj->unk_10 = 0;
    obj->handler = handler;
    obj->flags = flags | OBJF_NEW;
    obj->numGroups = 0;
    obj->lock = 0;
    obj->priority = priority;
    obj->id = List_Create(obj);
    Node(obj->id & NODE_INDEX)->obj = obj;
    List_Insert(0, obj);
    g_NewObjs[g_NewObjCount] = obj->id & NODE_INDEX;
    g_NewObjCount++;
    Obj_AllocMem(obj);
    msg_SendToList(obj->id, MSG_CREATE, params);
    return obj->id;
}
RE_HOOK(0x0042FE60, Obj_Create);

static inline ObjMemPage* P32* PageList(const GameObj* obj)
{
    return obj->flags & OBJF_SMALL_MEM ? &g_ObjPagesSmall : &g_ObjPagesLarge;
}

static inline s32 BlockSize(const GameObj* obj)
{
    return obj->flags & OBJF_SMALL_MEM ? 0x80 : 0x100;
}

// Takes a block from the first page. The pages are kept roughly in order, the fullest first; full ones are not listed.
void __fastcall Obj_AllocMem(GameObj* obj)
{
    if (obj->flags & OBJF_NO_MEM)
        return;
    ObjMemPage* P32* head = PageList(obj);
    ObjMemPage* page = *head;
    if (page == NULL) {
        page = (ObjMemPage*)gsys_malloc(sizeof(ObjMemPage), 0);
        page->prev = NULL;
        page->next = NULL;
        for (int i = 0; i < 0x40; i++)
            page->freeSlots[i] = (s8)i;
        page->freeCount = obj->flags & OBJF_SMALL_MEM ? 0x3f : 0x1f;
        *head = page;
    }
    s8 slot = page->freeSlots[page->freeCount];
    obj->memSlot = (u8)slot;
    page->freeCount--;
    obj->mem = page->data + slot * BlockSize(obj);
    re_JunkFill(obj->mem, BlockSize(obj), obj->handler);

    if (page->freeCount < 0) {
        if (page->prev != NULL)
            page->prev->next = page->next;
        else
            *head = page->next;
        if (page->next != NULL)
            page->next->prev = page->prev;
        page->prev = NULL;
        page->next = NULL;
    } else if (page->prev != NULL && page->prev->freeCount > page->freeCount) {
        // Fuller than the page before it: swap.
        if (page->next != NULL)
            page->next->prev = page->prev;
        page->prev->next = page->next;
        page->next = page->prev;
        if (page->prev->prev != NULL)
            page->prev->prev->next = page;
        else
            *head = page;
        page->prev = page->prev->prev;
        page->next->prev = page;
    }
}
RE_HOOK(0x0042FF50, Obj_AllocMem);

// Gives up one object: the last in the list that is neither locked nor new.
void __cdecl Obj_DeleteLowestPriority(void)
{
    for (u16 node = Node(1)->prev; node != NODE_NIL; node = Node(node)->prev) {
        GameObj* obj = Node(node)->obj;
        if (obj != NULL && obj->lock == 0 && (obj->flags & OBJF_NEW) == 0) {
            Obj_Delete(NodeId(node));
            return;
        }
    }
}
RE_HOOK(0x004300B0, Obj_DeleteLowestPriority);

// Any node of the object will do. Quirk: the generation in the id is not checked.
void __fastcall Obj_Delete(ObjId id)
{
#ifdef RE_FIXES
    GameObj* obj = Obj_Get(id);
#else
    GameObj* obj = Node(id & NODE_INDEX)->obj;
#endif
    if (obj == NULL)
        return;
    if (obj->lock != 0) {
        obj->flags |= OBJF_DELETED;
        return;
    }
    obj->frame = NULL;
    obj->lock++;
    if (obj->handler != NULL)
        ((ObjHandlerFn)obj->handler)(obj, MSG_DESTROY, NULL);
    obj->lock--;
    if (obj->flags & OBJF_NEW) {
        for (s32 i = 0; i < g_NewObjCount; i++) {
            if (Node(g_NewObjs[i])->obj == obj) {
                for (; i < g_NewObjCount - 1; i++)
                    g_NewObjs[i] = g_NewObjs[i + 1];
                g_NewObjCount--;
                break;
            }
        }
    }
    Obj_FreeMem(obj);
    for (s32 i = obj->numGroups - 1; i >= 0; i--)
        Node_Free(obj->groups[i] & NODE_INDEX);
    g_ObjFreeTop++;
    g_ObjFreeStack[g_ObjFreeTop] = obj;
}
RE_HOOK(0x00430130, Obj_Delete);

void __fastcall Obj_FreeMem(GameObj* obj)
{
    if (obj->flags & OBJF_NO_MEM) {
        if (obj->mem != NULL)
            gsys_free(obj->mem);
        return;
    }
    ObjMemPage* P32* head = PageList(obj);
    ObjMemPage* page = (ObjMemPage*)((u8*)obj->mem - obj->memSlot * BlockSize(obj) - offsetof(ObjMemPage, data));
    page->freeCount++;
    page->freeSlots[page->freeCount] = (s8)obj->memSlot;
    if (page->next == NULL && page->prev == NULL && page->freeCount == 0) {
        // It was full: list it again.
        page->next = *head;
        if (page->next != NULL)
            page->next->prev = page;
        *head = page;
    } else if (page->next != NULL && page->next->freeCount < page->freeCount) {
        // Emptier than the page behind it: swap.
        if (page->prev != NULL)
            page->prev->next = page->next;
        else
            *head = page->next;
        page->next->prev = page->prev;
        if (page->next->next != NULL)
            page->next->next->prev = page;
        page->prev = page->next;
        page->next = page->prev->next;
        page->prev->next = page;
    }
    obj->flags &= ~(OBJF_SMALL_MEM | OBJF_MEM_2);
    obj->mem = NULL;
}
RE_HOOK(0x004302E0, Obj_FreeMem);

// NULL if the object no longer exists.
GameObj* __fastcall Obj_Get(ObjId id)
{
    return IdValid(id) ? Node(id & NODE_INDEX)->obj : NULL;
}
RE_HOOK(0x00430420, Obj_Get);

ObjFrame* __fastcall Obj_GetFrame(ObjId id)
{
    GameObj* obj = Obj_Get(id);
    return obj != NULL ? obj->frame : NULL;
}
RE_HOOK(0x00430460, Obj_GetFrame);

// Moves the object by dir * scale. In levels with rooms its model's room follows, measured one unit below the position.
void __fastcall Obj_Move(GameObj* obj, const HalVec3* dir, f32 scale)
{
    HalVec3* pos = &obj->frame->pos;
    HalVec3 from = { pos->x, pos->y - 1.0f, pos->z };
    pos->x = scale * dir->x + pos->x;
    pos->y = scale * dir->y + pos->y;
    pos->z = scale * dir->z + pos->z;
    if (g_LevelHasRooms && obj->inst != NULL) {
        HalVec3 to = { pos->x, pos->y - 1.0f, pos->z };
        u16* room = &((ModelInst*)obj->inst)->unk_0e;
        World_TrackRoom(*room, &from, &to, room, 0, 0, 1);
    }
}
RE_HOOK(0x004304B0, Obj_Move);

void __fastcall Obj_MoveByVelocity(GameObj* obj, u32 unused, f32 seconds)
{
    (void)unused;
    Obj_Move(obj, &((ObjBody*)obj->frame)->vel, seconds);
}
RE_HOOK(0x004305C0, Obj_MoveByVelocity);

void __fastcall Obj_MoveTo(GameObj* obj, const HalVec3* pos)
{
    const HalVec3* old = &obj->frame->pos;
    HalVec3 way = { pos->x - old->x, pos->y - old->y, pos->z - old->z };
    Obj_Move(obj, &way, 1.0f);
}
RE_HOOK(0x004305F0, Obj_MoveTo);

static u16 FindObj(u16 node, bool withFrame)
{
    while (node != NODE_NIL) {
        GameObj* obj = Node(node)->obj;
        if (obj != NULL && (!withFrame || obj->frame != NULL))
            break;
        node = Node(node)->next;
    }
    return node;
}

// The first object at or behind the node `list`. *next, if given, is where List_Next continues.
ObjId __fastcall List_First(ObjId list, u32* next)
{
    u16 node = IdValid(list) ? FindObj(list & NODE_INDEX, false) : NODE_NIL;
    if (node == NODE_NIL)
        return NODE_NIL;
    if (next != NULL)
        *next = Node(node)->next;
    return Node(node)->obj->id;
}
RE_HOOK(0x00430640, List_First);

ObjId __fastcall List_Next(u32* next)
{
    u16 node = FindObj((u16)*next, false);
    if (node == NODE_NIL)
        return NODE_NIL;
    *next = Node(node)->next;
    return Node(node)->obj->id;
}
RE_HOOK(0x00430700, List_Next);

// The same for objects that have a frame.
ObjFrame* __fastcall List_FirstFrame(ObjId list, u32* next)
{
    u16 node = IdValid(list) ? FindObj(list & NODE_INDEX, true) : NODE_NIL;
    if (node == NODE_NIL)
        return NULL;
    if (next != NULL)
        *next = Node(node)->next;
    return Node(node)->obj->frame;
}
RE_HOOK(0x00430780, List_FirstFrame);

ObjFrame* __fastcall List_NextFrame(u32* next)
{
    u16 node = FindObj((u16)*next, true);
    if (node == NODE_NIL)
        return NULL;
    *next = Node(node)->next;
    return Node(node)->obj->frame;
}
RE_HOOK(0x00430820, List_NextFrame);
