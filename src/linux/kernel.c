// Native Linux build: kernel objects and waiting, critical sections, threads, multimedia timers, time, memory.
#include "linux.h"
#include "linux/guard.h"

#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#include <pthread.h>
#ifdef RE_64
#include <malloc.h>
#include <sys/mman.h>
#endif
#include <semaphore.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/sysinfo.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>

// ---- handles ----
// As on Windows a handle is a small number, so that closing one twice or waiting for a closed one, which the game does, is
// an error and no damage. Everything here is guarded by s_lock; each waiting thread has its own condition variable.

typedef enum { EVENT = 1, SEMAPHORE, MUTEX, THREAD, FILE_ } ObjectType;

typedef struct Object {
    ObjectType type;
    int refs;                // handles, waiting threads, and the thread itself
    int manual;              // event: stays set
    LONG count, max;         // event: set or not. semaphore. mutex: times taken. thread: 1 when it has ended
    pthread_t owner;         // mutex
    int fd;                  // file
    // thread
    pthread_t thread;
    LPTHREAD_START_ROUTINE P32 fn;
    void* P32 param;
    DWORD id;
    volatile int suspended;
    int started;             // runs the game's function, so a signal has to stop it
    pthread_cond_t resume;
} Object;

typedef struct Waiter {
    struct Waiter* P32 next;
    Object* P32* P32 objects;
    DWORD count;
    pthread_cond_t wake;
} Waiter;

enum { MAX_HANDLES = 4096, MAX_WAIT = 256 };
static Object* P32 s_handles[MAX_HANDLES];
static Waiter* P32 s_waiters;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static __thread Object* P32 t_self;
static __thread DWORD t_lastError;

DWORD WINAPI GetLastError(void) { return t_lastError; }
void WINAPI SetLastError(DWORD error) { t_lastError = error; }

