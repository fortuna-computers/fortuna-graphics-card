// System information on the Pico 2.
//
// Total memory is the whole SRAM; available memory and the largest free
// block describe the slot memory arena, since that is what uploads come from.
#include "sysinfo/sysinfo.h"

#include "framebuffer/slot_memory.h"
#include "input/input_core.h"
#include "output/output.h"

#include <hardware/regs/addressmap.h>
#include <malloc.h>
#include <pico/mutex.h>

void sysinfo_get(SysInfo *info)
{
    *info = (SysInfo){
        .total_memory = SRAM_END - SRAM_BASE,   // 520 KB
        .available_memory = (uint32_t)slot_available(),
        .largest_free_block = (uint32_t)slot_largest_free(),
        // Every mode fits double-buffered, even 848x480 (398 KB of a ~445 KB heap): a mode
        // switch empties the slots and gives their arena back before the framebuffer is
        // reallocated. Which modes the monitor takes is the output's (aspect ratio).
        .resolutions_single = output_resolutions(),
        .resolutions_double = output_resolutions(),
        .keyboard_connected = input_keyboard_is_connected(),
        .mouse_connected = input_mouse_is_connected(),
        .output_type = SYSINFO_OUTPUT_VGA,
        .max_spi_clock_khz = 1200,   // drawing keeps up with the link below ~1.7 MHz, busy pin or not
    };
}

// newlib calls these around malloc, free and mallinfo. The SDK leaves them
// empty and guards only malloc and free (with its own mutex), but the RAM
// map calls mallinfo on Core 1 while Core 0 may be in malloc: this lock
// keeps mallinfo from walking the heap while it changes.
auto_init_recursive_mutex(heap_lock);

void __malloc_lock(struct _reent *reent)
{
    (void)reent;
    recursive_mutex_enter_blocking(&heap_lock);
}

void __malloc_unlock(struct _reent *reent)
{
    (void)reent;
    recursive_mutex_exit(&heap_lock);
}

// Linker symbols (pico_standard_link): the heap runs from the end of bss to
// __HeapLimit, the end of main RAM; the stacks fill the two 4 KB scratch
// banks after it.
extern char __end__[];
extern char __HeapLimit[];

void sysinfo_memory(SysMemory *memory)
{
    uint32_t total = SRAM_END - SRAM_BASE;
    uint32_t program = (uint32_t)((uintptr_t)__end__ - SRAM_BASE);
    uint32_t heap = (uint32_t)(__HeapLimit - __end__);
    *memory = (SysMemory){
        .total = total,
        .program = program,
        .stacks = total - program - heap,
        .heap = heap,
        .heap_used = (uint32_t)mallinfo().uordblks,
    };
}
