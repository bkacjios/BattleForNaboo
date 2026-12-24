// Gsys resource manager, part 1: set-up and the data (resource) thread.
// DATA.HDR directory + DATA.BIN payload; requests are messages to a dedicated thread
// Which runs up to 8 jobs (load, unload, get-data), copying at most 4 KB per pass.
#include "re/hook.h"
#include "gsys/base.h"
#include "gsys/gsys.h"

#include <stddef.h>
#include <string.h>
#include <windows.h>

#define g_ResCacheSize   RE_GLOBAL(0x0053D040, u32)
// One variable, because index 16 of the slots is read by a quirk (see DoLoad) and must be the first job.
typedef struct GsysResTables {
    GsysResSlot slots[16];
    GsysResJob  jobs[8];         // +0x180
} GsysResTables;
RE_VAR(0x0053CCD8, GsysResTables, g_ResTables);
RE_VAR_DEF(0x0053CCD8, 0x340, GsysResTables, g_ResTables);
RE_CHECK_LAYOUT(offsetof(GsysResTables, jobs) == 16 * sizeof(GsysResSlot), "the jobs follow the slots");
#define g_ResSlots       ((GsysResSlot*)&g_ResTables)
#define g_ResJobs        (g_ResTables.jobs)
RE_VAR(0x0053D018, GsysResEntry*, g_ResRootDir);
RE_VAR_DEF(0x0053D018, 4, GsysResEntry*, g_ResRootDir);
RE_VAR(0x0053D01C, void*, g_ResCache);
RE_VAR_DEF(0x0053D01C, 4, void*, g_ResCache);
RE_VAR(0x0053D020, CRITICAL_SECTION, g_ResCS);
RE_VAR_DEF(0x0053D020, 0x18, CRITICAL_SECTION, g_ResCS);        // 40 bytes in 64-bit Windows
#define g_ResFreeJobs    RE_GLOBAL(0x0053D038, u32)
RE_VAR(0x0053D03C, GsysFile*, g_ResDataFile);
RE_VAR_DEF(0x0053D03C, 4, GsysFile*, g_ResDataFile);
#define g_ResCacheSize2  RE_GLOBAL(0x0053CCD0, u32)
#define g_ResCurJob      RE_GLOBAL(0x0053D044, u32)
#define g_ResFreeRequests RE_GLOBAL(0x0053D048, u32)
#define g_ResRootCount   RE_GLOBAL(0x0053D190, u32)
RE_VAR(0x0053D194, GsysResEntry*, g_ResHeader);
RE_VAR_DEF(0x0053D194, 4, GsysResEntry*, g_ResHeader);
RE_VAR(0x0053D198, GsysResGroup[4], g_ResGroups);
RE_VAR_DEF(0x0053D198, 0x134, GsysResGroup[4], g_ResGroups);
#define g_ResThreadId    RE_GLOBAL(0x0053D2CC, u32)
#define g_ResJobRing     RE_GLOBAL(0x0053D2D0, u32)
#define g_ResRequestRing RE_GLOBAL(0x0053D2D4, u32)
#define g_ResHeaderSize  RE_GLOBAL(0x0053D2D8, u32)
#define g_ResUnused      RE_GLOBAL(0x0053D2DC, u32)

RE_VAR(0x0053D050, GsysResRequest[8], g_ResRequests);
RE_VAR_DEF(0x0053D050, 0x140, GsysResRequest[8], g_ResRequests);

u8 __stdcall gsys_UnregisterResource(s32 group);

// Next free job ring index, -1 if all 8 are busy.
int __cdecl gsys_AllocJob(void)
{
    if (g_ResFreeJobs == 0) {
        gsys_ErrorPrintf("_gsys_AllocJob(): No more free data jobs!\n");
        return -1;
    }
    u32 idx = g_ResJobRing;
    g_ResJobRing = (idx + 1) & 7;
    g_ResFreeJobs--;
    return (int)idx;
}
RE_HOOK(0x00427E50, gsys_AllocJob);