static void InitCond(pthread_cond_t* c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

static Object* Find(HANDLE h)   // s_lock held
{
    const u32 i = (u32)(uintptr_t)h / 4 - 1;
    Object* o = (u32)(uintptr_t)h % 4 == 0 && i < MAX_HANDLES ? s_handles[i] : NULL;
    if (!o)
        t_lastError = ERROR_INVALID_HANDLE;
    return o;
}

static void Unref(Object* o)
{
    if (--o->refs == 0) {
        if (o->type == FILE_)
            close(o->fd);
        free(o);
    }
}

static HANDLE NewHandle(Object* o)
{
    pthread_mutex_lock(&s_lock);
    static u32 next;         // a closed handle is not used again at once
    HANDLE h = NULL;
    for (u32 n = 0; n < MAX_HANDLES && !h; n++, next = (next + 1) % MAX_HANDLES)
        if (!s_handles[next]) {
            s_handles[next] = o;
            o->refs++;
            h = (HANDLE)((uintptr_t)(next + 1) * 4);
        }
    pthread_mutex_unlock(&s_lock);
    return h;
}

static Object* NewObject(ObjectType type, LONG count, LONG max)
{
    Object* o = calloc(1, sizeof *o);
    o->type = type;
    o->count = count;
    o->max = max;
    return o;
}

BOOL WINAPI CloseHandle(HANDLE h)
{
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    if (o) {
        s_handles[(u32)(uintptr_t)h / 4 - 1] = NULL;
        Unref(o);
    }
    pthread_mutex_unlock(&s_lock);
    return o != NULL;
}

// Another handle to the same object; to the calling thread too, whose own handle is a stand-in.
BOOL WINAPI DuplicateHandle(HANDLE fromProcess, HANDLE h, HANDLE toProcess, HANDLE P32* out, DWORD access, BOOL inherit, DWORD options)
{
    (void)fromProcess, (void)toProcess, (void)access, (void)inherit, (void)options;
    pthread_mutex_lock(&s_lock);
    Object* o = h == (HANDLE)-2 ? t_self : Find(h);
    pthread_mutex_unlock(&s_lock);
    if (!o && h == (HANDLE)-2) {            // the first thread, or one that is not ours
        o = NewObject(THREAD, 0, 1);
        o->thread = pthread_self();
        o->refs = 1;
        t_self = o;
    }
    *out = o ? NewHandle(o) : NULL;
    return *out != NULL;
}

HANDLE linux_NewFile(int fd)
{
    Object* o = NewObject(FILE_, 0, 0);
    o->fd = fd;
    return NewHandle(o);
}

int linux_Fd(HANDLE h)
{
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    const int fd = o && o->type == FILE_ ? o->fd : -1;
    pthread_mutex_unlock(&s_lock);
    return fd;
}

// ---- events, semaphores, mutexes ----
// The names that the game gives some of them are not needed: nothing opens one by name.

static void Wake(Object* o)
{
    for (Waiter* w = s_waiters; w; w = w->next)
        for (DWORD i = 0; i < w->count; i++)
            if (w->objects[i] == o) {
                pthread_cond_signal(&w->wake);
                break;
            }
}

HANDLE WINAPI CreateEventA(void* security, BOOL manualReset, BOOL initial, const char* name)
{
    (void)security, (void)name;
    Object* o = NewObject(EVENT, initial != 0, 1);
    o->manual = manualReset;
    return NewHandle(o);
}

HANDLE WINAPI CreateSemaphoreA(void* security, LONG initial, LONG maximum, const char* name)
{
    (void)security, (void)name;
    return NewHandle(NewObject(SEMAPHORE, initial, maximum));
}

HANDLE WINAPI CreateMutexA(void* security, BOOL owned, const char* name)
{
    (void)security, (void)name;
    Object* o = NewObject(MUTEX, owned != 0, 0);
    o->owner = pthread_self();
    return NewHandle(o);
}

static BOOL SetState(HANDLE h, int set)
{
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    const BOOL ok = o && o->type == EVENT;
    if (ok) {
        o->count = set;
        if (set)
            Wake(o);
    }
    pthread_mutex_unlock(&s_lock);
    return ok;
}

BOOL WINAPI SetEvent(HANDLE h) { return SetState(h, 1); }
BOOL WINAPI ResetEvent(HANDLE h) { return SetState(h, 0); }

BOOL WINAPI ReleaseSemaphore(HANDLE h, LONG count, LONG* previous)
{
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    const BOOL ok = o && o->type == SEMAPHORE && count > 0 && o->count + count <= o->max;
    if (ok) {
        if (previous)
            *previous = o->count;
        o->count += count;
        Wake(o);
    }
    pthread_mutex_unlock(&s_lock);
    return ok;
}

BOOL WINAPI ReleaseMutex(HANDLE h)
{
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    const BOOL ok = o && o->type == MUTEX && o->count > 0 && pthread_equal(o->owner, pthread_self());
    if (ok && --o->count == 0)
        Wake(o);
    pthread_mutex_unlock(&s_lock);
    return ok;
}

// ---- waiting ----

static int Ready(const Object* o)
{
    if (o->type == MUTEX)
        return o->count == 0 || pthread_equal(o->owner, pthread_self());
    return o->count > 0;
}

static void Take(Object* o)
{
    if (o->type == MUTEX) {
        o->owner = pthread_self();
        o->count++;
    } else if (o->type == SEMAPHORE || (o->type == EVENT && !o->manual)) {
        o->count--;
    }
}

static void EndWait(void* arg)   // s_lock held; also when the thread is terminated while it waits
{
    Waiter* w = arg;
    for (Waiter* P32* p = &s_waiters; *p; p = &(*p)->next)
        if (*p == w) {
            *p = w->next;
            break;
        }
    for (DWORD i = 0; i < w->count; i++)
        Unref(w->objects[i]);
    pthread_cond_destroy(&w->wake);
    pthread_mutex_unlock(&s_lock);
}

// For tests: RE_SPEED=N lets the game's time pass N times as fast.
static unsigned Speed(void)
{
    static unsigned speed;
    if (!speed) {
        const char* v = getenv("RE_SPEED");
        const int n = v ? atoi(v) : 1;
        speed = n > 1 && n <= 16 ? (unsigned)n : 1;
    }
    return speed;
}

static struct timespec Deadline(DWORD ms)
{
    ms /= Speed();
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) {
        t.tv_nsec -= 1000000000;
        t.tv_sec++;
    }
    return t;
}

DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE P32* handles, BOOL all, DWORD ms)
{
    if (count == 0 || count > 64)   // the limit of Windows
        return WAIT_FAILED;
    pthread_testcancel();           // TerminateThread: also when nothing has to be waited for
    Object* P32 objects[64];
    Waiter w = {NULL, objects, 0, {{0}}};
    volatile DWORD result = WAIT_FAILED;
    pthread_mutex_lock(&s_lock);
    for (DWORD i = 0; i < count; i++)
        if (!(objects[i] = Find(handles[i]))) {
            pthread_mutex_unlock(&s_lock);
            return WAIT_FAILED;
        }
    for (DWORD i = 0; i < count; i++)
        objects[i]->refs++;
    w.count = count;
    InitCond(&w.wake);
    const struct timespec until = Deadline(ms == INFINITE ? 0 : ms);
    int timeout = ms == 0;
    pthread_cleanup_push(EndWait, &w);
    w.next = s_waiters;
    s_waiters = &w;
    for (;;) {
        DWORD ready = 0, first = count;
        for (DWORD i = 0; i < count; i++)
            if (Ready(objects[i])) {
                ready++;
                if (first == count)
                    first = i;
            }
        if (all ? ready == count : ready > 0) {
            for (DWORD i = first; i < count; i++) {
                Take(objects[i]);
                if (!all)
                    break;
            }
            result = WAIT_OBJECT_0 + (all ? 0 : first);
            break;
        }
        if (timeout) {
            result = WAIT_TIMEOUT;
            break;
        }
        if (ms == INFINITE)
            pthread_cond_wait(&w.wake, &s_lock);
        else
            timeout = pthread_cond_timedwait(&w.wake, &s_lock, &until) == ETIMEDOUT;
    }
    pthread_cleanup_pop(1);
    return result;
}

DWORD WINAPI WaitForSingleObject(HANDLE P32 h, DWORD ms) { return WaitForMultipleObjects(1, &h, FALSE, ms); }

// ---- critical sections ----

#ifdef RE_64
// A mutex is larger than the game's critical section, which holds its address instead: from the first use, since some are
// used without InitializeCriticalSection.
typedef struct Section { pthread_mutex_t*P32 mutex; } Section;

static pthread_mutex_t* Mutex(CRITICAL_SECTION* cs)
{
    pthread_mutex_t* m = ((Section*)cs)->mutex;
    if (m)
        return m;
    m = malloc(sizeof *m);
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(m, &a);
    pthread_mutexattr_destroy(&a);
    u32 other = 0;
    if (__atomic_compare_exchange_n((u32*)cs, &other, (u32)(uintptr_t)m, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
        return m;
    free(m);                 // another thread was faster
    return ((Section*)cs)->mutex;
}

void WINAPI InitializeCriticalSection(CRITICAL_SECTION* cs) { memset(cs, 0, sizeof *cs); }
void WINAPI EnterCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_lock(Mutex(cs)); }
void WINAPI LeaveCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_unlock(Mutex(cs)); }

void WINAPI DeleteCriticalSection(CRITICAL_SECTION* cs)
{
    pthread_mutex_t* m = ((Section*)cs)->mutex;
    if (m)
        pthread_mutex_destroy(m);
    free(m);
    memset(cs, 0, sizeof *cs);
}
#else
_Static_assert(sizeof(pthread_mutex_t) == sizeof(CRITICAL_SECTION), "a mutex must fit in place of the critical section");

void WINAPI InitializeCriticalSection(CRITICAL_SECTION* cs)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init((pthread_mutex_t*)cs, &a);
    pthread_mutexattr_destroy(&a);
}

