#include "memmap.h"

#include "fonts/builtin.h"
#include "fonts/font.h"
#include "framebuffer/slot_memory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    KEY_F12 = 0x45,
    BORDER = 1,
    PAD = 4,
    BAR_HEIGHT = 14,
    LINE = 11,           // legend row pitch (the 6x9 font plus 2)
    SWATCH = 7,
    LEGEND_ROWS = 4,
    LEGEND_CHARS = 20,   // "Images+fonts  338 KB"
    COLUMN = 136,        // legend column pitch
    WHITE = 15,
    BLACK = 0,
};

static_assert(MEMMAP_WIDTH == 2 * (BORDER + PAD) + COLUMN + SWATCH + 3 + LEGEND_CHARS * 6,
              "box width: two legend columns in the 6x9 font");
static_assert(MEMMAP_HEIGHT == 2 * (BORDER + PAD) + 9 + PAD + BAR_HEIGHT + PAD + 1 + LEGEND_ROWS * LINE - 2,
              "box height: title, bar and legend");

static struct {
    Framebuffer *fb;
    uint8_t *saved;     // the bytes under the box, each row PackBits-encoded
    int x, y;           // the box's top-left corner
    int first_byte;     // of each row, and how many
    int row_bytes;
} open_map;

void memmap_parts(const SysMemory *memory, uint32_t framebuffer, uint32_t arena,
                  uint32_t arena_free, MemmapPart parts[MEMMAP_PARTS])
{
    uint32_t known = framebuffer + arena;
    uint32_t heap_used = memory->heap_used > known ? memory->heap_used : known;
    uint32_t arena_used = arena > arena_free ? arena - arena_free : 0;
    const MemmapPart pile[MEMMAP_PARTS] = {
        { "Program", 8, memory->program },                       // red
        { "Stacks", 9, memory->stacks },                         // magenta
        { "Framebuffer", 3, framebuffer },                       // blue
        { "Images+fonts", 6, arena_used },                       // lime
        { "Other heap", 12, heap_used - known },                 // orange
        // Free memory last and black, so the bar reads used | free.
        { "Slots free", BLACK, arena - arena_used },
        { "Free heap", BLACK, memory->heap > heap_used ? memory->heap - heap_used : 0 },
    };
    memcpy(parts, pile, sizeof pile);
}

bool memmap_is_key(const InputEvent *ev)
{
    return ev->type == INPUT_KEY && ev->pressed && ev->hid == KEY_F12
           && (ev->modifiers & INPUT_MOD_CTRL) && (ev->modifiers & INPUT_MOD_SHIFT);
}

bool memmap_is_open(void)
{
    return open_map.saved != nullptr;
}

static uint32_t kb(uint32_t bytes)
{
    return (bytes + 512) / 1024;
}

static void text(Framebuffer *fb, int x, int y, const char *s)
{
    font_draw_text(fb, (int16_t)x, (int16_t)y, &font_tiny5, WHITE, BLACK, s, strlen(s));
}

// The segments are placed by running total, so they fill the bar exactly.
static void draw_bar(Framebuffer *fb, int x, int y, int w, const MemmapPart parts[MEMMAP_PARTS],
                     uint64_t scale)
{
    fb_rect(fb, (int16_t)x, (int16_t)y, (uint16_t)w, BAR_HEIGHT, WHITE);
    int inner = w - 2;
    uint64_t sum = 0;
    int left = 0;
    for (int i = 0; i < MEMMAP_PARTS; i++) {
        sum += parts[i].bytes;
        int right = (int)(inner * sum / scale);
        if (right > left)
            fb_fill_rect(fb, (int16_t)(x + 1 + left), (int16_t)(y + 1), (uint16_t)(right - left),
                         BAR_HEIGHT - 2, parts[i].color);
        left = right;
    }
}

static void draw_box(Framebuffer *fb, int x, int y, uint32_t total,
                     const MemmapPart parts[MEMMAP_PARTS])
{
    uint64_t sum = 0;
    for (int i = 0; i < MEMMAP_PARTS; i++)
        sum += parts[i].bytes;
    uint64_t scale = sum > total ? sum : total;   // emulators: the parts may add up past it

    fb_fill_rect(fb, (int16_t)x, (int16_t)y, MEMMAP_WIDTH, MEMMAP_HEIGHT, BLACK);
    fb_rect(fb, (int16_t)x, (int16_t)y, MEMMAP_WIDTH, MEMMAP_HEIGHT, WHITE);
    int left = x + BORDER + PAD;
    int top = y + BORDER + PAD;
    char line[32];
    snprintf(line, sizeof line, "RAM %lu KB", (unsigned long)kb(total));
    text(fb, left, top, line);
    const char *hint = "Any key closes";
    text(fb, x + MEMMAP_WIDTH - BORDER - PAD - (int)strlen(hint) * font_tiny5.width, top, hint);
    top += font_tiny5.height + PAD;

    draw_bar(fb, left, top, MEMMAP_WIDTH - 2 * (BORDER + PAD), parts, scale);
    top += BAR_HEIGHT + PAD + 1;

    for (int i = 0; i < MEMMAP_PARTS; i++) {
        int cx = left + i / LEGEND_ROWS * COLUMN;
        int cy = top + i % LEGEND_ROWS * LINE;
        fb_fill_rect(fb, (int16_t)cx, (int16_t)(cy + 1), SWATCH, SWATCH, parts[i].color);
        fb_rect(fb, (int16_t)cx, (int16_t)(cy + 1), SWATCH, SWATCH, WHITE);
        snprintf(line, sizeof line, "%-12s %4lu KB", parts[i].name, (unsigned long)kb(parts[i].bytes));
        text(fb, cx + SWATCH + 3, cy, line);
    }
}

