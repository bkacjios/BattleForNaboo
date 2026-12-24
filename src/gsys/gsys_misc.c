// gsys: small queries about the machine.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>

u8 __cdecl gsys_Stub_4273b0(void)
{
    return 0;
}
RE_HOOK(0x004273B0, gsys_Stub_4273b0);

u8 __cdecl gsys_Stub_4273d0(void)
{
    return 0;
}
RE_HOOK(0x004273D0, gsys_Stub_4273d0);

u32 __cdecl gsys_GetPhysicalMemory(void)
{
    MEMORYSTATUS st;
    GlobalMemoryStatus(&st);
    return (u32)st.dwTotalPhys;
}
RE_HOOK(0x004273F0, gsys_GetPhysicalMemory);

// Length of a frame in seconds.
f32 __cdecl gsys_GetFrameTime(void)
{
    return 1.0f / 60.0f;
}
RE_HOOK(0x00427420, gsys_GetFrameTime);
