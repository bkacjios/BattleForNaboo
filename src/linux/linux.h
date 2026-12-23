// Native Linux build: what the files of src/linux share. They provide the Windows functions that the game's source calls
// (include/windows.h), its C library functions with MSVC behaviour, DirectInput and DirectSound, all over SDL3 and POSIX.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "re/hook.h"

// Every other file of src has its own idea of these, see types/.
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
typedef long long s64;
typedef unsigned long long u64;
typedef float f32;

void linux_SetFpu(void);                          // a thread's x87 as Windows sets it: 53 bits
uint64_t linux_Ms(void);                          // since an arbitrary point in time
void linux_FilePath(char* out, const char* path); // Windows path -> a path here; out has room for LINUX_PATH
enum { LINUX_PATH = 1024 };
extern const char* P32 linux_cdDir;                   // the folder that is D:\, or NULL: the game's own
void linux_SetCommandLine(const char* line);
#ifdef RE_64
void linux_RunMain(void*(*fn)(void*), void* arg) __attribute__((noreturn));   // kernel.c
#endif

// kernel.c: handles
HANDLE linux_NewFile(int fd);
int linux_Fd(HANDLE h);                           // -1: not a file

// window.c: what input.c reads
extern volatile u8 linux_keys[256];               // by DirectInput key code, 0x80 = down
extern volatile u8 linux_mouseButtons[4];
void linux_TakeMouse(s32* x, s32* y, s32* wheel); // moved since the last call
