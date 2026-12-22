// The radar: timers, the tracked list and the texture upload. Loading, updating and drawing are still original.
#include "re/hook.h"
#include "main/radar.h"

#include <math.h>
#include <string.h>

#define g_Radar         RE_GLOBAL(0x00557110, Radar*)
#define g_GameConfig    RE_GLOBAL(0x0054C700, u8*)
#define g_AlertTime     RE_GLOBAL(0x005570E0, f32)
#define g_AlertOn       RE_GLOBAL(0x005570E4, u32)
#define g_AlertBlink    RE_GLOBAL(0x005570EC, u32)
#define g_ListCount     RE_GLOBAL(0x005570F4, s16)
#define g_List          RE_ARRAY(0x00557114, u32)       // [32]
#define g_LevelHasRooms RE_GLOBAL(0x00542D35, u8)
#define g_Unk_54310c    RE_GLOBAL(0x0054310C, u8)

RE_FUNC(0x00430420, u8*, __fastcall, Obj_Get, (u32 id));
RE_FUNC(0x004CC410, void, __fastcall, Radar_DrawTerrainRow, (Radar * radar, s32 row));
RE_FUNC(0x004CC610, void, __fastcall, Radar_DrawRoomRow, (Radar * radar, s32 row));

u8 __fastcall Radar_GetFlag(const Radar* radar)
{
    return radar->unk_dec;
}
RE_HOOK(0x004CC0E0, Radar_GetFlag);

// How well the radar's heading matches the craft's: 1 within 10 degrees, fading out to 0 at 30.
x87_ret __fastcall Radar_GetAlignment(const Radar* radar)
{
    const u8* craft = *(u8**)(g_GameConfig + 0x6C);
    f32 yaw_y = *(const f32*)(craft + 0xC);
    f32 yaw_x = *(const f32*)(craft + 0x14);
    x87_ret angle = Math_Atan2(yaw_y, yaw_x) * (x87_ret)57.29578f;
    if (radar->pointing == 0.0f)
        return 1.0f;
    x87_ret off = __builtin_fabsl(radar->heading - angle);
    if (off < 30.0) {
        if (off < 10.0)
            return 1.0f;
        return 1.0 - (off - 10.0) * 0.05;
    }
    return 0.0f;
}
RE_HOOK(0x004CC100, Radar_GetAlignment);

void __thiscall Radar_UpdateTimers(Radar* radar, f32 dt)
{
    if (radar->fade < 1.0f)
        radar->fade = (f32)((double)dt + radar->fade);
    double left = (double)g_AlertTime - dt;
    g_AlertTime = (f32)left;
    if (left < 0.0) {
        g_AlertOn = 0;
        g_AlertBlink = 0;
    } else {
        // Read back from memory: the time rounded to f32, as the original has it.
        g_AlertBlink = (s32)((double)*(volatile f32*)&g_AlertTime * 4.0f) & 1;
    }
}
RE_HOOK(0x004CDDF0, Radar_UpdateTimers);

// Draws the whole map anew at the craft's position.
void __cdecl Radar_Reset(void)
{
    const f32* craft = *(f32**)(g_GameConfig + 0x6C);
    Radar* radar = g_Radar;
    radar->row = (s32)((double)radar->unk_dc0 * craft[0]) & ~1;
    radar->column = (s32)((double)radar->unk_dc4 * craft[2]) & ~1;
    if (g_LevelHasRooms != 0) {
        for (s32 i = -32; i < 32; i += 2)
            Radar_DrawRoomRow(radar, radar->row + i);
    } else if (g_Unk_54310c != 0) {
        for (s32 i = -32; i < 32; i += 2)
            Radar_DrawTerrainRow(radar, radar->row + i);
    } else {
        memset(radar->pixels, 0, sizeof(radar->pixels));
    }
    radar->unk_da8 = 0;
    Radar_SwizzleTexture(radar->texture, radar->pixels);
    radar->unk_db8 = 0xFFFF;
    radar->fade = 0.0f;
}
RE_HOOK(0x004CDE80, Radar_Reset);

void __cdecl Radar_ClearList(void)
{
    g_ListCount = 0;
}
RE_HOOK(0x004CDF90, Radar_ClearList);

void __fastcall Radar_AddToList(u32 obj)
{
    s16 count = g_ListCount;
    if (count < 32) {
        g_List[count] = obj;
        g_ListCount = count + 1;
    }
}
RE_HOOK(0x004CDFB0, Radar_AddToList);

// Starts the alert for the object named at data + 0x38.
void __fastcall Radar_Alert(const u8* data)
{
    u32 id = *(const u32*)(data + 0x38);
    if (id == 0xFFFF)
        return;
    u8* obj = Obj_Get(id);
    if (obj == NULL)
        return;
    g_AlertTime = 2.0f;
    g_AlertOn = 1;
    g_AlertBlink = 1;
    obj[0x19] |= 1;
}
RE_HOOK(0x004CDFE0, Radar_Alert);

// Copies 64 rows of 32 bytes, with the two halves of every 8 bytes swapped in every other row.
void __fastcall Radar_SwizzleTexture(u8* dst, const u8* src)
{
    for (int row = 0; row < 64; row++) {
        u32 swap = (row & 1) << 2;
        for (u32 i = 0; i < 32; i++)
            dst[i ^ swap] = *src++;
        dst += 32;
    }
}
RE_HOOK(0x004CE030, Radar_SwizzleTexture);
