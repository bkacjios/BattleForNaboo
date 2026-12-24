// The picture that a menu page shows, loaded into materials that exist already.
// ghidra: 97
#pragma once
#include "gsys/gsys.h"

typedef struct Picture {
    u16 numTiles;                   /* +0x00 */
    u16 unk_02;
    const char* name;               /* +0x04 */
    u16 tileW, tileH;               /* +0x08 */
    u32 flags;                      /* +0x0c of the texture */
    const char* alphaName;          /* +0x10 may be NULL */
    u16 firstTile;                  /* +0x14 in g_PictureTiles */
    u16 unk_16;
} Picture;                          /* 0x18 */
RE_CHECK_LAYOUT32(sizeof(Picture) == 0x18, "Picture");

// The pictures of the pages, each list ended by one without tiles.
RE_VAR(0x0052D8D8, Picture [11], g_TitlePictures);
RE_VAR(0x0052DEE0, Picture [2], g_ResultsPictures);
RE_VAR(0x0052E490, Picture [12], g_OptionsPictures);
RE_VAR(0x0052ECA8, Picture [7], g_RecordPictures);
RE_VAR(0x0052F230, Picture [15], g_CodePictures);
RE_VAR(0x0052F888, Picture [5], g_ControlPictures);
RE_VAR(0x00530108, Picture [17], g_SelectGamePictures);
RE_VAR(0x005308A8, Picture [10], g_LevelPictures);

void __cdecl Picture_NopInit(void);
void __cdecl Picture_NopFree(void);
u8 __fastcall Picture_IsLoaded(u32 id);
void __cdecl Picture_NopWait(void);
u32 __fastcall Picture_Load(const Picture* picture);
