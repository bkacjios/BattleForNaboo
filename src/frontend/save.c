// Saved games, the ranking, the options that are saved with them, and the codes that switch cheats on.
#include <string.h>
#include "re/hook.h"
#include "frontend/save.h"
#include "hal/hal.h"
#include "gsys/input.h"
#include "main/hal_helper.h"
#include "main/speech.h"
#include "musyx/lib.h"
#include "main/game_flags.h"


RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x0040BE30, u8, __fastcall, hal_SetClearRectList, (ClearRectList* rects));
RE_FUNC(0x004273F0, u32, __cdecl, gsys_GetPhysicalMemory, (void));
RE_FUNC(0x00427440, u8, __cdecl, gsys_GetMemoryModel, (void));
RE_FUNC(0x004B92B0, void, __fastcall, Keys_SetDefaults, (void* player));

RE_VAR(0x00557090, SaveData*, g_Save);
RE_VAR_DEF(0x00557090, 4, SaveData*, g_Save);
#define g_SaveThread        RE_GLOBAL(0x00557094, u32)          // 0: saves are written right away
#define g_SaveReset         RE_GLOBAL(0x0055708C, u8)           // the callback asks for an empty saved game
#define g_SaveFailed        RE_GLOBAL(0x00543081, u8)           // a write failed, or there is no save
#define g_BigMemory         RE_GLOBAL(0x0054307F, u8)
RE_VAR(0x00521590, AppDescriptor, g_AppDescriptor);
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_InputLocked       RE_GLOBAL(0x00543080, u8)
#define g_Language          RE_GLOBAL(0x00543048, u8)           // first of the 0x60 bytes of the player's settings
#define g_Keys              RE_ARRAY(0x00543049, u8)            // [42]
#define g_OptionFlags        RE_GLOBAL(0x00543074, u32)          // options and cheats
#define g_OptionFlags2      RE_GLOBAL(0x00543078, u32)
#define g_Volumes           RE_ARRAY(0x0054307C, u8)            // [3] effects, music, speech
#define g_TechItems         RE_GLOBAL(0x00543082, u16)
#define g_PlayerName        RE_ARRAY(0x00543084, char)          // [4]
#define g_Medals            RE_ARRAY(0x00543088, u8)            // [LEVELS] by level
#define g_LastLevel         RE_GLOBAL(0x0054309C, u8)
#define g_SaveSlot          RE_GLOBAL(0x005430A6, u8)
#define g_PlayerNumber      RE_GLOBAL(0x005430A7, u8)
RE_VAR(0x005319D8, const char* [10], g_RankingNames);  // [10] of the ranking before anyone has played
RE_VAR_DATA(0x005319D8, 0x28, const char* [10], g_RankingNames,
{
    "SIG", "MFK", "BVT", "HOL", "BRI", "FLO", "JUE", "TOM", "BRE", "THG",
});
#define g_CheatCrcs         RE_ARRAY(0x00531A3C, u32)           // [27]

enum { LEVELS = 20, CHEATS = 27, CHEAT_RESERVED = 10, ITEM_GLOBAL = 0x42 };

// ------------------------------------------------------------------ the block and its writing

// The answers to gsys_save: 5 = the file is there and may be overwritten, 6 = start over.
u32 __stdcall Save_Callback(u32 error)
{
    if (error == 5)
        return 1;
    if (error == 6) {
        g_SaveReset = 1;
        return 2;
    }
    return 0;
}
RE_HOOK(0x004C6920, Save_Callback);