void WINAPI EnterCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_lock((pthread_mutex_t*)cs); }
void WINAPI LeaveCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_unlock((pthread_mutex_t*)cs); }
void WINAPI DeleteCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_destroy((pthread_mutex_t*)cs); }
#endif

// ---- threads ----

void linux_SetFpu(void)
{
#ifdef __i386__
    const uint16_t cw = 0x27f;
    __asm__ volatile("fldcw %0" : : "m"(cw));
#endif
}

static void ThreadEnded(void* arg)
{
    Object* o = arg;
    pthread_mutex_lock(&s_lock);
    o->count = 1;
    Wake(o);
    Unref(o);
    pthread_mutex_unlock(&s_lock);
}

static void Unlock(void* unused)
{
    (void)unused;
    pthread_mutex_unlock(&s_lock);
}

static void* ThreadMain(void* arg)
{
    Object* o = arg;
    t_self = o;
    linux_SetFpu();
    pthread_cleanup_push(ThreadEnded, o);
    pthread_mutex_lock(&s_lock);
    pthread_cleanup_push(Unlock, NULL);
    while (o->suspended)
        pthread_cond_wait(&o->resume, &s_lock);
    o->started = 1;
    pthread_cleanup_pop(1);
    o->fn(o->param);
    pthread_cleanup_pop(1);
    return NULL;
}

// SuspendThread: the thread stops inside a signal handler. The signal is sent with s_lock held, so it never stops while it
// holds that itself.
static sem_t s_stopped;

static void OnSuspend(int sig)
{
    const int e = errno;
    sigset_t wait;
    sigfillset(&wait);
    sigdelset(&wait, sig);   // ResumeThread sends it again
    if (t_self->suspended)
        sem_post(&s_stopped);
    while (t_self->suspended)
        sigsuspend(&wait);
    errno = e;
}

__attribute__((constructor)) static void InitSuspend(void)
{
    sem_init(&s_stopped, 0, 0);
    struct sigaction a = {.sa_handler = OnSuspend, .sa_flags = SA_RESTART};
    sigfillset(&a.sa_mask);
    sigaction(SIGRTMIN + 3, &a, NULL);
}

#ifdef RE_64
// The game keeps addresses of variables on its stacks in 32 bits, so the stacks lie in the window of its addresses
// (tools/ptr32), from the top down. The heap is there too: the program ends in it, and the heap follows the program as long as
// malloc extends just that one.
__attribute__((constructor(101))) static void InitHeap(void)
{
    mallopt(M_ARENA_MAX, 1);
    mallopt(M_MMAP_MAX, 0);
    mallopt(M_TOP_PAD, 16 << 20);
}

typedef struct Stack { char* memory; size_t size; pthread_t thread; int used; } Stack;