// Turn a request message into a job.
u8 __fastcall resthread_EvalMsg(GsysResRequest* msg)
{
    u16 id = msg->hdr.id;
    if (id < GSYS_MSG_RES_LOAD || id > GSYS_MSG_RES_DONE) {
        gsys_ErrorPrintf("EvalMsg(): Misrouted message (id: %04x)!\n", id);
        return 0;
    }
    int j = gsys_AllocJob();
    if (j == -1) {
        gsys_ErrorPrintf("EvalMsg(): No free jobs!\n");
        return 0;
    }
    GsysResJob* job = &g_ResJobs[j];
    job->active = 1;
    job->unk_02 = 0;
    job->req = msg;
    switch (id & 0xff) {
    case 0: job->type = GSYS_JOB_LOAD; break;
    case 1: job->type = GSYS_JOB_UNLOAD; break;
    case 2:
        job->type = GSYS_JOB_GETDATA;
        job->flags = 0;
        job->src = NULL;
        break;
    default:
        gsys_ErrorPrintf("EvalMsg(): Illegal message (id: %04x)!\n", id);
        break;
    }
    return 1;
}
RE_HOOK(0x00427D40, resthread_EvalMsg);

// Load job. Always "done" (returns 1); *outSlot is the slot or -1 on error.
// Quirk kept: with all 16 slots busy the "free" test reads index 16, which overlaps
// g_ResJobs[0] (its type byte), exactly as the original does.
u8 __fastcall resthread_DoLoad(s32* outSlot)
{
    u32 cur = g_ResCurJob;
    int i = 0;
    while (i < 16 && g_ResSlots[i].used != 0)
        i++;
    GsysResSlot* slot = &g_ResSlots[i];
#ifdef RE_FIXES
    if (i == 16) {
        gsys_ErrorPrintf("gsys_LoadResource(): Out of resource handles!\n");
#else
    if (slot->used != 0) {
        gsys_ErrorPrintf("gsys_LoadResource(): Out of resource handles!\n");
#endif
        *outSlot = -1;
        return 1;
    }
    slot->used = 1;
    GsysResRequest* req = g_ResJobs[cur].req;
    slot->entry = (GsysResEntry*)req->arg0;
    slot->flags = (u16)req->arg2;
    slot->unk_08 = 0;
    slot->group = req->arg1;
    slot->data = NULL;
    *outSlot = i;
    void** owner = &slot->data;

    if ((slot->flags & 1) == 0 && (slot->entry->flags & GSYS_RES_PRELOAD) == 0)
        return 1;                                   // nothing to cache now

    GsysResEntry* e = slot->entry;
    u32 baseOffset = g_ResGroups[slot->group].baseOffset;
    u32 len;
    bool compressed = false;
    if (e->flags & GSYS_RES_STORED) {
        len = e->packedSize;
    } else {
        len = e->size;
        compressed = (e->packedSize != -1);
    }

    if (compressed) {
        u32 packed = (u32)e->packedSize;
        u8* mem = (u8*)gsys_ArenaAlloc(len + 0x40, owner);
        *owner = mem;
        if (mem == NULL) {
            gsys_ErrorPrintf("RESMGR.LoadResource(): Cache exhausted!\n");
            *outSlot = -1;
            return 1;
        }
        if (!gsys_fseek(g_ResDataFile, baseOffset + e->offset, 0)) {
            gsys_ErrorPrintf("gsys_LoadResource(): Error seeking in resource!\n");
            *outSlot = -1;
            return 1;
        }
        void* dst = (void*)((uintptr_t)(mem + (len - packed) + 0x40) & ~(uintptr_t)7);
        if (gsys_fread(dst, 1, packed, g_ResDataFile) != packed) {
            gsys_ErrorPrintf("gsys_LoadResource(): Error loading resource!\n");
            *outSlot = -1;
            return 1;
        }
        gsys_ErrorPrintf("gsys_LoadResource(): Compressed resources are no longer supported!\n");
        *outSlot = -1;
        return 1;
    }

    *owner = gsys_ArenaAlloc(len, owner);
    if (*owner == NULL) {
        gsys_ErrorPrintf("gsys_LoadResource(): Cache exhausted!\n");
        *outSlot = -1;
        return 1;
    }
    if (!gsys_fseek(g_ResDataFile, baseOffset + e->offset, 0)) {
        gsys_ErrorPrintf("gsys_LoadResource(): Error seeking in resource!\n");
        *outSlot = -1;
        return 1;
    }
    if (gsys_fread(*owner, 1, len, g_ResDataFile) != len) {
        gsys_ErrorPrintf("gsys_LoadResource(): Error loading resource!\n");
        *outSlot = -1;
    }
    return 1;
}
RE_HOOK(0x004277F0, resthread_DoLoad);

// Unload job.
u8 __cdecl resthread_DoUnload(void)
{
    u32 idx = (u32)g_ResJobs[g_ResCurJob].req->arg0;
    if (idx >= 0x10) {
        gsys_ErrorPrintf("gsys_UnloadResource(): Illegal resource id %d!\n", idx);
        return 1;
    }
    GsysResSlot* slot = &g_ResSlots[idx];
    if (slot->used == 0) {
        gsys_ErrorPrintf("gsys_UnloadResource(): Resource %d not used!\n", idx);
        return 1;
    }
    if (slot->data != NULL) {
        gsys_ArenaFree(slot->data);
        gsys_Nop();
    }
    slot->used = 0;
    return 1;
}
RE_HOOK(0x00427AA0, resthread_DoUnload);

// get-data job. Returns 1 when finished (*error = 1 on failure), 0 while a cached
// Copy is still being transferred (4 KB per call).
u8 __fastcall resthread_DoGetData(u8* error)
{
    u32 cur = g_ResCurJob;
    GsysResJob* job = &g_ResJobs[cur];
    GsysResRequest* req = job->req;
    GsysResSlot* slot = &g_ResSlots[req->arg0];
    *error = 0;

    if (slot->data == NULL) {
        GsysResEntry* e = slot->entry;
        if (e->packedSize != -1 && (e->flags & GSYS_RES_STORED) == 0) {
            gsys_ErrorPrintf("gsys_GetData(): Compressed resources are no longer supported!\n");
            *error = 1;
            return 1;
        }
        if (!gsys_fseek(g_ResDataFile, g_ResGroups[slot->group].baseOffset + req->arg1 + e->offset, 0)) {
            gsys_ErrorPrintf("gsys_GetData(): Error seeking in resource!\n");
            *error = 1;
            return 1;
        }
        if (gsys_fread(req->arg3, 1, req->arg2, g_ResDataFile) != req->arg2) {
            gsys_ErrorPrintf("gsys_GetData(): Error reading resource!\n");
            *error = 1;
            return 1;
        }
        return 1;
    }

    if ((job->flags & 0x200) == 0) {
        job->flags |= 0x200;
        job->src = (u8*)slot->data + job->req->arg1;
        job->dst = (u8*)job->req->arg3;
        job->remaining = job->req->arg2;
    }
    u32 n = job->remaining;
    if (n >= 0x1000)
        n = 0x1000;
    job->chunk = n;
    memcpy(job->dst, job->src, n);
    u32 chunk = job->chunk;
    job->src += chunk;
    job->dst += chunk;
    job->remaining -= chunk;
    if (job->remaining != 0)
        return 0;
    job->src = NULL;
    return 1;
}
RE_HOOK(0x00427B40, resthread_DoGetData);

// Body of the data thread. Waits for a request, then keeps servicing the
// Current job (one pass per iteration) while polling for more requests.
u32 __cdecl gsys_ResourceThreadProc(GsysThread* self)
{
    gsys_ErrorPrintf("Data retrieval thread running...\n");
    for (int i = 0; i < 8; i++)
        g_ResJobs[i].active = 0;
    g_ResJobRing = 0;
    g_ResRequestRing = 0;
    g_ResFreeRequests = 8;
    g_ResFreeJobs = 8;
    g_ResCurJob = 0;

    bool busy = false;
    for (;;) {
        if (!busy) {
            resthread_EvalMsg(((GsysResRequest*)(gsys_WaitMsg(self->id))));
            busy = true;
            continue;
        }
        GsysResRequest* msg = ((GsysResRequest*)(gsys_GetMsg(self->id)));
        if (msg != NULL) {
            resthread_EvalMsg(msg);
            busy = true;
        }
        u32 cur = g_ResCurJob;
        GsysResJob* job = &g_ResJobs[cur];
        if (job->active == 1) {
            u8 done = 0;
            s32 slotOut;
            u8 errOut;
            switch (job->type) {
            case GSYS_JOB_LOAD:
                done = resthread_DoLoad(&slotOut);
                if (done == 1)
                    job->req->reply->result = (u32)slotOut;
                break;
            case GSYS_JOB_UNLOAD:
                done = resthread_DoUnload();
                break;
            case GSYS_JOB_GETDATA:
                done = resthread_DoGetData(&errOut);
                if (done == 1) {
                    gsys_free(job->src);
                    job->req->reply->result = errOut;
                }
                break;
            }
            if (done == 1) {
                gsys_SendMsg(g_ResThreadId, job->req->senderThread, job->req->reply, 1);
                g_ResJobs[g_ResCurJob].active = 0;
                g_ResCurJob = (g_ResCurJob + 1) & 7;
                g_ResFreeRequests++;
                g_ResFreeJobs++;
            }
            if (g_ResJobs[g_ResCurJob].active == 0)
                busy = false;
        }
        gsys_ThreadStub_429ee0(g_ResThreadId);
    }
}
RE_HOOK(0x004275D0, gsys_ResourceThreadProc);

// Allocate the cache and start the data thread. Returns the thread start result.
u8 __stdcall gsys_SetupResourceManager(u32 cacheSize, u32 unused)
{
    InitializeCriticalSection(&g_ResCS);
    g_ResUnused = unused;
    for (int i = 0; i < 4; i++)
        g_ResGroups[i].used = 0;
    for (int i = 0; i < 16; i++)
        g_ResSlots[i].used = 0;
    g_ResCacheSize2 = cacheSize;
    g_ResCacheSize = cacheSize;
    if (cacheSize != 0) {
        g_ResCache = gsys_malloc(cacheSize, 0x81);
        if (g_ResCache == NULL) {
            gsys_ErrorPrintf("gsys_SetupResourceManager(): Could not allocate resource cache memory!\n");
            return 0;
        }
    }
    gsys_InitArena(g_ResCache, g_ResCacheSize);
    g_ResRootDir = g_ResHeader;
    g_ResRootCount = g_ResHeaderSize >> 5;
    g_ResThreadId = gsys_CreateThread(8, 0x2000, 0x20, (void*)gsys_ResourceThreadProc);
    if (g_ResThreadId == 0) {
        gsys_ErrorPrintf("gsys_SetupResourceManager(): Cannot create data thread!\n");
        return 0;
    }
    u8 r = gsys_StartThread(g_ResThreadId);
    Sleep(100);
    return r;
}
RE_HOOK(0x004274A0, gsys_SetupResourceManager);

// PC set-up: read the directory file into memory, open the data file, start the manager.
u8 __stdcall gsys_SetupPCResourceManager(u32 cacheSize, u32 unused, const char* headerFile, const char* dataFile)
{
    if (!gsys_IsMemoryInitialized()) {
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): Memory has not been setup yet!\n");
        return 0;
    }
    if (!gsys_AreThreadsInitialized()) {
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): Threads have not been setup yet!\n");
        return 0;
    }
    if (!gsys_IsFileSystemInitialized()) {
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): File I/O has not been setup yet!\n");
        return 0;
    }
    GsysFile* hdr = gsys_fopen(headerFile, "rb");
    if (hdr == NULL) {
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): Could not open resource directory `%s'!\n", headerFile);
        return 0;
    }
    g_ResHeaderSize = gsys_filelength(hdr);
    g_ResHeader = ((GsysResEntry*)(gsys_malloc(g_ResHeaderSize, 0x81)));
    if (g_ResHeader == NULL) {
        gsys_fclose(hdr);
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): No memory to load resource directory!\n");
        return 0;
    }
    if (gsys_fread(g_ResHeader, 1, g_ResHeaderSize, hdr) != g_ResHeaderSize) {
        gsys_free(g_ResHeader);
        gsys_fclose(hdr);
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): Error loading resource directory `%s'!\n", headerFile);
        return 0;
    }
    gsys_fclose(hdr);
    g_ResDataFile = gsys_fopen(dataFile, "rb");
    if (g_ResDataFile == NULL) {
        gsys_free(g_ResHeader);
        gsys_ErrorPrintf("gsys_SetupPCResourceManager(): Could not find resource file `%s'!\n", dataFile);
        return 0;
    }
    return gsys_SetupResourceManager(cacheSize, unused);
}
RE_HOOK(0x00427EC0, gsys_SetupPCResourceManager);

