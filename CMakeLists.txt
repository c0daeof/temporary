cmake_minimum_required(VERSION 3.16)

project(NeuralWorld LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

include(CTest)

option(NEURALWORLD_BUILD_WINDOWS_PROBE
    "Build Stage 02.7.1 Windows PE probe and DLL fixtures" OFF)
option(NEURALWORLD_BUILD_DESKTOP_DEPS
    "Build opt-in SDL3 + Dear ImGui Desktop application and dependency probe" OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion
    )
endif()

add_subdirectory(core)

if(NEURALWORLD_BUILD_DESKTOP_DEPS)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Dependencies.cmake")
endif()

add_subdirectory(desktop)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

if(NEURALWORLD_BUILD_WINDOWS_PROBE)
    add_subdirectory(probe)
endif()

if(NEURALWORLD_BUILD_DESKTOP_DEPS)
    add_subdirectory(desktop_deps_probe)
endif()
