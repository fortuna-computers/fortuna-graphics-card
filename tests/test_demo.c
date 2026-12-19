// Demo (0xF0, task 11.2) on the test emulator: starting it, the host locked
// out, the menu and the API pages as reference images, and moving between
// them with the keyboard and the mouse; the GUI page's built-in host.
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm_test.h"
#include "config_storage_test.h"
#include "demo/demo.h"
#include "demo/pages.h"
#include "fortuna_client.h"
#include "framebuffer/band.h"
#include "gui/windows.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/emulator/edid_emulator.h"
#include "output/output.h"
#include "output_test.h"

#include <stdio.h>
#include <string.h>

enum {
    KEY_1 = 0x1E,
    KEY_4 = 0x21,
    KEY_5 = 0x22,
    KEY_6 = 0x23,
    KEY_N = 0x11,
    KEY_P = 0x13,
    KEY_X = 0x1B,
    KEY_B = 0x05,
    KEY_M = 0x10,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_LEFT_SHIFT = 0xE1,
    KEY_LEFT_CTRL = 0xE0,
    KEY_LEFT_ALT = 0xE2,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_TAB = 0x2B,
    KEY_PAGE_DOWN = 0x4E,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
};

static Framebuffer fb;

static void start_card(void)
{
    demo_stop();
    fb_free(&fb);
    CHECK(fb_set_mode(&fb, FB_RES_640X480, false));
    CHECK(output_start(&fb));
    CHECK(input_start(&fb));
    CHECK(comm_init(&fb));
}

// Core 0 then Core 1, n times: one demo frame and one VSync each.
static void run_frames(int n)
{
    for (int i = 0; i < n; i++) {
        comm_poll();
        output_frame();
    }
}

static void send(const uint8_t *bytes, int n, uint8_t *rx)
{
    comm_test_transfer(bytes, rx, (size_t)n);
}

static void start_demo(void)
{
    uint8_t cmd[1];
    send(cmd, fc_demo(cmd, sizeof cmd), nullptr);
    run_frames(3);
}

static void key(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    run_frames(3);
}

// The screen as shown (with double buffering, not the buffer being drawn).
static bool shown_matches(const char *name)
{
    Framebuffer view = {};
    if (!fb_init(&view, fb.width, fb.height))
        return false;
    memcpy(view.pixels, fb_shown(&fb), (size_t)fb.stride * fb.height);
    bool ok = reference_match(&view, name);
    fb_free(&view);
    return ok;
}

static void click(void)
{
    input_mouse_report(0, 0, 0, 1 << INPUT_BUTTON_LEFT);
    input_mouse_report(0, 0, 0, 0);
    run_frames(3);
}

static void click_at(int x, int y)
{
    input_mouse_report((int16_t)(x - fb.pointer.x), (int16_t)(y - fb.pointer.y), 0, 0);
    click();
}

static void key_with(uint8_t modifier, uint8_t hid)
{
    input_key(modifier, true);
    key(hid);
    input_key(modifier, false);
}

static bool on_menu(void)
{
    return fb.resolution == FB_RES_640X480 && fb_is_double(&fb);
}

static bool on_api_page(void)
{
    return fb.resolution == FB_RES_640X480 && !fb_is_double(&fb);
}

static void test_wire(void)
{
    uint8_t buf[2];
    CHECK(fc_demo(buf, sizeof buf) == 1 && buf[0] == 0xF0);
    CHECK(fc_demo(buf, 0) == -1);
}

