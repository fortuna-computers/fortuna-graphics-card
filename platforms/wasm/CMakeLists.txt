add_executable(fortuna main.c page_glue.c
    ${FORTUNA_SRC}/output/wasm/output_wasm.c
    ${FORTUNA_SRC}/output/emulator/edid_emulator.c
    ${FORTUNA_SRC}/input/wasm/input_wasm.c
    ${FORTUNA_SRC}/comm/direct/comm_direct.c
    ${FORTUNA_SRC}/comm/wasm/comm_wasm.c
    ${FORTUNA_SRC}/sysinfo/emulator/sysinfo_emulator.c
    ${FORTUNA_SRC}/config/wasm/config_storage_wasm.c)
target_include_directories(fortuna PRIVATE ${FORTUNA_SRC})
target_link_libraries(fortuna PRIVATE fortuna_framebuffer fortuna_comm fortuna_terminal fortuna_client)
fortuna_warnings(fortuna)
set_target_properties(fortuna PROPERTIES SUFFIX ".html")
target_link_options(fortuna PRIVATE
    --shell-file ${CMAKE_CURRENT_SOURCE_DIR}/shell.html
    -sALLOW_MEMORY_GROWTH=1
    # The page's command dropdown calls the client-library builders: each
    # command it offers adds its fc_* builder here.
    -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_fc_info,_fc_mode_switch,_fc_aspect_ratio,_fc_screenshot_start,_fc_screenshot_next,_fc_clear,_fc_pixel,_fc_pixels,_fc_pixels_colored,_fc_line,_fc_polyline,_fc_circle,_fc_rect,_fc_dotted_line,_fc_dotted_rect,_fc_bevel_rect,_fc_swap,_fc_scroll,_fc_motion_events,_fc_set_target,_fc_destroy_window,_fc_configure_window,_fc_set_focus,_fc_define_zone_set,_fc_window_zone_set,_fc_set_background,_fc_set_clip,_fc_double_buffer,_fc_swap_window,_fc_frame_events,_page_create_window,_page_set_insets,_fc_pointer,_fc_defragment,_fc_echo,_fc_demo,_fc_upload_image,_fc_delete_image,_fc_upload_font,_fc_delete_font,_fc_text,_fc_show_fps,_fc_image,_page_image_advanced,_fc_raw_pixels
    -sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString)
set_property(TARGET fortuna APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shell.html)
# The page's shared script (the transfer, mouse, keyboard), next to the page.
configure_file(card.js ${CMAKE_CURRENT_BINARY_DIR}/card.js COPYONLY)
