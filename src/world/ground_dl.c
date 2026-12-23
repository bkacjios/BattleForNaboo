// The display list the ground is drawn with: its start (render states, and a second chain when there is a second
// pass) and its end.
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"
#include "main/gameloop.h"
#include "world/ground.h"

#define g_SecondPass      RE_GLOBAL(0x005423EC, u8)
#define g_PassTextures    RE_ARRAY(0x0054A0FC, u16)
#define g_GroundUnk_54a180 RE_GLOBAL(0x0054A180, u16)
#define g_GroundUnk_54a184 RE_GLOBAL(0x0054A184, u32)
#define g_Map             RE_GLOBAL(0x00543120, const GroundMap* P32)


static inline void Ground_ClearCommand(u8* p)
{
    p[0] = 7;
    RE_AT(p + 2, u16) = 0;
    p[1] = 1;
    RE_AT(p + 4, u32) = 0;
    RE_AT(p + 8, u32) = 0;
    RE_AT(p + 0xc, u32) = 0;
    RE_AT(p + 0x10, u32) = 0;
}

void __fastcall Ground_BeginDraw(GroundNode* draw, u8* P32* dl, HalDLChain* chain, u32 pass)
{
    u8* p = hal_DLAllocBlock()->data;
    *dl = p;
    g_halDLEnd = p + 0xfff;
    if (g_SecondPass) {
        chain->head = NULL;
        hal_DLChainAlloc(chain);
    }
    draw->object.solidDL = *dl;
    draw->object.transDL = chain->data;
    if (g_SecondPass) {
        u8* c = chain->data;
        Ground_ClearCommand(c);
        c += 0x14;
        c[0] = 0xf;
        RE_AT(c + 2, u16) = g_PassTextures[pass & 0xff];
        c += 4;
        c[0] = 0xe;
        c[1] = 1;
        c += 4;
        c[0] = 0x10;
        c[1] = 2;
        c[2] = 1;
        c += 4;
        c[0] = 8;
        c[1] = 1;
        c += 4;
        c[0] = 0xd;
        c[1] = 1;
        c += 4;
        c[0] = 9;
        c[1] = 0;
        c[2] = 1;
        chain->data = c + 4;
    }

    const MapCell* cell = g_Map->cells;
    p = DLReserve(*dl, 0x14);
    Ground_ClearCommand(p);
    p = DLReserve(p + 0x14, 4);
    p[0] = 0xf;
    RE_AT(p + 2, u16) = g_Map->materials[cell->tile[0][0] - 1];
    p = DLReserve(p + 4, 4);
    p[0] = 0xe;
    p[1] = 0;
    p = DLReserve(p + 4, 4);
    p[0] = 0x10;
    p[1] = 1;
    p[2] = 0;
    p = DLReserve(p + 4, 4);
    p[0] = 8;
    p[1] = 1;
    p = DLReserve(p + 4, 4);
    p[0] = 0xd;
    p[1] = 1;
    p = DLReserve(p + 4, 4);
    p[0] = 9;
    p[1] = 1;
    p[2] = 0;
    *dl = p + 4;
    g_GroundUnk_54a184 = 0;
    g_GroundUnk_54a180 = 0xffff;
}
RE_HOOK(0x0047C7D0, Ground_BeginDraw);

// Ends the lists and puts the node at the front of the view's second list.
void __fastcall Ground_EndDraw(DrawView* view, HalNode* node, u8* P32* dl, HalDLChain* chain)
{
    **dl = 0;
    if (g_SecondPass) {
        *chain->data = 0;
        hal_DLAppendChain(chain);
    }
    node->next = view->lists[1];
    view->lists[1] = node;
    view->lists[2] = node;
}
RE_HOOK(0x0047CB80, Ground_EndDraw);
