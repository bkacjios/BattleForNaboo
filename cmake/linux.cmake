# The native Linux program "battle_for_naboo_re": the standalone build with src/linux in place of Windows, over SDL3.
# Included by CMakeLists.txt.

# The game's own code: structures as MSVC lays them out, and the x87 for all calculations, as in the original. The other
# files share structures with system libraries, which have the usual layout.
target_include_directories(bfn_re PRIVATE src/linux/include)
target_compile_options(bfn_re PRIVATE -march=i686 -mfpmath=387 -fno-pie -fstack-protector-all)   # stops where a local array is overrun
foreach(source ${RE_SOURCES})
    if(source MATCHES "/src/(linux|sdl|bgfx_glue)/")
        # -mstackrealign: the game calls with a 4-byte aligned stack, SDL and bgfx need 16
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-mstackrealign"
            COMPILE_DEFINITIONS "_GNU_SOURCE;_FILE_OFFSET_BITS=64;_TIME_BITS=64")
    else()
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-mms-bitfields;-malign-double"
            COMPILE_DEFINITIONS "_GNU_SOURCE")
    endif()
endforeach()
set_target_properties(bfn_re PROPERTIES OUTPUT_NAME battle_for_naboo_re POSITION_INDEPENDENT_CODE OFF)
target_link_options(bfn_re PRIVATE -no-pie -static-libgcc -static-libstdc++)
target_link_libraries(bfn_re PRIVATE m pthread dl)
