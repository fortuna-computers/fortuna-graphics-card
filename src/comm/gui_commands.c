#include "gui_commands.h"

#include "bytes.h"
#include "events.h"
#include "gui/windows.h"

#include <stdio.h>

static_assert((int)EVENT_PART_CLIENT == (int)GUI_PART_CLIENT
                  && (int)EVENT_PART_FRAME == (int)GUI_PART_FRAME,
              "event parts and window parts share their numbers");

// Expose (type 5): window, part, x, y, width, height, count.
static void send_expose(uint16_t window, GuiPart part, GuiRect area, uint8_t count)
{
    uint8_t e[14] = { EVENT_EXPOSE, event_flags(false, 0) };
    put_u16(&e[2], window);
    e[4] = (uint8_t)part;
    put_u16(&e[5], (uint16_t)area.x);
    put_u16(&e[7], (uint16_t)area.y);
    put_u16(&e[9], area.w);
    put_u16(&e[11], area.h);
    e[13] = count;
    event_push(e, sizeof e);
}

void gui_commands_enter(Framebuffer *fb)
{
    gui_enter(fb, send_expose);
}

// 0x94: window, part. Outside GUI mode there are no windows to target.
void cmd_set_target(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: set target (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_target(window, (GuiPart)params[2]);
}