// Shutdown (always succeeds).
u8 __cdecl gsys_ShutdownResourceManager(void)
{
    gsys_UnregisterResource(-1);
    gsys_Nop();
    u32 thread = g_ResThreadId;
    g_ResUnused = 0;
    gsys_DeleteThread(thread);
    if (g_ResCache != NULL)
        gsys_free(g_ResCache);
    DeleteCriticalSection(&g_ResCS);
    return 1;
}
RE_HOOK(0x00428070, gsys_ShutdownResourceManager);

// ---------------------------------------------------------------------------------------
// Part 2: client side (directory lookup and request senders)
// ---------------------------------------------------------------------------------------

// Next free request slot, -1 if all 8 are in flight.
int __cdecl gsys_AllocJobMsg(void)
{
    u32 idx = g_ResRequestRing;
    if (g_ResFreeRequests == 0) {
        gsys_ErrorPrintf("_gsys_AllocJobMsg(): No more free data job messages!\n");
        return -1;
    }
    g_ResRequestRing = (idx + 1) & 7;
    g_ResFreeRequests--;
    return (int)idx;
}
RE_HOOK(0x00428730, gsys_AllocJobMsg);

// Wait for the GSYS_MSG_RES_DONE reply, handing other messages back to the thread's queue.
static GsysMsg* WaitReply(u32 thread)
{
    GsysMsg* m;
    for (;;) {
        m = gsys_WaitMsg(thread);
        if (m->id == GSYS_MSG_RES_DONE)
            break;
        gsys_PutbackMsg(thread, m);
    }
    return m;
}

