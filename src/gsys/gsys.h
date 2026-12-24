// gsys, Factor 5's platform layer: memory, threads and messages, files, resources, input, log window.
// ghidra: 10
// The public functions are __stdcall, small internal ones __fastcall.
#pragma once
#include "re/hook.h"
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
    void * caller;        /* +0x00 return address of the gsys_malloc call */
    void * block;         /* +0x04 GsysMemBlockHeader* */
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
    struct GsysMemPage * next;    /* +0x1804 */
    struct GsysMemPage * prev;    /* +0x1808 */
} GsysMemPage;                   /* 0x180c */
// ghidra: off
RE_LAYOUT32(GsysMemRecord, 0x18);
RE_LAYOUT32(GsysMemPage, 0x180c);
// ghidra: on

/* In front of every block. After the block, from its size on: 0xCD up to the end, at least 8 bytes. */
typedef struct GsysMemBlockHeader {
    GsysMemPage   * page;
    GsysMemRecord * record;
// ghidra: off
#if UINTPTR_MAX > 0xffffffffu
    u32            unk_10[2];    /* the guards stay right in front of the block, and the block at a multiple of 16 */
#endif
// ghidra: on
    u32            guard0;       /* 0xCDCDCDCD */
    u32            guard1;       /* 0xCDCDCDCD */
} GsysMemBlockHeader;
// ghidra: off
RE_LAYOUT32(GsysMemBlockHeader, 0x10);
RE_CHECK_LAYOUT(sizeof(GsysMemBlockHeader) % 16 == 0, "blocks aligned as the heap's");
// ghidra: on

typedef struct GsysMemState {
    u8           cs[0x18];       /* +0x00 CRITICAL_SECTION */
    u32          heapBytes;      /* +0x18 taken from Windows, bookkeeping included */
    u32          freeBytes;      /* +0x1c */
    u32          availBytes;     /* +0x20 */
    GsysMemPage * permList;       /* +0x24 */
    u32          totalBytes;     /* +0x28 */
    GsysMemPage * tempList;       /* +0x2c freed by gsys_FreeTempMemory */
    u8           initialized;    /* +0x30 */
    u8           debugFill;      /* +0x31 fill freed blocks with 0xCD */
    u8           debugList;      /* +0x32 gsys_CheckMemory lists every block */
} GsysMemState;
// ghidra: off
RE_LAYOUT32(GsysMemState, 0x34);
RE_VAR(0x0053CC80, GsysMemState, g_GsysMem);
// ghidra: on

/* Speed and kind of the processor, see gsys_GetCpuInfo. */
typedef enum GsysCpuType { GSYS_CPU_386 = 0, GSYS_CPU_486 = 1, GSYS_CPU_PENTIUM = 2 } GsysCpuType;

