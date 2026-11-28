# Portable modules, shared by every platform. Kept free of PC-only settings so
# the Pico 2 project can pull this directory in with add_subdirectory.

add_library(fortuna_framebuffer STATIC
    framebuffer/framebuffer.c
    framebuffer/primitives.c
    framebuffer/scroll.c
    framebuffer/blit.c
    framebuffer/slot_memory.c
    framebuffer/pointer.c
    framebuffer/palette.c)
target_include_directories(fortuna_framebuffer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(fortuna_framebuffer PUBLIC
    FORTUNA_BPP=${FORTUNA_BPP}
    FORTUNA_SLOT_BUDGET=${FORTUNA_SLOT_BUDGET}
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
    comm/image_commands.c
    comm/input_events.c
    comm/rx_queue.c)
target_include_directories(fortuna_comm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fortuna_comm PUBLIC fortuna_framebuffer fortuna_input fortuna_images)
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

# Fonts module: FVF format so far (the converter writes, task 7 loads).
add_library(fortuna_fonts STATIC
    fonts/fvf.c)
target_include_directories(fortuna_fonts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
fortuna_warnings(fortuna_fonts)