static int StartThread(pthread_t* thread, size_t size, void*(*fn)(void*), void* arg)
{
    static Stack stacks[64];
    static uintptr_t top = 0x1f0000000;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    int failed = EAGAIN;
    size = (size + 0xffff) & ~(size_t)0xffff;
    pthread_mutex_lock(&lock);
    Stack* s = NULL;
    for (int i = 0; i < 64; i++) {
        if (stacks[i].used && pthread_tryjoin_np(stacks[i].thread, NULL) == 0)
            stacks[i].used = 0;
        if (!stacks[i].used && (!stacks[i].memory || stacks[i].size >= size) && (!s || (!s->memory && stacks[i].memory)))
            s = &stacks[i];
    }
    if (s && !s->memory) {
        void* p = mmap((void*)(top - size), size, PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if ((uintptr_t)p == top - size) {
            top -= size;
            mprotect(p, 4096, PROT_NONE);
            s->memory = p;
            s->size = size;
        } else {
            s = NULL;
        }
    }
    if (s) {
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstack(&a, s->memory, s->size);
        failed = pthread_create(&s->thread, &a, fn, arg);
        pthread_attr_destroy(&a);
        s->used = !failed;
        *thread = s->thread;
    }
    pthread_mutex_unlock(&lock);
    return failed;
}

// The program's main thread does nothing but wait for this one.
void linux_RunMain(void*(*fn)(void*), void* arg)
{
    pthread_t t;
    char* p = malloc(1);
    if ((uintptr_t)p >> 32 != 1 || StartThread(&t, 16 << 20, fn, arg) != 0) {
        fprintf(stderr, "No memory below 0x200000000 (heap at %p)\n", (void*)p);
        _exit(1);
    }
    free(p);
    for (;;)
        pause();             // the game ends in ExitProcess
}
#endif

HANDLE WINAPI CreateThread(void* security, size_t stack, LPTHREAD_START_ROUTINE fn, void* param, DWORD flags, DWORD* id)
{
    (void)security;
    static LONG lastId = 0x100;
    Object* o = NewObject(THREAD, 0, 1);
    o->refs = 1;             // the thread's own
    o->fn = fn;
    o->param = param;
    o->id = (DWORD)InterlockedIncrement(&lastId);
    o->suspended = (flags & CREATE_SUSPENDED) != 0;
    InitCond(&o->resume);
    if (id)
        *id = o->id;
    HANDLE h = NewHandle(o);
#ifdef RE_64
    const int failed = StartThread(&o->thread, stack > 0x400000 ? stack : 0x400000, ThreadMain, o);
#else
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, stack > 0x400000 ? stack : 0x400000);   // 1 MB on Windows; the libraries here need more
    const int failed = pthread_create(&o->thread, &a, ThreadMain, o);
    pthread_attr_destroy(&a);
#endif
    if (failed) {
        CloseHandle(h);
        free(o);
        return NULL;
    }
    return h;
}

DWORD WINAPI SuspendThread(HANDLE h)
{
    DWORD before = WAIT_FAILED;
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    if (o && o->type == THREAD && o->count == 0 && o != t_self) {
        before = (DWORD)o->suspended++;
        if (before == 0 && o->started) {
            while (sem_trywait(&s_stopped) == 0) {}
            pthread_kill(o->thread, SIGRTMIN + 3);
            while (sem_wait(&s_stopped) != 0) {}
        }
    }
    pthread_mutex_unlock(&s_lock);
    return before;
}

DWORD WINAPI ResumeThread(HANDLE h)
{
    DWORD before = WAIT_FAILED;
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    if (o && o->type == THREAD) {
        before = (DWORD)o->suspended;
        if (before && --o->suspended == 0 && o->count == 0) {
            if (o->started) {
                pthread_kill(o->thread, SIGRTMIN + 3);
            } else {
                pthread_cond_signal(&o->resume);
            }
        }
    }
    pthread_mutex_unlock(&s_lock);
    return before;
}

// The thread ends at its next wait, not at once.
BOOL WINAPI TerminateThread(HANDLE h, DWORD code)
{
    (void)code;
    pthread_mutex_lock(&s_lock);
    Object* o = Find(h);
    const BOOL ok = o && o->type == THREAD;
    if (ok && o->count == 0)
        pthread_cancel(o->thread);
    pthread_mutex_unlock(&s_lock);
    return ok;
}

// Real-time priorities need privileges on Linux, and the scheduler does well without them.
BOOL WINAPI SetThreadPriority(HANDLE h, int priority) { (void)h, (void)priority; return TRUE; }
HANDLE WINAPI GetCurrentThread(void) { return (HANDLE)-2; }
DWORD WINAPI GetCurrentThreadId(void) { return t_self ? t_self->id : 1; }

void WINAPI Sleep(DWORD ms)
{
    if (ms == INFINITE)
        for (;;)
            pause();
    if (ms == 0) {
        sched_yield();
        return;
    }
    const struct timespec until = Deadline(ms);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == EINTR) {}
}

// ---- multimedia timers: winmm ----
// All callbacks run on one thread, one after another, as winmm does it.

typedef void(__stdcall* TimerFn)(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b);
typedef struct Timer { UINT id, period; TimerFn P32 fn; DWORD_PTR user; uint64_t due; } Timer;
static Timer s_timers[16];
static pthread_mutex_t s_timerLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_timerWake;

