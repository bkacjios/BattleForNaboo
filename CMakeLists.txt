cmake_minimum_required(VERSION 3.20)
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/i686-w64-mingw32.cmake)
endif()
project(bfn_re C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-include ${CMAKE_CURRENT_SOURCE_DIR}/src/re/prelude.h)
# MSVC 6 assumed neither strict aliasing nor undefined signed overflow, and the decompiled code relies on that.
add_compile_options(-fno-strict-aliasing -fwrapv)

# Native Linux: -DCMAKE_TOOLCHAIN_FILE=cmake/i686-linux.cmake (cmake/linux.cmake). It is always standalone, with the modern
# renderer and SDL; src/linux has the Windows functions that the game calls.
if(NOT WIN32)
    set(RE_STANDALONE ON CACHE BOOL "" FORCE)
    set(RE_SDL ON CACHE BOOL "" FORCE)
    set(RE_MODERN_RENDERER ON CACHE BOOL "" FORCE)
endif()

# What to build. OFF: bfn_re.dll, which hooks the original EXE (the reference build). ON: the standalone
# "Battle for Naboo RE.exe", with the game's data taken from your own copy of the original EXE (tools/make_image.py).
option(RE_STANDALONE "build the standalone EXE instead of the hook DLL" OFF)
set(RE_ORIGINAL_EXE "${CMAKE_CURRENT_SOURCE_DIR}/../work/game/data_pc/bfn.exe" CACHE FILEPATH "your original BFN.EXE (1.0)")
cmake_path(GET RE_ORIGINAL_EXE PARENT_PATH game_dir)
set(RE_LAUNCHER_EXE "${game_dir}/../BattleforNaboo.exe" CACHE FILEPATH "the original's launcher, for its icon")

# Behaviour. Everything OFF = the original's. The switches are independent; docs/deviations.md lists what each one does.
#   RE_FIXES  fixes for bugs of the original
#   RE_NO_CD  no check for the disc
option(RE_FIXES "fix the original's bugs instead of keeping them" ${RE_STANDALONE})
option(RE_NO_CD "start without the disc in the drive" ${RE_STANDALONE})
#   RE_ENHANCEMENTS     things the original never did: any resolution, wide screen, windowed mode
#   RE_MODERN_RENDERER  a renderer on bgfx beside Direct3D 7: Direct3D 11/12, OpenGL, Vulkan (src/bgfx_glue). In progress
#   RE_SDL              SDL3 for settings, joysticks, pads, rumble and sound (src/sdl); with the modern renderer
option(RE_ENHANCEMENTS "improvements the original never had" ${RE_STANDALONE})
option(RE_SDL "SDL3 for settings, joysticks, pads, rumble and sound" OFF)
option(RE_MODERN_RENDERER "renderer on Direct3D 11/12, OpenGL and Vulkan" ${RE_SDL})
if((RE_MODERN_RENDERER OR RE_SDL) AND NOT RE_STANDALONE)
    message(FATAL_ERROR "RE_MODERN_RENDERER and RE_SDL need RE_STANDALONE")
endif()
if(RE_SDL AND NOT RE_MODERN_RENDERER)
    message(FATAL_ERROR "RE_SDL needs RE_MODERN_RENDERER")
endif()
#   RE_64               a 64-bit program: cmake/x86_64-linux.cmake, docs/64bit.md
option(RE_64 "64-bit build" OFF)
if(RE_64 AND NOT RE_SDL)
    message(FATAL_ERROR "RE_64 needs RE_STANDALONE and RE_SDL")
endif()
foreach(flag RE_FIXES RE_NO_CD RE_ENHANCEMENTS RE_MODERN_RENDERER RE_SDL RE_64)
    if(${flag})
        add_compile_definitions(${flag})
    endif()
endforeach()