// Draws empty frames. Quirk: with memory model 1 the count starts over each frame, so it never ends for more than one.
void __fastcall Video_ShowBlankFrames(s32 frames)
{
    HalView view;
    memset(&view, 0, sizeof view);
    view.width = (s16)g_AppDescriptor.video.width;
    view.height = (s16)g_AppDescriptor.video.height;
    view.centerX = (s16)((s16)g_AppDescriptor.video.width >> 1);
    view.centerY = (s16)((s16)g_AppDescriptor.video.height >> 1);
    view.fovDeg = 45.0f;
    view.zNear = 0.5f;
    view.zFar = 10.0f;
    hal_MtxIdentity(&view.view);
    hal_SetBorderColor(0, 0, 0);
    hal_SetBorderFlagA(1);
    hal_SetBorderFlagC(1);
    hal_SetBorderFlagB(1);
    hal_SetClearRectList(NULL);
    for (s32 i = 0; i < frames; i++) {
        gsys_PollInput();
        hal_Nop_406990();
        hal_BeginFrame();
        hal_RenderView(&view);
        hal_TerminateFrameDL();
        hal_EndFrame();
#ifndef RE_FIXES
        if (gsys_GetMemoryModel() == 1)
            i = 0;
#endif
    }
}
RE_HOOK(0x004C6700, Video_ShowBlankFrames);

// Loads the saved game at startup, or starts an empty one.
void __cdecl Save_Init(void)
{
    g_SaveReset = 0;
    g_SaveThread = 0;
    Video_ShowBlankFrames(16);
    g_Save = gsys_malloc(SAVE_SIZE, 0x80);
    memset(g_Save, 0, SAVE_SIZE);
    Player_SetDefaults();
    g_LevelResGroup = gsys_RegisterResource((const char*)RE_ADDR(0x005216A4));                   // "data"
    GsysSaveDesc* desc = Data_LoadResourceEx((const char*)RE_ADDR(0x00531A30), 0);               // "gamesave"
    desc->dataSize = SAVE_SIZE;
    u8 ok = gsys_InitSaves(desc, (GsysSaveFn)RE_CODE(0x004C6920));
    gsys_free(desc);
    gsys_UnregisterResource(g_LevelResGroup);
    if (!ok)
        g_SaveFailed = 1;
    if (g_SaveReset || !Save_Read() || g_Save->magic != SAVE_MAGIC) {
        Save_Reset();
        g_SaveReset = 0;
    }
    Video_ShowBlankFrames(32);
    g_InputLocked = 0;
    Save_ApplyOptions();
}
RE_HOOK(0x004C5AC0, Save_Init);

void __cdecl Save_Reset(void)
{
    memset(g_Save, 0, SAVE_SIZE);
    Player_SetDefaults();
    Ranking_Reset(0);
    Save_StoreOptions();
}
RE_HOOK(0x004C66C0, Save_Reset);

// The first copy, or the second if the first is bad.
u8 __cdecl Save_Read(void)
{
    if (g_SaveFailed)
        return 0;
    u32 error = gsys_ReadSave(0, 0, 0, g_Save, SAVE_SIZE);
    if ((u8)error)
        error = gsys_ReadSave(0, 0, 1, g_Save, SAVE_SIZE);
    return (u8)error == 0;
}
RE_HOOK(0x004C6810, Save_Read);

// Writes both copies, or asks the thread that does it unless now is set.
void __fastcall Save_Write(u8 now)
{
    g_Save->magic = SAVE_MAGIC;
    if (g_SaveThread != 0 && !now) {
        Save_WriteLater();
        return;
    }
    char name[16] = { 0 };      // Quirk: the original passes 16 bytes that it never set
    if ((u8)gsys_WriteSave(0, 0, 0, name, g_Save, SAVE_SIZE))
        g_SaveFailed = 1;
    if ((u8)gsys_WriteSave(0, 0, 1, name, g_Save, SAVE_SIZE))
        g_SaveFailed = 1;
}
RE_HOOK(0x004C6880, Save_Write);

void __cdecl Save_WriteLater(void)
{
    GsysMsg* msg = gsys_malloc(sizeof(GsysMsg) + 4, 0);
    memset(msg, 0, sizeof(GsysMsg) + 4);
    gsys_SendMsg(g_GameThreadId, g_SaveThread, msg, 0);
}
RE_HOOK(0x004C69A0, Save_WriteLater);

// ------------------------------------------------------------------ names and medals as bits

