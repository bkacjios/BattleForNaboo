// The game's random number generator (Park-Miller, 16807 mod 2^31 - 1), computed by Schrage's method.
#include "re/hook.h"
#include "main/random.h"

#define g_RandomSeed RE_GLOBAL(0x0055971C, s32)

void __fastcall Random_SetSeed(u32 seed)
{
    g_RandomSeed = seed;
}
RE_HOOK(0x004DCA90, Random_SetSeed);
RE_HOOK(0x004DCB20, Random_SetSeed);    // a second entry that only jumps to the first

// Quirk: the quotient is by 127773 as in Schrage's method, but it is multiplied back as 2^31 - 1.
static s32 Step(void)
{
    s32 s = g_RandomSeed;
    s = (s32)((u32)s * 16807u - (u32)(s / 127773) * 0x7FFFFFFFu);
    g_RandomSeed = s;
    if (s < 0) {
        s = (s32)((u32)s + 0x7FFFFFFFu);
        g_RandomSeed = s;
    }
    return s;
}

// 0..1
x87_ret __cdecl Random_Float(void)
{
    return Step() * (x87_ret)4.656613e-10f;
}
RE_HOOK(0x004DCAB0, Random_Float);

// 0..0x7fff
u32 __cdecl Random_Next(void)
{
    return Step() >> 6 & 0x7FFF;
}
RE_HOOK(0x004DCB40, Random_Next);
