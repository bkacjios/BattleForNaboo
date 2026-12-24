# How every 64-bit build (RE_64) compiles the game. Included by linux.cmake and, for Windows, by CMakeLists.txt.
# As the 32-bit builds: char is signed, long double is what MSVC has (double), and pointers may wrap and point to 0.
# A multiplication and an addition stay two operations (-ffp-contract).
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")   # on a Mac long double is that already
    target_compile_options(bfn_re PRIVATE -mlong-double-64)
elseif(ANDROID)     # clang itself can do it, only its command line refuses
    target_compile_options(bfn_re PRIVATE "SHELL:-Xclang -mlong-double-64")
endif()
target_compile_options(bfn_re PRIVATE $<$<NOT:$<PLATFORM_ID:Windows,Android>>:-fPIE> $<$<PLATFORM_ID:Android>:-fPIC> -fms-extensions -ffp-contract=off -fsigned-char
    -fno-delete-null-pointer-checks $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-unknown-attributes> -Wno-ignored-attributes -Wno-attributes)
include(CheckCCompilerFlag)   # where it is unknown, -fwrapv is for pointers too
check_c_compiler_flag(-fwrapv-pointer RE_HAS_WRAPV_POINTER)
if(RE_HAS_WRAPV_POINTER)
    target_compile_options(bfn_re PRIVATE -fwrapv-pointer)
endif()