// Three characters of 5 bits each; the three behind 'Z' stand for '!', '?' and '&'.
void __fastcall Name_Unpack(u16 packed, char* name)
{
    name[0] = (char)((packed & 31) + 'A');
    name[1] = (char)(((packed >> 5) & 31) + 'A');
    name[2] = (char)(((packed >> 10) & 31) + 'A');
    name[3] = 0;
    for (u32 i = 0; i < 3; i++) {
        switch ((s8)name[i]) {
        case '[':  name[i] = '!'; break;
        case '\\': name[i] = '?'; break;
        case ']':  name[i] = '&'; break;
        }
    }
}
RE_HOOK(0x004C5FD0, Name_Unpack);

void __fastcall Name_Pack(u16* packed, const char* name)
{
    u8 c[3];
    for (u32 i = 0; i < 3; i++) {
        switch (name[i]) {
        case '!': c[i] = 26; break;
        case '&': c[i] = 28; break;
        case '?': c[i] = 27; break;
        default:  c[i] = (u8)(name[i] - 1) & 31; break;
        }
    }
    *packed = (u16)((((c[2] << 5) | c[1]) << 5) | c[0]);
}
RE_HOOK(0x004C6050, Name_Pack);

// counts, if given, gets the number of medals of each kind from 1 on.
void __fastcall Medals_Unpack(const u32* bits, u8* medals, u8* counts)
{
    if (counts != NULL)
        memset(counts, 0, 4);
    for (u32 i = 0; i < LEVELS; i++) {
        const u32 at = 3 * i, word = at / 32, shift = at % 32;
        u32 medal = (bits[word] >> shift) & 7;
        if (shift >= 30)
            medal |= (bits[word + 1] << (32 - shift)) & 7;
        medals[i] = (u8)medal;
        if (counts != NULL && medal != 0)
            counts[(s32)(medal - 1)]++;            // Quirk: kinds 5 to 7 count past the four
    }
}
RE_HOOK(0x004C60D0, Medals_Unpack);

void __fastcall Medals_Pack(u32* bits, const u8* medals)
{
    bits[0] = 0;
    bits[1] = 0;
    for (u32 i = 0; i < LEVELS; i++) {
        const u32 at = 3 * i, word = at / 32, shift = at % 32;
        const u32 medal = medals[i] & 7;
        bits[word] |= medal << shift;
        if (shift >= 30)
            bits[word + 1] |= medal >> (32 - shift);
    }
}
RE_HOOK(0x004C61B0, Medals_Pack);

// ------------------------------------------------------------------ the three players

void __fastcall Profile_Reset(u8 slot, const char* name)
{
    memset(g_Medals, 0, LEVELS);
    g_TechItems = 0;
    g_SaveSlot = slot;
    g_StartLevel = LEVEL_ESCAPE_FROM_THEED;
    g_LastLevel = 1;
    g_PlayerNumber = Save_FreePlayerNumber();
    memcpy(g_PlayerName, name, strlen(name) + 1);
}
RE_HOOK(0x004C5BE0, Profile_Reset);

void __fastcall Save_Load(u8 slot)
{
    const SaveSlot* s = &g_Save->slots[slot];
    g_StartLevel = (u8)((s->level >> 11) & 31);
    g_LastLevel = s->lastLevel;
    g_TechItems = s->cheats;
    g_SaveSlot = slot;
    g_PlayerNumber = s->player;
    Name_Unpack(s->name, g_PlayerName);
    Medals_Unpack(s->medals, g_Medals, NULL);
    if ((g_Save->flags & 3) != slot) {
        g_Save->flags &= 0xFC;
        g_Save->flags |= slot;
        Save_Write(0);
    }
}
RE_HOOK(0x004C5C70, Save_Load);

// Puts the player of the moment into a slot.
void __fastcall Save_Store(u8 slot)
{
    SaveSlot s;
    memset(&s, 0, sizeof s);
    hal_MemCopy(s.seen, g_Save->slots[slot].seen, SAVE_SEEN);
    s.level = (u16)(g_StartLevel << 11);
    s.cheats = g_TechItems;
    s.lastLevel = g_LastLevel;
    s.player = g_PlayerNumber;
    Name_Pack(&s.name, g_PlayerName);
    Medals_Pack(s.medals, g_Medals);
    Save_SetSlot(&s, slot);
}
RE_HOOK(0x004C5D50, Save_Store);

