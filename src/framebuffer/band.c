#include "band.h"

// See pointer.c: on the Pico the overlay runs in the video interrupt.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_band")]]
#else
#define TIME_CRITICAL
#endif

static unsigned pack(int16_t high, int16_t low)
{
    return (unsigned)(uint16_t)high << 16 | (uint16_t)low;
}

static int16_t high_half(unsigned v)
{
    return (int16_t)(uint16_t)(v >> 16);
}

static int16_t low_half(unsigned v)
{
    return (int16_t)(uint16_t)v;
}

// A seqlock: seq is odd while the writer (Core 0 only) changes the band.
static void write_band(Framebuffer *fb, FbRect rect, bool on)
{
    FbBand *b = &fb->band;
    unsigned seq = atomic_load_explicit(&b->seq, memory_order_relaxed);
    atomic_store_explicit(&b->seq, seq + 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    atomic_store_explicit(&b->top_left, pack(rect.left, rect.top), memory_order_relaxed);
    atomic_store_explicit(&b->bottom_right, pack(rect.right, rect.bottom), memory_order_relaxed);
    atomic_store_explicit(&b->on, on, memory_order_relaxed);
    atomic_store_explicit(&b->seq, seq + 2, memory_order_release);
}

void fb_band_show(Framebuffer *fb, FbRect rect)
{
    write_band(fb, rect, true);
}

void fb_band_hide(Framebuffer *fb)
{
    if (atomic_load_explicit(&fb->band.on, memory_order_relaxed))
        write_band(fb, (FbRect){}, false);
}

TIME_CRITICAL
FbBandFrame fb_band_frame(const Framebuffer *fb)
{
    const FbBand *b = (const FbBand *)&fb->band;
    for (;;) {   // the writer is on the other core: a retry waits a few stores at most
        unsigned seq = atomic_load_explicit(&b->seq, memory_order_acquire);
        if (seq % 2 != 0)
            continue;
        unsigned top_left = atomic_load_explicit(&b->top_left, memory_order_relaxed);
        unsigned bottom_right = atomic_load_explicit(&b->bottom_right, memory_order_relaxed);
        bool on = atomic_load_explicit(&b->on, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
        if (atomic_load_explicit(&b->seq, memory_order_relaxed) != seq)
            continue;
        return (FbBandFrame){ { high_half(top_left), low_half(top_left), high_half(bottom_right),
                                low_half(bottom_right) },
                              on };
    }
}

TIME_CRITICAL
static void invert(uint8_t *row_copy, int x)
{
    row_copy[x / 2] ^= x % 2 == 0 ? 0xF0 : 0x0F;
}

// Pixels left..right-1, already inside the row: whole bytes at once.
TIME_CRITICAL
static void invert_span(uint8_t *row_copy, int left, int right)
{
    if (left % 2 != 0 && left < right)
        invert(row_copy, left++);
    if (right % 2 != 0 && left < right)
        invert(row_copy, --right);
    for (int i = left / 2; i < right / 2; i++)
        row_copy[i] ^= 0xFF;
}

TIME_CRITICAL
void fb_band_overlay_row(const Framebuffer *fb, FbBandFrame b, int row, uint8_t *row_copy)
{
    if (!fb_band_on_row(b, row))
        return;
    int left = b.rect.left, right = b.rect.right;
    if (row == b.rect.top || row == b.rect.bottom - 1) {
        invert_span(row_copy, left < 0 ? 0 : left, right > fb->width ? fb->width : right);
        return;
    }
    if (left >= 0 && left < fb->width)
        invert(row_copy, left);
    if (right - 1 > left && right - 1 >= 0 && right - 1 < fb->width)
        invert(row_copy, right - 1);
}