// Bytes after 0xF0, in the same transfer or later ones, are never run, and
// the card sends nothing back: no info answer, no key events.
static void test_host_locked_out(void)
{
    start_card();
    CHECK(!demo_running());
    uint8_t tx[8];
    int n = fc_demo(tx, sizeof tx);
    n += fc_mode_switch(tx + n, sizeof tx - (size_t)n, FC_MODE_SINGLE, FC_RESOLUTION_320X240);
    send(tx, n, nullptr);
    CHECK(demo_running());
    run_frames(3);
    CHECK(on_menu());

    input_keyboard_connected(true);
    input_key(KEY_UP, true);
    input_key(KEY_UP, false);
    uint8_t info[1], rx[32];
    send(info, fc_info(info, sizeof info), nullptr);
    run_frames(2);
    uint8_t idle[32];
    memset(idle, 0xFF, sizeof idle);
    send(idle, sizeof idle, rx);
    bool quiet = true;
    for (size_t i = 0; i < sizeof rx; i++)
        quiet = quiet && rx[i] == 0xFF;
    CHECK(quiet);
}

static void test_menu_picture(void)
{
    start_card();
    start_demo();
    run_frames(30);
    CHECK(on_menu());
    CHECK(shown_matches("demo_menu"));
}

static void test_keyboard_navigation(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);

    key(KEY_DOWN);   // from the last item (API reference) round to the first
    key(KEY_ENTER);
    CHECK(fb.resolution == FB_RES_320X240 && fb_is_double(&fb));   // the plasma
    key(KEY_ESCAPE);
    CHECK(on_menu());

    key(KEY_UP);     // back to the API reference: its main page
    key(KEY_ENTER);
    run_frames(2);
    CHECK(shown_matches("demo_api_index"));
    key(KEY_ENTER);  // the first section, Setup
    run_frames(2);
    CHECK(shown_matches("demo_api_section_00"));
    key(KEY_ENTER);  // its first function
    CHECK(on_api_page());
    CHECK(shown_matches("demo_api_00"));

    int pages = api_page_count();
    CHECK(pages == 61);
    for (int i = 0; i < pages; i++)   // to the last page, and one more: it stays
        key(KEY_PAGE_DOWN);
    CHECK(on_api_page());
    CHECK(shown_matches("demo_api_60"));   // the connector
    key(KEY_ESCAPE);      // up to its section, Hardware
    run_frames(2);
    CHECK(shown_matches("demo_api_section_10"));
    key(KEY_LEFT);        // the section before, Guides: its first entry
    key(KEY_DOWN);        // the second, the window manager
    key(KEY_ENTER);
    CHECK(on_api_page());
    CHECK(shown_matches("demo_api_59"));
    key(KEY_ESCAPE);      // Guides, with that entry selected
    run_frames(2);
    CHECK(shown_matches("demo_api_section_wm"));
    key(KEY_ESCAPE);      // the main page, on the Guides tile
    run_frames(2);
    CHECK(shown_matches("demo_api_index_guides"));
    key(KEY_ESCAPE);      // the menu
    run_frames(2);
    CHECK(on_menu());

    key(KEY_6);           // number keys open a section directly; the main
    run_frames(2);        // page still shows the last tile chosen
    CHECK(shown_matches("demo_api_index_guides"));
}

// A selection deep in one section must not carry over to another chosen on
// the main page (it crashed the Pico: an entry past the section's end).
static void test_selection_stays_with_its_section(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    key(KEY_ENTER);       // the API reference (the menu starts on it)
    key(KEY_RIGHT);       // the Drawing tile
    key(KEY_ENTER);
    for (int i = 0; i < 7; i++)   // its last entry, fc_rect
        key(KEY_DOWN);
    key(KEY_ESCAPE);      // the main page, on Drawing
    key(KEY_DOWN);
    key(KEY_DOWN);
    key(KEY_DOWN);        // the Hardware tile: one entry
    key(KEY_ENTER);
    run_frames(2);
    CHECK(shown_matches("demo_api_section_10"));
    key(KEY_ESCAPE);      // back to Drawing by the arrows: from its first entry
    key(KEY_UP);
    key(KEY_UP);
    key(KEY_UP);
    key(KEY_ENTER);
    run_frames(2);
    CHECK(shown_matches("demo_api_section_01"));
}

