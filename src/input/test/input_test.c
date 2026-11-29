// Input for the test emulator: there are no devices. The test plays the
// keyboard and mouse by calling the input core directly (input_key,
// input_mouse_report...), so the shared code is what gets tested.
#include "input/input.h"
#include "input/input_core.h"

bool input_start(Framebuffer *fb)
{
    input_core_init(fb);
    return true;
}

void input_poll(void)
{
}
