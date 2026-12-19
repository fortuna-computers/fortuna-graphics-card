// Every client-library function the API reference documents (api_*.c).
#pragma once

#include "api_doc.h"

// Setup (api_setup.c)
extern const ApiFunc api_fc_info, api_fc_mode_switch, api_fc_aspect_ratio;
// Drawing (api_drawing.c)
extern const ApiFunc api_fc_clear, api_fc_pixel, api_fc_pixels, api_fc_pixels_colored,
    api_fc_line, api_fc_polyline, api_fc_circle, api_fc_rect, api_fc_dotted_line,
    api_fc_dotted_rect, api_fc_bevel_rect;
// Text & images (api_text_images.c)
extern const ApiFunc api_fc_text, api_fc_image, api_fc_image_advanced, api_fc_raw_pixels;
// Uploads (api_uploads.c)
extern const ApiFunc api_fc_upload_image, api_fc_upload_font, api_fc_delete_image,
    api_fc_delete_font;
// Screen (api_screen.c)
extern const ApiFunc api_fc_swap, api_fc_show_fps, api_fc_scroll, api_fc_double_buffer,
    api_fc_swap_window, api_fc_frame_events;
// Card (api_card.c)
extern const ApiFunc api_fc_motion_events, api_fc_pointer, api_fc_defragment, api_fc_echo,
    api_fc_screenshot_start, api_fc_screenshot_next, api_fc_demo;
// Events (api_events.c)
extern const ApiFunc api_fc_parser_feed, api_ev_keyboard, api_ev_mouse_button,
    api_ev_mouse_motion, api_ev_info, api_ev_echo, api_ev_screenshot, api_ev_frame_shown;
// Windows (api_windows.c)
extern const ApiFunc api_fc_create_window, api_fc_destroy_window, api_fc_configure_window,
    api_fc_set_focus, api_fc_set_target, api_fc_set_insets, api_fc_define_zone_set,
    api_fc_window_zone_set, api_fc_set_background, api_fc_set_clip;
// Window events (api_window_events.c)
extern const ApiFunc api_ev_expose, api_ev_configured, api_ev_resize_requested,
    api_ev_frame_button, api_ev_focus_changed;
// Guides (api_guides.c): pages of their own (draw_page).
extern const ApiFunc api_guide_first_window, api_guide_window_manager;
// Hardware (api_connector.c): not a function, so only name, command and
// explain are set (for the index); its page is drawn by api_connector_draw.
extern const ApiFunc api_hw_connector;
void api_connector_draw(Framebuffer *fb);
