// Shared by hangar.c and hangar_screen.c: the two arrows of the hangar's screen.
#pragma once
#include "re/hook.h"
#include "main/score.h"

RE_VAR(0x0055B858, HudSprite, h_Arrow1);    // on the left, then the one on the right
RE_VAR(0x0055CD60, HudSprite, h_Arrow2);
// Their materials: as they are and lit
#define h_ArrowRightTile    RE_GLOBAL(0x0055CCF8, u16)      // "arrowf"
#define h_ArrowLeftLitTile  RE_GLOBAL(0x0055B764, u16)      // "arrowhif"
#define h_ArrowTile         RE_GLOBAL(0x0055B762, u16)      // "arrow"
#define h_ArrowLitTile      RE_GLOBAL(0x0055B766, u16)      // "arrowhi"
