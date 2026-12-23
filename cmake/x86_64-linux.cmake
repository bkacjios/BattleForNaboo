# Native 64-bit Linux (RE_64), with clang: the game's memory keeps its 32-bit addresses, and a compiler plugin
# (tools/ptr32) makes full ones of them. Needs clang, lld and LLVM's headers.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_ASM_COMPILER clang)
set(CMAKE_C_FLAGS_INIT -fPIE)
set(CMAKE_CXX_FLAGS_INIT -fPIE)
set(RE_64 ON CACHE BOOL "64-bit build")
