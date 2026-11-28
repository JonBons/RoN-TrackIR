cmake_minimum_required(VERSION 3.20)

project(RON_TrackIR VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

enable_testing()

add_subdirectory(src/TrackingCore)
add_subdirectory(src/Tools/tir-diag)
add_subdirectory(tests)

option(RON_BUILD_ADAPTER "Build the UE4SS C++ adapter (requires the UE4SS SDK)" OFF)
if(RON_BUILD_ADAPTER)
    add_subdirectory(src/RoNAdapter)
endif()
