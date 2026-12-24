// Game objects: every entity of a level is a GameObj with a message handler. Objects are grouped in lists.
// ghidra: 71
#pragma once
#include "gsys/base.h"
#include "hal/hal.h"

enum { NODE_NIL = 0xffff, NUM_NODES = 0x800, NUM_OBJS = 0xc0, MAX_OBJ_GROUPS = 16 };

// Ids of objects and lists: the index of a node, and in the upper 16 bits its generation, which changes when the node is
// freed. So an old id is recognized.
typedef u32 ObjId;

typedef enum ObjMsg {
    MSG_CREATE = 1,      // data: the parameters given to Obj_Create
    MSG_DESTROY = 2,
    MSG_UPDATE = 3,      // data: f32* seconds
    MSG_DRAW = 4,           // data: the views; not for objects with OBJF_NOT_DRAWN
    MSG_HIT = 5,         // data: DamageMsg*
    MSG_LOAD = 6,        // sent once to a handler, before the level starts: load the models
    MSG_NOTE = 7,        // data: AiOrderMsg*, an order of a script
    MSG_MODIFY_SHOT = 8, // data: WeaponModifyMsg*
    MSG_RELEASE = 9,     // to a trail whose owner is gone: fade and end; to the display: show the lives
    MSG_END_SHOW = 0x2000, // the fireworks
} ObjMsg;

enum {
    OBJF_SMALL_MEM = 1,  // 0x80 bytes of memory instead of 0x100
    OBJF_MEM_2     = 2,
    OBJF_NO_MEM    = 4,  // no block; the handler may set mem to one from gsys_malloc
    OBJF_DELETED   = 8,  // deleted as soon as it is unlocked
    OBJF_NEW       = 0x10, // created in this frame: no MSG_UPDATE yet, except from Obj_UpdateNew
    OBJF_NOT_DRAWN   = 0x20,
};

typedef struct ObjFrame {
    HalVec3 pos;
    HalVec3 fwd;
    HalVec3 up;
} ObjFrame;

typedef struct ObjBody {
    ObjFrame frame;
    HalVec3 vel;         // +24
} ObjBody;

typedef struct GameObj {
    void* handler;       // ObjHandlerFn
    void* mem;           // the handler's variables
    ObjFrame* frame;     // often an ObjBody
    void* inst;          // model instance
    struct AiRec* ai; // the variables of a computer-controlled object
    ObjId id;            // +14
    u16 flags;           // OBJF_
    u16 unk_1a;
    u8 memSlot;          // +1c
    u8 priority;
    u8 lock;             // a message is being delivered
    u8 numGroups;
    ObjId groups[16];    // +20 the nodes that refer to it
} GameObj;

typedef struct ObjNode {
    u16 prev;
    u16 next;
    u16 generation;
    u16 unk_06;
    GameObj* obj;
} ObjNode;

// The size of the memory blocks: with larger pointers the handlers' variables take more, up to twice as much.
enum {
    OBJMEM_LARGE = 0x100 * sizeof(void*) / 4,
    OBJMEM_SMALL = 0x80 * sizeof(void*) / 4,    // with OBJF_SMALL_MEM
};

typedef struct ObjMemPage {
    s8 freeCount;        // free blocks - 1
    s8 freeSlots[0x40];
    u8 unk_41[3];
    struct ObjMemPage* prev;
    struct ObjMemPage* next;
    u8 data[32 * OBJMEM_LARGE]; // +4c 32 large blocks or 64 small ones
} ObjMemPage;
RE_LAYOUT32(ObjMemPage, 0x204c);

// ghidra: off
typedef s32 (__fastcall *ObjHandlerFn)(GameObj* obj, s32 msg, void* data); // 0 stops the broadcast
// ghidra: on

void __cdecl Node_InitPool(void);
void __cdecl Node_ShutdownPool(void);
ObjId __fastcall List_Create(GameObj* owner);
ObjId __fastcall List_Insert(ObjId list, GameObj* obj);
u8 __fastcall List_Remove(ObjId list, GameObj* obj);
void __cdecl Node_FreePending(void);
void __fastcall Obj_UpdateNew(f32* seconds);
s32 __fastcall msg_SendToList(ObjId list, s32 msg, void* data);
void __cdecl Obj_InitPool(void);
void __cdecl Obj_ShutdownPool(void);
void __cdecl Obj_DeleteUnlocked(void);
ObjId __fastcall Obj_Create(void* handler, void* params, u16 flags, u8 priority);
void __fastcall Obj_AllocMem(GameObj* obj);
void __cdecl Obj_DeleteLowestPriority(void);
void __fastcall Obj_Delete(ObjId id);
void __fastcall Obj_FreeMem(GameObj* obj);
GameObj* __fastcall Obj_Get(ObjId id);
ObjFrame* __fastcall Obj_GetFrame(ObjId id);
void __fastcall Obj_Move(GameObj* obj, const HalVec3* dir, f32 scale);
void __fastcall Obj_MoveByVelocity(GameObj* obj, u32 unused, f32 seconds);
void __fastcall Obj_MoveTo(GameObj* obj, const HalVec3* pos);
ObjId __fastcall List_First(ObjId list, u32* next);
ObjId __fastcall List_Next(u32* next);
ObjFrame* __fastcall List_FirstFrame(ObjId list, u32* next);
ObjFrame* __fastcall List_NextFrame(u32* next);
