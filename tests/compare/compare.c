// Runs every function of the original next to our version of it, on the same memory, and compares what they do.
//
// The original EXE is loaded at its address; nothing of it runs except the function under test. Every other function, the
// original's and ours, is replaced by a stub that notes who was called with what and returns the same made-up result
// to both. Memory is made up as well: a page appears when it is first touched, filled with values that depend only on
// the seed and the address, of the type the source gives it. Compared are the calls, in order, with their parameters and
// the records these point to, the result, and all memory written.
//
//     compare DESCRIPTION... [-v] [-j JOBS] [-s SEEDS] [ADDRESS or NAME...]
//     compare --list          the functions with an address, for describe.py
#include "re/hook.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;

enum {
    BASE = 0x400000, TEXT_END = 0x51A000, DATA = 0x51A000, VARS = 0x51D000, DATA_END = 0x62B000, IMAGE_END = 0x62D000,
    TYPED = 0x70000000,         // a pointer to type t is in TYPED + t * 0x10000
    ANY = 0x60000000,           // memory of no known type
    HEAP = 0x68000000,          // what malloc returns
    STACK = 0x50000000, STACK_SIZE = 0x80000, STACK_TOP = STACK + STACK_SIZE - 0x4000,
    UNSET = 0xA7A7A7A7,         // what the stack holds before the function runs
    MAX_PAGES = 400, MAX_EVENTS = 400, MAX_BLOB = 0x200, STUBS = 4000, IMPORT = 0x2000,
};

typedef struct Type { u32 size; char* kinds; u16* targets; u32 words; } Type;
typedef struct Param { char kind; u8 size, constant; u16 type; s32 elem, room;
    u8 width;                   // the bytes the original looks at, 9 = not known
    u8 learned;                 // of what it points to, `reads` has a bit for every word that matters
    u32 reads[4];
} Param;                        // kind: i f s p v
typedef struct Func {
    u32 addr, ours;
    char name[64], where[80];
    u8 cc;                      // 0 cdecl, 1 stdcall, 2 fastcall, 3 thiscall
    Param ret, params[40];
    u32 count, pops;
    u8 typed, saved[5], savedOurs[5];
    u32 *blocks, *consts, *data, numBlocks, numConsts, numData;
    u16 *real, numReal;
} Func;
typedef struct Arg { u32 value[3]; u16 size; char kind; u8 blob[MAX_BLOB]; u8 type; u16 typeId; } Arg;
typedef struct Event { u32 id, ret, count; Arg args[40]; } Event;
typedef enum End { END_RET, END_CALL, END_CRASH, END_TIME, END_PAGES, END_EVENTS, END_STACK } End;
typedef struct Page { u32 addr; u8* copy; } Page;
typedef struct Run {
    End end;
    u32 at, eip, eax, edx, numEvents, numPages;
    long double st;
    u8 invalid;                 // it calculated with something that is not a number, or out of range
    Event* events;
    Page pages[MAX_PAGES];
    u8* data;
    u8* stack;
} Run;

static const char* const kEnds[] = {"returned", "called a pointer", "crashed", "ran too long", "used too much memory", "made too many calls", "lost the stack"};

extern const struct { u32 slot, id; } import_slots[];
extern const struct { const char* name; u32 pops; void* thunk; } import_info[];
extern const struct { u32 addr; const char* name; } absent_functions[];
extern char stub_table[], __executable_start[], _end[];

static Type* g_Types;
static u32 g_NumTypes;
static Func g_Funcs[STUBS];
static u32 g_NumFuncs;
static struct { u8 kind; u16 type; } g_Globals[(DATA_END - DATA) / 4];
static u8 *g_Pristine, *g_Base;     // the original as it is in the file; the variables at the start of a run
static u8* g_PagePool;
static Func* g_Test;
static u32 g_Seed;
static Run* g_Run;
static Run g_A, g_B;
static u8 g_IsOurs, g_Verbose;
static struct { s32 param, word; u32 flip, addr, was, is; } g_Poke = {-1, -1, 0, 0, 0, 0};    // a change to the input, to see if it matters
static sigjmp_buf g_Out;
static volatile u8 g_Running;
static u8* g_Covered;

// ---- the hooks of our code ----

static re_HookReg* g_Hooks;
void re_RegisterHook(re_HookReg* h) { h->next = g_Hooks; g_Hooks = h; }
void re_Log(const char* fmt, ...) { (void)fmt; }

// ---- made-up values ----

static u32 Hash(u32 a, u32 b, u32 c)
{
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}

static u32 FloatBits(float f) { u32 u; memcpy(&u, &f, 4); return u; }

static u32 GenFloat(u32 h)
{
    const float unit = (float)(h >> 8 & 0xffff) / 65536.0f;
    switch (h & 15) {
    case 0: return 0;
    case 1: return FloatBits(1.0f);
    case 2: return FloatBits(-1.0f);
    case 3: case 4: case 5: case 6: return FloatBits(unit);
    case 7: case 8: return FloatBits(-unit);
    case 9: case 10: return FloatBits(unit * 100.0f);
    case 11: case 12: return FloatBits(-unit * 100.0f);
    case 13: return FloatBits(unit * 5000.0f);
    case 14: return FloatBits(-unit * 5000.0f);
    default: return FloatBits((float)(s32)(h >> 8 & 15));
    }
}

static u32 GenPointer(u32 type, u32 h)
{
    if ((h & 15) == 0)
        return 0;
    if (type == 0 || type > g_NumTypes)
        return ANY + (h >> 8 & 0xfff0);
    const u32 size = g_Types[type].size;
    if (size == 0 || size > 0x4000)
        return TYPED + type * 0x10000;
    return TYPED + type * 0x10000 + (h >> 8) % (0x4000 / size + 1) * size;
}

static u32 GenInt(u32 h, u32 bytes)
{
    const u32 mask = bytes >= 4 ? ~0u : (1u << bytes * 8) - 1;
    u32 v;
    switch (h & 15) {
    case 0: case 1: case 2: v = 0; break;
    case 3: case 4: case 5: case 6: v = h >> 8 & 3; break;
    case 7: v = 1; break;
    case 8: v = ~0u; break;
    case 9: v = h >> 8 & 31; break;
    case 10: v = h >> 8 & 0xff; break;
    default:
        if (g_Test && g_Test->numConsts) {
            v = g_Test->consts[(h >> 8) % g_Test->numConsts];
            v += (h >> 5 & 3) == 0 ? 1 : (h >> 5 & 3) == 1 ? -1u : 0;
        } else {
            v = h >> 8 & 15;
        }
    }
    return v & mask;
}

static u32 GenWord(char kind, u32 type, u32 h)
{
    switch (kind) {
    case 'f': return GenFloat(h);
    case 'p': return GenPointer(type, h);
    case 'i': return GenInt(h, 4);
    case 'h': return GenInt(h, 2) | GenInt(Hash(h, 1, 7), 2) << 16;
    case 'b': return GenInt(h, 1) | GenInt(Hash(h, 1, 7), 1) << 8 | GenInt(Hash(h, 2, 7), 1) << 16 | GenInt(Hash(h, 3, 7), 1) << 24;
    case 'd': return h & 0xf0000000;
    case 'D': return (h & 0x80000000) | (0x3fe00000 + (h >> 4 & 0x7fffff));
    }
    const u32 h2 = Hash(h, 9, 9);
    switch (h & 7) {
    case 0: case 1: return GenInt(h2, 4);
    case 2: return GenWord('b', 0, h2);
    case 3: return GenWord('h', 0, h2);
    case 4: case 5: return GenFloat(h2);
    default: return GenPointer(0, h2);
    }
}