// Load a top-level directory ("data", "data2"); returns group 0..3 or -1.
s32 __stdcall gsys_RegisterResource(const char* name)
{
    EnterCriticalSection(&g_ResCS);
    const char* fmt;
    s32 count = (s32)g_ResRootCount;
    s32 i = 0;
    if (count > 0) {
        const GsysResRoot* rec = (const GsysResRoot*)g_ResRootDir;
        for (; i < count; i++, rec++) {
            if (strcmp(rec->name, name) == 0)
                break;
        }
    }
    if (i == count) {
        gsys_ErrorPrintf("gsys_RegisterResource(): \"%s\" does not exist!\n", name);
        LeaveCriticalSection(&g_ResCS);
        return -1;
    }
    u32 base = ((const GsysResRoot*)g_ResRootDir)[i].offset;

    int g = 0;
    while (g < 4 && g_ResGroups[g].used != 0)
        g++;
    if (g == 4) {
        fmt = "gsys_RegisterResource(): No more free resource handles!\n";
    } else if (!gsys_fseek(g_ResDataFile, base, 0)) {
        fmt = "gsys_RegisterResource(): Error locating the resource header!\n";
    } else {
        u32 hdr[2];
        if (gsys_fread(hdr, 1, 8, g_ResDataFile) != 8) {
            fmt = "gsys_RegisterResource(): Error reading the resource header!\n";
        } else {
            u32 size = hdr[1] & 0x7fffffff;
            GsysResGroup* grp = &g_ResGroups[g];
            grp->dir = ((GsysResEntry*)(gsys_malloc(size, 9)));
            if (grp->dir == NULL) {
                fmt = "gsys_RegisterResource(): No free memory!\n";
            } else {
                grp->used = 1;
                grp->baseOffset = base;
                grp->unk_00[0] = 0;
                grp->path[0] = 0;
                grp->entryCount = size >> 5;
                if (!gsys_fseek(g_ResDataFile, hdr[0] + base, 0)) {
                    fmt = "gsys_RegisterResource(): Error locating the resource directory!\n";
                } else if (gsys_fread(grp->dir, 1, size, g_ResDataFile) == size) {
                    LeaveCriticalSection(&g_ResCS);
                    return g;
                } else {
                    fmt = "gsys_RegisterResource(): Error reading the resource directory!\n";
                }
            }
        }
    }
    gsys_ErrorPrintf(fmt);
    LeaveCriticalSection(&g_ResCS);
    return -1;
}
RE_HOOK(0x004280E0, gsys_RegisterResource);

