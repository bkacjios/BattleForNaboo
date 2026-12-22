# bgfx's shader compiler as a native tool for Linux or Windows (MinGW-w64, 64-bit; bgfx ships no binary of it). Only needed to change the shaders of
# RE_MODERN_RENDERER: their compiled form is in the repository. Use tools/shaderc/build.sh.
cmake_minimum_required(VERSION 3.20)
project(shaderc C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_BUILD_TYPE Release)
set(T ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party)
set(P ${T}/bgfx/3rdparty)
add_compile_options(-w)

file(GLOB_RECURSE opt ${P}/spirv-tools/source/opt/*.cpp ${P}/spirv-tools/source/reduce/*.cpp
    ${P}/spirv-tools/source/val/*.cpp ${P}/spirv-tools/source/util/*.cpp)
file(GLOB opt_top ${P}/spirv-tools/source/*.cpp)
list(FILTER opt_top EXCLUDE REGEX "mimalloc|pch_")
add_library(spirv-opt STATIC ${opt} ${opt_top})
target_include_directories(spirv-opt PUBLIC ${P}/spirv-tools/include PRIVATE ${P}/spirv-tools
    ${P}/spirv-tools/include/generated ${P}/spirv-tools/source ${P}/spirv-headers/include)

file(GLOB cross ${P}/spirv-cross/spirv_*.cpp)
list(FILTER cross EXCLUDE REGEX "spirv_cross_c\\.cpp$")
add_library(spirv-cross STATIC ${cross})
target_compile_definitions(spirv-cross PRIVATE SPIRV_CROSS_EXCEPTIONS_TO_ASSERTIONS)
target_include_directories(spirv-cross PUBLIC ${P}/spirv-cross PRIVATE ${P}/spirv-cross/include)

file(GLOB_RECURSE glsl ${P}/glslang/glslang/*.cpp ${P}/glslang/hlsl/*.cpp ${P}/glslang/SPIRV/*.cpp)
if(WIN32)
    list(FILTER glsl EXCLUDE REGEX "OSDependent/(Unix|Web)")
else()
    list(FILTER glsl EXCLUDE REGEX "OSDependent/(Windows|Web)")
endif()
add_library(glslang STATIC ${glsl})
target_compile_definitions(glslang PRIVATE ENABLE_OPT=1 ENABLE_HLSL=1)
target_compile_options(glslang PRIVATE -fno-strict-aliasing)
target_include_directories(glslang PUBLIC ${P}/glslang ${P}/glslang/glslang/Public ${P}/glslang/glslang/Include
    PRIVATE ${P} ${P}/spirv-tools/source)
target_link_libraries(glslang PUBLIC spirv-opt)

file(GLOB src ${T}/bgfx/tools/shaderc/*.cpp)
add_executable(shaderc ${src} ${T}/bgfx/src/vertexlayout.cpp ${T}/bgfx/src/shader.cpp ${T}/bx/src/amalgamated.cpp)
target_compile_definitions(shaderc PRIVATE BX_CONFIG_DEBUG=0 SHADERC_CONFIG_HAS_TINT=0 __STDC_FORMAT_MACROS
    __STDC_LIMIT_MACROS __STDC_CONSTANT_MACROS)
target_compile_options(shaderc PRIVATE -fno-exceptions -fno-rtti -msse4.2)
target_include_directories(shaderc PRIVATE ${T}/bx/include ${T}/bx/3rdparty ${T}/bimg/include ${T}/bgfx/include)
if(WIN32)   # Microsoft's compiler for Direct3D: d3dcompiler_47.dll and dxcompiler.dll beside shaderc.exe
    target_include_directories(shaderc PRIVATE ${T}/bx/include/compat/mingw ${P}/directx-headers/include/directx
        ${P}/directx-headers/include)
    target_link_libraries(shaderc PRIVATE glslang spirv-opt spirv-cross psapi)
    target_link_options(shaderc PRIVATE -static)
else()
    target_include_directories(shaderc PRIVATE ${T}/bx/include/compat/linux ${P}/d3d4linux/include
        ${P}/directx-headers/include/directx ${P}/directx-headers/include ${P}/directx-headers/include/wsl/stubs)
    target_link_libraries(shaderc PRIVATE glslang spirv-opt spirv-cross pthread dl)
endif()
