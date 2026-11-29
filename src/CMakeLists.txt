# Portable modules, shared by every platform. Kept free of PC-only settings so
# the Pico 2 project can pull this directory in with add_subdirectory.

# Font data and lookup with no framebuffer dependency (the framebuffer's FPS
# overlay draws with it): the FVF format (shared with the converter), the
# in-memory font, UTF-8 decoding and the generated built-in fonts.
add_library(fortuna_fvf STATIC fonts/fvf.c)
target_include_directories(fortuna_fvf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
fortuna_warnings(fortuna_fvf)

add_library(fortuna_glyphs STATIC
    fonts/font.c
    fonts/utf8.c
    fonts/builtin/fortuna.c
    fonts/builtin/toshiba.c
    fonts/builtin/vga.c
    fonts/builtin/ibm.c)
target_include_directories(fortuna_glyphs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
fortuna_warnings(fortuna_glyphs)

add_library(fortuna_framebuffer STATIC
    framebuffer/framebuffer.c
    framebuffer/fps.c
    framebuffer/primitives.c
    framebuffer/scroll.c
    framebuffer/blit.c
    framebuffer/slot_memory.c
    framebuffer/pointer.c
    framebuffer/palette.c)
target_include_directories(fortuna_framebuffer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_framebuffer PUBLIC fortuna_glyphs)
target_compile_definitions(fortuna_framebuffer PUBLIC
    FORTUNA_BPP=${FORTUNA_BPP}
    FORTUNA_SLOT_BUDGET=${FORTUNA_SLOT_BUDGET}
    FORTUNA_HEAP_RESERVE=${FORTUNA_HEAP_RESERVE}
    FORTUNA_WORK_COUNTERS=$<BOOL:${FORTUNA_WORK_COUNTERS}>)
fortuna_warnings(fortuna_framebuffer)

# Shared part of the input module: pointer movement, keyboard state, layouts
# and the event queue from Core 1 to Core 0. The platform part
# (src/input/<platform>/) is added by each target.
add_library(fortuna_input STATIC
    input/input_core.c
    input/layout.c
    input/layout_us.c)
target_include_directories(fortuna_input PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_input PUBLIC fortuna_framebuffer)
fortuna_warnings(fortuna_input)

# Shared part of the communication module. An object library, so its objects
# land in each consumer next to the platform transport and sysinfo they call.
add_library(fortuna_comm OBJECT
    comm/comm_core.c
    comm/commands.c
    comm/dispatch.c
    comm/draw_commands.c
    comm/events.c
    comm/font_commands.c
    comm/image_commands.c
    comm/input_events.c
    comm/rx_queue.c
    comm/terminal_mode.c
    comm/uart_queue.c)
target_include_directories(fortuna_comm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_comm PUBLIC fortuna_framebuffer fortuna_input fortuna_images
    fortuna_fonts fortuna_demo fortuna_terminal)
target_compile_definitions(fortuna_comm PUBLIC
    FORTUNA_SPI_QUEUE_SIZE=${FORTUNA_SPI_QUEUE_SIZE}
    FORTUNA_EVENT_QUEUE_SIZE=${FORTUNA_EVENT_QUEUE_SIZE})
fortuna_warnings(fortuna_comm)


# Images module: FVB format (shared with the converter), image slots, drawing.
add_library(fortuna_images STATIC
    images/fvb.c
    images/images.c)
target_include_directories(fortuna_images PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_images PUBLIC fortuna_framebuffer)
fortuna_warnings(fortuna_images)

# Fonts module: font slots, FVF upload, text drawing.
add_library(fortuna_fonts STATIC
    fonts/fonts.c
    fonts/text.c)
target_include_directories(fortuna_fonts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_fonts PUBLIC fortuna_framebuffer fortuna_fvf)
fortuna_warnings(fortuna_fonts)

# Demo (0xF0): showcase and API reference drawn by the card itself. It calls
# the client library to show the bytes of each example command.
add_library(fortuna_demo STATIC
    demo/demo.c
    demo/gfx.c
    demo/api_doc.c
    demo/api_art.c
    demo/art/paintings.c
    demo/page_menu.c
    demo/page_plasma.c
    demo/page_balls.c
    demo/page_game.c
    demo/page_palette.c
    demo/page_text.c
    demo/page_paintings.c
    demo/page_solids.c
    demo/page_terrain.c
    demo/api_index.c
    demo/api_setup.c
    demo/api_drawing.c
    demo/api_text_images.c
    demo/api_uploads.c
    demo/api_screen.c
    demo/api_card.c
    demo/api_events.c)
target_include_directories(fortuna_demo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_demo PUBLIC fortuna_framebuffer fortuna_input fortuna_images
    fortuna_fonts fortuna_client m)
fortuna_warnings(fortuna_demo)

# libvterm (third_party/libvterm, unmodified): the VT220/xterm state machine
# and screen layer behind the terminal. Vendored code: no warning flags of
# ours, and the C99 it was written for.
set(LIBVTERM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/libvterm)
add_library(vterm STATIC
    ${LIBVTERM_DIR}/src/encoding.c
    ${LIBVTERM_DIR}/src/keyboard.c
    ${LIBVTERM_DIR}/src/mouse.c
    ${LIBVTERM_DIR}/src/parser.c
    ${LIBVTERM_DIR}/src/pen.c
    ${LIBVTERM_DIR}/src/screen.c
    ${LIBVTERM_DIR}/src/state.c
    ${LIBVTERM_DIR}/src/unicode.c
    ${LIBVTERM_DIR}/src/vterm.c)
target_include_directories(vterm SYSTEM PUBLIC ${LIBVTERM_DIR}/include)
set_target_properties(vterm PROPERTIES C_STANDARD 99)

# One character per cell instead of six (base + combining characters): the
# terminal draws only the first, and it cuts what libvterm allocates for 91x34
# from 236 KB to 110 KB. The vendored files stay untouched: a patched copy
# of vterm.h is generated here and found first, by libvterm's sources
# ("vterm.h" isn't next to them) and ours alike (doc/DECISIONS.md).
file(READ ${LIBVTERM_DIR}/include/vterm.h LIBVTERM_HEADER)
string(REPLACE "#define VTERM_MAX_CHARS_PER_CELL 6" "#define VTERM_MAX_CHARS_PER_CELL 1"
       LIBVTERM_PATCHED "${LIBVTERM_HEADER}")
if (LIBVTERM_PATCHED STREQUAL LIBVTERM_HEADER)
    message(FATAL_ERROR "libvterm: '#define VTERM_MAX_CHARS_PER_CELL 6' not found in vterm.h "
                        "(libvterm updated?): see src/CMakeLists.txt")
endif ()
# Written beside, then copied only when it differs, so a reconfigure doesn't
# rebuild everything that includes it.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/vterm.h.patched "${LIBVTERM_PATCHED}")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/vterm.h.patched
               ${CMAKE_CURRENT_BINARY_DIR}/vterm_include/vterm.h COPYONLY)
target_include_directories(vterm SYSTEM BEFORE PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/vterm_include)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${LIBVTERM_DIR}/include/vterm.h)

# Terminal module (doc/modules/terminal.md): libvterm drawn into the
# framebuffer, keys turned into what xterm would send.
add_library(fortuna_terminal STATIC
    terminal/terminal.c
    terminal/cell.c
    terminal/colors.c
    terminal/keys.c
    terminal/setup.c)
target_include_directories(fortuna_terminal PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_terminal PUBLIC fortuna_framebuffer fortuna_input fortuna_fonts vterm)
fortuna_warnings(fortuna_terminal)
