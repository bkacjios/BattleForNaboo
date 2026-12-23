// The medals of a level and the rank they add up to.
#include <string.h>
#include "re/hook.h"
#include "frontend/medal.h"
#include "main/hal_helper.h"

// An entry of the resource "medal_info": four medals for each level.
typedef struct MedalInfo {
    f32 minutes;                // +0x00
    u16 kills;                  // +0x04
    u8  accuracy;               // +0x06
    u8  unk_07;
    u8  saves;                  // +0x08
    u8  unk_09;
    u8  bonus;                  // +0x0a
    u8  unk_0b;
    u8  lives;                  // +0x0c
    u8  unk_0d[3];
} MedalInfo;
_Static_assert(sizeof(MedalInfo) == 16, "MedalInfo");

RE_VAR(0x005570A0, const MedalInfo* P32, g_MedalInfo);
RE_VAR_DEF(0x005570A0, 4, const MedalInfo* P32, g_MedalInfo);
#define g_MedalNeeds        RE_GLOBAL(0x005570A8, MedalNeeds)

enum { MEDAL_KINDS = 4, MEDAL_LEVELS = 20, RANK_TOP = 12 };

void __cdecl Medal_LoadRequirements(void)
{
    g_MedalInfo = Data_LoadResourceEx((const char*)RE_ADDR(0x00531AC0), 0);     // "medal_info"
}
RE_HOOK(0x004C7350, Medal_LoadRequirements);

// Levels and medals count from 1. The result is one buffer that the next call overwrites.
const MedalNeeds* __fastcall Medal_GetRequirements(u8 level, u8 medal)
{
    const MedalInfo* info = g_MedalInfo + (level * MEDAL_KINDS + medal) - 1;
    g_MedalNeeds.time = (s32)(s64)((long double)info->minutes * 60.0f);
    g_MedalNeeds.kills = info->kills;
    g_MedalNeeds.accuracy = info->accuracy;
    g_MedalNeeds.saves = info->saves;
    g_MedalNeeds.bonus = info->bonus;
    g_MedalNeeds.lives = info->lives;
    return &g_MedalNeeds;
}
RE_HOOK(0x004C7380, Medal_GetRequirements);

// One bit for each demand that is met; MEDAL_ALL: the medal is won.
u8 __fastcall Medal_CheckRequirements(const MedalNeeds* needed, const LevelStats* stats)
{
    const u8 percent = Medal_GetPercentDestroyed(stats);
    u8 met = (u32)stats->time > (u32)needed->time ? 0x3E : MEDAL_ALL;
    if (stats->kills < needed->kills)
        met &= 0xFD;
    if (percent < needed->accuracy)
        met &= 0xFB;
    if (stats->bonusActors < needed->saves)
        met &= 0xF7;
    if (stats->bonus < needed->bonus)
        met &= 0xEF;
    if (stats->lives < (s32)needed->lives)
        met &= 0xDF;
    return met;
}
RE_HOOK(0x004C7410, Medal_CheckRequirements);

// The accuracy: hits of 100 shots, not above 100.
u8 __fastcall Medal_GetPercentDestroyed(const LevelStats* stats)
{
    if (stats->shots == 0)
        return 0;
    const u8 percent = (u8)(stats->hits * 100u / stats->shots);
    return percent > 100 ? 100 : percent;
}
RE_HOOK(0x004C74A0, Medal_GetPercentDestroyed);

// The best medal of the level that is won, 4 the best, 0 none.
u8 __fastcall Medal_GetEarned(u8 level, const LevelStats* stats)
{
    u8 medal;
    for (medal = MEDAL_KINDS; medal >= 1; medal--)
        if (Medal_CheckRequirements(Medal_GetRequirements(level, medal), stats) == MEDAL_ALL)
            break;
    return medal;
}
RE_HOOK(0x004C74E0, Medal_GetEarned);

// Ranks 0 to 11 by the points of the medals; 12 for the best medal in 18 levels.
static u8 Rank(u8 points)
{
    u8 rank = (u8)(points * 11 / 72);
    return rank >= RANK_TOP ? RANK_TOP - 1 : rank;
}

u8 __fastcall Medal_GetRank(const u8* medals)
{
    u8 points = 0, best = 0;
    for (u32 i = 0; i < MEDAL_LEVELS; i++) {
        const u8 m = medals[i];
        if (m == 0)
            continue;
        const u32 shift = (m - 1u) & 31;
        if (shift < 8)
            points += (u8)(1u << shift);        // 1, 2, 4, 8
        if (m == MEDAL_KINDS)
            best++;
    }
    const u8 rank = Rank(points);
    return best == 18 ? RANK_TOP : rank;
}
RE_HOOK(0x004C7530, Medal_GetRank);

// The same from the number of medals of each kind.
u8 __fastcall Medals_RankFromCounts(const u8* counts)
{
    u8 points = 0;
    for (u32 i = 0; i < MEDAL_KINDS; i++)
        points += (u8)(counts[i] << i);
    const u8 rank = Rank(points);
    return counts[MEDAL_KINDS - 1] == 18 ? RANK_TOP : rank;
}
RE_HOOK(0x004C75D0, Medals_RankFromCounts);

// 1 if the levels 1 to upTo, without the 12th, all have at least this medal. medals[1] is level 1.
u8 __fastcall Medals_AtLeast(u8 medal, u8 upTo, const u8* medals)
{
    u8 level = 1;
    if (upTo >= level) {
        do {
            if (level != 12 && medals[level] < medal)
                return 0;
            level++;
        } while (level <= upTo);
    }
    return 1;
}
RE_HOOK(0x004C7650, Medals_AtLeast);
