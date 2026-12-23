// The picture that a menu page shows, loaded into materials that exist already.
// ghidra: 97
#pragma once
#include "gsys/gsys.h"

typedef struct Picture {
    u16 numTiles;                   /* +0x00 */
    u16 unk_02;
    const char* P32 name;               /* +0x04 */
    u16 tileW, tileH;               /* +0x08 */
    u32 flags;                      /* +0x0c of the texture */
    const char* P32 alphaName;          /* +0x10 may be NULL */
    u16 firstTile;                  /* +0x14 in g_PictureTiles */
    u16 unk_16;
} Picture;                          /* 0x18 */

void __cdecl Picture_NopInit(void);
void __cdecl Picture_NopFree(void);
u8 __fastcall Picture_IsLoaded(u32 id);
void __cdecl Picture_NopWait(void);
u32 __fastcall Picture_Load(const Picture* picture);
