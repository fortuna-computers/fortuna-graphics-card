// Demo navigation: the menu, the sections and their pages, the keyboard and
// mouse that move between them, and the mode each page needs. The pages
// themselves only draw (pages.h).
#include "demo.h"

#include "comm/comm_local.h"
#include "fonts/fonts.h"
#include "framebuffer/pointer.h"
#include "framebuffer/slot_memory.h"
#include "gfx.h"
#include "gui/windows.h"
#include "images/images.h"
#include "input/input_core.h"
#include "output/output.h"
#include "pages.h"

#include <stdio.h>

// USB HID key codes the demo reacts to.
enum {
    KEY_1 = 0x1E,
    KEY_9 = 0x26,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_BACKSPACE = 0x2A,
    KEY_TAB = 0x2B,
    KEY_SPACE = 0x2C,
    KEY_HOME = 0x4A,
    KEY_PAGE_UP = 0x4B,
    KEY_PAGE_DOWN = 0x4E,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
    KEY_KP_ENTER = 0x58,
};

static const DemoPage *const animation_pages[] = { &page_plasma, &page_balls, &page_game };
static const DemoPage *const color_pages[] = {
    &page_palette, &page_text, &page_great_wave, &page_american_gothic,
};
static const DemoPage *const wireframe_pages[] = { &page_solids, &page_terrain };
static const DemoPage *const gui_pages[] = { &page_gui };
static const DemoPage *const monitor_pages[] = { &page_edid };

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const DemoSection sections[] = {
    { "Animations", "Plasma, balls, a shooter game", animation_pages,
      COUNT(animation_pages), false },
    { "Color, text & images", "Colors, fonts, paintings", color_pages,
      COUNT(color_pages), false },
    { "3D wireframe", "Solids and a fly-over", wireframe_pages,
      COUNT(wireframe_pages), false },
    { "GUI", "A window manager on the card", gui_pages, COUNT(gui_pages), false },
    { "Monitor", "What it says about itself (EDID)", monitor_pages, COUNT(monitor_pages),
      false },
    { "API reference", "Every command and event; guides", nullptr, 0, true },
};

enum { MENU = -1 };

static struct {
    Framebuffer *fb;
    bool requested;      // demo_start called
    bool running;        // first step done
    int section;         // MENU or an index into sections
    int page;
    bool in_index;       // on the section's index (sections with has_index)
    int selected;        // menu item under the cursor
    int pointer_x, pointer_y;   // from the mouse events
    bool entered;        // false: the current page's mode must be set up
    uint32_t frame;      // frames drawn since the page was entered
} demo = { .section = MENU, .selected = COUNT(sections) - 1, .pointer_x = 320, .pointer_y = 240 };

static const DemoPage menu_page = { "Menu", FB_RES_640X480, true, nullptr, nullptr };
static const DemoPage index_page = { "API index", FB_RES_640X480, true, nullptr, nullptr };
static const DemoPage api_page = { "API", FB_RES_640X480, false, nullptr, nullptr };

static int page_count(int section)
{
    return sections[section].has_index ? api_page_count() : sections[section].page_count;
}

void demo_start(Framebuffer *fb)
{
    if (demo.requested)
        return;
    demo.fb = fb;
    demo.requested = true;
    printf("demo: started; runs until reset\n");
}

bool demo_running(void)
{
    return demo.requested;
}

void demo_stop(void)
{
    demo.requested = false;
    demo.running = false;
    demo.section = MENU;
    demo.page = 0;
    demo.in_index = false;
    api_index_reset();
    demo.selected = COUNT(sections) - 1;
    demo.entered = false;
    demo.pointer_x = 320;
    demo.pointer_y = 240;
}

static const DemoPage *current_page(void)
{
    if (demo.section == MENU)
        return &menu_page;
    if (demo.in_index)
        return &index_page;
    if (sections[demo.section].has_index)
        return &api_page;
    return sections[demo.section].pages[demo.page];
}

static void go_to(int section, int page)
{
    demo.section = section;
    demo.page = page;
    demo.in_index = false;
    demo.entered = false;
}

static void go_to_index(int section)
{
    go_to(section, 0);
    demo.in_index = true;
}

