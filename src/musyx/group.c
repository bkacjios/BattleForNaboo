// MusyX sound groups.
#include "musyx/lib.h"

void __cdecl sndGroupStackReset(void)
{
    g_groupStackDepth = 0;
}
RE_HOOK(0x004F5AB0, sndGroupStackReset);
