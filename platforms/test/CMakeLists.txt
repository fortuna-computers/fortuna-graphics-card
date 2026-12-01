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
# The settings storage compiles into each test executable: config.c (in
# fortuna_config, late on the link line) calls it, and nothing else would
# pull it out of the test emulator's archive.
# Compiled into each test, not the library: called only from libraries
# linked after it (the demo's Monitor page, the terminal's settings).
target_sources(fortuna_test_emulator INTERFACE ${FORTUNA_SRC}/config/test/config_storage_test.c
    ${FORTUNA_SRC}/output/emulator/edid_emulator.c)
target_include_directories(fortuna_test_emulator PUBLIC ${FORTUNA_SRC}/config/test)

# Vendored code is compiled without our warning flags.
add_library(stb_image_write STATIC ${FORTUNA_SRC}/output/test/stb_image_write.c)
target_include_directories(stb_image_write PUBLIC ${CMAKE_SOURCE_DIR}/third_party/stb)