// Free every cached slot that belongs to group `g`.
static void ReleaseGroupSlots(u32 g)
{
    for (int i = 0; i < 16; i++) {
        GsysResSlot* s = &g_ResSlots[i];
        if (s->used == 1 && s->group == g) {
            if (s->data != NULL)
                gsys_ArenaFree(s->data);
            s->used = 0;
        }
    }
}

// Group -1 = release all groups.
u8 __stdcall gsys_UnregisterResource(s32 group)
{
    EnterCriticalSection(&g_ResCS);
    if (group == -1) {
        for (u32 g = 0; g < 4; g++) {
            GsysResGroup* grp = &g_ResGroups[g];
            if (grp->used == 1) {
                ReleaseGroupSlots(g);
                gsys_free(grp->dir);
                grp->used = 0;
            }
        }
        LeaveCriticalSection(&g_ResCS);
        return 1;
    }
    const char* fmt;
    if ((u32)group >= 4) {
        fmt = "gsys_UnregisterResource(): Illegal ID (%d)!\n";
    } else if (g_ResGroups[group].used == 0) {
        fmt = "gsys_UnregisterResource(): Resource %d not used!\n";
    } else {
        ReleaseGroupSlots((u32)group);
        gsys_Nop();
        gsys_free(g_ResGroups[group].dir);
        g_ResGroups[group].used = 0;
        LeaveCriticalSection(&g_ResCS);
        return 1;
    }
    gsys_ErrorPrintf(fmt, group);
    LeaveCriticalSection(&g_ResCS);
    return 0;
}
RE_HOOK(0x00428300, gsys_UnregisterResource);

