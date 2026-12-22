// The medals of a level and the rank they add up to.
// ghidra: 140
#pragma once

#include "main/gameloop.h"

// What a medal asks of a level.
typedef struct MedalNeeds {
    s32 time;                   // +0x00 frames at 60 a second
    u16 kills;                  // +0x04
    u8  accuracy;               // +0x06 percent
    u8  saves;                  // +0x07
    u8  bonus;                  // +0x08
    u8  lives;                  // +0x09
} MedalNeeds;

enum { MEDAL_ALL = 0x3F };

void __cdecl Medal_LoadRequirements(void);
const MedalNeeds* __fastcall Medal_GetRequirements(u8 level, u8 medal);
u8 __fastcall Medal_CheckRequirements(const MedalNeeds* needed, const LevelStats* stats);
u8 __fastcall Medal_GetPercentDestroyed(const LevelStats* stats);
u8 __fastcall Medal_GetEarned(u8 level, const LevelStats* stats);
u8 __fastcall Medal_GetRank(const u8* medals);
u8 __fastcall Medals_RankFromCounts(const u8* counts);
u8 __fastcall Medals_AtLeast(u8 medal, u8 upTo, const u8* medals);