// What is at an address nobody has written to.
static u32 Fresh(u32 addr)
{
    const u32 h = Hash(g_Seed, addr, 3);
    if (addr >= TYPED && addr < TYPED + (g_NumTypes + 1) * 0x10000) {
        const u32 type = (addr - TYPED) >> 16;
        const Type* t = &g_Types[type];
        if (type && t->words) {
            const u32 off = addr & 0xffff, in = t->size >= 4 && t->size % 4 == 0 ? off % t->size : 0;
            if (in / 4 < t->words)
                return GenWord(t->kinds[in / 4], t->targets[in / 4], h);
        }
    }
    if (addr >= HEAP && addr < HEAP + 0x1000000)
        return 0xCDCDCDCD;
    return GenWord('g', 0, h);
}

// ---- memory ----

static u8 Invalid(void)
{
    unsigned short sw;
    __asm__ volatile("fnstsw %0" : "=m"(sw));
    return sw & 1;
}

static void Finish(End end, u32 at)
{
    g_Run->end = end;
    g_Run->at = at;
    siglongjmp(g_Out, 1);
}

static int OwnMemory(u32 a)     // the test program and its library
{
    return (a >= (u32)__executable_start && a < 0x30000000) || a >= 0xe0000000;
}

static int MapPage(u32 addr)
{
    addr &= ~0xfffu;
    if (addr < 0x10000 || OwnMemory(addr) || (addr >= BASE && addr < IMAGE_END) || g_Run->numPages == MAX_PAGES)
        return 0;
    if (mmap((void*)addr, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void*)addr)
        return 0;
    for (u32 i = 0; i < 0x1000; i += 4)
        *(u32*)(addr + i) = Fresh(addr + i);
    Page* p = &g_Run->pages[g_Run->numPages];
    p->addr = addr;
    p->copy = g_PagePool + ((g_Run == &g_B ? MAX_PAGES : 0) + g_Run->numPages) * 0x1000;
    g_Run->numPages++;
    return 1;
}

static void OnSignal(int sig, siginfo_t* info, void* context)
{
    ucontext_t* u = context;
    const u32 eip = (u32)u->uc_mcontext.gregs[REG_EIP], addr = (u32)info->si_addr;
    if (sig == SIGTRAP && eip > BASE && eip <= TEXT_END) {      // the start of a block, for the coverage
        *(u8*)(eip - 1) = g_Pristine[eip - 1 - BASE];
        g_Covered[eip - 1 - BASE] = 1;
        u->uc_mcontext.gregs[REG_EIP] = (greg_t)(eip - 1);
        return;
    }
    if (!g_Running)                             // a run has spoiled the test program's own memory
        _exit(3);
    g_Run->eip = eip;
    if (u->uc_mcontext.fpregs)
        g_Run->invalid = u->uc_mcontext.fpregs->sw & 1;
    if (sig == SIGVTALRM || sig == SIGALRM)
        Finish(END_TIME, eip);
    if (sig == SIGSEGV && addr == eip) {        // through a pointer to a function: how much it pops is unknown
        g_Run->eax = (u32)u->uc_mcontext.gregs[REG_ECX];
        Finish(END_CALL, eip);
    }
    if (sig == SIGSEGV && MapPage(addr))
        return;
    Finish(sig == SIGSEGV && g_Run->numPages == MAX_PAGES ? END_PAGES : END_CRASH, addr);
}

// ---- stubs ----

u32 s_eax, s_ecx, s_edx, s_esp, r_eax, r_edx, r_float, r_pops, r_ret, s_back, s_entry, s_mainEsp;
long double r_st;
u8 s_handlerStack[0x20000] __attribute__((aligned(16)));

__asm__(".text\n.globl stub_common\nstub_common:\n"
        "movl %eax, s_eax\nmovl %ecx, s_ecx\nmovl %edx, s_edx\nmovl %esp, s_esp\n"
        "movl $s_handlerStack+0x1fff0, %esp\ncld\ncall stub_handler\n"
        "movl s_esp, %esp\nmovl 4(%esp), %ecx\nmovl %ecx, r_ret\n"
        "addl $8, %esp\naddl r_pops, %esp\n"
        "cmpl $0, r_float\nje 1f\nfldt r_st\n1: movl r_eax, %eax\nmovl r_edx, %edx\nmovl $0xDEAD0001, %ecx\n"
        "jmp *r_ret\n"
        ".globl stub_table\n.p2align 4\nstub_table:\n.set i, 0\n.rept 4000\n.byte 0x68\n.long i\n"
        ".byte 0xe9\n.long stub_common - . - 4\n.set i, i+1\n.endr\n"
        // void RunCode(void): s_entry with s_ecx, s_edx on the stack s_esp, which holds the parameters
        ".globl RunCode\nRunCode:\npushal\nmovl %esp, s_mainEsp\nmovl s_esp, %esp\npushl $1f\n"
        "movl s_ecx, %ecx\nmovl s_edx, %edx\nmovl $0xB0B0B0B0, %ebx\nmovl $0xB1B1B1B1, %esi\nmovl $0xB2B2B2B2, %edi\n"
        "movl $0xB3B3B3B3, %ebp\nmovl $0xB4B4B4B4, %eax\njmp *s_entry\n"
        "1: movl %esp, s_back\nmovl %eax, r_eax\nmovl %edx, r_edx\nmovl s_mainEsp, %esp\npopal\nret\n");
void RunCode(void);

static int InStack(u32 a) { return a >= STACK && a < STACK + STACK_SIZE; }

