// The credits.
// ghidra: 98
#pragma once
#include "main/textset.h"

typedef enum CreditsState {
    CREDITS_READ, CREDITS_FADEIN, CREDITS_HOLD, CREDITS_FADEOUT, CREDITS_SCROLL
} CreditsState;

typedef struct Credits {
    char* P32 next;                     /* +0x00 in the script */
    char* P32 script;                   /* +0x04 */
    f32   hold;                     /* +0x08 seconds the page stays */
    f32   alpha;                    /* +0x0c 0..1 */
    u32   used;                     /* +0x10 bit per text */
    u8    state;                    /* +0x14 CreditsState */
    u8    mode;                     /* +0x15 1 = the next page scrolls */
    u8    last;                     /* +0x16 the credits end with this page */
    u8    unk_17;
    char* P32 lines[16];                /* +0x18 of a scrolling page: left column, right column, centred lines */
    f32   scroll;                   /* +0x58 */
    f32   speed;                    /* +0x5c per second */
} Credits;                          /* 0x60 */

void __cdecl Credits_Run(void);
Credits* __cdecl Credits_Create(void);
void __thiscall Credits_Update(Credits* c, f32 fade, f32 dt);
u32 __fastcall Credits_ReadPage(Credits* c);
void __fastcall Credits_AllocLines(Credits* c);
u8 __thiscall Credits_Scroll(Credits* c, f32 dt);