uint64_t linux_Ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return ((uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000) * Speed() / 1000;
}

__attribute__((noreturn)) static DWORD WINAPI TimerThread(LPVOID unused)
{
    (void)unused;
    pthread_mutex_lock(&s_timerLock);
    for (;;) {
        Timer* next = NULL;
        for (int i = 0; i < 16; i++)
            if (s_timers[i].fn && (!next || s_timers[i].due < next->due))
                next = &s_timers[i];
        const uint64_t now = linux_Ms();
        if (next && next->due <= now) {
            const Timer t = *next;
            if (t.period)
                next->due += t.period * ((now - next->due) / t.period + 1);
            else
                next->fn = NULL;
            pthread_mutex_unlock(&s_timerLock);
            t.fn(t.id, 0, t.user, 0, 0);
            pthread_mutex_lock(&s_timerLock);
        } else if (next) {
            const uint64_t due = next->due * 1000 / Speed() + 1;       // microseconds
            const struct timespec until = {(time_t)(due / 1000000), (long)(due % 1000000) * 1000};
            pthread_cond_timedwait(&s_timerWake, &s_timerLock, &until);
        } else {
            pthread_cond_wait(&s_timerWake, &s_timerLock);
        }
    }
}

UINT WINAPI timeSetEvent(UINT delay, UINT resolution, void* fn, DWORD_PTR user, UINT flags)
{
    (void)resolution;
    static int running;
    static UINT lastId;
    UINT id = 0;
    pthread_mutex_lock(&s_timerLock);
    if (!running) {
        running = 1;
        InitCond(&s_timerWake);
        CloseHandle(CreateThread(NULL, 0, TimerThread, NULL, 0, NULL));
    }
    for (int i = 0; i < 16 && !id; i++)
        if (!s_timers[i].fn) {
            id = ++lastId;
            s_timers[i] = (Timer){id, flags & 1 ? (delay ? delay : 1) : 0, (TimerFn)fn, user, linux_Ms() + delay};
            pthread_cond_signal(&s_timerWake);
        }
    pthread_mutex_unlock(&s_timerLock);
    return id;
}

UINT WINAPI timeKillEvent(UINT id)
{
    UINT error = 97;   // MMSYSERR_INVALPARAM of timers
    pthread_mutex_lock(&s_timerLock);
    for (int i = 0; i < 16; i++)
        if (s_timers[i].fn && s_timers[i].id == id) {
            s_timers[i].fn = NULL;
            error = 0;
        }
    pthread_mutex_unlock(&s_timerLock);
    return error;
}

UINT WINAPI timeBeginPeriod(UINT ms) { (void)ms; return 0; }
UINT WINAPI timeEndPeriod(UINT ms) { (void)ms; return 0; }
DWORD WINAPI timeGetTime(void) { return (DWORD)linux_Ms(); }
DWORD WINAPI GetTickCount(void) { return (DWORD)linux_Ms(); }

// ---- time ----

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* f)
{
    f->QuadPart = 10000000;   // as Windows 10
    return TRUE;
}

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* c)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = ((LONGLONG)t.tv_sec * 10000000 + t.tv_nsec / 100) * Speed();
    return TRUE;
}

static FILETIME FileTime(struct timespec t)   // 100 ns since 1601
{
    const uint64_t v = ((uint64_t)t.tv_sec + 11644473600u) * 10000000 + (uint64_t)t.tv_nsec / 100;
    return (FILETIME){(DWORD)v, (DWORD)(v >> 32)};
}

static struct timespec s_startTime;
__attribute__((constructor)) static void NoteStart(void) { clock_gettime(CLOCK_REALTIME, &s_startTime); }

void WINAPI GetSystemTimeAsFileTime(FILETIME* out)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    *out = FileTime(t);
}

BOOL WINAPI GetProcessTimes(HANDLE process, FILETIME* created, FILETIME* exited, FILETIME* kernel, FILETIME* user)
{
    (void)process;
    *created = FileTime(s_startTime);
    *exited = *kernel = *user = (FILETIME){0, 0};
    return TRUE;
}