static void test_mouse_navigation(void)
{
    start_card();
    start_demo();
    input_mouse_connected(true);
    // The pointer starts in the middle; the API reference item is the sixth
    // on the right.
    input_mouse_report(150, 148, 0, 0);
    click();
    run_frames(2);
    CHECK(shown_matches("demo_api_index"));

    click_at(320, 90);    // the Drawing tile
    run_frames(2);
    CHECK(shown_matches("demo_api_section_01"));
    click_at(100, 174);   // fc_line, its fifth row (28 px rows: 11 entries)
    CHECK(on_api_page());
    CHECK(shown_matches("demo_api_07"));

    // The middle of the footer goes up a level, each time.
    click_at(320, 472);
    run_frames(2);
    CHECK(shown_matches("demo_api_section_line"));
    click_at(560, 472);   // the footer's right third: the next section
    run_frames(2);
    CHECK(shown_matches("demo_api_section_02"));
    click_at(320, 472);
    run_frames(2);
    CHECK(shown_matches("demo_api_index_text"));
    click_at(320, 472);   // and from the main page, the menu
    CHECK(on_menu());
}

// Every page of every section, as reference images after 240 frames (the
// text page has typed itself out by then), and in the mode it asks for. The
// bouncing balls have no reference image: their chaotic float simulation
// came out differently on the PC and the bench Pi (Andre's choice: just a
// demo page).
static void test_every_page(void)
{
    static const struct {
        const DemoPage *page;
        const char *reference;
    } sections[][4] = {
        {
            { &page_plasma, "demo_plasma" },
            { &page_balls, nullptr },
            { &page_game, "demo_game" },
        },
        {
            { &page_palette, "demo_palette" },
            { &page_text, "demo_text" },
            { &page_great_wave, "demo_great_wave" },
            { &page_american_gothic, "demo_american_gothic" },
        },
        {
            { &page_solids, "demo_solids" },
            { &page_terrain, "demo_terrain" },
        },
        {
            { &page_gui, "demo_gui" },
        },
        {
            { &page_edid, "demo_edid" },
        },
    };
    start_card();
    start_demo();
    input_keyboard_connected(true);
    for (int s = 0; s < 5; s++) {
        key((uint8_t)(KEY_1 + s));
        for (int p = 0; p < 4 && sections[s][p].page != nullptr; p++) {
            const DemoPage *page = sections[s][p].page;
            if (p > 0)
                key(KEY_PAGE_DOWN);
            run_frames(240);
            CHECK(fb.resolution == page->resolution);
            CHECK(fb_is_double(&fb) == page->double_buffer);
            if (sections[s][p].reference != nullptr)
                CHECK(shown_matches(sections[s][p].reference));
        }
        key(KEY_ESCAPE);
        CHECK(on_menu());
    }
    // The API reference: every section's page, then every function's.
    key(KEY_6);
    key(KEY_ENTER);
    for (int sec = 0; sec < 11; sec++) {
        if (sec > 0)
            key(KEY_RIGHT);
        run_frames(2);
        char name[32];
        snprintf(name, sizeof name, "demo_api_section_%02d", sec);
        CHECK(shown_matches(name));
    }
    key(KEY_RIGHT);       // round to the first, Setup
    key(KEY_ENTER);
    for (int p = 0; p < api_page_count(); p++) {
        if (p > 0)
            key(KEY_PAGE_DOWN);
        char name[32];
        snprintf(name, sizeof name, "demo_api_%02d", p);
        CHECK(on_api_page());
        CHECK(shown_matches(name));
    }
}

// The Monitor page when the monitor didn't answer for EDID (the page with
// the emulators' made-up monitor is in test_every_page).
static void test_edid_no_answer(void)
{
    edid_emulator_set_answers(false);
    start_card();
    start_demo();
    input_keyboard_connected(true);
    key(KEY_5);
    run_frames(2);
    CHECK(fb.resolution == FB_RES_640X480 && !fb_is_double(&fb));
    CHECK(shown_matches("demo_edid_none"));
    edid_emulator_set_answers(true);
}

