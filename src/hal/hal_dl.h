// Writing display-list commands: every command goes through DLReserve, which continues in a fresh block when the
// current one is full.
#pragma once
#include "re/hook.h"
#include "hal/hal.h"

// Last usable byte of the block being written.
#define g_halDLEnd RE_GLOBAL(0x00616D04, u8* P32)

// Room for a command of `size` bytes at p: p, or the start of a new block after a "next block" command (0xff).
// Quirk: a failed allocation is not noticed.
static inline u8* DLReserve(u8* p, u32 size)
{
    if (p + size > g_halDLEnd) {
        *p = 0xFF;
        p = (u8*)hal_DLAllocBlock() + 8;
        g_halDLEnd = p + 0xFFF;
    }
    return p;
}
