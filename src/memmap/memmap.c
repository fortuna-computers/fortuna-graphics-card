#include "memmap.h"

#include "fonts/builtin.h"
#include "fonts/font.h"
#include "framebuffer/box_overlay.h"
#include "framebuffer/slot_memory.h"
#include "input/input_core.h"

#include <stdio.h>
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
    COLUMN = 140,        // legend column pitch
    WHITE = 15,
    BLACK = 0,
};

static_assert(MEMMAP_WIDTH == 2 * (BORDER + PAD) + COLUMN + SWATCH + 3 + LEGEND_CHARS * 6,
              "box width: two legend columns in the 6x9 font");
static_assert(MEMMAP_HEIGHT == 2 * (BORDER + PAD) + 9 + PAD + BAR_HEIGHT + PAD + 1 + LEGEND_ROWS * LINE - 2,
              "box height: title, bar and legend");

static Framebuffer *open_on;    // the framebuffer the map shows on; null when closed
static uint8_t held[256 / 8];   // keys whose press the map took: their release is the map's too

void memmap_parts(const SysMemory *memory, uint32_t framebuffer, uint32_t arena,
                  uint32_t arena_used, MemmapPart parts[MEMMAP_PARTS])
{
    uint32_t known = framebuffer + arena;
    uint32_t heap_used = memory->heap_used > known ? memory->heap_used : known;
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

bool memmap_is_open(void)
{
    return open_on != nullptr;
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

// What the box overlay's painter needs.
typedef struct {
    uint32_t total;
    MemmapPart parts[MEMMAP_PARTS];
} Figures;

static void paint(Framebuffer *strip, int top, void *context)
{
    const Figures *f = context;
    draw_box(strip, 0, -top, f->total, f->parts);
}

static uint32_t framebuffer_bytes(const Framebuffer *fb)
{
    return (uint32_t)(fb->stride * fb->height * (fb_is_double(fb) ? 2 : 1));
}

static void open_map(Framebuffer *fb)
{
    if (fb->width < MEMMAP_WIDTH || fb->height < MEMMAP_HEIGHT) {
        fprintf(stderr, "memmap: screen %dx%d too small for the map\n", fb->width, fb->height);
        return;
    }
    SysMemory memory;
    sysinfo_memory(&memory);
    size_t arena, arena_used;
    slot_memory_figures(&arena, &arena_used);
    Figures f = { .total = memory.total };
    memmap_parts(&memory, framebuffer_bytes(fb), (uint32_t)arena, (uint32_t)arena_used, f.parts);
    print_parts(memory.total, f.parts);
    if (fb_box_show(fb, MEMMAP_WIDTH, MEMMAP_HEIGHT, paint, &f))
        open_on = fb;
}

static void close_map(void)
{
    if (open_on != nullptr)
        fb_box_hide(open_on);
    open_on = nullptr;
}

static bool is_held(uint8_t hid)
{
    return held[hid / 8] & (1u << (hid % 8));
}

static void set_held(uint8_t hid, bool on)
{
    if (on)
        held[hid / 8] |= (uint8_t)(1u << (hid % 8));
    else
        held[hid / 8] &= (uint8_t)~(1u << (hid % 8));
}

bool memmap_key(Framebuffer *fb, uint8_t hid, bool pressed, uint8_t modifiers)
{
    if (!pressed) {
        bool mine = is_held(hid);
        set_held(hid, false);
        return mine;
    }
    if (memmap_is_open()) {
        close_map();
    } else {
        bool chord = (modifiers & INPUT_MOD_CTRL) && (modifiers & INPUT_MOD_SHIFT);
        if (hid != KEY_F12 || !chord || fb == nullptr)
            return false;
        open_map(fb);
    }
    set_held(hid, true);
    return true;
}

void memmap_reset(void)
{
    close_map();
    memset(held, 0, sizeof held);
}
