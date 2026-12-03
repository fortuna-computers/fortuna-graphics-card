# PC / host tools.

# The skeleton's test picture as commands; tests/test_skeleton uses it too.
add_library(fortuna_picture STATIC fortuna-host/picture.c fortuna-host/gui_picture.c)
target_include_directories(fortuna_picture PUBLIC fortuna-host)
target_link_libraries(fortuna_picture PUBLIC fortuna_client)
fortuna_warnings(fortuna_picture)

# fortuna-host: runs the skeleton sequence against the card, over TCP (the
# visual emulator) or SPI (Linux spidev, the bench Pi). POSIX only for now.
if (UNIX)
    add_executable(fortuna-host
        fortuna-host/main.c
        fortuna-host/link_spi.c
        fortuna-host/link_tcp.c
        fortuna-host/skeleton.c
        fortuna-host/animation.c
        fortuna-host/playground.c)
    target_link_libraries(fortuna-host PRIVATE fortuna_client fortuna_picture)
    fortuna_warnings(fortuna-host)

    # fortuna-term: a shell on a pty, connected to the card's UART (task 12.4).
    add_library(fortuna_size_filter STATIC fortuna-term/size_filter.c)
    target_include_directories(fortuna_size_filter PUBLIC fortuna-term)
    fortuna_warnings(fortuna_size_filter)
    add_executable(fortuna-term fortuna-term/main.c)
    target_link_libraries(fortuna-term PRIVATE fortuna_size_filter util)
    fortuna_warnings(fortuna-term)
endif ()

# fvb-convert: PNG/JPG/BMP to FVB (task 12.1). Needs the shared modules, so
# not in the host-only build.
if (TARGET fortuna_images)
    add_library(fvb_convert STATIC
        fvb-convert/convert.c
        fvb-convert/palette_file.c)
    target_include_directories(fvb_convert PUBLIC fvb-convert)
    target_link_libraries(fvb_convert PUBLIC fortuna_framebuffer fortuna_images)
    fortuna_warnings(fvb_convert)

    # Vendored code is compiled without our warning flags.
    add_library(stb_image_converter STATIC fvb-convert/stb_image.c)
    target_include_directories(stb_image_converter PUBLIC ${CMAKE_SOURCE_DIR}/third_party/stb)

    add_executable(fvb-convert fvb-convert/main.c)
    target_link_libraries(fvb-convert PRIVATE fvb_convert stb_image_converter)
    fortuna_warnings(fvb-convert)
endif ()

# fvf-convert: PNG character sheet + text description to FVF (task 12.2).
if (TARGET fortuna_fvf)
    add_library(fvf_convert STATIC
        fvf-convert/c_source.c
        fvf-convert/description.c
        fvf-convert/sheet.c)
    target_include_directories(fvf_convert PUBLIC fvf-convert)
    target_link_libraries(fvf_convert PUBLIC fortuna_fvf)
    fortuna_warnings(fvf_convert)

    add_executable(fvf-convert fvf-convert/main.c)
    target_link_libraries(fvf-convert PRIVATE fvf_convert stb_image_converter)
    fortuna_warnings(fvf-convert)
endif ()

# xkb-convert: Linux XKB layouts to the built-in layout tables (task 12.3).
# Only built where libxkbcommon is installed; its output is checked in
# (src/input/layouts/), so no other build needs it.
if (TARGET fortuna_input AND NOT EMSCRIPTEN)
    find_package(PkgConfig QUIET)
    if (PkgConfig_FOUND)
        pkg_check_modules(XKBCOMMON IMPORTED_TARGET xkbcommon>=1.6)
    endif ()
    if (XKBCOMMON_FOUND)
        add_executable(xkb-convert
            xkb-convert/main.c
            xkb-convert/xkb_layout.c
            xkb-convert/compose.c
            ${CMAKE_SOURCE_DIR}/src/input/layout.c)
        target_include_directories(xkb-convert PRIVATE ${CMAKE_SOURCE_DIR}/src)
        target_link_libraries(xkb-convert PRIVATE PkgConfig::XKBCOMMON)
        fortuna_warnings(xkb-convert)
    else ()
        message(STATUS "libxkbcommon not found: xkb-convert not built")
    endif ()
endif ()

# site-api: the web site's API reference page (site/api.html), drawn from the
# demo's API tables on the test emulator (task 13.6).
if (TARGET fortuna_test_emulator)
    add_executable(site-api site-api/main.c)
    target_link_libraries(site-api PRIVATE fortuna_test_emulator stb_image_write)
    fortuna_warnings(site-api)
endif ()