void WINAPI GetLocalTime(SYSTEMTIME* out)
{
    struct timespec t;
    struct tm l;
    clock_gettime(CLOCK_REALTIME, &t);
    localtime_r(&t.tv_sec, &l);
    *out = (SYSTEMTIME){(WORD)(l.tm_year + 1900), (WORD)(l.tm_mon + 1), (WORD)l.tm_wday, (WORD)l.tm_mday,
                        (WORD)l.tm_hour, (WORD)l.tm_min, (WORD)l.tm_sec, (WORD)(t.tv_nsec / 1000000)};
}

// The forms of an English (US) Windows.
int WINAPI GetTimeFormatA(DWORD locale, DWORD flags, const SYSTEMTIME* t, const char* format, char* out, int size)
{
    (void)locale, (void)flags, (void)format;
    return snprintf(out, (size_t)size, "%d:%02d:%02d %s", t->wHour % 12 ? t->wHour % 12 : 12, t->wMinute, t->wSecond,
                    t->wHour < 12 ? "AM" : "PM") + 1;
}

int WINAPI GetDateFormatA(DWORD locale, DWORD flags, const SYSTEMTIME* t, const char* format, char* out, int size)
{
    (void)locale, (void)flags, (void)format;
    return snprintf(out, (size_t)size, "%d/%d/%d", t->wMonth, t->wDay, t->wYear) + 1;
}

// ---- memory, system ----

void* WINAPI HeapAlloc(HANDLE heap, DWORD flags, size_t size)
{
    (void)heap;
    if (linux_GuardOn())
        return linux_GuardAlloc(size);
    return flags & HEAP_ZERO_MEMORY ? calloc(1, size) : malloc(size);
}
BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, void* p) { (void)heap, (void)flags; linux_GuardOn() ? linux_GuardFree(p) : free(p); return TRUE; }
void* WINAPI VirtualAlloc(void* at, size_t size, DWORD type, DWORD protect) { (void)at, (void)type, (void)protect; return linux_GuardOn() ? linux_GuardAlloc(size) : calloc(1, size); }
BOOL WINAPI VirtualFree(void* p, size_t size, DWORD type) { (void)size, (void)type; linux_GuardOn() ? linux_GuardFree(p) : free(p); return TRUE; }
HGLOBAL WINAPI GlobalAlloc(UINT flags, size_t size) { return flags & GMEM_ZEROINIT ? calloc(1, size) : malloc(size); }
void* WINAPI GlobalLock(HGLOBAL h) { return h; }
BOOL WINAPI GlobalUnlock(HGLOBAL h) { (void)h; return TRUE; }
HGLOBAL WINAPI GlobalFree(HGLOBAL h)
{
    free(h);
    return NULL;
}

void WINAPI GlobalMemoryStatus(MEMORYSTATUS* ms)
{
    struct sysinfo si;
    sysinfo(&si);
    const uint64_t cap = 0x7fffffff, total = (uint64_t)si.totalram * si.mem_unit, avail = (uint64_t)si.freeram * si.mem_unit;
    ms->dwMemoryLoad = total ? (DWORD)(100 - avail * 100 / total) : 0;
    ms->dwTotalPhys = ms->dwTotalPageFile = ms->dwTotalVirtual = (size_t)(total < cap ? total : cap);
    ms->dwAvailPhys = ms->dwAvailPageFile = ms->dwAvailVirtual = (size_t)(avail < cap ? avail : cap);
}

void WINAPI GetSystemInfo(SYSTEM_INFO* si)
{
    memset(si, 0, sizeof *si);
    si->dwPageSize = 4096;
    si->dwAllocationGranularity = 0x10000;
    si->dwNumberOfProcessors = (DWORD)sysconf(_SC_NPROCESSORS_ONLN);
    si->dwActiveProcessorMask = si->dwNumberOfProcessors >= 32 ? 0xffffffffu : (1u << si->dwNumberOfProcessors) - 1;
    si->dwProcessorType = 0x24a;   // Pentium
}

