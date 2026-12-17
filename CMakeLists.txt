cmake_minimum_required(VERSION 3.20)
project(psycoopdx VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PSYCOOPDX_BUILD_TESTS "Build unit tests for psycoopdx_core" ON)
option(PSYCOOPDX_BUILD_DLL "Build the Windows x86 runtime hook DLL" ${WIN32})
option(PSYCOOPDX_BUILD_LINUX_PRELOAD "Build the 32-bit Linux LD_PRELOAD adapter (.so) for native GOG/Steam Psychonauts" OFF)

if (PSYCOOPDX_BUILD_LINUX_PRELOAD AND UNIX AND NOT APPLE)
    add_compile_options(-m32)
    add_link_options(-m32)
endif()

# Core platform-independent networking, sync, and adapter interfaces
add_library(psycoopdx_core STATIC
    src/core/session.cpp
    src/sync/sync_table.cpp
)
target_include_directories(psycoopdx_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (MSVC)
    target_compile_options(psycoopdx_core PRIVATE /W4)
else()
    target_compile_options(psycoopdx_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Phase 1 Windows x86 runtime DLL (injectable via Astralathe or proxy DLL)
if (PSYCOOPDX_BUILD_DLL)
    add_library(psycoopdx SHARED
        src/core/dll_main.cpp
    )
    target_link_libraries(psycoopdx PRIVATE psycoopdx_core)
endif()

# Phase 1 Native Linux 32-bit LD_PRELOAD adapter (targets unstripped GOG/Steam ELF binary)
if (PSYCOOPDX_BUILD_LINUX_PRELOAD AND UNIX AND NOT APPLE)
    add_library(psycoopdx SHARED
        src/adapter/linux_preload_adapter.cpp
    )
    target_link_libraries(psycoopdx PRIVATE psycoopdx_core dl)
endif()

if (PSYCOOPDX_BUILD_TESTS)
    enable_testing()
    add_executable(psycoopdx_tests
        tests/test_sync_table.cpp
    )
    target_link_libraries(psycoopdx_tests PRIVATE psycoopdx_core)
    add_test(NAME psycoopdx_tests COMMAND psycoopdx_tests)
endif()