SaveSlot* __fastcall Save_GetSlot(u8 slot)
{
    if (!(g_Save->flags & (u8)(1u << ((slot + 2) & 31))))
        return NULL;
    return &g_Save->slots[slot];
}
RE_HOOK(0x004C5E20, Save_GetSlot);

void __fastcall Save_SetSlot(const SaveSlot* data, u8 slot)
{
    if (data != &g_Save->slots[slot])
        hal_MemCopy(&g_Save->slots[slot], data, sizeof(SaveSlot));
    g_Save->flags |= (u8)(1u << ((slot + 2) & 31));
    g_Save->flags &= 0xFC;
    g_Save->flags |= slot;
    Save_Write(0);
}
RE_HOOK(0x004C5E70, Save_SetSlot);

void __fastcall Save_DeleteSlot(u8 slot)
{
    memset(&g_Save->slots[slot], 0, sizeof(SaveSlot));
    g_Save->flags &= (u8)~(1u << ((slot + 2) & 31));
    Save_Write(0);
}
RE_HOOK(0x004C5F10, Save_DeleteSlot);

u8 __cdecl Save_GetUsedSlots(void)
{
    return (u8)((g_Save->flags >> 2) & 7);
}
RE_HOOK(0x004C5F80, Save_GetUsedSlots);

u8 __cdecl Save_GetLastSlot(void)
{
    return g_Save->flags & 3;
}
RE_HOOK(0x004C5FB0, Save_GetLastSlot);

// The lowest number that no slot and no entry of the ranking has; 255 if there is none.
u8 __cdecl Save_FreePlayerNumber(void)
{
    const SaveData* save = g_Save;
    u8 number;
    for (number = 1; number < 0xFF; number++) {
        u8 ranked = 0, used = 0;
        for (u32 i = 0; i < SAVE_RANKINGS; i++)
            if (save->ranking[i].player == number) {
                ranked = 1;
                break;
            }
        for (u32 i = 0; i < SAVE_SLOTS; i++)
            if (save->slots[i].player == number) {
                used = 1;
                break;
            }
        if (!used && !ranked)
            break;
    }
    return number;
}
RE_HOOK(0x004C62A0, Save_FreePlayerNumber);

// ------------------------------------------------------------------ the ranking

Ranking* __cdecl Save_GetRanking(void)
{
    return g_Save->ranking;
}
RE_HOOK(0x004C6280, Save_GetRanking);

// What a new score is compared with: the fields of the entry's score weighted by their rank, the player's own entry first.
s32 __fastcall Ranking_Key(u8 index)
{
    const Ranking* r = &g_Save->ranking[index];
    const s32 v = r->score;
    s32 key = ((v >> 15) & 31) * 2 + ((v >> 10) & 31);
    key = key * 2 + ((v >> 5) & 31);
    key = (key * 2 + (v & 31)) * 2;
    if (r->player == g_PlayerNumber)
        key++;
    return key;
}
RE_HOOK(0x004C6540, Ranking_Key);

void __fastcall Ranking_Set(u8 index, s32 score, u8 level)
{
    Name_Pack(&g_Save->ranking[index].name, g_PlayerName);
    g_Save->ranking[index].level = level;
    g_Save->ranking[index].score = score;
    g_Save->ranking[index].player = g_PlayerNumber;
}
RE_HOOK(0x004C65B0, Ranking_Set);

