// gsys threads with message queues.
//
// Each thread owns two semaphores: one guards its queue, the other counts the queued messages.
#include "re/hook.h"
#include "gsys/gsys.h"

#include <windows.h>
#include <stddef.h>
#include <stdio.h>

#define g_MsgSerial          RE_GLOBAL(0x0053D458, u16)
#define g_LastThreadId       RE_GLOBAL(0x0053D45C, u32)
RE_VAR(0x0053D460, GsysThread*, g_ThreadList);
RE_VAR_DEF(0x0053D460, 4, GsysThread*, g_ThreadList);
#define g_ThreadCS           ((CRITICAL_SECTION*)RE_ADDR(0x0053D468))
#define g_ThreadsInitialized RE_GLOBAL(0x0053D480, u8)
RE_VAR(0x0057A8F4, HANDLE, g_hAdoptedThread);
RE_VAR_DEF(0x0057A8F4, 4, HANDLE, g_hAdoptedThread);

static GsysThread* FindThread(u32 id)
{
    GsysThread* t = g_ThreadList;
    while (t != NULL && t->id != id)
        t = t->next;
    return t;
}

u8 __cdecl gsys_InitThreads(void)
{
    InitializeCriticalSection(g_ThreadCS);
    g_LastThreadId = 0;
    g_MsgSerial = 0;
    g_ThreadList = NULL;
    g_ThreadsInitialized = 1;
    return 1;
}
RE_HOOK(0x00429710, gsys_InitThreads);

u8 __cdecl gsys_ShutdownThreads(void)
{
    DeleteCriticalSection(g_ThreadCS);
    g_ThreadsInitialized = 0;
    return 1;
}
RE_HOOK(0x00429750, gsys_ShutdownThreads);

// Win32 thread priority, -15 (idle) to 15 (time critical).
int __fastcall gsys_MapPriority(u8 priority)
{
    if (priority == 0)
        return THREAD_PRIORITY_IDLE;
    if (priority < 5)
        return THREAD_PRIORITY_LOWEST;
    if (priority < 10)
        return THREAD_PRIORITY_BELOW_NORMAL;
    if (priority < 15)
        return THREAD_PRIORITY_NORMAL;
    if (priority < 20)
        return THREAD_PRIORITY_ABOVE_NORMAL;
    return priority == 255 ? THREAD_PRIORITY_TIME_CRITICAL : THREAD_PRIORITY_HIGHEST;
}
RE_HOOK(0x00429A20, gsys_MapPriority);

// Creates a suspended thread with a queue of msgSlots messages. Without proc, the calling thread gets a record and a queue.
// Returns the id, 0 = error.
u32 __stdcall gsys_CreateThread(u16 msgSlots, u32 stackSize, u8 priority, void* proc)
{
    if (msgSlots == 0) {
        gsys_ErrorPrintf("gsys_CreateThread(): Please specify a size for the message queue!\n");
        return 0;
    }
    EnterCriticalSection(g_ThreadCS);
    GsysThread* t = gsys_malloc(msgSlots * (u32)sizeof(GsysMsg*) + (u32)offsetof(GsysThread, msgSlots), GSYS_MEM_PERM | GSYS_MEM_FIXED);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_CreateThread(): No memory for thread structure!\n");
        LeaveCriticalSection(g_ThreadCS);
        return 0;
    }
    t->id = ++g_LastThreadId;
    t->queue.capacity = msgSlots;
    t->proc = proc;
    t->priority = priority;
    t->stackSize = stackSize;
    t->state = GSYS_THREAD_CREATED;
    t->next = NULL;
    t->queue.ownerId = t->id;
    t->queue.count = 0;
    t->queue.head = 0;
    t->queue.slots = t->msgSlots;

    sprintf(t->accessSemName, "SA%08x", t->id);
    t->hAccessSem = CreateSemaphoreA(NULL, 1, 1, t->accessSemName);
    if (t->hAccessSem == NULL) {
        gsys_ErrorPrintf("gsys_CreateThread(): Could not create a new message queue semaphore!\n");
        gsys_free(t);
        LeaveCriticalSection(g_ThreadCS);
        return 0;
    }
    sprintf(t->msgSemName, "SM%08x", t->id);
    t->hMsgSem = CreateSemaphoreA(NULL, 0, t->queue.capacity, t->msgSemName);
    if (t->hMsgSem == NULL) {
        gsys_ErrorPrintf("gsys_CreateThread(): Could not create a new message queue semaphore!\n");
        CloseHandle(t->hAccessSem);
        gsys_free(t);
        LeaveCriticalSection(g_ThreadCS);
        return 0;
    }

    if (g_ThreadList == NULL) {
        g_ThreadList = t;
    } else {
        GsysThread* last = g_ThreadList;
        while (last->next != NULL)
            last = last->next;
        last->next = t;
    }

    if (proc != NULL) {
        t->hThread = CreateThread(NULL, t->stackSize, (LPTHREAD_START_ROUTINE)t->proc, t, CREATE_SUSPENDED, (LPDWORD)&t->threadId);
    } else {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &t->hThread, 2, FALSE, DUPLICATE_SAME_ACCESS);
        g_hAdoptedThread = t->hThread;
    }
    u32 id = t->id;
    if (proc != NULL && !SetThreadPriority(t->hThread, gsys_MapPriority(t->priority))) {
        gsys_ErrorPrintf("gsys_CreateThread(): Failed to set thread priority!\n");
        TerminateThread(t->hThread, 0);
#ifdef RE_FIXES
        GsysThread** link = &g_ThreadList;
        while (*link != t)
            link = &(*link)->next;
        *link = t->next;
        gsys_free(t);
#else
        gsys_free(t);   // Quirk: it stays in the list.
#endif
        id = 0;
    }
    LeaveCriticalSection(g_ThreadCS);
    return id;
}
RE_HOOK(0x00429780, gsys_CreateThread);

