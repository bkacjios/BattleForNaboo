# RE_64: the compiler plugin tools/ptr32 and the options of the code that it compiles. Included by linux.cmake.
if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "RE_64 needs clang: -DCMAKE_TOOLCHAIN_FILE=cmake/x86_64-linux.cmake")
endif()
enable_language(CXX)
get_filename_component(RE_CLANG ${CMAKE_C_COMPILER} REALPATH)
get_filename_component(RE_CLANG_DIR ${RE_CLANG} DIRECTORY)
find_program(RE_LLVM_CONFIG NAMES llvm-config HINTS ${RE_CLANG_DIR} REQUIRED)
execute_process(COMMAND ${RE_LLVM_CONFIG} --cxxflags OUTPUT_VARIABLE flags OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
separate_arguments(flags UNIX_COMMAND "${flags}")
set(RE_PTR32 ${CMAKE_BINARY_DIR}/ptr32.so)
set(RE_PTR32_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/tools/ptr32/ptr32.cpp)
add_custom_command(OUTPUT ${RE_PTR32}
    COMMAND ${CMAKE_CXX_COMPILER} -shared -fPIC -O1 ${flags} -std=c++20 -w ${RE_PTR32_SOURCE} -o ${RE_PTR32}
    DEPENDS ${RE_PTR32_SOURCE} VERBATIM)
add_custom_target(re_ptr32 DEPENDS ${RE_PTR32})
add_dependencies(bfn_re re_ptr32)
set_source_files_properties(${RE_SOURCES} PROPERTIES OBJECT_DEPENDS ${RE_PTR32})
# -fms-extensions: __ptr32. -mlong-double-64: long double, the x87's in the i686 builds, is double as on MSVC.
target_compile_options(bfn_re PRIVATE $<$<COMPILE_LANGUAGE:C>:-fpass-plugin=${RE_PTR32}> -fms-extensions
    -mlong-double-64 -fsigned-char
    -fwrapv-pointer -fno-delete-null-pointer-checks -Wno-unknown-attributes -Wno-ignored-attributes)
