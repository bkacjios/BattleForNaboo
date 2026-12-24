// Display-list commands that set up a material and its blending.
#include "re/hook.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

// DLOP_TEXTURE and DLOP_TEXENV. flags bit 1 clears the texenv mode byte, bit 0 is passed on.
u8* __fastcall hal_EmitMaterial(u8* dl, u16 material, u8 flags)
{
    dl = DLReserve(dl, 4);
    dl[0] = DLOP_TEXTURE;
    *(u16*)(dl + 2) = material;
    dl += 4;
    if (flags & 2) {
        dl = DLReserve(dl, 4);
        dl[0] = DLOP_TEXENV;
        dl[1] = 0;
        dl[2] = flags & 1;
    } else {
        dl = DLReserve(dl, 4);
        dl[0] = DLOP_TEXENV;
        dl[1] = 1;
        dl[2] = flags & 1;
    }
    return dl + 4;
}
RE_HOOK(0x004107D0, hal_EmitMaterial);

// DLOP_DEPTH from the object flags (bit 17 HALOBJ_NOZWRITE, bit 18 HALOBJ_NOZTEST), DLOP_MATERIAL when material flag 4
// is set, and DLOP_BLEND off.
u8* __fastcall hal_EmitBlendOpaque(u8* dl, u32 objectFlags, u16 material, u8 materialFlags)
{
    dl = DLReserve(dl, 4);
    dl[1] = !((objectFlags >> 17) & 1);
    dl[0] = DLOP_DEPTH;
    dl[2] = !((objectFlags >> 18) & 1);
    dl += 4;
    if (materialFlags & 4) {
        dl = DLReserve(dl, 4);
        dl[0] = DLOP_MATERIAL;
        *(u16*)(dl + 2) = material;
        dl += 4;
    }
    dl = DLReserve(dl, 4);
    dl[0] = DLOP_BLEND;
    dl[1] = 0;
    return dl + 4;
}
RE_HOOK(0x004108B0, hal_EmitBlendOpaque);

// The same for the transparent pass: no depth write and blending on.
u8* __fastcall hal_EmitBlendTrans(u8* dl, u32 objectFlags, u16 material, u8 materialFlags)
{
    dl = DLReserve(dl, 4);
    dl[0] = DLOP_DEPTH;
    dl[1] = 0;
    dl[2] = !((objectFlags >> 18) & 1);
    dl += 4;
    if (materialFlags & 4) {
        dl = DLReserve(dl, 4);
        dl[0] = DLOP_MATERIAL;
        *(u16*)(dl + 2) = material;
        dl += 4;
    }
    dl = DLReserve(dl, 4);
    dl[0] = DLOP_BLEND;
    dl[1] = 1;
    return dl + 4;
}
RE_HOOK(0x004109A0, hal_EmitBlendTrans);