u8 __stdcall gsys_StartThread(u32 id)
{
    EnterCriticalSection(g_ThreadCS);
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_StartThread(): There is no thread #%d!\n", id);
    } else if (t->state != GSYS_THREAD_CREATED) {
        gsys_ErrorPrintf("gsys_StartThread(): Cannot start thread #%d. It is not in a startable state!\n", id);
    } else if (ResumeThread(t->hThread) == 0xFFFFFFFF) {
        gsys_ErrorPrintf("gsys_CreateThread(): Failed to resume thread #%d!\n", id);
    } else {
        t->state = GSYS_THREAD_RUNNING;
        LeaveCriticalSection(g_ThreadCS);
        return 1;
    }
    LeaveCriticalSection(g_ThreadCS);
    return 0;
}
RE_HOOK(0x00429A70, gsys_StartThread);

u8 __stdcall gsys_ThreadStub_429b30(u32 id)
{
    (void)id;
    return 1;
}
RE_HOOK(0x00429B30, gsys_ThreadStub_429b30);

// Kills the thread. Of a thread without proc, only the handle is closed.
u8 __stdcall gsys_DeleteThread(u32 id)
{
    EnterCriticalSection(g_ThreadCS);
    GsysThread* prev = g_ThreadList;
    GsysThread* t = g_ThreadList;
    while (t != NULL && t->id != id) {
        prev = t;
        t = t->next;
    }
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_DeleteThread(): Cannot kill thread #%d. It does not exist!\n", id);
        LeaveCriticalSection(g_ThreadCS);
        return 0;
    }
    HANDLE hThread = t->hThread;
    void* proc = t->proc;
    t->state = GSYS_THREAD_DEAD;
    BOOL accessClosed = CloseHandle(t->hAccessSem);
    BOOL msgClosed = CloseHandle(t->hMsgSem);
    if (t == g_ThreadList)
        g_ThreadList = t->next;
    else
        prev->next = t->next;
    gsys_free(t);
    LeaveCriticalSection(g_ThreadCS);

    BOOL ended = proc != NULL ? TerminateThread(hThread, 0) : CloseHandle(hThread);
    if (!ended) {
        gsys_ErrorPrintf("gsys_DeleteThread(): Failed to terminate thread #%d.\n\tIt might have been system terminated!\n", id);
        return 0;
    }
    if (!accessClosed || !msgClosed) {
        gsys_ErrorPrintf("gsys_DeleteThread(): Failed to close semaphore on thread #%d!\n", id);
        return 0;
    }
    return 1;
}
RE_HOOK(0x00429B50, gsys_DeleteThread);