// Look up "path-prefix/name" in a group's directory tree, one '/' component at a time.
GsysResEntry* __fastcall gsys_FindResource(s32 group, const char* name, u8 quiet)
{
    char buf[0x100];
    char comp[0x14];

    if ((u32)group >= 4) {
        gsys_ErrorPrintf("__gsys_FindResource(): Illegal resource id!\n");
        return NULL;
    }
    GsysResGroup* grp = &g_ResGroups[group];
    if (grp->used == 0) {
        gsys_ErrorPrintf("__gsys_FindResource(): Resource %d not used!\n", group);
        return NULL;
    }
    strcpy(buf, grp->path);
    if (buf[0] != 0 && buf[strlen(buf) - 1] != '/')
        strcat(buf, "/");
    strcat(buf, name);
    strcat(buf, "/");
    if (buf[0] == '/') {
        gsys_ErrorPrintf("__GSYS_FindResource(): Resource name may not begin with a slash ('/')!\n");
        return NULL;
    }

    GsysResEntry* e = grp->dir;
    s32 left = (s32)grp->entryCount;
    char* p = strchr(buf, '/');
    char* next = p + 1;
    strncpy(comp, buf, (size_t)(p - buf));
    comp[p - buf] = 0;

    for (;;) {
        if (strncmp(comp, e->name, 0x10) == 0) {
            if ((e->flags & GSYS_RES_DIR) == 0)
                return e;                           // found
            left = (s32)(e->childBytes >> 5);
            char* q = strchr(next, '/');
            if (q == NULL) {
                if (quiet == 0)
                    gsys_ErrorPrintf("__GSYS_FindResource(): Resource \"%s\" not found!\n", buf);
                return NULL;
            }
            strncpy(comp, next, (size_t)(q - next));
            comp[q - next] = 0;
            next = q + 1;
            e++;
            left--;
        } else if ((e->flags & GSYS_RES_DIR) == 0) {
            e++;
            left--;
        } else {
            u32 n = (u32)(e->childBytes >> 5);       // skip whole subtree
            e += n;
            left -= (s32)n;
        }
        if (left <= 0) {
            if (quiet == 0)
                gsys_ErrorPrintf("__gsys_FindResource(): Resource \"%s\" not found!\n", buf);
            return NULL;
        }
    }
}
RE_HOOK(0x00428830, gsys_FindResource);

// Group -1 = search all registered groups; on success *group is the one that matched.
GsysResEntry* __fastcall gsys_FindResourceAnyGroup(s32* group, const char* name, u8 quiet)
{
    if (*group != -1)
        return gsys_FindResource(*group, name, quiet);
    for (s32 i = 0; i < 4; i++) {
        if (g_ResGroups[i].used != 0) {
            GsysResEntry* e = gsys_FindResource(i, name, quiet);
            if (e != NULL) {
                *group = i;
                return e;
            }
        }
    }
    return NULL;
}
RE_HOOK(0x004287A0, gsys_FindResourceAnyGroup);

