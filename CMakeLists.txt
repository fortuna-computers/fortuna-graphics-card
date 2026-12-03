# PC-side build: a native toolchain builds the SDL and test emulators and the
# tests; the Emscripten toolchain (emcmake) builds the WebAssembly target.
# The Pico 2 is a separate Pico SDK project in platforms/pico2.
# Use the Makefile in this directory rather than calling CMake by hand.
cmake_minimum_required(VERSION 3.25)
project(fortuna C)

# compile_commands.json for clangd (the root symlink points at build/pc's).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/fortuna.cmake)
set(FORTUNA_SRC ${CMAKE_SOURCE_DIR}/src)
# Every target here is an emulator: uploads fit where they fit on a Pico 2
# (520 KB - 32 KB firmware - 150 KB framebuffer; see sysinfo_emulator.c).
set(FORTUNA_SLOT_BUDGET 346112 CACHE STRING "" FORCE)

# Host side only (client library and host tools), e.g. on the bench Pi,
# which has no SDL3: make host.
option(FORTUNA_HOST_ONLY "Build only the client library and host tools" OFF)
if (FORTUNA_HOST_ONLY)
    add_subdirectory(client)
    add_subdirectory(tools)
    return()
endif ()

add_subdirectory(src)
add_subdirectory(client)

if (EMSCRIPTEN)
    add_subdirectory(platforms/wasm)
else ()
    enable_testing()
    # The SDL emulator; OFF where SDL3 isn't installed (the web site's CI
    # build, .github/workflows/pages.yml).
    option(FORTUNA_SDL "Build the SDL visual emulator (needs SDL3)" ON)
    if (FORTUNA_SDL)
        add_subdirectory(platforms/sdl)
    endif ()
    add_subdirectory(platforms/test)
    add_subdirectory(tools)
    add_subdirectory(tests)
endif ()
