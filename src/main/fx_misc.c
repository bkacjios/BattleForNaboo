// Small pieces of several of the effect and screen systems.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/fx_misc.h"

#define g_Unk55B618        RE_GLOBAL(0x0055B618, u8*)
#define g_Set              RE_ARRAY(0x0055B628, u32)
#define g_SetCount         RE_GLOBAL(0x0055B6DC, u32)
#define g_SetUnk           RE_GLOBAL(0x0055B66C, u32)
#define g_Unk55B6FC        RE_GLOBAL(0x0055B6FC, u32)
#define g_Unk55B704        RE_GLOBAL(0x0055B704, u32)
#define g_GameConfig       RE_GLOBAL(0x0054C700, u8*)
#define g_SavedSettings    RE_ARRAY(0x0055B8C8, u8)
#define g_Unk55D27C        RE_GLOBAL(0x0055D27C, u8*)
#define g_Unk55D284        RE_GLOBAL(0x0055D284, void*)

#define g_AnnounceTimer    RE_GLOBAL(0x0055CDD4, f32)
#define g_AnnouncePlayer   RE_GLOBAL(0x0055B988, u32)
#define g_PlayerBlocks     RE_ARRAY(0x0055B9A8, u8)          // 0x4d4 bytes each
#define g_AnnounceSounds   RE_ARRAY(0x00532E00, u16)

RE_FUNC(0x004A9CC0, void, __fastcall, Sound_Unk_4A9CC0, (u16 sound, u8 volume, f32 a, u16 b));
RE_FUNC(0x004A9E00, void, __stdcall, Speech_Update, (f32 seconds));
RE_FUNC(0x004E54F0, u8, __fastcall, Unk_4E54F0, (void* a, u8* rgb, u32 b, u32 c, u32 d));
RE_FUNC(0x004E5B30, u8, __fastcall, Unk_4E5B30, (void* a, u8 b));
RE_FUNC(0x004EF6B0, void*, __cdecl, Unk_4EF6B0, (void));

void __cdecl Unk_4E4200_Free(void)
{
    if (g_Unk55B618 != NULL)
        gsys_free(g_Unk55B618);
    g_Unk55B618 = NULL;
}
RE_HOOK(0x004E4200, Unk_4E4200_Free);

void __fastcall Unk_4E4230_Clear(u8* p)
{
    *(u16*)p = 0;
    *(u16*)(p + 0xFC0) = 0;
}
RE_HOOK(0x004E4230, Unk_4E4230_Clear);

void __fastcall Unk_4E4590_Clear(u8* rgb)
{
    rgb[0] = 0;
    rgb[2] = 0;
    rgb[1] = 0;
}
RE_HOOK(0x004E4590, Unk_4E4590_Clear);

// Puts an entry at the head of the used list of the object at 0x55b618.
void __fastcall Unk_4E4A20_Link(u8* e)
{
    u8* head = *(u8**)(g_Unk55B618 + 0x174C);
    if (head != NULL)
        *(u8**)(head + 0x38) = e;
    head = *(u8**)(g_Unk55B618 + 0x174C);
    *(u32*)(e + 0x38) = 0;
    *(u8**)(e + 0x34) = head;
    *(u8**)(g_Unk55B618 + 0x174C) = e;
    (*(u32*)(g_Unk55B618 + 0x1748))++;
}
RE_HOOK(0x004E4A20, Unk_4E4A20_Link);

// All 32 entries back on the free list.
void __cdecl Unk_4E4A70_Reset(void)
{
    u8* base = g_Unk55B618;
    u8* e = base + 0xF8C;
    for (u32 i = 0; i < 0x20; i++, e += 0x3C) {
        *(u32*)(e + 0x3C) = 0;
        *(u8**)(e + 0x74) = i != 0 ? e : NULL;
        *(u8**)(e + 0x70) = i < 0x1F ? e + 0x78 : NULL;
    }
    *(u32*)(base + 0x174C) = 0;
    *(u32*)(base + 0x1748) = 0;
    *(u8**)(base + 0x1750) = base + 0xFC8;
}
RE_HOOK(0x004E4A70, Unk_4E4A70_Reset);

void __cdecl Unk_4E6340_ClearSet(void)
{
    for (s32 i = 0; i < 10; i++)
        g_Set[i] = 0;
    g_SetCount = 0;
    g_SetUnk = 0;
}
RE_HOOK(0x004E6340, Unk_4E6340_ClearSet);

void __fastcall Unk_4E6370_AddToSet(u32 value)
{
    g_Set[g_SetCount] = value;
    g_SetCount++;
}
RE_HOOK(0x004E6370, Unk_4E6370_AddToSet);

