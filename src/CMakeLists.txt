# Portable modules, shared by every platform. Kept free of PC-only settings so
# the Pico 2 project can pull this directory in with add_subdirectory.

add_library(fortuna_framebuffer STATIC
    framebuffer/framebuffer.c
    framebuffer/primitives.c
    framebuffer/palette.c)
target_include_directories(fortuna_framebuffer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(fortuna_framebuffer PUBLIC FORTUNA_BPP=${FORTUNA_BPP})
fortuna_warnings(fortuna_framebuffer)

add_library(fortuna_skeleton STATIC skeleton/skeleton.c)
target_link_libraries(fortuna_skeleton PUBLIC fortuna_framebuffer)
fortuna_warnings(fortuna_skeleton)
