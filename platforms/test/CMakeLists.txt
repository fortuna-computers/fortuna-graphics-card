# Test emulator: headless and single-threaded. It has no main; each test
# executable links this library and drives it directly.

add_library(fortuna_test_emulator STATIC
    ${FORTUNA_SRC}/output/test/output_test.c
    ${FORTUNA_SRC}/input/test/input_test.c
    ${FORTUNA_SRC}/comm/direct/comm_direct.c
    ${FORTUNA_SRC}/comm/test/comm_test.c
    ${FORTUNA_SRC}/sysinfo/emulator/sysinfo_emulator.c)
target_include_directories(fortuna_test_emulator PUBLIC
    ${FORTUNA_SRC} ${FORTUNA_SRC}/output/test ${FORTUNA_SRC}/comm/test)
target_link_libraries(fortuna_test_emulator PUBLIC fortuna_framebuffer fortuna_comm fortuna_terminal PRIVATE stb_image_write)
fortuna_warnings(fortuna_test_emulator)

# Vendored code is compiled without our warning flags.
add_library(stb_image_write STATIC ${FORTUNA_SRC}/output/test/stb_image_write.c)
target_include_directories(stb_image_write PUBLIC ${CMAKE_SOURCE_DIR}/third_party/stb)