typedef struct GsysCpuInfo {
    u32 unk_00;
    u16 mhz;                     /* +0x04 */
    u8  type;                    /* +0x06 GsysCpuType */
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

// ---------------------------------------------------------------- arena (gsys_arena.c)

/* Header in front of every arena block. */
typedef struct GsysArenaBlock {
    struct GsysArenaBlock * next;
    struct GsysArenaBlock * prev;
    u32   size;                  /* bytes including the header */
    void * owner;                 /* the user's pointer variable (NULL = free block); cleared on free */
} GsysArenaBlock;
// ghidra: off
RE_LAYOUT32(GsysArenaBlock, 0x10);
RE_CHECK_LAYOUT(sizeof(GsysArenaBlock) % 16 == 0, "blocks aligned to 16");
// ghidra: on

u8 __fastcall gsys_InitArena(void* mem, u32 size);
void __fastcall gsys_ArenaReset(GsysArenaBlock* mem, u32 size);
u32 __cdecl gsys_ArenaGetFree(void);
void* __fastcall gsys_ArenaAlloc(u32 size, void* owner);
void __fastcall gsys_ArenaFree(void* ptr);
void __cdecl gsys_Nop(void);

// ---------------------------------------------------------------- threads and messages (gsys_thread.c)

typedef enum GsysMsgFlag {
    GSYS_MSG_REPLY = 0x40,       /* set by gsys_ReplyMsg */
    GSYS_MSG_WAIT  = 0x80        /* set by gsys_SendWaitHandshake: the sender waits for the reply */
} GsysMsgFlag;

/* Every message starts with this. Messages are passed by pointer. */
typedef struct GsysMsg {
    u16   id;
    u16   serial;                /* +0x02 set when sent */
    u8    flag;                  /* +0x04 GsysMsgFlag */
    u8    unk_05[3];
    struct GsysMsgQueue * senderQueue; /* +0x08 set when sent */
    u32   result;                /* +0x0c reply value */
} GsysMsg;

typedef struct GsysMsgQueue {
    u32       capacity;
    u32       count;             /* +0x04 */
    u32       head;              /* +0x08 read index */
    u32       ownerId;           /* +0x0c thread id */
    GsysMsg ** slots;             /* +0x10 -> GsysThread.msgSlots */
} GsysMsgQueue;

typedef enum GsysThreadState {
    GSYS_THREAD_DEAD      = 0,
    GSYS_THREAD_CREATED   = 1,
    GSYS_THREAD_RUNNING   = 2,
    GSYS_THREAD_SUSPENDED = 4
} GsysThreadState;

typedef struct GsysThread {
    u32          id;             /* +0x00 from 1 up */
    u8           priority;       /* +0x04 0-255, see gsys_MapPriority */
    u8           state;          /* +0x05 GsysThreadState */
    u8           unk_06[2];
    void        * proc;           /* +0x08 gets the GsysThread*; NULL = the thread that called gsys_CreateThread */
    u32          stackSize;      /* +0x0c */
    struct GsysThread * next;     /* +0x10 */
    GsysMsgQueue queue;          /* +0x14 */
    void        * hAccessSem;     /* +0x28 guards the queue */
    void        * hMsgSem;        /* +0x2c counts the queued messages */
    char         accessSemName[12]; /* +0x30 "SA%08x" */
    char         msgSemName[12]; /* +0x3c "SM%08x" */
    void        * hThread;        /* +0x48 */
    u32          threadId;       /* +0x4c */
    GsysMsg     * msgSlots[1];    /* +0x50 [capacity] */
} GsysThread;
// ghidra: off
RE_LAYOUT32(GsysMsg, 0x10);
RE_LAYOUT32(GsysMsgQueue, 0x14);
RE_LAYOUT32(GsysThread, 0x54);
// ghidra: on

u8 __cdecl gsys_InitThreads(void);
u8 __cdecl gsys_ShutdownThreads(void);
u32 __stdcall gsys_CreateThread(u16 msgSlots, u32 stackSize, u8 priority, void* proc);
u8 __stdcall gsys_StartThread(u32 id);
u8 __stdcall gsys_DeleteThread(u32 id);
u8 __stdcall gsys_SuspendThread(u32 id);
u8 __stdcall gsys_ResumeThread(u32 id);
u8 __stdcall gsys_ChangeThreadPri(u32 id, u8 priority);
u8 __stdcall gsys_SendMsg(u32 from, u32 to, GsysMsg* msg, u32 flags);
GsysMsg* __stdcall gsys_GetMsg(u32 id);
GsysMsg* __stdcall gsys_WaitMsg(u32 id);
GsysMsg* __stdcall gsys_WaitMsgTimeout(u32 id, u32 ms);
u8 __stdcall gsys_PeekMsg(u32 id);
u8 __stdcall gsys_ReplyMsg(GsysMsg* msg);
u8 __stdcall gsys_PutbackMsg(u32 id, GsysMsg* msg);
u8 __stdcall gsys_SendWaitHandshake(u32 from, u32 to, GsysMsg* msg, u32 flags);
u8 __stdcall gsys_ThreadStub_429ee0(u32 id);
u32 __stdcall gsys_GetMsgResult(GsysMsg* msg);
u8 __cdecl gsys_AreThreadsInitialized(void);

// ---------------------------------------------------------------- files (gsys_file.c)

typedef enum GsysFileError {
    GSYS_FERR_NONE        = 0,
    GSYS_FERR_ALREADYOPEN = 1,
    GSYS_FERR_NOHANDLE    = 2,
    GSYS_FERR_BADMODE     = 3,
    GSYS_FERR_NOTFOUND    = 4,
    GSYS_FERR_INUSE       = 6,
    GSYS_FERR_NOTOPEN     = 7,
    GSYS_FERR_READ        = 8,
    GSYS_FERR_IO          = 9,
    GSYS_FERR_BADHANDLE   = 10,
    GSYS_FERR_SEEK        = 11,
    GSYS_FERR_NOTWRITABLE = 12,
    GSYS_FERR_NOTREADY    = 13, /* also any other write error */
    GSYS_FERR_DISKFULL    = 14,
    GSYS_FERR_PROTECTED   = 15,
    GSYS_FERR_OTHER       = 255
} GsysFileError;

/* Not the order of stdio. */
typedef enum GsysSeek {
    GSYS_SEEK_SET = 0,
    GSYS_SEEK_END = 1,
    GSYS_SEEK_CUR = 2
} GsysSeek;

typedef struct GsysFile {
    char  name[0x100];           /* path relative to the data dir */
    void * hFile;                 /* +0x100 */
    u32   pos;                   /* +0x104 */
    u8    used;                  /* +0x108 */
    u8    open;                  /* +0x109 */
    u8    modeRead;              /* +0x10a 'r' or '+' */
    u8    modeWrite;             /* +0x10b 'w' or '+' */
    u8    modeBinary;            /* +0x10c 'b' (required) */
    u8    modeV;                 /* +0x10d 'v' */
    u8    unk_10e[2];
} GsysFile;                      /* 0x110 */

/* A directory search, gsys_FindFirst to gsys_FindClose. */
typedef struct GsysFind {
    char  name[0x100];           /* the file found */
    u32   size;                  /* +0x100 */
    u8    unk_104[0x100];
    u8    active;                /* +0x204 */
    u8    unk_205[3];
    void * hFind;                 /* +0x208 */
} GsysFind;
// ghidra: off
RE_LAYOUT32(GsysFile, 0x110);
RE_LAYOUT32(GsysFind, 0x20c);
// ghidra: on

u8 __stdcall gsys_InitFileSystem(const char* dataDir);
u8 __cdecl gsys_ShutdownFileSystem(void);
GsysFile* __stdcall gsys_fopen(const char* name, const char* mode);
u8 __stdcall gsys_fclose(GsysFile* f);
u8 __stdcall gsys_fseek(GsysFile* f, s32 offset, u32 origin);
u32 __stdcall gsys_ftell(GsysFile* f);
u32 __stdcall gsys_fread(void* buf, u32 size, u32 count, GsysFile* f);
u32 __stdcall gsys_fwrite(const void* buf, u32 size, u32 count, GsysFile* f);
u8 __stdcall gsys_feof(GsysFile* f);
u8 __stdcall gsys_fflush(GsysFile* f);
u8 __stdcall gsys_rename(const char* from, const char* to);
u8 __stdcall gsys_remove(const char* name);
u8 __stdcall gsys_FindFirst(const char* pattern, GsysFind* find);
u8 __stdcall gsys_FindNext(GsysFind* find);
u8 __stdcall gsys_FindClose(GsysFind* find);
u32 __stdcall gsys_filelength(GsysFile* f);
u32 __cdecl gsys_GetFileError(void);
u8 __cdecl gsys_IsFileSystemInitialized(void);

// ---------------------------------------------------------------- resources (gsys_resource.c): DATA.HDR directory and DATA.BIN

typedef enum GsysResFlag {
    GSYS_RES_DIR                 = 0x80, /* GsysResEntry.flags: directory; childBytes = size of children */
    GSYS_RES_PRELOAD             = 0x40,
    GSYS_RES_STORED              = 0x04 /* not compressed even if packedSize != -1 */
} GsysResFlag;

/* DATA.HDR directory record, 32 bytes. */
typedef struct GsysResEntry {
    u32  offset;                 /* +0x00 relative to the group base */
    u32  size;                   /* +0x04 unpacked size */
    s32  packedSize;             /* +0x08 -1 = not compressed */
    u8   flags;                  /* +0x0c GSYS_RES_* */
    u8   unk_0d;
    u16  childBytes;             /* +0x0e directories: child count * 32 */
    char name[16];               /* +0x10 not necessarily terminated */
} GsysResEntry;

/* Record of the root directory, 32 bytes as well. */
typedef struct GsysResRoot {
    char name[0x1c];             /* +0x00 terminated */
    u32  offset;                 /* +0x1c in the data file */
} GsysResRoot;
// ghidra: off
RE_LAYOUT(GsysResEntry, 0x20);
RE_LAYOUT(GsysResRoot, 0x20);
// ghidra: on

#pragma pack(push, 1)
/* Registered resource group (level directory, "data2"), 0x4d bytes, 4 of them. */
typedef struct GsysResGroup {
    char          unk_00[0x20];
    char          path[0x20];    /* +0x20 prefix prepended by gsys_FindResource */
    GsysResEntry * dir;           /* +0x40 loaded directory */
    u32           baseOffset;    /* +0x44 offset in DATA.BIN */
    u32           entryCount;    /* +0x48 */
    u8            used;          /* +0x4c */
} GsysResGroup;
#pragma pack(pop)

/* Loaded resource slot (handle = index), 16 of them. */
typedef struct GsysResSlot {
    u8            used;          /* +0x00 */
    u8            unk_01[3];
    GsysResEntry * entry;         /* +0x04 */
    u32           unk_08;
    u16           flags;         /* +0x0c from the load request; bit0 = load into cache now */
    u8            unk_0e[2];
    u32           group;         /* +0x10 */
    void         * data;          /* +0x14 cached data (arena block) or NULL */
} GsysResSlot;

/* Request message sent to the data thread. 8 in a ring. */
typedef enum GsysResMsgId {
    GSYS_MSG_RES_LOAD            = 0x8000,
    GSYS_MSG_RES_UNLOAD          = 0x8001,
    GSYS_MSG_RES_GETDATA         = 0x8002,
    GSYS_MSG_RES_DONE            = 0x80ff
} GsysResMsgId;

typedef struct GsysResRequest {
    GsysMsg  hdr;                /* +0x00 */
    GsysMsg * reply;              /* +0x10 reply message (local wait) or caller's async status word */
    u32      senderThread;       /* +0x14 */
    uintptr_t arg0;              /* +0x18 load: GsysResEntry*; unload/getdata: slot */
    u32      arg1;               /* +0x1c load: group; getdata: offset */
    u32      arg2;               /* +0x20 load: flags (u16); getdata: length */
    void    * arg3;               /* +0x24 getdata: destination */
} GsysResRequest;

/* Data-thread job, 8 of them. */
typedef enum GsysResJobType { GSYS_JOB_LOAD = 0, GSYS_JOB_UNLOAD = 1, GSYS_JOB_GETDATA = 2 } GsysResJobType;

typedef struct GsysResJob {
    u8              type;        /* +0x00 GsysResJobType */
    u8              active;      /* +0x01 */
    u16             unk_02;
    GsysResRequest * req;         /* +0x04 */
    u16             flags;       /* +0x08 0x200 = transfer started */
    u8              unk_0a[2];
    u8             * src;         /* +0x0c */
    u8             * dst;         /* +0x10 */
    u8              unk_14[0xc];
    u32             chunk;       /* +0x20 bytes copied this step (max 0x1000) */
    u8              unk_24[0xc];
    u32             remaining;   /* +0x30 */
    u8              unk_34[4];
} GsysResJob;                    /* 0x38 */
// ghidra: off
RE_LAYOUT32(GsysResGroup, 0x4d);
RE_LAYOUT32(GsysResSlot, 0x18);
RE_LAYOUT32(GsysResRequest, 0x28);
RE_LAYOUT32(GsysResJob, 0x38);
// ghidra: on

u8 __stdcall gsys_SetupResourceManager(u32 cacheSize, u32 unused);
u8 __stdcall gsys_SetupPCResourceManager(u32 cacheSize, u32 unused, const char* headerFile, const char* dataFile);
u8 __cdecl gsys_ShutdownResourceManager(void);
s32 __stdcall gsys_RegisterResource(const char* name);
u8 __stdcall gsys_UnregisterResource(s32 group);
u8 __stdcall gsys_CdResource(u32 group, const char* path);
s32 __stdcall gsys_LoadResource(u32 thread, u16* asyncStatus, s32 group, const char* name, u16 flags);
u8 __stdcall gsys_UnloadResource(u32 thread, s32 slot);
u32 __stdcall gsys_ResourceExists(s32 group, const char* name);
u32 __stdcall gsys_GetResourceLength(s32 group, const char* name);
u32 __stdcall gsys_GetResourceSize(s32 group, const char* name);
u8 __stdcall gsys_GetData(u32 thread, u16* asyncStatus, s32 slot, u32 offset, u32 length, void* dest);

// ---------------------------------------------------------------- saved games (gsys_save.c)

typedef enum GsysSaveError {
    GSYS_SAVE_OK        = 0,
    GSYS_SAVE_NOSPACE   = 1, /* disk full, or the file cannot be created */
    GSYS_SAVE_NOTFOUND  = 2,
    GSYS_SAVE_CORRUPT   = 3, /* too short or a wrong checksum */
    GSYS_SAVE_WRITE     = 4,
    GSYS_SAVE_EXISTS    = 5  /* there already, and the callback did not allow to overwrite it */
} GsysSaveError;

/* Called with GSYS_SAVE_EXISTS (nonzero = overwrite) and GSYS_SAVE_NOTFOUND (result ignored). */
typedef u32 (__stdcall *GsysSaveFn)(u32 error);

/* The resource "gamesave". */
typedef struct GsysSaveDesc {
    u8  unk_00[8];
    u32 dataSize;                /* +0x08 set by the game */
    u8  unk_0c[2];
    u16 slotCount;               /* +0x0e */
    u8  unk_10[0x10];
} GsysSaveDesc;                  /* 0x20 */

/* saves\savegame.NNN: this and the data. */
typedef struct GsysSaveHeader {
    u32  dataCrc;
    u32  nameCrc;                /* +0x04 */
    char name[16];               /* +0x08 not necessarily terminated */
} GsysSaveHeader;                /* 0x18 */
// ghidra: off
RE_LAYOUT(GsysSaveDesc, 0x20);
RE_LAYOUT(GsysSaveHeader, 0x18);
// ghidra: on

u8 __stdcall gsys_InitSaves(const GsysSaveDesc* desc, GsysSaveFn callback);
u8 __cdecl gsys_ShutdownSaves(void);
void __stdcall gsys_SetSaveCallback(GsysSaveFn callback);
u32 __stdcall gsys_WriteSave(u32 unused0, u32 unused1, u32 slot, const char* name, const void* data, u32 size);
u32 __stdcall gsys_ReadSave(u32 unused0, u32 unused1, u32 slot, void* data, u32 size);
void __stdcall gsys_ListSaves(u32 unused0, u32 unused1, char (*names)[16]);

// ---------------------------------------------------------------- messages to the log or console (gsys_boot.c)

// ghidra: off
int __cdecl gsys_ErrorPrintf(const char* fmt, ...);
int __cdecl gsys_ScreenPrintf(const char* fmt, ...);
// ghidra: on
void __stdcall gsys_SetErrorToLog(u32 on);

// ---------------------------------------------------------------- application (gsys_boot.c, gsys_window.c)

/* What the display devices offer, filled by d3d_EnumerateDevices. */
typedef struct VideoDevice {
    char name[0x40];
    u8   unk_40[0xc0];
} VideoDevice;

typedef struct VideoDeviceList {
    u8          count;           /* +0x00 */
    u8          driverType[4];   /* +0x01 */
    u8          ddrawDevice[4];  /* +0x05 passed to ddraw_Init */
    u8          numModes[4];     /* +0x09 */
    u8          unk_0d[3];
    void       * modes[4];        /* +0x10 */
    VideoDevice devices[4];      /* +0x20 */
    u8          guids[4][0x10];  /* +0x420 */
} VideoDeviceList;               /* 0x460 */
// ghidra: off
RE_LAYOUT32(VideoDeviceList, 0x460);
RE_VAR(0x00538E00, VideoDeviceList, g_VideoDevices);
// ghidra: on

typedef struct AppVideoMode {
    u8  driverPref;              /* +0x00 */
    u8  unk_01;
    u16 width;                   /* +0x02 */
    u16 height;                  /* +0x04 */
    u16 bpp;                     /* +0x06 */
    u8  fullscreen;              /* +0x08 */
    u8  unk_09;                  /* +0x09 passed to hal_Init and hal_SetMode */
} AppVideoMode;                  /* 0x0a */

typedef struct AppSoundConfig {
    u32 sampleRate;              /* +0x00 */
    u8  numVoices;                 /* +0x04 the number of voices, 0 = no sound */
    u8  musicVoices;                  /* +0x05 at most for music */
    u8  sfxVoices;                /* +0x06 at most for effects */
    u8  unk_07;
    u16 auxEnable;                  /* +0x08 room for the aux bus (sal.c) */
    u8  unk_0a[2];
    u32 qualityFlags;            /* +0x0c see musyx/ds.c */
} AppSoundConfig;                /* 0x10 */

typedef struct AppHalConfig {
    u32 vsync;                  /* +0x00 bit 0: wait for the vertical retrace */
    u32 flags;                   /* +0x04 1 no force feedback, 2 joysticks centre themselves, bit 31 goes to ddraw_Init */
    u16 borderTop;                  /* +0x08 black lines above and below the picture */
    u16 borderBottom;                  /* +0x0a */
    u8  videoDevice;             /* +0x0c index in VideoDeviceList, 0xff = default */
    u8  unk_0d[3];
} AppHalConfig;                  /* 0x10 */

typedef void (__stdcall *AppPreInitFn)(VideoDeviceList *devices);
typedef void (__stdcall *AppThreadFn)(GsysThread *thread);
typedef void (__cdecl *AppTimerFn)(void);

/* The game's description of itself, from its command line parser. */
typedef struct AppDescriptor {
    AppPreInitFn   preInit;      /* +0x00 may choose the video device; NULL = none */
    AppThreadFn    appMain;      /* +0x04 the game thread; NULL = none */
    AppTimerFn     timerFn;      /* +0x08 called every timerPeriodMs; NULL = none */
    u32            timerPeriodMs; /* +0x0c */
    AppVideoMode   video;        /* +0x10 */
    AppSoundConfig sound;        /* +0x1c */
    AppHalConfig   hal;          /* +0x2c */
    char          * dataDir;      /* +0x3c */
    char          * resHeaderFile; /* +0x40 */
    char          * resDataFile;  /* +0x44 */
    u32            resCacheSize; /* +0x48 */
} AppDescriptor;                 /* 0x4c */
// ghidra: off
RE_LAYOUT(AppVideoMode, 0x0a);
RE_LAYOUT(AppSoundConfig, 0x10);
RE_LAYOUT(AppHalConfig, 0x10);
RE_LAYOUT32(AppDescriptor, 0x4c);
// ghidra: on

void __fastcall gsys_FatalError(const char* msg);
u8 __fastcall gsys_CreateMainWindow(const char* name);
void __cdecl gsys_ShowMainWindow(void);
void __fastcall gsys_OpenLogFile(const char* name);
void __fastcall gsys_LogFileWrite(const char* text);
void __fastcall gsys_LogLine(const char* text);
u8 __cdecl gsys_DetectSystem(void);
void __cdecl gsys_EnumerateVideoDevices(void);
void __cdecl gsys_StartAppThreads(void);
void __cdecl gsys_StopAppThreads(void);
u32 __cdecl gsys_IsQuitRequested(void);
void __cdecl gsys_AppThreadDone(void);
void __cdecl gsys_QuitApp(void);
u8 __fastcall gsys_ChangeMode(const AppVideoMode* video, const AppHalConfig* hal, const AppSoundConfig* sound);
char* __cdecl HAL_GetAppName(void);
// ghidra: off
void __cdecl gsys_LogPrintf(const char* fmt, ...);
// ghidra: on

// ---------------------------------------------------------------- log window (logwin.c)

u8 __cdecl LogWin_RegisterClass(void);
void __cdecl LogWin_DestroyAll(void);
u16 __fastcall LogWin_Create(const char* title, s16 x, s16 y, s16 w, s16 h, u16 cols, u16 rows, u8 autoScroll);
void __fastcall LogWin_Print(u32 win, const char* text);