static int FuncOf(u32 a)
{
    s32 lo = 0, hi = (s32)g_NumFuncs - 1;
    while (lo <= hi) {
        const s32 mid = (lo + hi) / 2;
        if (g_Funcs[mid].addr == a)
            return mid;
        if (g_Funcs[mid].addr < a)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

// The bytes a parameter points to.
static u32 BlobSize(const Func* f, const Param* p, u32 index)
{
    (void)index;
    u32 n = p->room > 0 ? (u32)p->room : p->elem > 0 ? (u32)p->elem : 0;
    if (p->elem > 0 && p->room > 0 && p->room > p->elem)
        n = (u32)p->elem;
    (void)f;
    return n > MAX_BLOB ? MAX_BLOB : n;
}

static void TakeBlob(Arg* a, u32 at, u32 size)
{
    if (at < 0x10000 || OwnMemory(at) || (at >= BASE && at < DATA))
        return;
    if (InStack(at) && at + size > STACK + STACK_SIZE)
        size = STACK + STACK_SIZE - at;
    memcpy(a->blob, (void*)at, size);
    a->size = (u16)size;
}

// How the records of a call are handed over depends on the caller: see `R` in the description.
static struct { u32 caller, callee, index; s32 room; } g_Rooms[4096];
static u32 g_NumRooms;

static s32 Room(u32 caller, u32 callee, u32 index)
{
    for (u32 i = 0; i < g_NumRooms; i++)
        if (g_Rooms[i].caller == caller && g_Rooms[i].callee == callee && g_Rooms[i].index == index)
            return g_Rooms[i].room;
    return 0;
}

static void MakeResult(const Param* ret, u32 h)
{
    r_float = 0;
    r_edx = Hash(h, 5, 5);
    switch (ret->kind) {
    case 'f': {
        const u32 bits = GenFloat(h);
        float v;
        memcpy(&v, &bits, 4);
        r_st = v;
        r_float = 1;
        r_eax = 0xDEAD0002;
        break;
    }
    case 'p': r_eax = GenPointer(ret->type, h); break;
    case 'v': r_eax = 0xDEAD0003; break;
    default:
        r_eax = GenInt(h, ret->size);
        if (ret->size < 4)
            r_eax |= h << ret->size * 8;        // a caller must not look at the rest
    }
}

__attribute__((used)) void stub_handler(void)
{
    const u32 id = *(u32*)s_esp;
    const u32* stack = (const u32*)(s_esp + 8);
    Run* r = g_Run;
    if (r->numEvents == MAX_EVENTS)
        r->invalid = Invalid(), Finish(END_EVENTS, id);
    Event* e = &r->events[r->numEvents];
    u32 h = 0;                  // by the name: some functions are in the program twice
    for (const char* c = id < IMPORT ? g_Funcs[id].name : import_info[id - IMPORT].name; *c; c++)
        h = h * 31 + (u8)*c;
    h = Hash(g_Seed, r->numEvents, h);
    e->id = id;
    e->ret = *(u32*)(s_esp + 4);
    e->count = 0;
    r->numEvents++;
    if (id >= IMPORT) {
        const u32 n = id - IMPORT;
        r_pops = import_info[n].pops;
        static const char* const constant[] = {"GetProcessHeap", "LoadIconA", "LoadCursorA", "GetStockObject"};
        for (u32 i = 0; i < 4; i++)
            if (!strcmp(import_info[n].name, constant[i])) {    // src/linux has these as constants
                r->numEvents--;
                r_float = r_edx = 0;
                r_eax = i == 0;
                return;
            }
        e->count = r_pops / 4 < 12 ? r_pops / 4 : 12;
        for (u32 i = 0; i < e->count; i++) {
            Arg* a = &e->args[i];
            a->kind = 'p';
            a->type = 0;
            a->size = 0;
            a->value[0] = stack[i];
        }
        r_float = 0;
        r_edx = h;
        r_eax = GenInt(h, 4);
        return;
    }
    const Func* f = &g_Funcs[id];
    u32 reg = 0, at = 0;
    const u32 regs = f->cc == 2 ? 2 : f->cc == 3 ? 1 : 0;
    for (u32 i = 0; i < f->count && i < 40; i++) {
        const Param* p = &f->params[i];
        Arg* a = &e->args[i];
        a->kind = p->kind;
        a->size = 0;
        a->type = p->size;
        a->typeId = p->type;
        e->count = i + 1;
        if (p->kind == 's') {
            const u32 n = (g_Types[p->type].size + 3) & ~3u;
            memcpy(a->blob, &stack[at], n < MAX_BLOB ? n : MAX_BLOB);
            a->size = (u16)(n < MAX_BLOB ? n : MAX_BLOB);
            at += n / 4;
        } else if (p->kind != 'f' && p->size <= 4 && reg < regs) {
            a->value[0] = reg++ ? s_edx : s_ecx;
        } else {
            const u32 n = p->kind == 'p' ? 1 : (p->size + 3u) / 4;
            memcpy(a->value, &stack[at], n * 4);
            at += n;
        }
    }
    r_pops = f->cc ? at * 4 : 0;
    for (u32 i = 0; i < e->count; i++) {
        Arg* a = &e->args[i];
        if (a->kind != 'p' || a->value[0] < 0x10000)
            continue;
        const Param* p = &f->params[i];
        const s32 room = Room(g_Test->addr, f->addr, i);
        if (p->elem == -1) {
            if (!OwnMemory(a->value[0]) || g_IsOurs)
                for (u32 k = 0; k < 63; k++) {
                    a->blob[k] = *(u8*)(a->value[0] + k);
                    a->size = (u16)(k + 1);
                    if (!a->blob[k])
                        break;
                }
            continue;
        }
        Param q = *p;
        q.room = room;
        if (p->elem <= 0 && !room)
            continue;
        TakeBlob(a, a->value[0], BlobSize(f, &q, i));
    }
    // Records the function may fill in come back filled in.
    u32 limit = 0;
    for (u32 i = 0; i < e->count; i++) {
        const Arg* a = &e->args[i];
        const Param* p = &f->params[i];
        if (a->kind != 'p' || p->constant || p->elem <= 0 || a->value[0] < 0x10000 || p->type == 0)
            continue;
        const u32 to = a->value[0];
        if (!InStack(to) && (p->elem > 0x60 || OwnMemory(to) || (to >= BASE && to < VARS)))
            continue;
        const Type* t = &g_Types[p->type];
        const s32 room = Room(g_Test->addr, f->addr, i);
        const u32 elem = (u32)p->elem, n = room > 0 && ((u32)room < elem || (u32)room >= elem * 2) ? (u32)room : elem;
        if (n >= elem * 2)
            limit = n / elem + 1;               // an array: a result is likely the number of elements in it
        for (u32 k = 0; k < n; k += 4) {
            const u32 w = k % (elem < 4 ? 4 : elem) / 4;
            if (w >= t->words)
                continue;
            const u32 v = GenWord(t->kinds[w], t->targets[w], Hash(h, i + 20, k));
            memcpy((void*)(to + k), &v, n - k < 4 ? n - k : 4);
        }
    }
    MakeResult(&f->ret, h);
    if (limit && f->ret.kind == 'i')
        r_eax = (r_eax & 0xff) % limit;
    if (f->addr == 0x004DCAB0)                  // Random_Float: 0 to 1
        r_st = (h & 0xffffff) / 16777216.0f;
    if (f->addr == 0x004DCB40)                  // Random_Next
        r_eax = h & 0x7fff;
    if (f->addr == 0x00504C03 || f->addr == 0x00505601)
        r_eax = HEAP + r->numEvents * 0x10000;
}

// ---- patches ----

static void Jump(u32 from, u32 to)
{
    *(u8*)from = 0xe9;
    const u32 d = to - from - 5;
    memcpy((void*)(from + 1), &d, 4);
}

static void Stub(Func* f)
{
    const u32 to = (u32)stub_table + (u32)(f - g_Funcs) * 10;
    memcpy((void*)f->addr, f->saved, 5);
    Jump(f->addr, to);
    if (f->ours && f->typed)
        Jump(f->ours, to);
}

static void Unstub(Func* f, int ours)
{
    if (ours) {
        memcpy((void*)f->ours, f->savedOurs, 5);
        Jump(f->addr, f->ours);
    } else {
        memcpy((void*)f->addr, f->saved, 5);
    }
}

// ---- a run ----

static void SetTimer(u32 us)
{
    const struct itimerval t = {{0, us}, {0, us}};
    setitimer(ITIMER_VIRTUAL, &t, NULL);
}

static void PutParams(const Func* f)
{
    u32* stack = (u32*)STACK_TOP;
    const u32 regs = f->cc == 2 ? 2 : f->cc == 3 ? 1 : 0;
    u32 reg = 0, at = 0;
    s_ecx = 0xDEAD0004;
    s_edx = 0xDEAD0005;
    for (u32 i = 0; i < f->count; i++) {
        const Param* p = &f->params[i];
        const u32 h = Hash(g_Seed, i, 0x77);
        u32 v[3] = {0};
        u32 n = 1;
        if (p->kind == 's') {
            const Type* t = &g_Types[p->type];
            for (u32 k = 0; k < t->words; k++)
                stack[at++] = GenWord(t->kinds[k], t->targets[k], Hash(h, k, 1));
            continue;
        }
        if (p->kind == 'f') {
            v[0] = GenFloat(h);
            if (p->size == 8) {
                float x;
                memcpy(&x, v, 4);
                const double d = x;
                memcpy(v, &d, 8);
                n = 2;
            }
        } else if (p->kind == 'p') {
            v[0] = GenPointer(p->type, (h & 63) ? h | 1 : h & ~15u);     // rarely NULL
        } else {
            v[0] = GenInt(h, p->size);
            if (p->size < 4)
                v[0] |= Hash(h, 3, 3) << p->size * 8;
            if (p->size == 8)
                n = 2;
        }
        if (g_Poke.param == (s32)i) {
            if (g_Poke.word < 0) {
                v[0] ^= g_Poke.flip;
            } else if (v[0] >= 0x10000) {
                const Type* t = &g_Types[p->type];
                g_Poke.addr = v[0] + (u32)g_Poke.word * 4;
                g_Poke.was = *(u32*)g_Poke.addr;
                for (u32 k = 0; k < 4 && (k == 0 || g_Poke.is == g_Poke.was); k++)
                    g_Poke.is = GenWord(t->kinds[g_Poke.word], t->targets[g_Poke.word], Hash(h, k, 0x99));
                if (g_Poke.is == g_Poke.was)
                    g_Poke.is ^= 1;
                *(u32*)g_Poke.addr = g_Poke.is;
            }
        }
        if (p->kind != 'f' && p->size <= 4 && reg < regs) {
            if (reg++)
                s_edx = v[0];
            else
                s_ecx = v[0];
        } else {
            memcpy(&stack[at], v, n * 4);
            at += n;
        }
    }
}

static void Execute(Func* f, Run* r, int ours)
{
    const unsigned short cw = 0x27f;
    g_Run = r;
    g_IsOurs = (u8)ours;
    r->numEvents = r->numPages = 0;
    r->eax = r->edx = r->eip = r->at = 0;
    r->st = 0;
    r->invalid = 0;
    memcpy((void*)VARS, g_Base + (VARS - DATA), DATA_END - VARS);
    for (u32* p = (u32*)(STACK_TOP - 0x10000); p < (u32*)(STACK + STACK_SIZE); p++)
        *p = UNSET;
    Unstub(f, ours);
    for (u32 i = 0; i < f->numReal; i++)
        Unstub(&g_Funcs[f->real[i]], ours);
    if (!sigsetjmp(g_Out, 1)) {
        g_Running = 1;
        PutParams(f);
        s_esp = STACK_TOP;
        s_entry = ours ? f->ours : f->addr;
        __asm__ volatile("fninit\n\tfldcw %0" : : "m"(cw));
        SetTimer(20000);
        RunCode();
        SetTimer(0);
        r->end = END_RET;
        r->invalid = Invalid();
        r->eax = r_eax;
        r->edx = r_edx;
        if (f->ret.kind == 'f') {
            long double st;
            __asm__ volatile("fstpt %0" : "=m"(st));
            r->st = st;
        }
        if (s_back != STACK_TOP + f->pops) {
            r->end = END_STACK;
            r->at = s_back - STACK_TOP;
        }
    }
    g_Running = 0;
    SetTimer(0);
    __asm__ volatile("fninit\n\tfldcw %0" : : "m"((const unsigned short){0x37f}));
    Stub(f);
    for (u32 i = 0; i < f->numReal; i++)
        Stub(&g_Funcs[f->real[i]]);
    memcpy(r->data, (void*)VARS, DATA_END - VARS);
    memcpy(r->stack, (void*)STACK_TOP, 0x4000);
    for (u32 i = 0; i < r->numPages; i++) {
        memcpy(r->pages[i].copy, (void*)r->pages[i].addr, 0x1000);
        munmap((void*)r->pages[i].addr, 0x1000);
    }
}

// ---- comparing ----

static char g_Why[400];

static int Differ(const char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    vsnprintf(g_Why, sizeof g_Why, fmt, va);
    va_end(va);
    return 1;
}

static int SameFloat(double x, double y)
{
    if (x == y || (isnan(x) && isnan(y)))
        return 1;
    const double d = fabs(x - y), m = fmax(fabs(x), fabs(y));
    return d <= m * 2e-4 || (d < 1e-4 && m < 1.0) || (m > 1e18);
}

static u32 Normal(u32 v)        // a function of ours is the original's address
{
    for (u32 i = 0; i < g_NumFuncs; i++)
        if (v == g_Funcs[i].ours && v)
            return g_Funcs[i].addr;
    if (v >= BASE + 0x1000 && v < 0x404000 && g_Pristine[v - BASE] == 0xE9) {
        u32 d;
        memcpy(&d, &g_Pristine[v - BASE + 1], 4);
        return v + 5 + d;
    }
    return v;
}

static int SameWord(u32 x, u32 y)
{
    if (x == y)
        return 1;
    float fx, fy;
    memcpy(&fx, &x, 4);
    memcpy(&fy, &y, 4);
    const u32 ex = x >> 23 & 0xff, ey = y >> 23 & 0xff;
    if (((ex > 60 && ex < 200) || !(x << 1)) && ((ey > 60 && ey < 200) || !(y << 1)) && SameFloat(fx, fy))
        return 1;
    if (ex == 255 && ey == 255 && (x << 9) && (y << 9))
        return 1;
    if (InStack(x) && InStack(y))
        return 1;
    if (OwnMemory(y) || (y >= BASE && y < 0x404000)) {
        if (Normal(x) == Normal(y))
            return 1;
        if (x >= DATA && x < DATA_END && y < (u32)_end && y >= (u32)__executable_start)     // a constant of either's own
            return memcmp((void*)x, (void*)y, 4) == 0;
    }
    return 0;
}

static const char* IdName(u32 id) { return id >= IMPORT ? import_info[id - IMPORT].name : g_Funcs[id].name; }

// The first bytes that differ, or -1. On the stack, what the original left unset does not count.
static s32 BlobDiffers(const u8* x, const u8* y, u32 size, int stack, const Param* p)
{
    int given = 0;                  // ours has set something
    for (u32 k = 0; k < size; k++)
        given |= y[k] != 0xA7;
    if (!given && stack == 2)       // an output, for which the original uses the place of one of its parameters
        return -1;
    for (u32 k = 0; k < size; k += 4) {
        u32 a = 0, b = 0;
        const u32 n = size - k < 4 ? size - k : 4;
        memcpy(&a, x + k, n);
        memcpy(&b, y + k, n);
        if (SameWord(a, b) || (p && p->learned && k / 4 < 128 && !(p->reads[k / 128] >> (k / 4 % 32) & 1)))
            continue;
        if (stack) {
            int same = 1;
            for (u32 i = 0; i < n; i++)
                if (x[k + i] != y[k + i] && x[k + i] != 0xA7)
                    same = 0;
            if (same)
                continue;
        }
        return (s32)k;
    }
    return -1;
}

static int SameBlob(const Arg* p, const Arg* q)
{
    return p->size == q->size && p->size && BlobDiffers(p->blob, q->blob, p->size, 0, NULL) < 0;
}

static int CompareEvents(const Run* x, const Run* y)
{
    const int partial = x->end != END_RET && x->end != END_CALL;
    for (u32 i = 0; i < x->numEvents || i < y->numEvents; i++) {
        if (i >= x->numEvents || i >= y->numEvents) {
            if (partial)
                return 0;
            const Event* e = i >= x->numEvents ? &y->events[i] : &x->events[i];
            return Differ("call %u: only %s calls %s", i, i >= x->numEvents ? "ours" : "the original", IdName(e->id));
        }
        const Event *a = &x->events[i], *b = &y->events[i];
        if (a->id != b->id && strcmp(IdName(a->id), IdName(b->id)))     // some functions are in the program twice
            return Differ("call %u: the original calls %s, ours %s", i, IdName(a->id), IdName(b->id));
        const int swapped = a->id < IMPORT && !strcmp(g_Funcs[a->id].name, "hal_VecDot") && !SameBlob(&a->args[0], &b->args[0]) &&
                            SameBlob(&a->args[0], &b->args[1]) && SameBlob(&a->args[1], &b->args[0]);
        for (u32 k = 0; k < a->count && !swapped; k++) {
            const Arg *p = &a->args[k], *q = &b->args[k];
            const Param* def = a->id < IMPORT ? &g_Funcs[a->id].params[k] : NULL;
            const char* n = IdName(a->id);
            if (p->kind == 'f') {
                double dx, dy;
                if (p->type == 8) {
                    memcpy(&dx, p->value, 8);
                    memcpy(&dy, q->value, 8);
                } else {
                    float fx, fy;
                    memcpy(&fx, p->value, 4);
                    memcpy(&fy, q->value, 4);
                    dx = fx;
                    dy = fy;
                }
                if (!SameFloat(dx, dy))
                    return Differ("call %u, %s, parameter %u: %g, ours %g", i, n, k + 1, dx, dy);
            } else if (p->kind == 'i' || p->kind == 'p') {
                u32 mask = p->kind == 'p' || p->type >= 4 ? ~0u : (1u << p->type * 8) - 1;
                if (def && def->width < 4)
                    mask &= (1u << def->width * 8) - 1;
                const u32 v = p->value[0] & mask, w = q->value[0] & mask;
                const int text = p->kind == 'p' && p->size && q->size && (OwnMemory(w) || InStack(w)) && !(v < 0x10000);
                if (def && def->width == 8 && ((w < 0x100 && (v & 0xff) == w) || (w < 0x10000 && (v & 0xffff) == w)))
                    continue;
                if (p->kind == 'p' && InStack(v) && OwnMemory(w))       // a constant that the original copies first
                    continue;
                if (!text && !SameWord(v, w))
                    return Differ("call %u, %s, parameter %u: %#x, ours %#x", i, n, k + 1, v, w);
            }
            if (p->size && q->size) {
                const s32 at = BlobDiffers(p->blob, q->blob, p->size < q->size ? p->size : q->size, p->kind == 's' ? 1 : !InStack(p->value[0]) ? 0 : p->value[0] >= STACK_TOP ? 2 : 1, def);
                if (at >= 0) {
                    u32 v = 0, w = 0;
                    memcpy(&v, p->blob + at, 4);
                    memcpy(&w, q->blob + at, 4);
                    float fv, fw;
                    memcpy(&fv, &v, 4);
                    memcpy(&fw, &w, 4);
                    return Differ("call %u, %s, parameter %u, +%#x: %#x (%g), ours %s%#x (%g)", i, n, k + 1, at, v, fv,
                                  w == UNSET ? "unset " : "", w, fw);
                }
            }
        }
    }
    return 0;
}

static const Page* FindPage(const Run* r, u32 addr)
{
    for (u32 i = 0; i < r->numPages; i++)
        if (r->pages[i].addr == addr)
            return &r->pages[i];
    return NULL;
}

static int CompareWords(u32 addr, u32 v, u32 w)
{
    if (SameWord(v, w) || (addr >= 0x57A740 && addr < 0x57A760))   // there: flags of C++ statics that ours has no need for
        return 0;
    u32 unset = 1;                                  // bytes that the original copies from what it never set
    for (u32 i = 0; i < 32; i += 8)
        unset &= (v >> i & 0xff) == (w >> i & 0xff) || (v >> i & 0xff) == 0xA7;
    if (unset)
        return 0;
    if (addr == g_Poke.addr && v == g_Poke.was && w == g_Poke.is)
        return 0;
    if (addr >= DATA && addr < DATA_END) {
        const u32 was = *(u32*)(g_Base + (addr - DATA));
        float fv, fw;
        memcpy(&fv, &v, 4);
        memcpy(&fw, &w, 4);
        return Differ("%#x: %#x (%g), ours %#x (%g), was %#x", addr, v, fv, w, fw, was);
    }
    float fv, fw;
    memcpy(&fv, &v, 4);
    memcpy(&fw, &w, 4);
    if (addr >= TYPED && addr < TYPED + (g_NumTypes + 1) * 0x10000) {
        const u32 t = (addr - TYPED) >> 16, size = g_Types[t].size;
        return Differ("record %u, element %u +%#x: %#x (%g), ours %#x (%g), was %#x", t, size ? (addr & 0xffff) / size : 0,
                      size ? (addr & 0xffff) % size : addr & 0xffff, v, fv, w, fw, Fresh(addr));
    }
    return Differ("memory %#x: %#x (%g), ours %#x (%g), was %#x", addr, v, fv, w, fw, Fresh(addr));
}

static int g_All;                   // -a: print every difference in memory, not only the first

static int CompareMemory(const Run* x, const Run* y)
{
    int found = 0;
    if (memcmp(x->data, y->data, DATA_END - VARS))
        for (u32 i = 0; i < DATA_END - VARS; i += 4)
            if (CompareWords(VARS + i, *(u32*)(x->data + i), *(u32*)(y->data + i)))
                {
                    found = 1;
                    if (!g_All)
                        return 1;
                    puts(g_Why);
                }
    for (int side = 0; side < 2; side++) {
        const Run *r = side ? y : x, *o = side ? x : y;
        for (u32 i = 0; i < r->numPages; i++) {
            const Page *p = &r->pages[i], *q = FindPage(o, p->addr);
            if (side && q)
                continue;
            for (u32 k = 0; k < 0x1000; k += 4) {
                const u32 v = *(u32*)(p->copy + k), w = q ? *(u32*)(q->copy + k) : Fresh(p->addr + k);
                if (v != w && (side ? CompareWords(p->addr + k, w, v) : CompareWords(p->addr + k, v, w)))
                {
                    found = 1;
                    if (!g_All)
                        return 1;
                    puts(g_Why);
                }
            }
        }
    }
    return found;
}

// 0 the same, 1 different, 2 says nothing.
static int CompareRuns(const Func* f, const Run* x, const Run* y)
{
    if (x->end == END_TIME || x->end == END_PAGES || x->end == END_EVENTS || y->end == END_TIME)
        return CompareEvents(x, y) && x->end != END_TIME && y->end != END_TIME ? 1 : 2;
    if (CompareEvents(x, y))
        return 1;
    if (x->end == END_CRASH && x->at < 0x10000)     // the original does not check for NULL here, so there never is one
        return 2;
    if (x->end != y->end)
        return Differ("the original %s (%#x at %#x), ours %s (%#x at %#x)", kEnds[x->end], x->at, x->eip, kEnds[y->end], y->at, y->eip);
    if (x->end == END_CRASH || x->end == END_STACK)
        return 2;
    if (x->end == END_CALL && Normal(x->at) != Normal(y->at))
        return Differ("calls the pointer %#x, ours %#x", x->at, y->at);
    if (x->end == END_RET) {
        const Param* p = &f->ret;
        if (p->kind == 'f' && !SameFloat((double)x->st, (double)y->st))
            return Differ("returns %g, ours %g", (double)x->st, (double)y->st);
        u32 mask = p->kind == 'p' || p->size >= 4 ? ~0u : (1u << p->size * 8) - 1;
        if (p->kind == 'i' && (y->eax & mask) < 0x100)      // the original sets no more than al
            mask &= 0xff;
        if ((p->kind == 'i' || p->kind == 'p') && !SameWord(x->eax & mask, y->eax & mask))
            return Differ("returns %#x, ours %#x", x->eax & mask, y->eax & mask);
        if (p->kind == 'i' && p->size == 8 && x->edx != y->edx)
            return Differ("returns %#x in the upper half, ours %#x", x->edx, y->edx);
    }
    return CompareMemory(x, y);
}

// ---- a function ----

static void* Pool(u32 size)
{
    void* p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED || !OwnMemory((u32)p)) {
        fprintf(stderr, "no memory\n");
        exit(2);
    }
    return p;
}

enum { BASES = 24, VARIABLES = 0x539000 };      // behind VARIABLES the file has nothing: zero when the game starts
static u8* g_Bases[BASES];

static void MakeGlobal(u8* base, u32 a, u32 h)
{
    const u32 i = (a - DATA) / 4;
    const u8 kind = g_Globals[i].kind;
    if (a < VARIABLES && !(kind && (h >> 24) < 60))
        return;                                 // tables and such keep their values
    *(u32*)(base + (a - DATA)) = kind ? GenWord((char)kind, g_Globals[i].type, h) : (h >> 28) ? GenWord('g', 0, h) : 0;
}

// A few whole sets for all functions; those the function itself uses are different every time.
static void MakeBases(void)
{
    for (u32 b = 0; b < BASES; b++) {
        g_Bases[b] = Pool(DATA_END - DATA);
        memcpy(g_Bases[b], g_Pristine + (DATA - BASE), DATA_END - DATA);
        for (u32 a = VARS; a < DATA_END; a += 4)
            MakeGlobal(g_Bases[b], a, Hash(b, a, 5));
    }
}

static void MakeGlobals(void)
{
    static u32 last = ~0u;
    const u32 b = g_Seed % BASES;
    if (last != b || g_Seed != b)
        memcpy(g_Base, g_Bases[b], DATA_END - DATA);
    last = b;
    for (u32 i = 0; i < g_Test->numData; i++)
        for (u32 a = g_Test->data[i] & ~3u; a < (g_Test->data[i] & ~3u) + 16 && a < DATA_END; a += 4)
            if (a >= VARS)
                MakeGlobal(g_Base, a, Hash(g_Seed, a, 6));
    memset(g_Base + (0x57A740 - DATA), 0, 0x20);        // C++ statics: not made yet
}

// Which part of its parameters the original looks at: runs it twice with a small change in between.
static int Matters(Func* f, s32 param, s32 word, u32 flip)
{
    u32 same = 0;
    for (u32 s = 1; s <= 40 && same < 14; s++) {
        g_Seed = s;
        MakeGlobals();
        g_Poke.param = -1;
        g_Poke.addr = 0;
        Execute(f, &g_A, 0);
        if (g_A.end == END_TIME || g_A.end == END_CALL)     // what it calls may look at it
            return 1;
        if (g_A.end != END_RET)
            continue;
        g_Poke.param = param;
        g_Poke.word = word;
        g_Poke.flip = flip;
        Execute(f, &g_B, 0);
        if (CompareRuns(f, &g_A, &g_B) != 0)
            return 1;
        same++;
    }
    return same < 6 ? 2 : 0;
}

static void LearnFunction(Func* f, FILE* out)
{
    g_Test = f;
    for (u32 i = 0; i < f->count; i++) {
        const Param* p = &f->params[i];
        if (p->kind != 'i' && p->kind != 'p')
            continue;
        u32 width = 9;
        if (!Matters(f, (s32)i, -1, p->kind == 'p' ? 0x10000 : 0x01010100)) {
            width = p->kind == 'i' && !Matters(f, (s32)i, -1, 1) && !Matters(f, (s32)i, -1, 0xff) ? 0 : p->kind == 'p' ? 0 : 1;
        } else if (p->kind == 'i' && !Matters(f, (s32)i, -1, 0x01010000)) {
            width = 2;
        }
        u32 reads[4] = {0};
        const u32 words = p->elem > 0 && p->type ? (u32)p->elem / 4 : 0;
        const int records = p->kind == 'p' && words && words <= 64 && p->elem % 4 == 0 && width == 9;
        if (width == 9 && p->kind == 'i' && Matters(f, (s32)i, -1, 0x01010000) == 2)
            width = 8;                          // could not be tried: garbage in the upper bits is let pass
        if (records)
            for (u32 k = 0; k < words; k++)
                if (Matters(f, (s32)i, (s32)k, 0))
                    reads[k / 32] |= 1u << k % 32;
        if (records)
            fprintf(out, "W %x %u %u %x %x %x %x\n", f->addr, i, width, reads[0], reads[1], reads[2], reads[3]);
        else if (width != 9)
            fprintf(out, "W %x %u %u\n", f->addr, i, width);
    }
    fflush(out);
}

static double Now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void Show(const Run* r)
{
    printf("    %s at %#x, eip %#x, eax %#x, st %Lg\n", kEnds[r->end], r->at, r->eip, r->eax, r->st);
    for (u32 i = 0; i < r->numEvents && i < 40; i++) {
        const Event* e = &r->events[i];
        printf("      %2u %s(", i, IdName(e->id));
        for (u32 k = 0; k < e->count; k++) {
            float v;
            memcpy(&v, e->args[k].value, 4);
            if (e->args[k].kind == 'f')
                printf("%s%g", k ? ", " : "", v);
            else
                printf("%s%#x", k ? ", " : "", e->args[k].value[0]);
        }
        printf(") from %#x\n", e->ret);
    }
}

static void TestFunction(Func* f, u32 seeds, FILE* out)
{
    u32 same = 0, different = 0, nothing = 0, covered = 0, firstSeed = 0, last = 0, ends[8] = {0};
    char why[sizeof g_Why] = "";
    const double start = Now();
    g_Test = f;
    for (u32 i = 0; i < f->numBlocks; i++)
        if (f->blocks[i] >= f->addr + 5)
            *(u8*)f->blocks[i] = 0xCC;
        else
            g_Covered[f->blocks[i] - BASE] = 1;
    for (u32 s = 1; s <= seeds; s++) {
        g_Seed = s;
        MakeGlobals();
        Execute(f, &g_A, 0);
        ends[g_A.end]++;
        u32 now = 0;
        for (u32 i = 0; i < f->numBlocks; i++)
            now += g_Covered[f->blocks[i] - BASE];
        if (now > covered) {
            covered = now;
            last = s;
        }
        if (g_A.end == END_TIME) {
            nothing++;
            if (Now() - start > 2.0)
                break;
            continue;
        }
        Execute(f, &g_B, 1);
        g_Why[0] = 0;
        const int d = CompareRuns(f, &g_A, &g_B);
        if (d == 0)
            same++;
        else if (d == 2 || g_A.invalid || g_B.invalid)      // compilers branch differently on what is not a number
            nothing++;
        else if (different++ == 0) {
            strcpy(why, g_Why);
            firstSeed = s;
            if (g_Verbose) {
                printf("seed %u: %s\n    parameters %#x %#x | %#x %#x %#x %#x\n", s, why, s_ecx, s_edx, *(u32*)(g_A.stack), *(u32*)(g_A.stack + 4),
                       *(u32*)(g_A.stack + 8), *(u32*)(g_A.stack + 12));
                Show(&g_A);
                Show(&g_B);
            }
        }
        if ((different >= 5 || (same >= 60 && s > last + 100)) || Now() - start > 4.0)
            break;
    }
    fprintf(out, "%x\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%s\t%s\t%u/%u/%u/%u/%u\n", f->addr, f->name, same, different, nothing, covered,
            f->numBlocks, firstSeed, why, f->where, ends[0], ends[1], ends[2], ends[3], ends[4] + ends[5] + ends[6]);
    fflush(out);
}

// ---- set-up ----

static void ParseParam(const char* s, Param* p)
{
    memset(p, 0, sizeof *p);
    p->kind = s[0];
    p->width = 9;
    if (s[0] == 'p') {
        u32 t, c;
        sscanf(s, "p:%u:%d:%u", &t, &p->elem, &c);
        p->type = (u16)t;
        p->constant = (u8)c;
        p->size = 4;
    } else if (s[0] == 's') {
        p->type = (u16)atoi(s + 2);
        p->size = 255;
    } else {
        p->size = (u8)atoi(s + 1);
    }
    if (strstr(s, ":u"))
        p->width = 0;
}

static Func* AddFunc(u32 addr, u32 ours, const char* name)
{
    Func* f = &g_Funcs[g_NumFuncs++];
    memset(f, 0, sizeof *f);
    f->addr = addr;
    f->ours = ours;
    snprintf(f->name, sizeof f->name, "%s", name);
    return f;
}

static int ByAddress(const void* a, const void* b) { return ((const Func*)a)->addr < ((const Func*)b)->addr ? -1 : 1; }

static void ReadDescription(const char* path)
{
    FILE* f = fopen(path, "r");
    static char line[1 << 18];
    if (!f) {
        perror(path);
        exit(2);
    }
    while (fgets(line, sizeof line, f)) {
        char* save;
        line[strcspn(line, "\n")] = 0;
        const char kind = line[0];
        char* s = strtok_r(line + 1, " ", &save);
        if (!s)
            continue;
#define NEXT() strtok_r(NULL, " ", &save)
        if (kind == 'T') {
            const u32 id = (u32)atoi(s);
            g_Types = realloc(g_Types, (id + 1) * sizeof(Type));
            if (id == 1)
                memset(g_Types, 0, sizeof(Type));
            Type* t = &g_Types[id];
            g_NumTypes = id;
            t->size = (u32)atoi(NEXT());
            t->kinds = strdup(NEXT());
            t->words = strlen(t->kinds);
            t->targets = calloc(t->words, 2);
            for (u32 i = 0; i < t->words; i++)
                if (t->kinds[i] == 'p')
                    t->targets[i] = (u16)atoi(NEXT());
        } else if (kind == 'F') {
            const int id = FuncOf(strtoul(s, NULL, 16));
            NEXT();
            if (id < 0)
                continue;
            Func* fn = &g_Funcs[id];
            const char* cc = NEXT();
            fn->cc = cc[0] == 'c' ? 0 : cc[0] == 's' ? 1 : cc[0] == 'f' ? 2 : 3;
            snprintf(fn->where, sizeof fn->where, "%s", NEXT());
            ParseParam(NEXT(), &fn->ret);
            fn->typed = 1;
            while ((s = NEXT()))
                ParseParam(s, &fn->params[fn->count++]);
            u32 reg = 0, bytes = 0;
            const u32 regs = fn->cc == 2 ? 2 : fn->cc == 3 ? 1 : 0;
            for (u32 i = 0; i < fn->count; i++) {
                const Param* p = &fn->params[i];
                if (p->kind == 's')
                    bytes += (g_Types[p->type].size + 3) & ~3u;
                else if (p->kind != 'f' && p->size <= 4 && reg < regs)
                    reg++;
                else
                    bytes += (p->size + 3u) & ~3u;
            }
            fn->pops = fn->cc ? bytes : 0;
        } else if (kind == 'G') {
            const u32 a = strtoul(s, NULL, 16);
            const char* array = NEXT();
            const Type* t = &g_Types[atoi(NEXT())];
            if (a & 3)
                continue;
            for (u32 i = 0; i < (array[0] == 'A' ? t->words * 4 : t->words) && a + i * 4 < DATA_END; i++) {
                g_Globals[(a - DATA) / 4 + i].kind = (u8)t->kinds[i % t->words];
                g_Globals[(a - DATA) / 4 + i].type = t->targets[i % t->words];
            }
        } else if (kind == 'R') {
            g_Rooms[g_NumRooms].caller = strtoul(s, NULL, 16);
            g_Rooms[g_NumRooms].callee = strtoul(NEXT(), NULL, 16);
            g_Rooms[g_NumRooms].index = (u32)atoi(NEXT());
            g_Rooms[g_NumRooms++].room = atoi(NEXT());
        } else if (kind == 'W') {               // learned: function, parameter, width or the words that are read
            const int id = FuncOf(strtoul(s, NULL, 16));
            Param* p = &g_Funcs[id].params[atoi(NEXT())];
            const u8 width = (u8)atoi(NEXT());
            p->width = p->width ? width : 0;
            if ((s = NEXT())) {
                p->learned = 1;
                for (u32 i = 0; i < 4 && s; i++, s = NEXT())
                    p->reads[i] = strtoul(s, NULL, 16);
            }
        } else if (kind == 'B' || kind == 'C' || kind == 'P' || kind == 'D') {
            const int id = FuncOf(strtoul(s, NULL, 16));
            u32* v = malloc(4 * 20000);
            u32 n = 0;
            while ((s = NEXT()) && n < 20000)
                v[n++] = strtoul(s, NULL, 16);
            v = realloc(v, 4 * n + 4);
            Func* fn = &g_Funcs[id];
            if (kind == 'B') {
                fn->blocks = v;
                fn->numBlocks = n;
            } else if (kind == 'D') {
                fn->data = v;
                fn->numData = n;
            } else if (kind == 'C') {
                fn->consts = v;
                fn->numConsts = n;
            } else {
                fn->real = calloc(n, 2);
                for (u32 i = 0; i < n; i++)
                    if (FuncOf(v[i]) >= 0 && g_Funcs[FuncOf(v[i])].typed)
                        fn->real[fn->numReal++] = (u16)FuncOf(v[i]);
            }
        }
    }
    fclose(f);
}

static void LoadOriginal(void)
{
    const char* path = getenv("BFN_EXE");
    const int fd = open(path ? path : "../work/bin/bfn_game.exe", O_RDONLY);
    static u8 h[0x1000];
    if (fd < 0 || pread(fd, h, sizeof h, 0) != sizeof h) {
        fprintf(stderr, "the game's EXE is missing: set BFN_EXE\n");
        exit(2);
    }
    void* m = mmap((void*)BASE, IMAGE_END - BASE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)BASE) {
        perror("no room for the original");
        exit(2);
    }
    const u32 pe = *(u32*)(h + 60);
    const u8* sec = h + pe + 24 + *(u16*)(h + pe + 20);
    for (u32 i = 0; i < *(u16*)(h + pe + 6); i++, sec += 40) {
        const u32 va = *(u32*)(sec + 12), size = *(u32*)(sec + 16), off = *(u32*)(sec + 20);
        if (BASE + va + size <= IMAGE_END && pread(fd, (void*)(BASE + va), size, off) != (ssize_t)size)
            exit(2);
    }
    close(fd);
    for (u32 i = 0; import_slots[i].slot; i++)
        *(void**)import_slots[i].slot = import_info[import_slots[i].id].thunk;
}