// Tab on the menu (task 14.6) switches the monitor between 4:3 and 16:9
// (the menu pillarboxed), without saving anything.
static void test_tab_aspect(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    int writes = config_storage_test_writes();
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    key(KEY_TAB);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    CHECK(on_menu() && fb.width == 640);
    key(KEY_TAB);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    CHECK(config_storage_test_writes() == writes);
}

// The GUI page is a built-in host (task 17.2): it puts the card in GUI mode
// through the dispatcher and reads the root's Expose itself, so the SPI
// side sees no events; leaving the page leaves GUI mode.
static void test_gui(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    key(KEY_4);
    run_frames(2);
    CHECK(fb.resolution == FB_RES_640X480 && !fb_is_double(&fb));
    CHECK(gui_active());
    CHECK(!comm_irq());
    uint8_t idle[16], rx[16];
    memset(idle, 0xFF, sizeof idle);
    send(idle, sizeof idle, rx);
    CHECK(rx[0] == 0xFF && rx[15] == 0xFF);
    // The desktop: the menu bar, the dotted dark green desktop.
    CHECK(fb_get_pixel(&fb, 2, 2) == 15);
    CHECK(fb_get_pixel(&fb, 2, 30) == 2 && fb_get_pixel(&fb, 4, 24) == 4);

    // Task 17.3: N opens a window, P a popup (above every window), X closes
    // the newest; what it uncovers is repainted. Task 17.5: the card places
    // the windows, cascading: window 1 at 24,24, window 2 at 48,48.
    key(KEY_N);
    key(KEY_P);
    key(KEY_N);
    CHECK(fb_get_pixel(&fb, 30, 30) == 15);    // window 1's title bar (its frame), not focused
    CHECK(fb_get_pixel(&fb, 60, 55) == 1);     // window 2's, over window 1, focused
    CHECK(fb_get_pixel(&fb, 570, 125) == 14);  // the popup
    CHECK(fb_get_pixel(&fb, 250, 200) == 12);  // window 2's disc
    CHECK(shown_matches("demo_gui_windows"));
    // Closing repaints about what the window uncovered (260x160), not the
    // whole desktop: the screen is shown while drawn, so a full repaint
    // made it blink. Task 17.7: X closes the focused window; the card gives
    // the focus to window 1 (its title bar turns navy).
    uint64_t drawn = fb.pixels_drawn;
    key(KEY_X);
    CHECK(fb.pixels_drawn - drawn < 3 * 260 * 160);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1);
    CHECK(fb_get_pixel(&fb, 250, 160) == 5);   // window 1's disc, repainted
    CHECK(fb_get_pixel(&fb, 301, 201) == 2);   // the desktop
    CHECK(fb_get_pixel(&fb, 570, 125) == 14);

    // Task 17.4: B takes the focused window's frame off (set insets),
    // and puts it back; the WM and the app repaint the parts exposed.
    key(KEY_B);
    CHECK(fb_get_pixel(&fb, 30, 30) == 15);    // client area now, white
    CHECK(fb_get_pixel(&fb, 250, 160) == 5);
    key(KEY_B);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1);
    CHECK(fb_get_pixel(&fb, 25, 25) == 15);    // the bevel's highlight
    CHECK(rx[0] == 0xFF);

    // Task 17.6: the arrows move the focused window (window 1, at 24,24,
    // 260x160) with configure. The card copies its pixels, so only the
    // desktop strip it uncovers is repainted. Shift moves 1 px; a held
    // arrow repeats. M maximizes it below the menu bar, M again restores.
    drawn = fb.pixels_drawn;
    key(KEY_RIGHT);
    // The copy (each pixel counts), the 8 px strip and the panel's status
    // line (about 49,300); a repaint would also fill the window and draw its
    // frame and disc again (over 60,000).
    CHECK(fb.pixels_drawn - drawn < 260 * 160 + 10000);
    CHECK(fb_get_pixel(&fb, 25, 30) != 1);        // the desktop where the bar was
    CHECK(fb_get_pixel(&fb, 38, 30) == 1);        // the title bar, moved
    CHECK(fb_get_pixel(&fb, 258, 160) == 5);      // the disc, copied
    input_key(KEY_LEFT_SHIFT, true);
    key(KEY_RIGHT);
    input_key(KEY_LEFT_SHIFT, false);
    CHECK(fb_get_pixel(&fb, 33, 33) == 0 && fb_get_pixel(&fb, 34, 33) == 15);   // border at 33
    input_key(KEY_RIGHT, true);
    run_frames(31);   // the first move at once, then repeats from frame 20 every 2 frames
    input_key(KEY_RIGHT, false);
    run_frames(10);
    CHECK(fb_get_pixel(&fb, 33 + 8 * 7, 33) == 0);   // moved 7 times in all
    CHECK(fb_get_pixel(&fb, 33 + 8 * 7 + 1, 33) == 15);
    key(KEY_M);
    CHECK(fb_get_pixel(&fb, 0, 20) == 0 && fb_get_pixel(&fb, 1, 21) == 15);   // maximized
    CHECK(fb_get_pixel(&fb, 620, 30) == 1);       // its title bar spans the desk
    CHECK(fb_get_pixel(&fb, 2, 2) == 15);         // the menu bar stays
    key(KEY_M);
    CHECK(fb_get_pixel(&fb, 620, 30) != 1 && fb_get_pixel(&fb, 33 + 56, 33) == 0);

    // Task 17.7: input goes through the card. Window 1 is at 89,24; a new
    // window (focused by the WM) cascades to 72,72. Ctrl+Tab focuses the
    // next one (window 1, raised); a click on window 3's title bar raises
    // and focuses it; Alt+Tab goes back; a click on the popup closes it.
    input_mouse_connected(true);
    key(KEY_N);
    CHECK(fb_get_pixel(&fb, 77, 80) == 1 && fb_get_pixel(&fb, 92, 30) == 15);
    CHECK(fb_get_pixel(&fb, 200, 80) == 1);    // window 3's title bar over window 1
    key_with(KEY_LEFT_CTRL, KEY_TAB);
    CHECK(fb_get_pixel(&fb, 77, 80) == 15 && fb_get_pixel(&fb, 92, 30) == 1);
    CHECK(fb_get_pixel(&fb, 200, 80) != 1);    // window 1 raised over window 3's bar
    click_at(77, 80);
    CHECK(fb_get_pixel(&fb, 77, 80) == 1 && fb_get_pixel(&fb, 92, 30) == 15);
    CHECK(fb_get_pixel(&fb, 200, 80) == 1);
    key_with(KEY_LEFT_ALT, KEY_TAB);
    CHECK(fb_get_pixel(&fb, 92, 30) == 1);
    CHECK(fb_get_pixel(&fb, 570, 125) == 14);
    click_at(450, 90);
    CHECK(fb_get_pixel(&fb, 570, 125) != 14);
    CHECK(fb_get_pixel(&fb, 92, 30) == 1);     // the focus stayed

    key(KEY_ESCAPE);
    CHECK(on_menu());
    CHECK(!gui_active());
}

