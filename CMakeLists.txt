cmake_minimum_required(VERSION 3.20)
project(psycoopdx VERSION 0.9.18 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PSYCOOPDX_BUILD_TESTS "Build unit tests for psycoopdx_core" ON)
option(PSYCOOPDX_BUILD_DLL "Build the Windows/macOS-Wine x86 dinput8.dll proxy" ${WIN32})
option(PSYCOOPDX_BUILD_LINUX_PRELOAD "Build the 32-bit Linux LD_PRELOAD adapter (.so) for native GOG/Steam Psychonauts" OFF)
option(PSYCOOPDX_BUILD_MACOS_DYLIB "Build the 64-bit x86_64 macOS DYLD_INSERT_LIBRARIES adapter (.dylib) for native GOG Psychonauts.app" ${APPLE})

if (PSYCOOPDX_BUILD_LINUX_PRELOAD AND UNIX AND NOT APPLE)
    add_compile_options(-m32)
    add_link_options(-m32)
endif()

# Core platform-independent networking, sync, gamemode, and adapter interfaces
add_library(psycoopdx_core STATIC
    src/core/session.cpp
    src/mods/gamemode_manager.cpp
    src/net/lan_discovery.cpp
    src/net/network_manager.cpp
    src/net/udp_transport.cpp
    src/sync/sync_table.cpp
)
target_include_directories(psycoopdx_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (WIN32)
    target_compile_definitions(psycoopdx_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(psycoopdx_core PUBLIC ws2_32)
endif()

if (MSVC)
    target_compile_options(psycoopdx_core PRIVATE /W4)
else()
    target_compile_options(psycoopdx_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Phase 1 Windows & macOS (CrossOver/Whisky/Wine) x86 drop-in dinput8.dll proxy
if (PSYCOOPDX_BUILD_DLL)
    add_library(psycoopdx SHARED
        src/core/dll_main.cpp
        src/core/dinput8.def
    )
    set_target_properties(psycoopdx PROPERTIES OUTPUT_NAME "dinput8")
    target_link_libraries(psycoopdx PRIVATE psycoopdx_core user32 gdi32)
endif()

# Phase 1 Native Linux 32-bit LD_PRELOAD adapter (targets unstripped GOG/Steam ELF binary)
if (PSYCOOPDX_BUILD_LINUX_PRELOAD AND UNIX AND NOT APPLE)
    add_library(psycoopdx SHARED
        src/adapter/linux_preload_adapter.cpp
    )
    target_link_libraries(psycoopdx PRIVATE psycoopdx_core dl)
endif()

# Phase 1 Native macOS 64-bit x86_64 dylib adapter (targets unstripped 2021+ GOG Psychonauts.app)
if (PSYCOOPDX_BUILD_MACOS_DYLIB AND APPLE)
    add_library(psycoopdx SHARED
        src/adapter/macos_dylib_adapter.cpp
    )
    target_link_libraries(psycoopdx PRIVATE psycoopdx_core "-framework CoreFoundation" "-framework AppKit" objc)
endif()

# Standalone MIT UDP Matchmaking & NAT Hole-Punching Relay Server (#5)
add_executable(psycoop_relay tools/psycoop_relay.cpp)
target_link_libraries(psycoop_relay PRIVATE psycoopdx_core)

if (PSYCOOPDX_BUILD_TESTS)
    enable_testing()

    add_executable(test_sync_table tests/test_sync_table.cpp)
    target_link_libraries(test_sync_table PRIVATE psycoopdx_core)
    add_test(NAME test_sync_table COMMAND test_sync_table)

    add_executable(test_net_protocol tests/test_net_protocol.cpp)
    target_link_libraries(test_net_protocol PRIVATE psycoopdx_core)
    add_test(NAME test_net_protocol COMMAND test_net_protocol)

    add_executable(test_loopback_session tests/test_loopback_session.cpp)
    target_link_libraries(test_loopback_session PRIVATE psycoopdx_core)
    add_test(NAME test_loopback_session COMMAND test_loopback_session)

    add_executable(test_gamemode_and_resilience tests/test_gamemode_and_resilience.cpp)
    target_link_libraries(test_gamemode_and_resilience PRIVATE psycoopdx_core)
    add_test(NAME test_gamemode_and_resilience COMMAND test_gamemode_and_resilience)

    add_executable(test_discovery_and_entities tests/test_discovery_and_entities.cpp)
    target_link_libraries(test_discovery_and_entities PRIVATE psycoopdx_core)
    add_test(NAME test_discovery_and_entities COMMAND test_discovery_and_entities)

    add_executable(test_win32_scanner tests/test_win32_scanner.cpp)
    target_link_libraries(test_win32_scanner PRIVATE psycoopdx_core)
    add_test(NAME test_win32_scanner COMMAND test_win32_scanner)

    add_executable(test_relay_server tests/test_relay_server.cpp)
    target_link_libraries(test_relay_server PRIVATE psycoopdx_core)
    add_test(NAME test_relay_server COMMAND test_relay_server)

    add_executable(test_security tests/test_security.cpp)
    target_link_libraries(test_security PRIVATE psycoopdx_core)
    add_test(NAME test_security COMMAND test_security)
endif()
