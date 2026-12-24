// The saved game: three players, the ranking, the options and which things have been seen. One block of 0x104 bytes,
// written twice (gsys_WriteSave, slot 0 and 1) so that one good copy is left if a write fails.
// ghidra: 139
#pragma once

#include "gsys/gsys.h"

enum { SAVE_SLOTS = 3, SAVE_RANKINGS = 10, SAVE_MAGIC = 0xD1, SAVE_SIZE = 0x104, SAVE_KEYS = 42, SAVE_SEEN = 9 };

typedef struct SaveSlot {
    u16 cheats;                 // +0x00
    u16 unk_02;
    u32 medals[2];              // +0x04 20 medals of 3 bits
    u16 level;                  // +0x0c bits 11-15: the level the player is at
    u16 name;                   // +0x0e three characters of 5 bits
    u8  lastLevel;              // +0x10 the last one that is open
    u8  player;                 // +0x11 the number the ranking knows the player by
    u8  seen[SAVE_SEEN];        // +0x12
    u8  unk_1b;
} SaveSlot;                     // 0x1c

typedef struct Ranking {
    u16 name;                   // +0x00 packed as in SaveSlot
    u8  level;                  // +0x02
    u8  unk_03;
    s32 score;                  // +0x04 the medals of each kind, 5 bits each
    u8  player;                 // +0x08
    u8  unk_09[3];
} Ranking;                      // 0xc

typedef struct SaveData {
    SaveSlot slots[SAVE_SLOTS];         // +0x00
    Ranking  ranking[SAVE_RANKINGS];    // +0x54
    u8  flags;                          // +0xcc bits 0-1: the slot last used, bits 2-4: the slots in use
    u8  magic;                          // +0xcd SAVE_MAGIC
    u16 volumes;                        // +0xce 5 bits each: effects, music, speech
    u8  options;                        // +0xd0 the low byte of the option flags
    u8  keys[SAVE_KEYS];                // +0xd1
    u8  seen[SAVE_SEEN];                // +0xfb things seen by any player
} SaveData;                             // 0x104
RE_LAYOUT(SaveSlot, 0x1c);
RE_LAYOUT(Ranking, 0xc);
RE_LAYOUT(SaveData, SAVE_SIZE);      // as the file has it

void __cdecl Save_Init(void);
u32 __stdcall Save_Callback(u32 error);
void __fastcall Profile_Reset(u8 slot, const char* name);
void __fastcall Save_Load(u8 slot);
void __fastcall Save_Store(u8 slot);
SaveSlot* __fastcall Save_GetSlot(u8 slot);
void __fastcall Save_SetSlot(const SaveSlot* data, u8 slot);
void __fastcall Save_DeleteSlot(u8 slot);
u8 __cdecl Save_GetUsedSlots(void);
u8 __cdecl Save_GetLastSlot(void);
void __fastcall Name_Unpack(u16 packed, char* name);
void __fastcall Name_Pack(u16* packed, const char* name);
void __fastcall Medals_Unpack(const u32* bits, u8* medals, u8* counts);
void __fastcall Medals_Pack(u32* bits, const u8* medals);
Ranking* __cdecl Save_GetRanking(void);
u8 __cdecl Save_FreePlayerNumber(void);
void __fastcall Ranking_Enter(u8 level);
s32 __fastcall Ranking_Key(u8 index);
void __fastcall Ranking_Set(u8 index, s32 score, u8 level);
void __fastcall Ranking_Reset(u8 write);
void __cdecl Save_Reset(void);
void __fastcall Video_ShowBlankFrames(s32 frames);
u8 __cdecl Save_Read(void);
void __fastcall Save_Write(u8 now);
void __cdecl Save_WriteLater(void);
void __cdecl Save_ApplyOptions(void);
void __cdecl Save_StoreOptions(void);
u16 __cdecl Options_PackVolumes(void);
void __fastcall Options_UnpackVolumes(u16 packed);
void __cdecl Player_SetDefaults(void);
u8 __fastcall Save_IsSeen(u8 item);
void __fastcall Save_SetSeen(u8 item);
void __cdecl Options_ApplyVolumes(void);
void __fastcall Options_Clear(void* player);
void __cdecl Options_SetDefaultFlags(void);
void __cdecl Options_SetDefaultSound(void);
u8 __fastcall Cheat_Enter(const char* code);
s32 __fastcall Cheat_Find(const char* code);
u32 __fastcall Cheat_Crc(const u32* table, const u8* code);
u32* __cdecl Cheat_MakeCrcTable(void);