u8 __stdcall gsys_SuspendThread(u32 id)
{
    EnterCriticalSection(g_ThreadCS);
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_SuspendThread(): Cannot suspend thread #%d. It does not exist!\n", id);
    } else if (t->state != GSYS_THREAD_RUNNING) {
        gsys_ErrorPrintf("gsys_SuspendThread(): Cannot suspend thread #%d. It is not in running state!\n", id);
    } else if (SuspendThread(t->hThread) == 0xFFFFFFFF) {
        gsys_ErrorPrintf("gsys_SuspendThread(): Failed to suspend thread #%d!\n", id);
    } else {
        t->state = GSYS_THREAD_SUSPENDED;
        LeaveCriticalSection(g_ThreadCS);
        return 1;
    }
    LeaveCriticalSection(g_ThreadCS);
    return 0;
}
RE_HOOK(0x00429CC0, gsys_SuspendThread);

u8 __stdcall gsys_ResumeThread(u32 id)
{
    EnterCriticalSection(g_ThreadCS);
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_ResumeThread(): Cannot resume thread #%d. It does not exist!\n", id);
    } else if (t->state != GSYS_THREAD_SUSPENDED) {
        gsys_ErrorPrintf("gsys_ResumeThread(): Cannot resume thread #%d. It is not suspended!\n", id);
    } else if (ResumeThread(t->hThread) == 0xFFFFFFFF) {
        gsys_ErrorPrintf("gsys_ResumeThread(): Failed to resume thread #%d!\n", id);
    } else {
        t->state = GSYS_THREAD_RUNNING;
        LeaveCriticalSection(g_ThreadCS);
        return 1;
    }
    LeaveCriticalSection(g_ThreadCS);
    return 0;
}
RE_HOOK(0x00429D80, gsys_ResumeThread);

u8 __stdcall gsys_ChangeThreadPri(u32 id, u8 priority)
{
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_ChangeTreadPri(): Cannot change priority on thread #%d. It does not exist!\n", id);
        return 0;
    }
    if (!SetThreadPriority(t->hThread, gsys_MapPriority(priority))) {
        gsys_ErrorPrintf("gsys_ChangeTreadPri(): Failed to change priority on thread #%d!\n", id);
        return 0;
    }
    t->priority = priority;
    return 1;
}
RE_HOOK(0x00429E40, gsys_ChangeThreadPri);

u8 __stdcall gsys_ThreadStub_429ee0(u32 id)
{
    (void)id;
    return 1;
}
RE_HOOK(0x00429EE0, gsys_ThreadStub_429ee0);

// Appends the message, or with atHead stores it at the read position. Always returns 0: the callers' handling of -1 (full)
// never comes into play.
// Quirk: a full queue is not detected, and atHead overwrites the oldest message instead of moving the head back.
s32 __fastcall gsys_QueuePut(GsysMsgQueue* q, GsysMsg* msg, u32 flags, u8 atHead)
{
    (void)flags;
#ifdef RE_FIXES
    if (q->count >= q->capacity)
        return -1;
    if (atHead == 0) {
        q->slots[(s32)(q->head + q->count) % (s32)q->capacity] = msg;
    } else {
        q->head = (s32)(q->head + q->capacity - 1) % (s32)q->capacity;
        q->slots[q->head] = msg;
    }
#else
    if (atHead == 0)
        q->slots[(s32)(q->head + q->count) % (s32)q->capacity] = msg;
    else
        q->slots[q->head] = msg;
#endif
    q->count++;
    return 0;
}
RE_HOOK(0x0042A0B0, gsys_QueuePut);

static GsysMsg* QueueTake(GsysMsgQueue* q)
{
    GsysMsg* msg = q->slots[q->head];
    q->head = (s32)(q->head + 1) % (s32)q->capacity;
    q->count--;
    return msg;
}

#ifdef RE_FIXES
// The next message under the queue's semaphore, NULL if there is none.
static GsysMsg* TakeLocked(GsysThread* t)
{
    LONG prev;
    WaitForSingleObject(t->hAccessSem, INFINITE);
    GsysMsg* msg = t->queue.count != 0 ? QueueTake(&t->queue) : NULL;
    ReleaseSemaphore(t->hAccessSem, 1, &prev);
    return msg;
}
#endif
// gsys_QueuePut under the queue's semaphore. Returns 0 when the semaphore could not be released.
static bool PutLocked(GsysThread* to, GsysMsg* msg, u32 flags, u8 atHead, s32* result)
{
    LONG prev;
    WaitForSingleObject(to->hAccessSem, INFINITE);
    *result = gsys_QueuePut(&to->queue, msg, flags, atHead);
    return ReleaseSemaphore(to->hAccessSem, 1, &prev) != 0;
}

