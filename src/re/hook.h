// Hook runtime for incremental decompilation of BFN.exe (Battle for Naboo, PC 1.0).
//
// bfn_re.dll is loaded into the original game process (the patched EXE
// imports it). At DLL attach it overwrites the first 5 bytes of each
// registered original function with `JMP replacement`, so every caller in
// the original code runs our C instead. Everything not yet decompiled stays
// original and is reached by address.
//
// Three tools, all keyed by the original virtual address (image base 0x400000):
//
//   1. Replace an original function:
//
//        u8 __cdecl gsys_FreeTempMemory(void) { ... }
//        RE_HOOK(0x00426A00, gsys_FreeTempMemory);
//
//      The replacement must have the original calling convention and
//      argument layout (see "Calling conventions" below).
//
//   2. Call an original function (not yet decompiled, or hooked: a call to a
//      hooked address lands in our replacement, which is what the game does):
//
//        RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));
//        crt_sprintf(buf, "%d", n);
//
//   3. Refer to an original global:
//
//        #define g_GsysMem RE_GLOBAL(0x0053CC80, GsysMemState)
//        #define g_appNameBuf RE_ARRAY(0x00538CF8, char)     // char*
//
// Calling conventions (MSVC 6 vs. MinGW GCC, i386):
//   __cdecl    identical.
//   __stdcall  identical (MinGW decorates names; irrelevant, we bind by address).
//   __fastcall identical: ECX, EDX, rest on stack, callee pops.
//   __thiscall MSVC: `this` in ECX, args on stack, callee pops. GCC supports
//              __thiscall (= __attribute__((thiscall))) on free functions, so
//              write methods as free functions with an explicit first `self`
//              parameter:   int __thiscall Craft_Update(Craft* self, float dt);
//              (Fallback if a compiler lacks it: __fastcall with an unused
//              second `int edx` parameter has the same ABI.)
//   Ghidra often labels MSVC CRT functions __thiscall because of stray ECX
//   use (lock helpers); check the callers' stack cleanup before trusting it.
//   Return values: EAX (EDX:EAX for 64-bit), float/double in ST0 in both.
//   Structs returned by value differ between compilers: avoid; use pointers.
//
// Hooks can be disabled at run time for A/B testing (the original code then
// runs): set RE_DISABLE=name1,name2 or RE_DISABLE=all in the environment.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct re_HookReg {
    uintptr_t original;          // original function address in the game EXE
    void* replacement;           // our function
    const char* name;            // for logs and RE_DISABLE
    struct re_HookReg* next;
} re_HookReg;

// Adds `h` to the hook list (RE_HOOK does this from a constructor at DLL load).
void re_RegisterHook(re_HookReg* h);

// Write all registered JMPs. Called once from DllMain. Returns hook count.
int InstallHooks(void);

// Log to bfn_hooks.log (in the game's cwd) and OutputDebugString.
void re_Log(const char* fmt, ...) __attribute__((format(__printf__, 1, 2)));

#define RE_CAT2(a, b) a##b
#define RE_CAT(a, b) RE_CAT2(a, b)

// Write addresses as 0x + 8 upper-case digits.

// Two ways to bind an address (CMake option RE_STANDALONE):
//
//   OFF  calls go through the original address in the EXE, where InstallHooks put a JMP to the replacement, and the
//        original's data is where the EXE has it.
//   ON   every function address is a linker symbol re_fn_0xADDR: an alias of the replacement, a jump to it for the
//        addresses of the EXE's jump table (tools/make_image.py), or a library function (src/re/libs.c). The data is
//        the object re_image, made from your copy of the EXE at build time. It is one object on purpose: the compiler
//        may assume that two objects never overlap, and many of these globals do (a struct and its fields).
#ifdef RE_STANDALONE