// Moves the pointer to (x, y) with these buttons held, and lets the demo run.
static void mouse_to(int x, int y, uint8_t buttons)
{
    input_mouse_report((int16_t)(x - fb.pointer.x), (int16_t)(y - fb.pointer.y), 0, buttons);
    run_frames(3);
}

// Task 17.8: the title bar buttons are frame zones (zone set 0); the WM
// draws one pressed at the press and acts on a release inside it. Window 1
// sits at 24,24, 260x160: minimize at 233..246, maximize at 249..262, close
// at 265..278, all at y 29..40 on screen.
static void test_gui_buttons(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    input_mouse_connected(true);
    key(KEY_4);
    run_frames(2);
    key(KEY_N);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1);       // the title bar, focused
    CHECK(fb_get_pixel(&fb, 266, 32) == 15);     // the close button's face
    CHECK(shown_matches("demo_gui_buttons"));

    // Pressed: drawn black; slid off and released: nothing happens.
    mouse_to(266, 32, 1);
    CHECK(fb_get_pixel(&fb, 266, 32) == 0);
    mouse_to(150, 120, 1);
    mouse_to(150, 120, 0);
    CHECK(fb_get_pixel(&fb, 266, 32) == 15 && fb_get_pixel(&fb, 30, 30) == 1);

    // Maximize, and back (its button is then at 605..618 on screen).
    click_at(255, 35);
    run_frames(2);
    CHECK(fb_get_pixel(&fb, 0, 20) == 0 && fb_get_pixel(&fb, 1, 21) == 15);
    CHECK(fb_get_pixel(&fb, 622, 26) == 15 && fb_get_pixel(&fb, 580, 30) == 1);
    click_at(610, 30);
    run_frames(2);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1 && fb_get_pixel(&fb, 300, 30) != 1);

    // Minimize: the window goes, a button in the menu bar brings it back.
    click_at(240, 35);
    run_frames(2);
    CHECK(fb_get_pixel(&fb, 30, 30) != 1 && fb_get_pixel(&fb, 30, 30) != 15);   // the desktop
    CHECK(fb_get_pixel(&fb, 72, 2) == 0);        // the menu bar button's border
    CHECK(shown_matches("demo_gui_minimized"));
    click_at(90, 10);
    run_frames(2);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1);       // back, focused
    CHECK(fb_get_pixel(&fb, 72, 2) == 15);       // its menu bar button gone

    // Close.
    click_at(270, 35);
    run_frames(2);
    CHECK(fb_get_pixel(&fb, 30, 30) != 1 && fb_get_pixel(&fb, 30, 30) != 15);
    key(KEY_ESCAPE);
    CHECK(on_menu());
}