# bfn_re.dll: the hook runtime and the decompiled game code. bfn_re.exe (tools/patch_exe.py) loads it, and it sends the
# original functions to the replacements in src/. A file that does not compile yet is named *.wip.c.
file(GLOB_RECURSE RE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
list(FILTER RE_SOURCES EXCLUDE REGEX "\\.wip\\.c$")
if(NOT RE_MODERN_RENDERER)
    list(FILTER RE_SOURCES EXCLUDE REGEX "/src/bgfx_glue/")
endif()
if(NOT RE_SDL)
    list(FILTER RE_SOURCES EXCLUDE REGEX "/src/sdl/")
endif()
if(WIN32)
    list(FILTER RE_SOURCES EXCLUDE REGEX "/src/linux/")
else()
    list(FILTER RE_SOURCES EXCLUDE REGEX "/src/(dx_glue/windowed|re/testkeys)\\.c$")
endif()
if(RE_64 OR NOT WIN32)   # without Direct3D 7, which 64-bit Windows does not have either
    list(FILTER RE_SOURCES EXCLUDE REGEX "/src/dx_glue/(d3d|d3d_draw|d3d_error|d3d_exec|d3d_mode|d3d_texture|ddraw)\\.c$")
    list(APPEND RE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/nod3d.c)
    list(REMOVE_DUPLICATES RE_SOURCES)
endif()
if(RE_STANDALONE)
    add_executable(bfn_re WIN32 ${RE_SOURCES})      # with symbols; "Battle for Naboo RE.exe" is the stripped copy
else()
    add_library(bfn_re SHARED ${RE_SOURCES})
endif()
set_target_properties(bfn_re PROPERTIES PREFIX "")
target_include_directories(bfn_re PRIVATE src)
target_compile_options(bfn_re PRIVATE -Wall -Wno-unused-function)
if(WIN32)
    target_link_libraries(bfn_re PRIVATE winmm dxguid dinput ddraw dsound ole32 dxguid)
    if(RE_64)
        include(cmake/options64.cmake)
        foreach(source ${RE_SOURCES})        # linux.cmake does this for its own
            if(NOT source MATCHES "/src/(sdl|bgfx_glue)/")
                set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-mms-bitfields;-DRE_GAME_CODE")
            endif()
        endforeach()
    endif()
else()
    include(cmake/linux.cmake)
endif()
if(NOT RE_STANDALONE)
    target_link_options(bfn_re PRIVATE -static-libgcc)
    return()
endif()

target_compile_definitions(bfn_re PRIVATE RE_STANDALONE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# The original's data, as an object that the linker places like any other (RE_ADDR in src/re/hook.h).
enable_language(ASM)
set(RE_IMAGE ${CMAKE_BINARY_DIR}/re_image.S)
if(WIN32)
    set(RE_IMAGE_KIND $<$<BOOL:${RE_64}>:pe64>)
else()
    set(RE_IMAGE_KIND $<IF:$<BOOL:${RE_64}>,elf64,elf>)
endif()
add_custom_command(OUTPUT ${RE_IMAGE}
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_image.py ${RE_ORIGINAL_EXE}
        ${CMAKE_CURRENT_SOURCE_DIR}/src ${RE_IMAGE} ${RE_IMAGE_KIND}
    DEPENDS tools/make_image.py ${RE_ORIGINAL_EXE} ${RE_SOURCES} VERBATIM COMMAND_EXPAND_LISTS)
set_source_files_properties(${RE_IMAGE} PROPERTIES COMPILE_OPTIONS "-x;assembler")
target_sources(bfn_re PRIVATE ${RE_IMAGE})
# The icon of the original's launcher, if it is there: for the EXE and the window.
if(EXISTS ${RE_LAUNCHER_EXE})
    if(WIN32)
        enable_language(RC)
        set(icon ${CMAKE_BINARY_DIR}/icon.rc)
    else()
        set(icon ${CMAKE_BINARY_DIR}/icon.S)
        set_source_files_properties(${icon} PROPERTIES COMPILE_OPTIONS "-x;assembler")
    endif()
    add_custom_command(OUTPUT ${icon}
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py ${RE_LAUNCHER_EXE} ${icon}
        DEPENDS tools/make_icon.py tools/exe_icon.py ${RE_LAUNCHER_EXE} VERBATIM)
    target_sources(bfn_re PRIVATE ${icon})
endif()
if(RE_MODERN_RENDERER)
    include(third_party/bgfx.cmake)
    target_link_libraries(bfn_re PRIVATE re_bgfx)
endif()
if(RE_SDL)
    include(cmake/sdl.cmake)
    target_link_libraries(bfn_re PRIVATE SDL3::SDL3-static)
endif()
if(NOT WIN32)
    return()
endif()
set(RE_IMAGE_BASE 0x400000 CACHE STRING "address of the standalone EXE (tools/check_image.py needs 0x10000000)")
if(RE_64)
target_link_options(bfn_re PRIVATE -static -static-libgcc)    # anywhere in memory
else()
# Header values as in the original EXE: fixed address, 1 MB stack and heap.
target_link_options(bfn_re PRIVATE -static -static-libgcc -Wl,--enable-stdcall-fixup
    -Wl,--image-base,${RE_IMAGE_BASE} -Wl,--disable-dynamicbase -Wl,--disable-nxcompat -Wl,--disable-reloc-section
    "SHELL:-Xlinker --stack -Xlinker 0x100000,0x1000" "SHELL:-Xlinker --heap -Xlinker 0x100000,0x1000")
endif()
set(RE_EXE "${CMAKE_BINARY_DIR}/Battle for Naboo RE$<$<BOOL:${RE_64}>: x64>.exe")
add_custom_command(OUTPUT ${RE_EXE} COMMAND ${CMAKE_STRIP} -o ${RE_EXE} $<TARGET_FILE:bfn_re> DEPENDS bfn_re VERBATIM)
add_custom_target(standalone ALL DEPENDS ${RE_EXE})