// flags bit 0: retry while the queue is full.
u8 __stdcall gsys_SendMsg(u32 from, u32 to, GsysMsg* msg, u32 flags)
{
    GsysThread* dst = FindThread(to);
    GsysThread* src = FindThread(from);
    if (dst == NULL) {
        gsys_ErrorPrintf("gsys_SendMsg(): Cannot send message to thread #%d. It does not exist!\n", to);
        return 0;
    }
    if (src == NULL) {
        gsys_ErrorPrintf("gsys_SendMsg(): Cannot send message. Your thread id is invalid!\n", from);
        return 0;
    }
    msg->flag = 0;
    msg->serial = g_MsgSerial++;
    msg->senderQueue = &src->queue;

    s32 r;
    for (;;) {
        if (!PutLocked(dst, msg, flags, 0, &r)) {
            gsys_ErrorPrintf("gsys_SendMsg(): Could not clear semaphore!\n");
            return 0;
        }
        if (r != -1)
            break;
        if ((flags & 1) == 0)
            return 0;
    }
    LONG prev;
    if (!ReleaseSemaphore(dst->hMsgSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_SendMsg(): Could not set message present semaphore!\n");
        return 0;
    }
    return 1;
}
RE_HOOK(0x00429F00, gsys_SendMsg);

// The next message, NULL if there is none.
// Quirk: the message semaphore is not counted down, so a later gsys_WaitMsg can return too early.
GsysMsg* __stdcall gsys_GetMsg(u32 id)
{
    LONG prev;
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_GetMsg(): Cannot get message for thread #%d. It does not exist!\n", id);
        return NULL;
    }
    WaitForSingleObject(t->hAccessSem, INFINITE);
    GsysMsg* msg = NULL;
    if (t->queue.count != 0)
        msg = QueueTake(&t->queue);
#ifdef RE_FIXES
    if (msg != NULL)
        WaitForSingleObject(t->hMsgSem, 0);     // counted down with it
#endif
    if (!ReleaseSemaphore(t->hAccessSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_SendMsg(): Could not clear semaphore!\n");
        return NULL;
    }
    return msg;
}
RE_HOOK(0x0042A120, gsys_GetMsg);

// Waits for the next message. Quirk: takes it without locking the queue.
GsysMsg* __stdcall gsys_WaitMsg(u32 id)
{
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_WaitMsg(): Cannot get message for thread #%d. It does not exist!\n", id);
        return NULL;
    }
#ifdef RE_FIXES
    GsysMsg* msg;
    do {
        WaitForSingleObject(t->hMsgSem, INFINITE);
        msg = TakeLocked(t);
    } while (msg == NULL);
    return msg;
#else
    WaitForSingleObject(t->hMsgSem, INFINITE);
    return QueueTake(&t->queue);
#endif
}
RE_HOOK(0x0042A210, gsys_WaitMsg);

GsysMsg* __stdcall gsys_WaitMsgTimeout(u32 id, u32 ms)
{
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_WaitMsg(): Cannot get message for thread #%d. It does not exist!\n", id);
        return NULL;
    }
    if (WaitForSingleObject(t->hMsgSem, ms) == WAIT_TIMEOUT)
        return NULL;
#ifdef RE_FIXES
    return TakeLocked(t);
#else
    if (t->queue.count == 0)
        return NULL;
    return QueueTake(&t->queue);
#endif
}
RE_HOOK(0x0042A290, gsys_WaitMsgTimeout);

// Is there a message?
u8 __stdcall gsys_PeekMsg(u32 id)
{
    LONG prev;
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_PeekMsg(): Cannot get message for thread #%d. It does not exist!\n", id);
        return 0;
    }
    WaitForSingleObject(t->hAccessSem, INFINITE);
    u32 count = t->queue.count;
    if (!ReleaseSemaphore(t->hAccessSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_SendMsg(): Could not clear semaphore!\n");
        return 0;
    }
    return count != 0;
}
RE_HOOK(0x0042A350, gsys_PeekMsg);

