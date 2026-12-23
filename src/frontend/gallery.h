// The extra pages that show pictures: the team, the time line, and the concept art with its juke box.
// ghidra: 142
#pragma once

#include "main/textset.h"

// The line of choices under the concept art.
typedef struct GalleryMenu {
    const char* P32 title;              /* +0x00 */
    u32  kind;                      /* +0x04 */
    u32  back;                      /* +0x08 the page the back button goes to; kind: leave */
    char* P32 texts[8];                 /* +0x0c */
    u32  ids[8];                    /* +0x2c GALLERY_ITEM_; 0: cannot be chosen */
    s16  pos[8][2];                 /* +0x4c in the 640 x 480 layout */
    s16  titlePos[2];               /* +0x6c */
    f32  scales[8];                 /* +0x70 */
    u32  next[8];                   /* +0x90 the page an item leads to */
    u8   selected;                  /* +0xb0 */
    u8   count;                     /* +0xb1 */
    s16  offsetY;                   /* +0xb2 */
    u16  mask;                      /* +0xb4 items with a text */
    u8   unk_b6[2];
    f32  glow;                      /* +0xb8 of the chosen item's shadow, 0-2 */
    f32  time;                      /* +0xbc */
    u8   unk_c0[0xc];
    f32  itemX[8];                  /* +0xcc where the texts went, in screen pixels */
    f32  itemY[8];                  /* +0xec */
    f32  titleX, titleY;            /* +0x10c */
    u8   unk_114[4];
} GalleryMenu;
_Static_assert(sizeof(GalleryMenu) == 0x118, "GalleryMenu");

enum { GALLERY_TEAM = 0, GALLERY_TIME = 1, GALLERY_CONCEPT = 2 };

void __fastcall Gallery_Run(u32 kind);
void __fastcall Gallery_SetSong(GalleryMenu* menu, s32 song);
void __fastcall Gallery_LoadConceptArt(s32 picture);
void __fastcall Gallery_LoadPicture(const char* name);
u8 __cdecl Gallery_IsPictureReady(void);
struct BitmapList* __cdecl Gallery_GetBitmaps(void);
GalleryMenu* __fastcall Gallery_InitMenu(u8 kind);
void __fastcall Gallery_PlaceItems(GalleryMenu* menu, u32 which, u8 hide);
void __fastcall Gallery_DrawItems(GalleryMenu* menu, u8 moving, f32 t, u8 slide);
void __cdecl Gallery_CreateTexts(void);
void __fastcall Gallery_Colour(u32* r, u32* g, u32* b, f32 t);