// Task 17.9: the rest of the title bar is a move zone; the card drags the
// window, the WM learns where from "configured". Esc during the drag puts
// it back and stays on the page; after it, Esc leaves as usual. Window 1:
// 24,24, title bar navy at 30,30.
static void test_gui_drag(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    input_mouse_connected(true);
    key(KEY_4);
    run_frames(2);
    key(KEY_N);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1);
    mouse_to(100, 32, 0);
    mouse_to(100, 32, 1);
    mouse_to(150, 82, 1);
    CHECK(fb_get_pixel(&fb, 80, 80) == 1);       // moved during the drag
    mouse_to(150, 82, 0);
    CHECK(fb_get_pixel(&fb, 80, 80) == 1 && fb_get_pixel(&fb, 30, 30) != 1);
    // The WM knows where it went: an arrow moves it on from there.
    key(KEY_RIGHT);
    CHECK(fb_get_pixel(&fb, 88, 80) == 1 && fb_get_pixel(&fb, 79, 80) != 1);

    mouse_to(150, 82, 1);
    mouse_to(250, 182, 1);
    CHECK(fb_get_pixel(&fb, 188, 180) == 1);
    key(KEY_ESCAPE);
    CHECK(!on_menu());
    CHECK(fb_get_pixel(&fb, 88, 80) == 1 && fb_get_pixel(&fb, 188, 180) != 1);
    mouse_to(250, 182, 0);
    CHECK(fb_get_pixel(&fb, 88, 80) == 1);
    key(KEY_ESCAPE);
    CHECK(on_menu());
}

// The newest window's rectangle is x, y, w, h.
static bool newest_at(int x, int y, int w, int h)
{
    uint16_t ids[FORTUNA_GUI_MAX_WINDOWS];
    int n = gui_window_ids(ids, FORTUNA_GUI_MAX_WINDOWS);
    GuiRect r;
    return n > 1 && gui_window_rect(ids[n - 1], &r) && r.x == x && r.y == y && r.w == w
           && r.h == h;
}

