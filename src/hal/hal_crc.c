// CRC-32 (reflected, polynomial 0xEDB88320) with a table built on first use.
#include "re/hook.h"
#include "hal/hal.h"

#define g_halCrcTable RE_ARRAY(0x0053A020, u32)
#define g_halCrcTableBuilt RE_GLOBAL(0x0053A420, u32)

void __fastcall hal_Crc32BuildTable(void)
{
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        g_halCrcTable[i] = c;
    }
    g_halCrcTableBuilt = 1;
}
RE_HOOK(0x00418840, hal_Crc32BuildTable);

// Continue a CRC without the initial and final inversion.
u32 __fastcall hal_Crc32Update(u32 crc, const void* data, u32 size)
{
    if (!g_halCrcTableBuilt)
        hal_Crc32BuildTable();
    const u8* p = data;
    for (u32 i = 0; i < size; i++)
        crc = (crc >> 8) ^ g_halCrcTable[(p[i] ^ crc) & 0xff];
    return crc;
}
RE_HOOK(0x004187D0, hal_Crc32Update);

u32 __fastcall hal_Crc32(const void* data, u32 size)
{
    return ~hal_Crc32Update(0xffffffffu, data, size);
}
RE_HOOK(0x00418890, hal_Crc32);
