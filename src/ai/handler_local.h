// Globals and small helpers shared by the handlers of the level actors.
#pragma once
#include <string.h>
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "gsys/gsys.h"
#include "main/collide.h"

#define g_HitList           RE_ARRAY(0x005430EC, ObjId)        // [4]
#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_MachineMoveSounds RE_ARRAY(0x00522774, MoveSound)

// Not ported yet (terrain).
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment,
        (const HalVec3* pos, const HalVec3* move, CollideHit* hit, u32 flags));

static inline u32 Handler_Bits(f32 f)
{
    union { f32 f; u32 u; } bits = { f };
    return bits.u;
}

// Into the list of the hit lists and the object list of the actor's mode (0..3).
static inline void Handler_Enlist(GameObj* obj, u32 moving)
{
    switch (Ai_GetMode(obj->unk_10)) {
    case SIDE_FRIEND:
        List_Insert(g_ObjLists[4], obj);
        List_Insert(g_HitList[2], obj);
        break;
    case SIDE_ENEMY:
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList[1], obj);
        break;
    default:
        List_Insert(g_ObjLists[moving], obj);
        List_Insert(g_HitList[3], obj);
        break;
    }
    List_Insert(g_HitList[0], obj);
}