BOOL WINAPI GetVersionExA(OSVERSIONINFOA* vi)
{
    vi->dwMajorVersion = 5;        // Windows XP: the game then takes what it does on NT
    vi->dwMinorVersion = 1;
    vi->dwBuildNumber = 2600;
    vi->dwPlatformId = 2;
    vi->szCSDVersion[0] = 0;
    return TRUE;
}

HANDLE WINAPI GetCurrentProcess(void) { return (HANDLE)-1; }
DWORD WINAPI GetCurrentProcessId(void) { return (DWORD)getpid(); }

static const char* P32 s_commandLine = "";
void linux_SetCommandLine(const char* line) { s_commandLine = line; }
const char* WINAPI GetCommandLineA(void) { return s_commandLine; }

DWORD WINAPI GetEnvironmentVariableA(const char* name, char* buf, DWORD size)
{
    const char* v = getenv(name);
    const size_t n = v ? strlen(v) : 0;
    if (n >= size)
        return n ? (DWORD)n + 1 : 0;
    strcpy(buf, v ? v : "");
    return (DWORD)n;
}

BOOL WINAPI IsBadReadPtr(const void* p, uintptr_t size)
{
    for (uintptr_t a = (uintptr_t)p, end = a + size; a < end; a = (a | 4095) + 1) {
        char c;
        struct iovec to = {&c, 1}, from = {(void*)a, 1};
        if (process_vm_readv(getpid(), &to, 1, &from, 1, 0) != 1)
            return TRUE;
    }
    return FALSE;
}

void WINAPI OutputDebugStringA(const char* text) { (void)text; }

void WINAPI ExitProcess(UINT code)
{
    fflush(NULL);
    _exit((int)code);   // without the libraries' clean-up: other threads are still using them
}

USHORT WINAPI RtlCaptureStackBackTrace(ULONG skip, ULONG count, void* P32* frames, ULONG* hash)
{
    (void)hash;
    void* all[64];
#if defined(__GLIBC__)
    const int n = backtrace(all, 64);
#else
    const int n = 0;   // musl has no backtrace()
#endif
    USHORT out = 0;
    for (int i = (int)skip + 1; i < n && out < count; i++)
        frames[out++] = all[i];
    return out;
}

// The only libraries that the source asks for by name: winmm.dll.
static char s_winmm;

HMODULE WINAPI GetModuleHandleA(const char* name) { return strcasecmp(name, "winmm.dll") == 0 ? &s_winmm : NULL; }
HMODULE WINAPI LoadLibraryA(const char* name) { return GetModuleHandleA(name); }
BOOL WINAPI FreeLibrary(HMODULE module) { (void)module; return TRUE; }

FARPROC WINAPI GetProcAddress(HMODULE module, const char* name)
{
    static const struct { const char* P32 name; void* P32 fn; } table[] = {
        {"timeBeginPeriod", (void*)timeBeginPeriod}, {"timeEndPeriod", (void*)timeEndPeriod},
        {"timeSetEvent", (void*)timeSetEvent}, {"timeKillEvent", (void*)timeKillEvent},
        {"timeGetTime", (void*)timeGetTime},
    };
    for (size_t i = 0; module == &s_winmm && i < sizeof table / sizeof *table; i++)
        if (strcmp(name, table[i].name) == 0)
            return (FARPROC)table[i].fn;
    return NULL;
}

int wsprintfA(char* out, const char* format, ...)
{
    va_list a;
    va_start(a, format);
    const int n = vsprintf(out, format, a);
    va_end(a);
    return n;
}

int WINAPI lstrcmpiA(const char* a, const char* b) { return strcasecmp(a, b); }
int WINAPI MulDiv(int a, int b, int c)
{
    const int64_t p = (int64_t)a * b;
    return c ? (int)((p + (p >= 0) * (c / 2) - (p < 0) * (c / 2)) / c) : -1;
}