// Returns the message to its sender, in front of the others.
u8 __stdcall gsys_ReplyMsg(GsysMsg* msg)
{
    GsysThread* t = FindThread(msg->senderQueue->ownerId);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_ReplyMsg(): Can't find message owner thread #%d. It does not exist!\n", msg->senderQueue->ownerId);
        return 0;
    }
    s32 r;
    do {
        LONG prev;
        WaitForSingleObject(t->hAccessSem, INFINITE);
        msg->flag |= GSYS_MSG_REPLY;
        r = gsys_QueuePut(&t->queue, msg, 1, 1);
        if (!ReleaseSemaphore(t->hAccessSem, 1, &prev)) {
            gsys_ErrorPrintf("gsys_ReplyMsg(): Could not clear semaphore!\n");
            return 0;
        }
    } while (r == -1);
    LONG prev;
    if (!ReleaseSemaphore(t->hMsgSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_ReplyMsg(): Could not set message present semaphore!\n");
        return 0;
    }
    return 1;
}
RE_HOOK(0x0042A3F0, gsys_ReplyMsg);

// Queues a message again that the thread has taken but not handled, behind the others.
u8 __stdcall gsys_PutbackMsg(u32 id, GsysMsg* msg)
{
    GsysThread* t = FindThread(id);
    if (t == NULL) {
        gsys_ErrorPrintf("gsys_PutbackMsg(): Cannot send message. Your thread id is invalid!\n", id);
        return 0;
    }
    s32 r;
    do {
        if (!PutLocked(t, msg, 1, 0, &r)) {
            gsys_ErrorPrintf("gsys_PutbackMsg(): Could not clear semaphore!\n");
            return 0;
        }
    } while (r == -1);
    LONG prev;
    if (!ReleaseSemaphore(t->hMsgSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_PutbackMsg(): Could not set message present semaphore!\n");
        return 0;
    }
    return 1;
}
RE_HOOK(0x0042A550, gsys_PutbackMsg);

// Sends the message and waits until it comes back with gsys_ReplyMsg.
u8 __stdcall gsys_SendWaitHandshake(u32 from, u32 to, GsysMsg* msg, u32 flags)
{
    GsysThread* dst = FindThread(to);
    GsysThread* src = FindThread(from);
    if (dst == NULL) {
        gsys_ErrorPrintf("gsys_SendWaitHandshake(): Cannot send message to thread #%d. It does not exist!\n", to);
        return 0;
    }
    if (src == NULL) {
        gsys_ErrorPrintf("gsys_SendWaitHandshake(): Cannot send message. Your thread id is invalid!\n", from);
        return 0;
    }
    msg->flag = GSYS_MSG_WAIT;
    msg->serial = g_MsgSerial++;
    msg->senderQueue = &src->queue;

    s32 r;
    LONG prev;
    for (;;) {
        if (!PutLocked(dst, msg, flags, 0, &r)) {
            gsys_ErrorPrintf("gsys_SendWaitHandshake(): Could not clear semaphore!\n");
            return 0;
        }
        if (r != -1)
            break;
        if ((flags & 1) == 0)
            return 0;
    }
    if (!ReleaseSemaphore(dst->hMsgSem, 1, &prev)) {
        gsys_ErrorPrintf("gsys_SendWaitHandshake(): Could not set message present semaphore!\n");
        return 0;
    }

    for (;;) {
        WaitForSingleObject(src->hMsgSem, INFINITE);
#ifdef RE_FIXES
        GsysMsg* got = TakeLocked(src);
        if (got == NULL)
            continue;
#else
        GsysMsg* got = QueueTake(&src->queue);
#endif
        if (got->serial == msg->serial)
            return 1;
        // Some other message: put it back. Quirk: it is msg that goes into the queue, so the other one is lost and the next
        // round takes msg for the reply.
        do {
#ifdef RE_FIXES
            Sleep(1);                           // let the replying thread run
            if (!PutLocked(src, got, 1, 0, &r)) {
#else
            if (!PutLocked(src, msg, 1, 0, &r)) {
#endif
                gsys_ErrorPrintf("gsys_SendWaitHandshake(): Could not clear semaphore!\n");
                return 0;
            }
        } while (r == -1);
        if (!ReleaseSemaphore(src->hMsgSem, 1, &prev)) {
            gsys_ErrorPrintf("gsys_SendWaitHandshake(): Could not set message present semaphore!\n");
            return 0;
        }
    }
}
RE_HOOK(0x0042A680, gsys_SendWaitHandshake);

// The value given to a message's reply.
u32 __stdcall gsys_GetMsgResult(GsysMsg* msg)
{
    return msg->result;
}
RE_HOOK(0x0042A8D0, gsys_GetMsgResult);

u8 __cdecl gsys_AreThreadsInitialized(void)
{
    return g_ThreadsInitialized;
}
RE_HOOK(0x0042A8F0, gsys_AreThreadsInitialized);
