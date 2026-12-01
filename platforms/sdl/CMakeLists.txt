find_package(SDL3 REQUIRED CONFIG)

add_executable(fortuna-sdl main.c
    ${FORTUNA_SRC}/output/sdl/output_sdl.c
    ${FORTUNA_SRC}/output/emulator/edid_emulator.c
    ${FORTUNA_SRC}/input/sdl/input_sdl.c
    ${FORTUNA_SRC}/comm/sdl/comm_sdl.c
    ${FORTUNA_SRC}/sysinfo/emulator/sysinfo_emulator.c
    ${FORTUNA_SRC}/config/file/config_storage_file.c)
target_include_directories(fortuna-sdl PRIVATE ${FORTUNA_SRC} ${FORTUNA_SRC}/comm/sdl
    ${FORTUNA_SRC}/output/sdl)
target_link_libraries(fortuna-sdl PRIVATE fortuna_framebuffer fortuna_comm fortuna_terminal SDL3::SDL3
    stb_image_write)   # screenshots; the target is in platforms/test
if (WIN32)
    target_link_libraries(fortuna-sdl PRIVATE ws2_32)   # Winsock
endif ()
fortuna_warnings(fortuna-sdl)