// Sync (asyncStatus NULL) returns the slot; async returns -1 and later sets *asyncStatus.
s32 __stdcall gsys_LoadResource(u32 thread, u16* asyncStatus, s32 group, const char* name, u16 flags)
{
    EnterCriticalSection(&g_ResCS);
    GsysResEntry* e = gsys_FindResourceAnyGroup(&group, name, 0);
    if (e == NULL) {
        gsys_ErrorPrintf("gsys_LoadResource(): \"%s\" (%d) not found!\n", name, group);
        LeaveCriticalSection(&g_ResCS);
        return 0;
    }
    int j = gsys_AllocJobMsg();
    if (j == -1) {
        gsys_ErrorPrintf("gsys_LoadResource(): Job queue is full!\n");
        LeaveCriticalSection(&g_ResCS);
        return 0;
    }
    GsysResRequest* r = &g_ResRequests[j];
    r->hdr.id = GSYS_MSG_RES_LOAD;
    r->senderThread = thread;
    r->arg0 = (uintptr_t)e;
    r->arg1 = (u32)group;
    *((u16*)(&r->arg2)) = flags;      // only the low word is written
    s32 result;
    if (asyncStatus == NULL) {
        GsysMsg local;
        r->reply = &local;
        local.id = GSYS_MSG_RES_DONE;
        gsys_SendMsg(thread, g_ResThreadId, &r->hdr, 1);
        result = (s32)WaitReply(thread)->result;
    } else {
        *asyncStatus = 0xffff;
        r->reply = (GsysMsg*)asyncStatus;
        gsys_SendMsg(thread, g_ResThreadId, &r->hdr, 1);
        result = -1;
    }
    LeaveCriticalSection(&g_ResCS);
    return result;
}
RE_HOOK(0x004285B0, gsys_LoadResource);

u8 __stdcall gsys_UnloadResource(u32 thread, s32 slot)
{
    EnterCriticalSection(&g_ResCS);
    int j = gsys_AllocJobMsg();
    if (j == -1) {
        gsys_ErrorPrintf("gsys_UnloadResource(): Job queue is full!\n");
        LeaveCriticalSection(&g_ResCS);
        return 0;
    }
    GsysMsg local;
    local.id = GSYS_MSG_RES_DONE;
    GsysResRequest* r = &g_ResRequests[j];
    r->hdr.id = GSYS_MSG_RES_UNLOAD;
    r->senderThread = thread;
    r->reply = &local;
    r->arg0 = (u32)slot;
    gsys_SendMsg(thread, g_ResThreadId, &r->hdr, 1);
    WaitReply(thread);
    LeaveCriticalSection(&g_ResCS);
    return 1;
}
RE_HOOK(0x00428B50, gsys_UnloadResource);

// 0 = not found, 1 = file, 2 = directory.
u32 __stdcall gsys_ResourceExists(s32 group, const char* name)
{
    EnterCriticalSection(&g_ResCS);
    GsysResEntry* e = gsys_FindResourceAnyGroup(&group, name, 1);
    u32 r = 0;
    if (e != NULL)
        r = (e->flags & GSYS_RES_DIR) ? 2 : 1;
    LeaveCriticalSection(&g_ResCS);
    return r;
}
RE_HOOK(0x00428C40, gsys_ResourceExists);

// Allocation size (+0x40 slack for compressed resources).
u32 __stdcall gsys_GetResourceLength(s32 group, const char* name)
{
    EnterCriticalSection(&g_ResCS);
    GsysResEntry* e = gsys_FindResourceAnyGroup(&group, name, 0);
    if (e == NULL) {
        gsys_ErrorPrintf("gsys_GetResourceLength(): \"%s\" not found!\n", name);
    } else if (e->flags & GSYS_RES_DIR) {
        gsys_ErrorPrintf("gsys_GetResourceLength(): \"%s\" is a directory!\n", name);
    } else {
        u32 len = (u32)e->packedSize;
        u32 extra = (e->packedSize == -1 || (e->flags & 0x44)) ? 0 : 0x40;
        if ((e->flags & GSYS_RES_STORED) == 0)
            len = e->size;
        LeaveCriticalSection(&g_ResCS);
        return extra + len;
    }
    LeaveCriticalSection(&g_ResCS);
    return 0;
}
RE_HOOK(0x00428CC0, gsys_GetResourceLength);

// Data size.
u32 __stdcall gsys_GetResourceSize(s32 group, const char* name)
{
    EnterCriticalSection(&g_ResCS);
    GsysResEntry* e = gsys_FindResourceAnyGroup(&group, name, 0);
    if (e == NULL) {
        gsys_ErrorPrintf("gsys_GetResourceLength(): \"%s\" not found!\n", name);
    } else if (e->flags & GSYS_RES_DIR) {
        gsys_ErrorPrintf("gsys_GetResourceLength(): \"%s\" is a directory!\n", name);
    } else {
        u32 v = (e->flags & GSYS_RES_STORED) ? (u32)e->packedSize : e->size;
        LeaveCriticalSection(&g_ResCS);
        return v;
    }
    LeaveCriticalSection(&g_ResCS);
    return 0;
}
RE_HOOK(0x00428D80, gsys_GetResourceSize);

