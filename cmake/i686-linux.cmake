# Native 32-bit Linux: the original's data holds 32-bit pointers, so the game stays 32-bit.
# Needs the 32-bit libraries of the distribution (Arch: lib32-*, Debian: i386 packages).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR i686)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_CXX_COMPILER g++)
set(CMAKE_C_FLAGS_INIT -m32)
set(CMAKE_CXX_FLAGS_INIT -m32)
set(CMAKE_ASM_FLAGS_INIT -m32)
set(CMAKE_LIBRARY_PATH /usr/lib32 /usr/lib/i386-linux-gnu)
set(ENV{PKG_CONFIG_LIBDIR} /usr/lib32/pkgconfig:/usr/lib/i386-linux-gnu/pkgconfig:/usr/share/pkgconfig)