// Library functions both sides use for real, or that become stubs.
static int StubPrintf(const char* f, ...) { (void)f; return 0; }
static void AddLibrary(u32 addr, const char* name, const char* ret, const char* a, const char* b)
{
    Func* f = AddFunc(addr, 0, name);
    ParseParam(ret, &f->ret);
    if (a)
        ParseParam(a, &f->params[f->count++]);
    if (b)
        ParseParam(b, &f->params[f->count++]);
}

// What the C library's file functions do in our code during a test.
void* cmp_fopen(const char* a, const char* b) { (void)a; (void)b; return NULL; }
#define NOTHING(name) int cmp_##name(void) { return 0; }
NOTHING(fclose) NOTHING(fputc) NOTHING(fputs) NOTHING(fread) NOTHING(fseek) NOTHING(ftell) NOTHING(fwrite) NOTHING(printf) NOTHING(puts)

int re_GetStartLevel(void) { return -1; }
void re_JunkFill(void) {}
void re_JunkForget(void) {}
void _splitpath(void) {}
char* _strupr(char* s) { return s; }

int main(int argc, char** argv)
{
    u32 seeds = 400, jobs = 4, learn = 0;
    const char* names[64];
    int numNames = 0;
    if (argc > 1 && !strcmp(argv[1], "--list")) {
        for (const re_HookReg* h = g_Hooks; h; h = h->next)
            printf("%x %x %s\n", (u32)h->original, (u32)h->replacement, h->name);
        return 0;
    }
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    LoadOriginal();
    for (const re_HookReg* h = g_Hooks; h; h = h->next)
        AddFunc((u32)h->original, (u32)h->replacement, h->name);
    for (u32 i = 0; absent_functions[i].addr; i++)
        AddFunc(absent_functions[i].addr, 0, absent_functions[i].name);
    AddLibrary(0x00504C03, "malloc", "p:0:0:0", "i4", NULL);
    AddLibrary(0x00505601, "new", "p:0:0:0", "i4", NULL);
    AddLibrary(0x00504CB5, "free", "v", "p:0:0:0", NULL);
    AddLibrary(0x005055F6, "delete", "v", "p:0:0:0", NULL);
    AddLibrary(0x005056EF, "atexit", "i4", "p:0:0:0", NULL);
    qsort(g_Funcs, g_NumFuncs, sizeof(Func), ByAddress);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-a"))
            g_All = 1;
        else if (!strcmp(argv[i], "-v"))
            g_Verbose = 1;
        else if (!strcmp(argv[i], "--learn"))
            learn = 1;
        else if (!strcmp(argv[i], "-j"))
            jobs = (u32)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s"))
            seeds = (u32)atoi(argv[++i]);
        else if (strchr(argv[i], '/') || strchr(argv[i], '.'))
            ReadDescription(argv[i]);
        else if (numNames < 64)
            names[numNames++] = argv[i];
    }

    Jump(0x00504644, (u32)sprintf);
    Jump(0x005049FD, (u32)StubPrintf);
    Jump(0x0050596A, (u32)atoi);
    Jump(0x00504A30, (u32)strcasecmp);
    Jump(0x005043F4, (u32)vsprintf);
    static const u32 files[] = {0x005043E1, 0x00504339, 0x0050438F, 0x005050D0, 0x00505044, 0x00504EEC};
    for (u32 i = 0; i < sizeof files / sizeof *files; i++)
        Jump(files[i], (u32)cmp_fclose);
    g_Pristine = Pool(IMAGE_END - BASE);
    memcpy(g_Pristine, (void*)BASE, IMAGE_END - BASE);
    g_Base = Pool(DATA_END - DATA);
    MakeBases();
    g_Covered = Pool(TEXT_END - BASE);
    g_PagePool = Pool(2 * MAX_PAGES * 0x1000);
    for (int i = 0; i < 2; i++) {
        Run* r = i ? &g_B : &g_A;
        r->events = Pool(MAX_EVENTS * sizeof(Event));
        r->data = Pool(DATA_END - VARS);
        r->stack = Pool(0x4000);
    }
    if (mmap((void*)STACK, STACK_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void*)STACK)
        return 2;
    const u32 first = (u32)__executable_start & ~0xfffu;
    mprotect((void*)first, 0x1000, PROT_NONE);      // the file's header: made-up pointers like 0x10000001 lead there
    extern char etext[];
    if (mprotect((void*)(first + 0x1000), (((u32)etext + 0xfff) & ~0xfffu) - first - 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC))
        perror("mprotect");
    for (u32 i = 0; i < g_NumFuncs; i++) {
        Func* f = &g_Funcs[i];
        memcpy(f->saved, (void*)f->addr, 5);
        if (f->ours)
            memcpy(f->savedOurs, (void*)f->ours, 5);
    }
    for (u32 i = 0; i < g_NumFuncs; i++)
        if (g_Funcs[i].typed || !g_Funcs[i].ours)
            Stub(&g_Funcs[i]);

    static u8 signalStack[0x10000] __attribute__((aligned(16)));
    const stack_t ss = {.ss_sp = signalStack, .ss_size = sizeof signalStack};
    sigaltstack(&ss, NULL);
    struct sigaction sa = {.sa_sigaction = OnSignal, .sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER};
    const int signals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGTRAP, SIGVTALRM};
    for (u32 i = 0; i < sizeof signals / sizeof *signals; i++)
        sigaction(signals[i], &sa, NULL);

    // Every function in a process of its own: what one spoils stays its own.
    static u32 list[STUBS];
    u32 count = 0;
    for (u32 i = 0; i < g_NumFuncs; i++) {
        const Func* f = &g_Funcs[i];
        if (!f->ours || !f->typed)
            continue;
        int wanted = numNames == 0;
        for (int k = 0; k < numNames; k++)
            wanted |= !strcmp(names[k], f->name) || strtoul(names[k], NULL, 16) == f->addr;
        if (wanted)
            list[count++] = i;
    }
    u32 running = 0, next = 0;
    static struct { pid_t pid; u32 id; } workers[64];
    while (next < count || running) {
        if (next < count && running < jobs) {
            const pid_t pid = fork();
            if (pid == 0) {
                alarm(20);                      // stops the process whatever it is stuck in
                if (learn)
                    LearnFunction(&g_Funcs[list[next]], stdout);
                else
                    TestFunction(&g_Funcs[list[next]], seeds, stdout);
                fflush(stdout);
                _exit(0);
            }
            for (u32 i = 0; i < 64; i++)
                if (!workers[i].pid) {
                    workers[i].pid = pid;
                    workers[i].id = list[next];
                    break;
                }
            next++;
            running++;
            continue;
        }
        int status;
        const pid_t pid = wait(&status);
        running--;
        for (u32 i = 0; i < 64; i++)
            if (workers[i].pid == pid) {
                workers[i].pid = 0;
                if (status && !learn) {
                    const Func* f = &g_Funcs[workers[i].id];
                    printf("%x\t%s\t0\t0\t1\t0\t%u\t0\tthe test itself stopped, status %#x\t%s\t\n", f->addr, f->name, f->numBlocks, status, f->where);
                    fflush(stdout);
                }
            }
    }
    return 0;
}
