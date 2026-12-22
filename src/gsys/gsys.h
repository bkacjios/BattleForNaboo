// gsys, Factor 5's platform layer: memory, threads and messages, files, resources, input, log window.
// ghidra: 10
// The public functions are __stdcall, small internal ones __fastcall.
#pragma once
#include "gsys/base.h"

// ---------------------------------------------------------------- memory (gsys_memory.c)

typedef enum GsysMemFlag {
    GSYS_MEM_FIXED    = 0x001, /* set by gsys_malloc when bits 0-1 are clear; "NOSWAP" in the block list */
    GSYS_MEM_MOVEABLE = 0x002, /* no effect any more */
    GSYS_MEM_FILL_FF  = 0x010, /* fill the block with 0xFF */
    GSYS_MEM_ALT_LIST = 0x020, /* the permanent list too */
    GSYS_MEM_PERM     = 0x080, /* permanent list; gsys_free only checks this one */
    GSYS_MEM_VIRTUAL  = 0x200  /* from VirtualAlloc; set by gsys_malloc above 1 MB */
} GsysMemFlag;

/* Bookkeeping record, 256 per page. */
typedef struct GsysMemRecord {
    void *caller;        /* +0x00 return address of the gsys_malloc call */
    void *block;         /* +0x04 GsysMemBlockHeader* */
    u32   size;          /* +0x08 requested size, 0 = unused record */
    u32   heapSize;      /* +0x0c size with header, padding and guards */
    u16   flags;         /* +0x10 GsysMemFlag */
    u16   index;         /* +0x12 own index in the page */
    u16   nextFree;      /* +0x14 */
    u16   prevFree;      /* +0x16 */
} GsysMemRecord;

typedef struct GsysMemPage {
    GsysMemRecord rec[256];
    u16           freeCount;     /* +0x1800 */
    u16           freeHead;      /* +0x1802 */
    struct GsysMemPage *next;    /* +0x1804 */
    struct GsysMemPage *prev;    /* +0x1808 */
} GsysMemPage;                   /* 0x180c */

/* In front of every block. After the block, from its size on: 0xCD up to the end, at least 8 bytes. */
typedef struct GsysMemBlockHeader {
    GsysMemPage   *page;
    GsysMemRecord *record;
    u32            guard0;       /* 0xCDCDCDCD */
    u32            guard1;       /* 0xCDCDCDCD */
} GsysMemBlockHeader;

typedef struct GsysMemState {
    u8           cs[0x18];       /* +0x00 CRITICAL_SECTION */
    u32          heapBytes;      /* +0x18 taken from Windows, bookkeeping included */
    u32          freeBytes;      /* +0x1c */
    u32          availBytes;     /* +0x20 */
    GsysMemPage *permList;       /* +0x24 */
    u32          totalBytes;     /* +0x28 */
    GsysMemPage *tempList;       /* +0x2c freed by gsys_FreeTempMemory */
    u8           initialized;    /* +0x30 */
    u8           debugFill;      /* +0x31 fill freed blocks with 0xCD */
    u8           debugList;      /* +0x32 gsys_CheckMemory lists every block */
} GsysMemState;

/* Speed and kind of the processor, see gsys_GetCpuInfo. */
typedef struct GsysCpuInfo {
    u32 unk_00;
    u16 mhz;                     /* +0x04 */
    u8  type;                    /* +0x06 0 386, 1 486, 2 Pentium */
    u8  count;                   /* +0x07 */
} GsysCpuInfo;

u8 __stdcall gsys_InitMemory(u32 budget);
u8 __cdecl gsys_ShutdownMemory(void);
u8 __cdecl gsys_FreeTempMemory(void);
void* __stdcall gsys_malloc(u32 size, u32 flags);
void __stdcall gsys_free(void* ptr);
u32 __cdecl gsys_GetAvailMemory(void);
u32 __cdecl gsys_GetFreeMemory(void);
u8 __cdecl gsys_CheckMemory(void);
void __stdcall gsys_SetMemoryDebugFill(u8 on);
void __stdcall gsys_SetMemoryDebugList(u8 on);
u8 __cdecl gsys_IsMemoryInitialized(void);
