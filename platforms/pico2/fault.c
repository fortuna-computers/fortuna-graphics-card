// Hard faults: report which core faulted, and whether it ran out of stack,
// over RTT (make log), then stop that core. Each core's stack has the whole
// 4 KB scratch bank (PICO_STACK_SIZE) with its limit (MSPLIM) at the bottom
// (PICO_USE_STACK_GUARDS), so an overflow faults here instead of silently
// writing over the other core's stack.
#include <SEGGER_RTT.h>
#include <hardware/structs/sio.h>
#include <hardware/sync.h>
#include <pico.h>

#include <stdint.h>

enum {
    FAULT_STACK_WORDS = 64,
    CFSR_STKOF = 1u << 20,   // UsageFault: stack limit (MSPLIM) crossed
};

#define CFSR (*(volatile uint32_t *)0xE000ED28)   // Configurable Fault Status
#define HFSR (*(volatile uint32_t *)0xE000ED2C)   // HardFault Status

// A stack per core for the report: the faulting stack is at its limit, or
// broken. isr_hardfault indexes them with a shift by 8.
static_assert(FAULT_STACK_WORDS * 4 == 1 << 8);
alignas(8) uint32_t fault_stacks[NUM_CORES][FAULT_STACK_WORDS];

static void put_hex(char *out, uint32_t v)
{
    for (int i = 7; i >= 0; i--, v >>= 4)
        out[i] = "0123456789ABCDEF"[v & 0xF];
}

// No printf: the faulting core may hold stdio's lock.
[[noreturn]] void fault_report(void)
{
    uint32_t cfsr = CFSR, hfsr = HFSR;
    char line[] = "fortuna: core 0 hard fault, CFSR 00000000 HFSR 00000000\n";
    line[14] = (char)('0' + sio_hw->cpuid);
    put_hex(line + 33, cfsr);
    put_hex(line + 47, hfsr);
    SEGGER_RTT_WriteString(0, line);
    if (cfsr & CFSR_STKOF)
        SEGGER_RTT_WriteString(0, "fortuna: that core ran out of stack (4 KB)\n");
    for (;;)
        __wfi();
}

// Lifts the stack limit and moves to this core's fault stack before any C
// code runs.
void __attribute__((naked)) isr_hardfault(void)
{
    pico_default_asm_volatile(
        "movs r0, #0\n"
        "msr msplim, r0\n"
        "ldr r1, =%c0\n"
        "ldr r1, [r1]\n"                 // this core's number
        "adds r1, r1, #1\n"
        "lsls r1, r1, #8\n"              // (core + 1) * FAULT_STACK_WORDS * 4
        "ldr r0, =fault_stacks\n"
        "add r0, r0, r1\n"
        "mov sp, r0\n"
        "b fault_report\n"
        :
        : "i"(SIO_BASE + SIO_CPUID_OFFSET));
}
