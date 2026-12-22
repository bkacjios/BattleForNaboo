# bgfx (with bx and bimg): one drawing interface over Direct3D 11, Direct3D 12, OpenGL and Vulkan, for RE_MODERN_RENDERER.
# The submodules stay unchanged; the three files that patches/bgfx-exclusive.patch changes are copied to the build directory
# (BGFX_SWAP_CHAIN_FULLSCREEN for Direct3D, which bgfx itself does not support yet). Their own build (GENie) only targets native compilers, so the few files needed are
# listed here. Defines the library re_bgfx.
set(RE_BX_DIR ${CMAKE_CURRENT_LIST_DIR}/bx)
set(RE_BIMG_DIR ${CMAKE_CURRENT_LIST_DIR}/bimg)
set(RE_BGFX_DIR ${CMAKE_CURRENT_LIST_DIR}/bgfx)
foreach(dir ${RE_BX_DIR} ${RE_BIMG_DIR} ${RE_BGFX_DIR})
    if(NOT EXISTS ${dir}/LICENSE)
        message(FATAL_ERROR "${dir} is empty: run `git submodule update --init`")
    endif()
endforeach()
enable_language(CXX)

if(WIN32)
    # MinGW's Direct3D 12 headers are older than bgfx needs. bgfx brings newer ones, but that folder as a whole breaks the
    # build (its winapifamily.h hides MinGW's): so only these, through forwarding headers.
    set(forward ${CMAKE_BINARY_DIR}/third_party/directx)
    foreach(header d3d12.h d3d12sdklayers.h d3d12video.h d3dcommon.h)
        file(CONFIGURE OUTPUT ${forward}/${header} CONTENT "#include <directx/${header}>\n")
    endforeach()
endif()

set(amalgamated ${RE_BGFX_DIR}/src/amalgamated.cpp)
if(WIN32)
    find_program(RE_PATCH patch REQUIRED)
    set(patched ${CMAKE_BINARY_DIR}/third_party/bgfx)
    set(patch ${CMAKE_CURRENT_LIST_DIR}/patches/bgfx-exclusive.patch)
    set(stamp "")
    foreach(f amalgamated.cpp dxgi.cpp renderer_d3d11.cpp renderer_d3d12.cpp)
        list(APPEND originals ${RE_BGFX_DIR}/src/${f})
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patch} ${originals})
    foreach(f ${originals} ${patch})
        file(SHA256 ${f} h)
        string(APPEND stamp ${h})
    endforeach()
    set(old "")
    if(EXISTS ${patched}.stamp)
        file(READ ${patched}.stamp old)
    endif()
    if(NOT old STREQUAL stamp)
        file(REMOVE_RECURSE ${patched})
        file(COPY ${originals} DESTINATION ${patched})
        execute_process(COMMAND ${RE_PATCH} -p1 -s -i ${patch} WORKING_DIRECTORY ${patched} COMMAND_ERROR_IS_FATAL ANY)
        file(WRITE ${patched}.stamp ${stamp})
    endif()
    set(amalgamated ${patched}/amalgamated.cpp)   # finds the patched files beside it, the others in bgfx/src
endif()

file(GLOB astc ${RE_BIMG_DIR}/3rdparty/astc-encoder/source/astcenc_*.cpp)
add_library(re_bgfx STATIC ${RE_BX_DIR}/src/amalgamated.cpp ${RE_BIMG_DIR}/src/image.cpp
    ${RE_BIMG_DIR}/src/image_encode_wic.cpp ${amalgamated} ${astc})
# -mstackrealign: the game calls with a 4-byte aligned stack, SSE code needs 16.
set_target_properties(re_bgfx PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    COMPILE_OPTIONS "-w;-O2;-fno-exceptions;-fno-rtti;-msse4.2;-mstackrealign;-ffunction-sections;-fdata-sections")
target_compile_definitions(re_bgfx PUBLIC BX_CONFIG_DEBUG=0 PRIVATE __STDC_FORMAT_MACROS __STDC_LIMIT_MACROS
    __STDC_CONSTANT_MACROS)
target_include_directories(re_bgfx PUBLIC ${RE_BGFX_DIR}/include ${RE_BX_DIR}/include
    PRIVATE ${RE_BX_DIR}/3rdparty ${RE_BIMG_DIR}/include ${RE_BIMG_DIR}/3rdparty
    ${RE_BIMG_DIR}/3rdparty/astc-encoder/include ${RE_BGFX_DIR}/3rdparty ${RE_BGFX_DIR}/3rdparty/khronos
    ${RE_BGFX_DIR}/3rdparty/directx-headers/include)
if(WIN32)
    target_compile_options(re_bgfx PRIVATE -Wa,-mbig-obj)
    target_compile_definitions(re_bgfx PRIVATE MINGW_HAS_SECURE_API=1 WIN32)
    target_include_directories(re_bgfx BEFORE PRIVATE ${forward})
    # for #include "..." only: its dxgi.h has the name of a system header
    target_compile_options(re_bgfx PRIVATE "SHELL:-iquote \"${RE_BGFX_DIR}/src\"")
    target_include_directories(re_bgfx PRIVATE ${RE_BX_DIR}/include/compat/mingw)
    target_link_libraries(re_bgfx PUBLIC gdi32 user32 psapi ole32 windowscodecs dxguid uuid)
else()
    target_compile_definitions(re_bgfx PRIVATE BGFX_CONFIG_RENDERER_DIRECT3D11=0 BGFX_CONFIG_RENDERER_DIRECT3D12=0
        BGFX_CONFIG_RENDERER_OPENGL=1 BGFX_CONFIG_RENDERER_VULKAN=1 BGFX_CONFIG_RENDERER_WEBGPU=0
        ASTCENC_POPCNT=0)   # its version with the instruction is for 64 bits only
    target_include_directories(re_bgfx PRIVATE ${RE_BX_DIR}/include/compat/linux)
    target_link_libraries(re_bgfx PUBLIC X11 EGL GL dl pthread)
endif()
