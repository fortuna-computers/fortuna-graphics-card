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
    comm/rx_queue.c)
target_include_directories(fortuna_comm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_comm PUBLIC fortuna_framebuffer fortuna_input fortuna_images
    fortuna_fonts fortuna_demo)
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
    demo/menu_proposals.c
    demo/page_plasma.c
    demo/page_balls.c
    demo/page_copper.c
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
    demo/api_card.c)
target_include_directories(fortuna_demo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_demo PUBLIC fortuna_framebuffer fortuna_input fortuna_images
    fortuna_fonts fortuna_client m)
fortuna_warnings(fortuna_demo)
