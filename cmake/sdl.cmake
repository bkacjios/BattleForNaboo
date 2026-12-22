# SDL3, as a static library, for RE_SDL and the native Linux build. Included by CMakeLists.txt and linux.cmake.
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL/CMakeLists.txt)
    message(FATAL_ERROR "third_party/SDL is empty: run `git submodule update --init`")
endif()
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_INSTALL OFF)
get_directory_property(options COMPILE_OPTIONS)      # without the game's: the prelude disturbs SDL's own set-up
set_directory_properties(PROPERTIES COMPILE_OPTIONS "")
add_subdirectory(third_party/SDL EXCLUDE_FROM_ALL)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${options}")