#ifdef __clang__
#define RE_HOOK_STR(x) #x
#define RE_HOOK(addr, fn) extern __typeof__(fn) re_fn_##addr __attribute__((alias(RE_HOOK_STR(fn))));
#else
#define RE_HOOK(addr, fn) __asm__(".globl re_fn_" #addr "\n.set re_fn_" #addr ", %cc0" :: "i"(fn));
#endif
#define RE_FUNC(addr, ret, cc, name, params) \
    extern ret cc name params __asm__("re_fn_" #addr)
#define RE_CODE(addr)                                        \
    (__extension__({                                         \
        extern char re_code_##addr[] __asm__("re_fn_" #addr);\
        (uintptr_t)re_code_##addr;                           \
    }))
extern unsigned char re_image[] __asm__("re_image");
#define RE_ADDR(addr) ((uintptr_t)re_image + ((addr) - 0x0051A000))

#else

// Register `fn` as the replacement for the original function at `addr`.
// Place at file scope after the function definition.
#ifdef RE_COMPARE       // tests/compare: every hooked function is called, never compiled into its callers
#define RE_HOOK_ALONE(fn) __typeof__(fn) fn __attribute__((noipa));
#else
#define RE_HOOK_ALONE(fn)
#endif
#define RE_HOOK(addr, fn)                                                                   \
    RE_HOOK_ALONE(fn)                                                                       \
    static re_HookReg RE_CAT(re_hook_, __LINE__) = {(uintptr_t)(addr), (void*)&(fn), #fn, 0}; \
    __attribute__((constructor)) static void RE_CAT(re_hookreg_, __LINE__)(void)            \
    {                                                                                       \
        re_RegisterHook(&RE_CAT(re_hook_, __LINE__));                                       \
    }

// Declare a callable original function.
//   RE_FUNC(0x00405350, void, __cdecl, gsys_LogPrintf, (const char* fmt, ...));
#define RE_FUNC(addr, ret, cc, name, params) \
    static ret(cc* const name) params __attribute__((unused)) = (ret(cc*) params)(addr)

// Address of a hooked function as a number, for callbacks: (void*)RE_CODE(0x004D40E1). Not a constant expression.
#define RE_CODE(addr) ((uintptr_t)(addr))

// Address of original data (.rdata, .data and the zeroed variables, 0x51A000-0x62B000), and the import slots behind it.
// Write every such address with one of these macros, never as a plain number.
#define RE_ADDR(addr) (addr)

#endif

// RE_ADDR(0x0053CC80): address of original data as a number.

// A variable of the original that is a real C variable in a standalone build. Everything that holds pointers has to become
// one before those pointers can have the machine's own size. RE_VAR declares it, in a header or in the file that uses it;
// RE_VAR_DEF makes it, in one file, with the size it has in the original:
//
//     RE_VAR(0x00558594, void*, g_GlowFrames);
//     RE_VAR_DEF(0x00558594, 4, void*, g_GlowFrames);
//
// In the hook build the name is the original's address. A standalone build's variable starts as zeros; what the EXE has there
// is read with RE_IMAGE. The macros above must not reach into it: tools/make_image.py checks that.
// RE_VIEW is the variable `name` seen as another pointer type. A type of another size (a u32) does not compile.
#define RE_VIEW(type, name) (*(__typeof__(type)*)((void)sizeof(char[sizeof(type) == sizeof(name) ? 1 : -1]), &(name)))

// RE_VAR_DATA is RE_VAR_DEF for a variable that starts with values: they follow the name, as C writes them after `=`.
#define RE_VAR_SIZE(size, type) _Static_assert(sizeof(void*) != 4 || sizeof(type) == (size), #type)
#ifdef RE_STANDALONE
#define RE_VAR(addr, type, name) extern __typeof__(type) name
#define RE_VAR_DEF(addr, size, type, name) RE_VAR_SIZE(size, type); __typeof__(type) name
#define RE_VAR_DATA(addr, size, type, name, ...) RE_VAR_SIZE(size, type); __typeof__(type) name = __VA_ARGS__

// The original's bytes at `addr`, for the code that fills a RE_VAR from them. Pointers in it are 32 bits, the distance from
// re_image in a 64-bit build: RE_IMAGE_PTR makes a pointer of one.
#define RE_IMAGE(addr, type) ((const type*)RE_ADDR(addr))
#if UINTPTR_MAX > 0xffffffffu
#define RE_IMAGE_PTR(word) ((void*)(re_image + (int32_t)(word)))
#else
#define RE_IMAGE_PTR(word) ((void*)(uintptr_t)(word))
#endif

// A function that the original calls through its import table: RE_IMPORT(0x0062B838, TimeGetTimeFn, timeGetTime, 0) is
// timeGetTime of type TimeGetTimeFn, which has 0 bytes of parameters. The slot in the table has only 32 bits.
#if defined(_WIN32) && !defined(_WIN64)
#define RE_IMPORT_SYMBOL(symbol, bytes) "_" #symbol "@" #bytes
#elif defined(__APPLE__)
#define RE_IMPORT_SYMBOL(symbol, bytes) "_" #symbol
#else
#define RE_IMPORT_SYMBOL(symbol, bytes) #symbol
#endif
#define RE_IMPORT(addr, type, symbol, bytes)                                                              \
    (__extension__({                                                                                      \
        extern __typeof__(*(type)0) re_import_##symbol __asm__(RE_IMPORT_SYMBOL(symbol, bytes));          \
        (type)re_import_##symbol;                                                                         \
    }))
#else
#define RE_IMAGE(addr, type) ((const type*)(addr))
#define RE_IMAGE_PTR(word) ((void*)(uintptr_t)(word))
#define RE_IMPORT(addr, type, symbol, bytes) (*(type*)(addr))
#ifdef _WIN32
#define RE_VAR_SYMBOL "_re_var_"
#else
#define RE_VAR_SYMBOL "re_var_"
#endif
#ifdef _WIN32
#define RE_VAR(addr, type, name) extern __typeof__(type) name __asm__(RE_VAR_SYMBOL #addr)
#else   // a test may include the one file that declares the variable and not the one that makes it
#define RE_VAR(addr, type, name)                                                              \
    __asm__(".weak " RE_VAR_SYMBOL #addr "\n.set " RE_VAR_SYMBOL #addr ", " #addr);            \
    extern __typeof__(type) name __asm__(RE_VAR_SYMBOL #addr)
#endif
#define RE_VAR_DEF(addr, size, type, name)                                                    \
    RE_VAR_SIZE(size, type);                                                                  \
    __asm__(".globl " RE_VAR_SYMBOL #addr "\n.set " RE_VAR_SYMBOL #addr ", " #addr)
#define RE_VAR_DATA(addr, size, type, name, ...) RE_VAR_DEF(addr, size, type, name)
#endif

// Lvalue of an original global of type `type` at `addr`.
#define RE_GLOBAL(addr, type) (*(type*)RE_ADDR(addr))

// Pointer to an original global array of `type` at `addr` (indexable).
#define RE_ARRAY(addr, type) ((type*)RE_ADDR(addr))

// Lvalue of type `type` at a run-time address (a pointer or the result of RE_ADDR).
#define RE_AT(ptr, type) (*(type*)(ptr))