// Task 17.10: the borders and corners are resize zones. While the pointer
// drags one the card shows a rubber band and the window stays; at the
// release the WM configures it to the band, no smaller than 120x60 (the
// edge not dragged stays). Esc cancels and stays on the page.
static void test_gui_resize(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    input_mouse_connected(true);
    key(KEY_4);
    run_frames(2);
    key(KEY_N);
    CHECK(newest_at(24, 24, 260, 160));
    mouse_to(283, 183, 0);   // the bottom-right corner
    mouse_to(283, 183, 1);
    mouse_to(333, 213, 1);
    FbBandFrame b = fb_band_frame(&fb);
    CHECK(b.on && b.rect.left == 24 && b.rect.top == 24 && b.rect.right == 334
          && b.rect.bottom == 214);
    CHECK(newest_at(24, 24, 260, 160));
    mouse_to(333, 213, 0);
    CHECK(!fb_band_frame(&fb).on && newest_at(24, 24, 310, 190));
    CHECK(fb_get_pixel(&fb, 280, 30) == 1);   // navy title bar, left of the buttons

    mouse_to(328, 100, 1);   // 2 px inside the client area: grabs the right border
    mouse_to(338, 100, 1);
    mouse_to(338, 100, 0);
    CHECK(newest_at(24, 24, 320, 190));

    mouse_to(24, 100, 1);    // the left border, to 110 wide: the WM makes it 120
    mouse_to(234, 100, 1);
    mouse_to(234, 100, 0);
    CHECK(newest_at(224, 24, 120, 190));

    mouse_to(343, 213, 1);   // the corner again, then Esc
    mouse_to(400, 300, 1);
    CHECK(fb_band_frame(&fb).on);
    key(KEY_ESCAPE);
    CHECK(!on_menu() && !fb_band_frame(&fb).on);
    mouse_to(400, 300, 0);
    CHECK(newest_at(224, 24, 120, 190));
    key(KEY_ESCAPE);
    CHECK(on_menu());
}

// Pixels on the bare desktop (no window, not the panel or its shadow, not
// the menu bar or the footer) that aren't the desktop's: dark green with a
// green dot every 8 px from (4, 24). The card fills what windows uncover
// with the root's background (dark green, set by the WM); a pixel off the
// pattern there is an area the WM didn't repaint (its dot missing).
static int unpainted_desk(void)
{
    enum { PANEL_X = 120, PANEL_Y = 232, PANEL_RIGHT = 524, PANEL_BOTTOM = 444 };
    uint16_t ids[FORTUNA_GUI_MAX_WINDOWS];
    int n = gui_window_ids(ids, FORTUNA_GUI_MAX_WINDOWS);
    int wrong = 0;
    for (int y = 20; y < 480 - DEMO_FOOTER_HEIGHT; y++)
        for (int x = 0; x < 640; x++) {
            if (x >= PANEL_X && x < PANEL_RIGHT && y >= PANEL_Y && y < PANEL_BOTTOM)
                continue;
            bool covered = false;
            for (int i = 1; i < n && !covered; i++) {
                GuiRect r;
                covered = gui_window_rect(ids[i], &r) && x >= r.x && x < r.x + r.w
                          && y >= r.y && y < r.y + r.h;
            }
            bool dot = x % 8 == 4 && y % 8 == 0;   // from (4, 24), every 8 px
            uint8_t want = dot ? 4 : 2;            // green, dark green (gfx.h)
            wrong += !covered && fb_get_pixel(&fb, (int16_t)x, (int16_t)y) != want;
        }
    return wrong;
}

