// RE_JUNK, see junk.c.
#pragma once
#include "gsys/base.h"

void re_JunkFill(void* p, u32 size, const void* who);
void re_JunkForget(const void* p);