// Enters the player's medals into the ranking, at the old entry if there is one, then sorts.
// Quirk: a new player is placed by the score itself, the entries by their keys.
void __fastcall Ranking_Enter(u8 level)
{
    u8 counts[256] = { 0 };     // of each kind of medal; only 1 to 4 are used
    for (u32 i = 0; i < LEVELS; i++)
        if (g_Medals[i] != 0)
            counts[g_Medals[i]]++;
    const s32 score = (((((counts[4] << 5) | counts[3]) << 5) | counts[2]) << 5) | counts[1];

    u32 at;
    for (at = 0; at < SAVE_RANKINGS; at++)
        if (g_Save->ranking[at].player == g_PlayerNumber)
            break;
    if (at < SAVE_RANKINGS) {
        Ranking_Set((u8)at, score, level);
    } else {
        for (at = 0; at < SAVE_RANKINGS; at++)
            if (score >= Ranking_Key((u8)at))
                break;
        if (at < SAVE_RANKINGS) {
            for (u32 i = SAVE_RANKINGS - 1; i > at; i--)
                g_Save->ranking[i] = g_Save->ranking[(s32)(i - 1)];
            Ranking_Set((u8)at, score, level);
        }
    }

    for (u32 i = 0; i < SAVE_RANKINGS; i++) {
        for (u32 j = i + 1; j < SAVE_RANKINGS; j++) {
            const s32 other = Ranking_Key((u8)j);
            if (Ranking_Key((u8)i) < other) {
                const Ranking t = g_Save->ranking[i];
                g_Save->ranking[i] = g_Save->ranking[j];
                g_Save->ranking[j] = t;
            }
        }
    }
}
RE_HOOK(0x004C6330, Ranking_Enter);

void __fastcall Ranking_Reset(u8 write)
{
    for (u32 i = 0; i < SAVE_RANKINGS; i++) {
        Name_Pack(&g_Save->ranking[i].name, g_RankingNames[i]);
        g_Save->ranking[i].score = (s32)(9 - i);
        g_Save->ranking[i].level = (u8)(10 - i);
    }
    if (write)
        Save_WriteLater();
}
RE_HOOK(0x004C6630, Ranking_Reset);

// ------------------------------------------------------------------ options

u16 __cdecl Options_PackVolumes(void)
{
    return (u16)((((((g_Volumes[2] >> 2) & 31) << 5) | ((g_Volumes[1] >> 2) & 31)) << 5) | ((g_Volumes[0] >> 2) & 31));
}
RE_HOOK(0x004C6B00, Options_PackVolumes);

void __fastcall Options_UnpackVolumes(u16 packed)
{
    for (u32 i = 0; i < 3; i++) {
        u8 v = (u8)(((packed >> (5 * i)) & 31) << 2);
        if (v >= 0x40)
            v |= 3;
        g_Volumes[i] = v;
    }
}
RE_HOOK(0x004C6B50, Options_UnpackVolumes);

void __cdecl Save_ApplyOptions(void)
{
    Options_UnpackVolumes(g_Save->volumes);
    g_OptionFlags = g_Save->options;
    hal_MemCopy(g_Keys, g_Save->keys, SAVE_KEYS);
    g_OptionFlags &= 0xFF | OPT_HARD;
    g_OptionFlags2 &= ~1u;
}
RE_HOOK(0x004C69E0, Save_ApplyOptions);

// Writes the saved game if the volumes, the options or the keys have changed.
void __cdecl Save_StoreOptions(void)
{
    const u16 volumes = Options_PackVolumes();
    if (volumes == g_Save->volumes && g_OptionFlags == g_Save->options && memcmp(g_Save->keys, g_Keys, SAVE_KEYS) == 0)
        return;
    g_Save->volumes = volumes;
    g_Save->options = (u8)g_OptionFlags;
    hal_MemCopy(g_Save->keys, g_Keys, SAVE_KEYS);
    Save_Write(0);
}
RE_HOOK(0x004C6A60, Save_StoreOptions);

void __cdecl Player_SetDefaults(void)
{
    Options_Clear(&g_Language);
    Keys_SetDefaults(&g_Language);
    u32 memory = gsys_GetPhysicalMemory();
    g_SaveFailed = 0;
    g_BigMemory = memory > 0x400000;
}
RE_HOOK(0x004C6BD0, Player_SetDefaults);

void __fastcall Options_Clear(void* player)
{
    memset(player, 0, 0x60);
    Options_SetDefaultFlags();
    Options_SetDefaultSound();
}
RE_HOOK(0x004C6DC0, Options_Clear);

