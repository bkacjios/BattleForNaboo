# The native Linux program "battle_for_naboo_re": the standalone build with src/linux in place of Windows, over SDL3.
# Included by CMakeLists.txt.

# The game's own code: structures as MSVC lays them out, and the x87 for all calculations, as in the original. The other
# files share structures with system libraries, which have the usual layout.
target_include_directories(bfn_re PRIVATE src/linux/include)
target_compile_options(bfn_re PRIVATE -fstack-protector-all)   # stops where a local array is overrun
if(RE_64)
    include(cmake/options64.cmake)
    set(host_options "")
    set(game_options "-mms-bitfields;-DRE_GAME_CODE")
else()
    target_compile_options(bfn_re PRIVATE -march=i686 -mfpmath=387 -fno-pie)
    set(host_options "-mstackrealign")
    set(game_options "-mms-bitfields;-malign-double")
endif()
foreach(source ${RE_SOURCES})
    if(source MATCHES "/src/(linux|sdl|bgfx_glue)/")
        # -mstackrealign: the game calls with a 4-byte aligned stack, SDL and bgfx need 16
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "${host_options}"
            COMPILE_DEFINITIONS "_GNU_SOURCE;_FILE_OFFSET_BITS=64;_TIME_BITS=64")
    else()
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "${game_options}"
            COMPILE_DEFINITIONS "_GNU_SOURCE")
    endif()
endforeach()
set_target_properties(bfn_re PROPERTIES OUTPUT_NAME battle_for_naboo_re POSITION_INDEPENDENT_CODE OFF)
if(RE_64)
    target_link_options(bfn_re PRIVATE -pie -Wl,-z,now)
else()
    target_link_options(bfn_re PRIVATE -no-pie -static-libgcc -static-libstdc++)
endif()
target_link_libraries(bfn_re PRIVATE m pthread dl)

# One file for other computers, such as the Steam Deck: tools/appimage.
option(RE_APPIMAGE "pack the program as an AppImage" OFF)
cmake_path(GET RE_ORIGINAL_EXE PARENT_PATH game_dir)
set(RE_APPIMAGE_GAME_DIR "${game_dir}" CACHE STRING "the folder with data.hdr and data.bin to pack, or empty")
set(RE_LAUNCHER_EXE "${game_dir}/../BattleforNaboo.exe" CACHE FILEPATH "the original's launcher, for its icon")
if(RE_APPIMAGE)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    target_compile_definitions(bfn_re PRIVATE RE_APPIMAGE)
    target_link_options(bfn_re PRIVATE -static-libgcc -static-libstdc++)
    # no marks that only glibc 2.42 and later know
    include(CheckLinkerFlag)
    foreach(flag --no-gnu-tls-tag --no-gnu2-tls-tag)
        string(MAKE_C_IDENTIFIER "RE_LD${flag}" has)
        check_linker_flag(C "-Wl,${flag}" ${has})
        if(${has})
            target_link_options(bfn_re PRIVATE "-Wl,${flag}")
        endif()
    endforeach()
    set(arch i686)
    if(RE_64)
        set(arch x86_64)
    endif()
    # the program that opens the AppImage is a 64-bit one for both
    set(RE_APPIMAGE_RUNTIME ${CMAKE_BINARY_DIR}/appimage-runtime-x86_64)
    file(DOWNLOAD https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 ${RE_APPIMAGE_RUNTIME}
        EXPECTED_HASH SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d)
    set(RE_APPIMAGE_FILE "${CMAKE_BINARY_DIR}/Battle_for_Naboo-${arch}.AppImage")
    add_custom_command(OUTPUT ${RE_APPIMAGE_FILE}
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/appimage/make_appimage.py $<TARGET_FILE:bfn_re>
            ${RE_LAUNCHER_EXE} "${RE_APPIMAGE_GAME_DIR}" ${RE_APPIMAGE_RUNTIME} ${RE_APPIMAGE_FILE}
        DEPENDS bfn_re tools/appimage/make_appimage.py tools/appimage/AppRun tools/exe_icon.py ${RE_LAUNCHER_EXE} VERBATIM)
    add_custom_target(appimage ALL DEPENDS ${RE_APPIMAGE_FILE})
endif()
