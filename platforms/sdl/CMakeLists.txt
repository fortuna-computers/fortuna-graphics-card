find_package(SDL3 REQUIRED CONFIG)

add_executable(fortuna-sdl main.c ${FORTUNA_SRC}/output/sdl/output_sdl.c)
target_include_directories(fortuna-sdl PRIVATE ${FORTUNA_SRC})
target_link_libraries(fortuna-sdl PRIVATE fortuna_skeleton fortuna_framebuffer SDL3::SDL3)
fortuna_warnings(fortuna-sdl)