static void print_parts(uint32_t total, const MemmapPart parts[MEMMAP_PARTS])
{
    printf("memmap: RAM %lu bytes:", (unsigned long)total);
    for (int i = 0; i < MEMMAP_PARTS; i++)
        printf("%s %s %lu", i == 0 ? "" : ",", parts[i].name, (unsigned long)parts[i].bytes);
    printf("\n");
}

static uint32_t framebuffer_bytes(const Framebuffer *fb)
{
    return (uint32_t)(fb->stride * fb->height * (fb_is_double(fb) ? 2 : 1));
}

// The pixels under the box are kept run-length encoded (PackBits), each
// row on its own: a control byte c, then c + 1 literal bytes (c < 128) or
// one byte repeated c - 126 times (2..129). Plain areas shrink a lot; the
// worst case (no two neighbors alike) grows by one byte in 128.
enum { MAX_LITERAL = 128, MIN_RUN = 2, MAX_RUN = 129 };

static size_t run_length(const uint8_t *src, size_t n)
{
    size_t len = 1;
    while (len < n && len < MAX_RUN && src[len] == src[0])
        len++;
    return len;
}

// Encodes n bytes into out (null: only counts). Returns the encoded size.
static size_t pack_row(const uint8_t *src, size_t n, uint8_t *out)
{
    size_t size = 0;
    size_t i = 0;
    while (i < n) {
        size_t run = run_length(src + i, n - i);
        if (run >= MIN_RUN) {
            if (out != nullptr) {
                out[size] = (uint8_t)(run + 126);
                out[size + 1] = src[i];
            }
            size += 2;
            i += run;
            continue;
        }
        // Literals up to the next run (or the limit).
        size_t start = i;
        while (i < n && i - start < MAX_LITERAL && run_length(src + i, n - i) < MIN_RUN)
            i++;
        size_t len = i - start;
        if (out != nullptr) {
            out[size] = (uint8_t)(len - 1);
            memcpy(out + size + 1, src + start, len);
        }
        size += 1 + len;
    }
    return size;
}

// Decodes one row of n bytes into dst; returns where the next row starts.
static const uint8_t *unpack_row(const uint8_t *src, uint8_t *dst, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint8_t c = *src++;
        if (c < MAX_LITERAL) {
            memcpy(dst + i, src, (size_t)c + 1);
            src += c + 1;
            i += (size_t)c + 1;
        } else {
            memset(dst + i, *src++, (size_t)c - 126);
            i += (size_t)c - 126;
        }
    }
    return src;
}

bool memmap_open(Framebuffer *fb)
{
    if (memmap_is_open())
        return true;
    if (fb->width < MEMMAP_WIDTH || fb->height < MEMMAP_HEIGHT) {
        fprintf(stderr, "memmap: screen %dx%d too small for the map\n", fb->width, fb->height);
        return false;
    }
    // Centred, on an even pixel so it starts on a byte boundary at 4 bpp.
    int x = (fb->width - MEMMAP_WIDTH) / 2 / 2 * 2;
    int y = (fb->height - MEMMAP_HEIGHT) / 2;
    int first = x * FORTUNA_BPP / 8;
    int row_bytes = ((x + MEMMAP_WIDTH) * FORTUNA_BPP + 7) / 8 - first;
    // Drawn on the buffer on screen: with double buffering the host's back
    // buffer is left alone. Nothing swaps while the map is open.
    uint8_t *shown = fb->buffers[fb->shown];
    size_t packed = 0;
    for (int row = 0; row < MEMMAP_HEIGHT; row++)
        packed += pack_row(shown + (y + row) * fb->stride + first, (size_t)row_bytes, nullptr);
    uint8_t *saved = malloc(packed);
    if (saved == nullptr) {
        fprintf(stderr, "memmap: no memory to save the %zu bytes (RLE) under the map\n", packed);
        return false;
    }
    uint8_t *out = saved;
    for (int row = 0; row < MEMMAP_HEIGHT; row++)
        out += pack_row(shown + (y + row) * fb->stride + first, (size_t)row_bytes, out);
    printf("memmap: %d bytes under the map saved in %zu (RLE)\n", row_bytes * MEMMAP_HEIGHT,
           packed);

    SysMemory memory;
    sysinfo_memory(&memory);
    MemmapPart parts[MEMMAP_PARTS];
    memmap_parts(&memory, framebuffer_bytes(fb), (uint32_t)slot_memory_size(),
                 (uint32_t)slot_available(), parts);
    print_parts(memory.total, parts);

    uint8_t *drawing = fb->pixels;
    fb->pixels = shown;
    draw_box(fb, x, y, memory.total, parts);
    fb->pixels = drawing;

    open_map = (typeof(open_map)){
        .fb = fb, .saved = saved, .x = x, .y = y, .first_byte = first, .row_bytes = row_bytes,
    };
    return true;
}

static void close_map(void)
{
    Framebuffer *fb = open_map.fb;
    uint8_t *shown = fb->buffers[fb->shown];
    const uint8_t *src = open_map.saved;
    for (int row = 0; row < MEMMAP_HEIGHT; row++)
        src = unpack_row(src, shown + (open_map.y + row) * fb->stride + open_map.first_byte,
                         (size_t)open_map.row_bytes);
    memmap_reset();
}

void memmap_input(const InputEvent *ev)
{
    if (memmap_is_open() && ev->type == INPUT_KEY && ev->pressed)
        close_map();
}

void memmap_reset(void)
{
    free(open_map.saved);
    open_map = (typeof(open_map)){};
}