void __cdecl Options_SetDefaultFlags(void)
{
    g_OptionFlags = (g_OptionFlags & ~(OPT_SHOWROOM | OPT_SHOWROOM_ART)) | OPT_DEFAULTS;
}
RE_HOOK(0x004C6DF0, Options_SetDefaultFlags);

void __cdecl Options_SetDefaultSound(void)
{
    g_OptionFlags &= ~OPT_MONO;
    g_Volumes[0] = 0x7F;
    g_Volumes[1] = 0x7F;
    g_Volumes[2] = 0x7F;
    Options_ApplyVolumes();
}
RE_HOOK(0x004C6E10, Options_SetDefaultSound);

void __cdecl Options_ApplyVolumes(void)
{
    sndMasterVolume(g_Volumes[0], 0, 1, 0);
    sndMasterVolume(g_Volumes[1], 0, 0, 1);
    Speech_SetVolume(g_Volumes[2]);
    sndOutputMode((u8)g_OptionFlags & OPT_MONO);
}
RE_HOOK(0x004C6D70, Options_ApplyVolumes);

// ------------------------------------------------------------------ things seen

// Item 0 and 0x42 are seen by the game, the others by each player on their own.
static u8* SeenByte(u8 item)
{
    if (item == 0 || item == ITEM_GLOBAL)
        return &g_Save->seen[item >> 3];
    return &g_Save->slots[g_SaveSlot].seen[item >> 3];
}

u8 __fastcall Save_IsSeen(u8 item)
{
    return (*SeenByte(item) & (1u << (item & 7))) != 0;
}
RE_HOOK(0x004C6C10, Save_IsSeen);

void __fastcall Save_SetSeen(u8 item)
{
    if (Save_IsSeen(item))
        return;
    *SeenByte(item) |= (u8)(1u << (item & 7));
    Save_Write(0);
}
RE_HOOK(0x004C6CB0, Save_SetSeen);

// ------------------------------------------------------------------ cheat codes

u32* __cdecl Cheat_MakeCrcTable(void)
{
    u32* table = gsys_malloc(0x400, 0);
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (u32 k = 0; k < 8; k++)
            c = c & 1 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        table[i] = c;
    }
    return table;
}
RE_HOOK(0x004C7300, Cheat_MakeCrcTable);

u32 __fastcall Cheat_Crc(const u32* table, const u8* code)
{
    u32 crc = 0xFAC5FAC5;
    for (u32 i = 0; i < 8; i++)
        crc = (crc >> 8) ^ table[(code[i] ^ crc) & 0xFF];
    return crc;
}
RE_HOOK(0x004C72B0, Cheat_Crc);

// The number of the cheat that the 8 characters are the code of, or -1. The codes are stored as CRCs only.
s32 __fastcall Cheat_Find(const char* code)
{
    u32* table = Cheat_MakeCrcTable();
    const u32 crc = Cheat_Crc(table, (const u8*)code);
    s32 i;
    for (i = 0; i < CHEATS; i++)
        if (g_CheatCrcs[i] == crc)
            break;
    gsys_free(table);
    if (i == CHEAT_RESERVED || i == CHEATS)
        return -1;
    return i;
}
RE_HOOK(0x004C7240, Cheat_Find);

// Switches on what the code is for.
u8 __fastcall Cheat_Enter(const char* code)
{
    const s32 cheat = Cheat_Find(code);
    if (cheat >= 0 && cheat < CHEAT_RESERVED)
        g_OptionFlags |= OPT_OPEN_STORY << cheat;
    else if (cheat == 11)
        g_OptionFlags |= OPT_CAR;
    else if (cheat == 12 || cheat == 13) {
        g_OptionFlags |= cheat == 12 ? OPT_SHOWROOM : OPT_SHOWROOM_ART;
        Save_StoreOptions();
    } else if (cheat >= 14 && cheat <= 25)
        g_OptionFlags |= OPT_FAST_RELOAD << (cheat - 14);
    else if (cheat == 26)
        g_OptionFlags2 |= 1;
    return cheat != -1;
}
RE_HOOK(0x004C6E50, Cheat_Enter);