// Copy `length` bytes at `offset` of a loaded resource into dest.
u8 __stdcall gsys_GetData(u32 thread, u16* asyncStatus, s32 slot, u32 offset, u32 length, void* dest)
{
    EnterCriticalSection(&g_ResCS);
    if ((u32)slot >= 0x10) {
        gsys_ErrorPrintf("gsys_GetData(): Illegal resource handle (%d)!\n", slot);
    } else if (g_ResSlots[slot].used == 0) {
        gsys_ErrorPrintf("gsys_GetData(): Resource %d is not used!\n", slot);
    } else {
        int j = gsys_AllocJobMsg();
        if (j == -1) {
            gsys_ErrorPrintf("gsys_GetData(): Job queue is full!\n");
        } else {
            GsysResRequest* r = &g_ResRequests[j];
            r->hdr.id = GSYS_MSG_RES_GETDATA;
            r->senderThread = thread;
            r->arg0 = (u32)slot;
            r->arg1 = offset;
            r->arg2 = length;
            r->arg3 = dest;
            if (asyncStatus == NULL) {
                GsysMsg local;
                r->reply = &local;
                local.id = GSYS_MSG_RES_DONE;
                gsys_SendMsg(thread, g_ResThreadId, &r->hdr, 1);
                GsysMsg* m = WaitReply(thread);
                u8 res = (u8)gsys_GetMsgResult(m);
                LeaveCriticalSection(&g_ResCS);
                return res;
            }
            *asyncStatus = 0xffff;
            r->reply = (GsysMsg*)asyncStatus;
            gsys_SendMsg(thread, g_ResThreadId, &r->hdr, 1);
        }
    }
    LeaveCriticalSection(&g_ResCS);
    return 0;
}
RE_HOOK(0x00428E20, gsys_GetData);

// Sets the path in front of every name looked up in the group; NULL or "" = none.
// Quirk: the test for the group -1 comes after the one for illegal groups, which already covers it.
u8 __stdcall gsys_CdResource(u32 group, const char* path)
{
    u8 ok = 0;
    EnterCriticalSection(&g_ResCS);
    if (group >= 4) {
        gsys_ErrorPrintf("gsys_CdResource(): Illegal resource id (%d)!\n", group);
    } else if (g_ResGroups[group].used == 0) {
        gsys_ErrorPrintf("gsys_CdResource(): Resource %d not used!\n", group);
    } else if (path != NULL && path[0] != 0 && path[strlen(path) - 1] == '/') {
        gsys_ErrorPrintf("gsys_CdResource(): No slash ('/') allowed at end of path!\n\t\"%s\"\n", path);
    } else if (group == 0xffffffff) {
        gsys_ErrorPrintf("gsys_CdResource(): Joker ID not allowed!\n");
    } else {
        if (path != NULL)
            strcpy(g_ResGroups[group].path, path);
        else
            g_ResGroups[group].path[0] = 0;
        ok = 1;
    }
    LeaveCriticalSection(&g_ResCS);
    return ok;
}
RE_HOOK(0x00428470, gsys_CdResource);

void __stdcall gsys_SetResourceUnused(u32 value)
{
    EnterCriticalSection(&g_ResCS);
    g_ResUnused = value;
    LeaveCriticalSection(&g_ResCS);
}
RE_HOOK(0x00428FB0, gsys_SetResourceUnused);

u32 __cdecl gsys_GetResourceUnused(void)
{
    EnterCriticalSection(&g_ResCS);
    u32 value = g_ResUnused;
    LeaveCriticalSection(&g_ResCS);
    return value;
}
RE_HOOK(0x00428FF0, gsys_GetResourceUnused);

// Debug listing of a group's directory.
void __stdcall gsys_PrintResource(u32 group)
{
    EnterCriticalSection(&g_ResCS);
    GsysResEntry* e = g_ResGroups[group].dir;
    gsys_ErrorPrintf("Contents of res #%d:\n", group);
    for (s32 i = 0; i < (s32)g_ResGroups[group].entryCount; i++, e++)
        gsys_ErrorPrintf("    #%02d: \"%-16s\" %6d (%6d (%d)) @ %06x, flg:%3d, dl:%d\n", i, e->name, e->size, e->packedSize,
                         e->unk_0d, e->offset, e->flags, e->childBytes);
    LeaveCriticalSection(&g_ResCS);
}
RE_HOOK(0x00429030, gsys_PrintResource);

void __cdecl gsys_ResStub_4280c0(void) {}
RE_HOOK(0x004280C0, gsys_ResStub_4280c0);