u8 __fastcall Unk_4E63A0_InSet(u32 value)
{
    for (u32 i = 0; i < g_SetCount; i++) {
        if (g_Set[i] == value)
            return 1;
    }
    return 0;
}
RE_HOOK(0x004E63A0, Unk_4E63A0_InSet);

void __cdecl Unk_4E6600_Reset(void)
{
    g_Unk55B704 = 0;
    g_Unk55B6FC = 0;
}
RE_HOOK(0x004E6600, Unk_4E6600_Reset);

void __stdcall Unk_4E6630_Set(u32 value)
{
    g_Unk55B704 = value;
}
RE_HOOK(0x004E6630, Unk_4E6630_Set);

// Remembers three settings of the current player.
void __cdecl Unk_4E8E30_SaveSettings(void)
{
    u8* config = g_GameConfig;
    u8* slot = g_SavedSettings + *(u32*)(config + 0x118) * 0x10;
    slot[0] = 1;
    *(u32*)(slot + 4) = *(u32*)(*(u8**)(config + 0x6C) + 0x34);
    *(u32*)(slot + 8) = *(u32*)(*(u8**)(config + 0x6C) + 0x150);
    slot[0xC] = (*(u8**)(config + 0x6C))[0x420];
}
RE_HOOK(0x004E8E30, Unk_4E8E30_SaveSettings);

void __cdecl Unk_4E8EA0_RestoreSettings(void)
{
    const u8* slot = g_SavedSettings + *(u32*)(g_GameConfig + 0x118) * 0x10;
    if (slot[0] == 0)
        return;
    *(u32*)(*(u8**)(g_GameConfig + 0x6C) + 0x34) = *(const u32*)(slot + 4);
    *(u32*)(*(u8**)(g_GameConfig + 0x6C) + 0x150) = *(const u32*)(slot + 8);
    (*(u8**)(g_GameConfig + 0x6C))[0x420] = slot[0xC];
}
RE_HOOK(0x004E8EA0, Unk_4E8EA0_RestoreSettings);

void __cdecl Unk_4EF480_SetFlag(void)
{
    if (g_Unk55D27C != NULL)
        g_Unk55D27C[0x29F9] = 1;
}
RE_HOOK(0x004EF480, Unk_4EF480_SetFlag);

void __cdecl Unk_4EF740_Create(void)
{
    if (g_Unk55D284 != NULL)
        gsys_free(g_Unk55D284);
    g_Unk55D284 = Unk_4EF6B0();
}
RE_HOOK(0x004EF740, Unk_4EF740_Create);

void __cdecl Unk_4EF770_Destroy(void)
{
    if (g_Unk55D284 != NULL)
        gsys_free(g_Unk55D284);
    g_Unk55D284 = NULL;
}
RE_HOOK(0x004EF770, Unk_4EF770_Destroy);

void __fastcall Unk_4E62F0_Query(void* a, u8* rgbOut, u32 b, u32 c)
{
    union {
        u32 all;
        u8 rgb[4];
    } buf;
    buf.all = c;
    Unk_4E54F0(a, buf.rgb, 0, b, c);
    if (rgbOut != NULL) {
        rgbOut[0] = buf.rgb[0];
        rgbOut[1] = buf.rgb[1];
        rgbOut[2] = buf.rgb[2];
    }
    Unk_4E5B30(a, 1);
}
RE_HOOK(0x004E62F0, Unk_4E62F0_Query);

// The current player's block.
void __thiscall Unk_4E8FD0_CopyPlayer(u32 index, void* out)
{
    __builtin_memcpy(out, g_PlayerBlocks + index * 0x4D4, 0x30);
}
RE_HOOK(0x004E8FD0, Unk_4E8FD0_CopyPlayer);

// Says the line for the player's current entry every 30 seconds, and runs the speech.
void __stdcall Unk_4E9920_Announce(f32 seconds)
{
    double left = (double)g_AnnounceTimer - seconds;
    g_AnnounceTimer = (f32)left;
    if (!(left >= 0.0)) {
        const u8* block = g_PlayerBlocks + g_AnnouncePlayer * 0x4D4;
        u32 n = *(const u32*)(block + 0x1F4);
        u16 sound = g_AnnounceSounds[*(const u32*)(block + n * 36 + 0x40)];
        if (sound != 0)
            Sound_Unk_4A9CC0((u16)(sound - 1), 0x73, 0.0f, 0x81);
        g_AnnounceTimer = 30.0f;
    }
    Speech_Update(seconds);
}
RE_HOOK(0x004E9920, Unk_4E9920_Announce);
