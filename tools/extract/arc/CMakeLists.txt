cmake_minimum_required(VERSION 3.20)
project(bfnarc LANGUAGES CXX)

# bfnarc: archive extractor/repacker.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(bfnarc
    src/main.cpp
    src/common.cpp
    src/dat.cpp
)
if(MSVC)
    target_compile_options(bfnarc PRIVATE /W4)
else()
    target_compile_options(bfnarc PRIVATE -Wall -Wextra -Wpedantic)
endif()