// Fast, wide drags of the app windows, several moves per frame, partly off
// the screen: the desktop is always repainted. Windows above the top edge
// have negative coordinates, whose bytes hold 0xFF; the WM once took that
// for "no more events" and lost the Exposes that followed (a black shadow).
// Each frame shown during the drag is checked too: the move and the WM's
// repaint happen in the same pass.
static void test_gui_drag_fast(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    input_mouse_connected(true);
    key(KEY_4);
    run_frames(2);
    key(KEY_N);
    key(KEY_N);
    key(KEY_P);
    CHECK(unpainted_desk() == 0);
    uint32_t seed = 12345;
    for (int round = 0; round < 40; round++) {
        uint16_t ids[FORTUNA_GUI_MAX_WINDOWS];
        // Root, the two app windows, the popup (unless a press landed on it,
        // which closes it).
        int n = gui_window_ids(ids, FORTUNA_GUI_MAX_WINDOWS);
        GuiRect r;
        CHECK(n >= 3 && gui_window_rect(ids[1 + round % 2], &r));
        int x = r.x + 40, y = r.y + 10;   // on its title bar, left of the buttons
        if (x < 0 || x >= 640 || y < 0 || y >= 480)
            continue;
        mouse_to(x, y, 0);
        input_mouse_report(0, 0, 0, 1);
        for (int k = 0; k < 10; k++) {
            seed = seed * 1103515245 + 12345;
            int dx = (int)(seed >> 16) % 161 - 80;
            seed = seed * 1103515245 + 12345;
            int dy = (int)(seed >> 16) % 121 - 60;
            input_mouse_report((int16_t)dx, (int16_t)dy, 0, 1);
            if (k % 3 == 0) {
                run_frames(1);
                CHECK(unpainted_desk() == 0);   // as shown at that VSync
            }
        }
        input_mouse_report(0, 0, 0, 0);
        run_frames(3);
        if (unpainted_desk() > 0) {
            CHECK(!"the desktop not repainted");
            printf("  after round %d\n", round);
            break;
        }
    }
}

// On the Pico the move waits for the video to pass the rows it touches,
// and the demo's frame (its WM's repaint) waits with it: both are drawn in
// the same pass. Window 1: 24,24, 260x160, title bar navy at 30,30.
static void test_gui_drag_beam(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    input_mouse_connected(true);
    key(KEY_4);
    run_frames(2);
    key(KEY_N);
    mouse_to(100, 32, 0);
    mouse_to(100, 32, 1);
    output_test_set_scan_row(100);   // inside rows 24..233 of the move
    mouse_to(150, 82, 1);
    CHECK(fb_get_pixel(&fb, 30, 30) == 1 && fb_get_pixel(&fb, 80, 80) != 1);
    output_test_set_scan_row(234);
    run_frames(1);
    CHECK(fb_get_pixel(&fb, 80, 80) == 1 && fb_get_pixel(&fb, 30, 30) != 1);
    CHECK(unpainted_desk() == 0);    // repainted in the same pass
    output_test_set_scan_row(OUTPUT_NO_BEAM);
    mouse_to(150, 82, 0);
}

// On a 16:9 monitor the GUI page's WM asks the card (info query) and runs
// GUI mode at 848x480, without pillar bars; the desktop spans the width.
static void test_gui_wide(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);
    key(KEY_TAB);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    key(KEY_4);
    run_frames(2);
    CHECK(gui_active());
    CHECK(fb.resolution == FB_RES_848X480 && fb.width == 848);
    CHECK(fb_get_pixel(&fb, 844, 24) == 4);    // a dot near the right edge
    CHECK(fb_get_pixel(&fb, 840, 2) == 15);    // the menu bar
    key(KEY_N);
    CHECK(shown_matches("demo_gui_wide"));
    key(KEY_ESCAPE);
    CHECK(on_menu() && !gui_active());
    key(KEY_TAB);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
}

int main(void)
{
    test_wire();
    test_host_locked_out();
    test_menu_picture();
    test_keyboard_navigation();
    test_selection_stays_with_its_section();
    test_mouse_navigation();
    test_every_page();
    test_edid_no_answer();
    test_tab_aspect();
    test_gui();
    test_gui_buttons();
    test_gui_drag();
    test_gui_drag_fast();
    test_gui_drag_beam();
    test_gui_resize();
    test_gui_wide();
    demo_stop();
    return check_exit_code();
}