// Esc from a page: the section's index if it has one, else the menu.
static void go_back(void)
{
    if (sections[demo.section].has_index) {
        api_index_show_page(demo.page);
        go_to_index(demo.section);
    } else {
        go_to(MENU, 0);
    }
}

static void open_section(int i)
{
    if (i < 0 || i >= COUNT(sections))
        return;
    demo.selected = i;
    if (sections[i].has_index) {
        api_index_show_main();
        go_to_index(i);
    } else if (sections[i].page_count > 0) {
        go_to(i, 0);
    }
}

static void turn_page(int delta)
{
    int page = demo.page + delta;
    if (page >= 0 && page < page_count(demo.section))
        go_to(demo.section, page);
}

// Tab on the menu (task 14.6): the monitor's shape, 4:3 or 16:9, until
// reboot and never saved, like the host's 0x02. The demo's modes are all
// 4:3 ones, so on 16:9 they show pillarboxed.
static void toggle_aspect(void)
{
    OutputAspect next = output_aspect() == OUTPUT_ASPECT_16_9 ? OUTPUT_ASPECT_4_3 : OUTPUT_ASPECT_16_9;
    if (output_set_aspect(next))
        printf("demo: aspect ratio %s (Tab, not saved)\n", next == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3");
}

static void menu_key(uint8_t hid)
{
    int n = COUNT(sections);
    switch (hid) {
    case KEY_UP:
    case KEY_LEFT: demo.selected = (demo.selected + n - 1) % n; break;
    case KEY_DOWN:
    case KEY_RIGHT: demo.selected = (demo.selected + 1) % n; break;
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_SPACE: open_section(demo.selected); break;
    case KEY_TAB: toggle_aspect(); break;
    default:
        if (hid >= KEY_1 && hid <= KEY_9)
            open_section(hid - KEY_1);
    }
}

// False for keys the navigation doesn't use.
static bool page_key(uint8_t hid)
{
    // Left and right turn pages only where there are pages to turn; a
    // section of one page gets them (the GUI page moves windows with them).
    bool pages = demo.section == MENU || page_count(demo.section) > 1;
    switch (hid) {
    case KEY_RIGHT:
        if (!pages)
            return false;
        [[fallthrough]];
    case KEY_PAGE_DOWN:
    case KEY_SPACE: turn_page(1); return true;
    case KEY_LEFT:
        if (!pages)
            return false;
        [[fallthrough]];
    case KEY_PAGE_UP: turn_page(-1); return true;
    case KEY_ESCAPE:
        if (comm_local_dragging())
            return false;   // the card's: it cancels the drag
        [[fallthrough]];
    case KEY_BACKSPACE:
    case KEY_HOME: go_back(); return true;
    }
    return false;
}

// The footer's thirds: previous page, back to the menu, next page. False
// for clicks above the footer.
static bool page_click(int x, int y)
{
    if (y < demo.fb->height - DEMO_FOOTER_HEIGHT)
        return false;
    int third = x * 3 / demo.fb->width;
    if (third == 0)
        turn_page(-1);
    else if (third == 1)
        go_back();
    else
        turn_page(1);
    return true;
}

static void index_event(const InputEvent *ev)
{
    int open = API_INDEX_NONE;
    if (ev->type == INPUT_KEY && ev->pressed)
        open = api_index_key(ev->hid);
    else if (ev->type == INPUT_MOUSE_MOTION)
        api_index_hover(ev->x, ev->y);
    else if (ev->type == INPUT_MOUSE_BUTTON && ev->pressed && ev->button == INPUT_BUTTON_LEFT)
        open = api_index_click(ev->x, ev->y, demo.fb->width, demo.fb->height);
    if (open == API_INDEX_LEAVE)
        go_to(MENU, 0);
    else if (open >= 0)
        go_to(demo.section, open);
}

// Events the navigation didn't use go to the page.
static void page_event(const InputEvent *ev)
{
    if (demo.in_index) {
        index_event(ev);
        return;
    }
    bool used = false;
    if (ev->type == INPUT_KEY && ev->pressed)
        used = page_key(ev->hid);
    else if (ev->type == INPUT_MOUSE_BUTTON && ev->pressed && ev->button == INPUT_BUTTON_LEFT)
        used = page_click(ev->x, ev->y);
    if (used || !demo.entered || demo.section == MENU || demo.in_index)
        return;
    const DemoPage *p = current_page();
    if (p->input != nullptr)
        p->input(ev);
}

static void handle_input(void)
{
    InputEvent ev;
    while (input_next_event(&ev)) {
        bool menu = demo.section == MENU;
        if (ev.type != INPUT_KEY) {
            demo.pointer_x = ev.x;
            demo.pointer_y = ev.y;
        }
        if (!menu) {
            page_event(&ev);
        } else if (ev.type == INPUT_KEY && ev.pressed) {
            menu_key(ev.hid);
        } else if (ev.type == INPUT_MOUSE_MOTION) {
            int item = menu_item_at(ev.x, ev.y, COUNT(sections));
            if (item >= 0)
                demo.selected = item;
        } else if (ev.type == INPUT_MOUSE_BUTTON && ev.pressed && ev.button == INPUT_BUTTON_LEFT) {
            open_section(menu_item_at(ev.x, ev.y, COUNT(sections)));
        }
    }
}

// Sets up the page's mode and restarts the random numbers. Leaves GUI mode,
// which the GUI page's built-in host may have entered.
static void enter_page(void)
{
    const DemoPage *p = current_page();
    Framebuffer *fb = demo.fb;
    gui_leave();
    if (fb->resolution != p->resolution || fb_is_double(fb) != p->double_buffer) {
        if (!output_set_mode(p->resolution, p->double_buffer))
            fprintf(stderr, "demo: cannot switch to the mode of page '%s'\n", p->title);
    }
    printf("demo: page '%s'\n", p->title);
    gfx_random_restart();
    demo.entered = true;
    demo.frame = 0;
}

// One line at the bottom, as in fortuna-vga's demo: the keys on the left,
// where you are on the right. A section of one page has no page keys or
// page number.
static void draw_footer(Framebuffer *fb)
{
    const DemoSection *s = &sections[demo.section];
    const Font *f = gfx_fortuna();
    int y = fb->height - DEMO_FOOTER_HEIGHT;
    int count = page_count(demo.section);
    bool pages = count > 1;
    fb_fill_rect(fb, 0, (int16_t)y, (uint16_t)fb->width, DEMO_FOOTER_HEIGHT, C_BLACK);
    char keys[64], where[64];
    if (s->has_index) {
        api_page_footer(demo.page, keys, sizeof keys, where, sizeof where);
    } else {
        snprintf(keys, sizeof keys, "%sEsc menu", pages ? "\u25C4 \u25BA page    " : "");
        if (pages)
            snprintf(where, sizeof where, "%s %d/%d", s->name, demo.page + 1, count);
        else
            snprintf(where, sizeof where, "%s", s->name);
    }
    gfx_text(fb, 4, y + 1, f, C_SKY, keys);
    gfx_text(fb, fb->width - 4 - gfx_text_width(f, where), y + 1, f, C_SKY, where);
}

void demo_step(void)
{
    if (!demo.requested)
        return;
    Framebuffer *fb = demo.fb;
    if (!demo.running) {
        // Nothing uploaded by a host is drawn from here on, and no host can
        // upload again: the slot memory goes back to the heap for good, for
        // the framebuffer modes and the demo's own buffers.
        images_delete_all();
        fonts_delete_all();
        slot_memory_release();
        fb_pointer_show(fb, true);
        demo.running = true;
    }
    if (fb_swap_pending(fb))
        return;
    handle_input();
    if (!demo.entered)
        enter_page();

    const DemoPage *p = current_page();
    bool full = demo.frame < (p->double_buffer ? 2u : 1u);
    if (demo.section == MENU) {
        menu_draw(fb, demo.frame, demo.pointer_x, demo.pointer_y, sections, COUNT(sections),
                  demo.selected);
    } else if (demo.in_index) {
        api_index_draw(fb);
    } else {
        if (sections[demo.section].has_index) {
            if (full)
                api_page_draw(fb, demo.page);
        } else {
            p->draw(fb, demo.frame, full);
        }
        if (full || p->double_buffer)
            draw_footer(fb);
    }
    fb_request_swap(fb);
    demo.frame++;
}
