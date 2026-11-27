# PC-side build: a native toolchain builds the SDL and test emulators and the
# tests; the Emscripten toolchain (emcmake) builds the WebAssembly target.
# The Pico 2 will be a separate Pico SDK project in platforms/pico2.
# Use the Makefile in this directory rather than calling CMake by hand.
cmake_minimum_required(VERSION 3.25)
project(fortuna C)

include(cmake/fortuna.cmake)
set(FORTUNA_SRC ${CMAKE_SOURCE_DIR}/src)

add_subdirectory(src)

if (EMSCRIPTEN)
    add_subdirectory(platforms/wasm)
else ()
    enable_testing()
    add_subdirectory(platforms/sdl)
    add_subdirectory(platforms/test)
    add_subdirectory(tests)
endif ()
