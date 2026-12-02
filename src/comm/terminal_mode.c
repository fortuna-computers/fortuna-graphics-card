#include "terminal_mode.h"

#include "comm.h"
#include "fonts/fonts.h"
#include "gui/windows.h"
#include "framebuffer/pointer.h"
#include "framebuffer/slot_memory.h"
#include "images/images.h"
#include "output/output.h"
#include "terminal/terminal.h"

#include <stdio.h>

bool terminal_mode_enter(Framebuffer *fb)
{
    gui_leave();
    images_delete_all();
    fonts_delete_all();
    slot_memory_release();   // libvterm's screen needs the memory
    if (terminal_start(fb, comm_uart_write)) {
        fb_pointer_show(fb, true);   // the host can't show it in terminal mode (0xF2 is skipped)
        printf("comm: terminal mode\n");
        return true;
    }
    fprintf(stderr, "comm: terminal mode failed, staying in graphics mode\n");
    output_set_mode(FB_RES_640X480, false);
    slot_memory_claim();
    return false;
}

void terminal_mode_leave(void)
{
    terminal_stop();
}

bool terminal_mode_active(void)
{
    return terminal_running();
}
