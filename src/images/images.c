#include "images.h"

#include "fvb.h"
#include "framebuffer/slot_memory.h"

#include <stdio.h>
#include <string.h>

// An image in slot memory: uncompressed, rows of (width + 1) / 2 bytes.
typedef struct {
    uint16_t width, height;
    uint8_t transparent;   // 0-15, or FVB_NO_TRANSPARENCY
    uint8_t pixels[];
} Image;

// Owners of the slot memory blocks (slot_memory.h): only these pointers may
// hold an Image across commands.
static void *slots[IMAGE_SLOTS];

static int image_stride(const Image *img)
{
    return (img->width + 1) / 2;
}

static const Image *image_in(uint16_t slot)
{
    return slot < IMAGE_SLOTS ? slots[slot] : nullptr;
}

// ---- Upload -----------------------------------------------------------------

typedef enum {
    UPLOAD_IDLE,
    UPLOAD_HEADER,   // collecting the FVB header
    UPLOAD_RAW,      // copying format 0 rows
    UPLOAD_RLE,      // decoding format 1 runs
    UPLOAD_DONE,     // every pixel is in; only the end may come
    UPLOAD_DRAIN,    // rejected: the rest of the file is ignored
} UploadState;

static struct {
    UploadState state;
    uint16_t slot;
    uint32_t size;      // file size announced by the command
    uint8_t header[FVB_HEADER_SIZE];
    size_t header_len;
    size_t data_len;    // raw: bytes stored so far
    uint16_t x, y;      // RLE: next pixel to write
    uint8_t format;
} up;

static Image *uploading(void)
{
    return slots[up.slot];
}

// Rejects the upload in progress: logs why, frees what it allocated and
// ignores the rest of its bytes.
static void upload_fail(const char *why)
{
    fprintf(stderr, "images: upload to slot %u rejected: %s\n", up.slot, why);
    if (up.state != UPLOAD_IDLE && up.state != UPLOAD_HEADER && up.slot < IMAGE_SLOTS)
        slot_free(&slots[up.slot]);
    up.state = UPLOAD_DRAIN;
}

void images_upload_begin(uint16_t slot, uint32_t size)
{
    if (up.state != UPLOAD_IDLE && up.state != UPLOAD_DRAIN) {
        // The previous upload never ended (e.g. a resync): it is incomplete.
        upload_fail("abandoned before its end");
    }
    up = (typeof(up)){ .state = UPLOAD_HEADER, .slot = slot, .size = size };
    if (slot >= IMAGE_SLOTS) {
        fprintf(stderr, "images: upload to slot %u rejected: slots are 0-%d\n", slot,
                IMAGE_SLOTS - 1);
        up.state = UPLOAD_DRAIN;
    } else if (slots[slot] != nullptr) {
        fprintf(stderr, "images: upload to slot %u rejected: slot in use (delete it first)\n",
                slot);
        up.state = UPLOAD_DRAIN;
    } else if (size < FVB_HEADER_SIZE) {
        fprintf(stderr, "images: upload to slot %u rejected: %lu bytes is shorter than an FVB header\n",
                slot, (unsigned long)size);
        up.state = UPLOAD_DRAIN;
    }
}

// The header is complete: check it against the file size and allocate.
static void start_pixels(void)
{
    fvb_header h;
    if (!fvb_parse_header(up.header, &h)) {
        upload_fail("not an FVB file (bad magic, version, format or transparent color)");
        return;
    }
    if (h.width == 0 || h.height == 0) {
        upload_fail("image has no pixels (width or height 0)");
        return;
    }
    size_t raw_size = fvb_raw_size(h.width, h.height);
    if (h.format == FVB_RAW && up.size - FVB_HEADER_SIZE != raw_size) {
        char why[96];
        snprintf(why, sizeof why, "%ux%u raw needs %zu data bytes, file has %lu", h.width,
                 h.height, raw_size, (unsigned long)(up.size - FVB_HEADER_SIZE));
        upload_fail(why);
        return;
    }
    if (!slot_alloc(&slots[up.slot], sizeof(Image) + raw_size)) {
        upload_fail("does not fit in memory");
        return;
    }
    Image *img = uploading();
    img->width = h.width;
    img->height = h.height;
    img->transparent = h.transparent;
    up.format = h.format;
    up.state = h.format == FVB_RAW ? UPLOAD_RAW : UPLOAD_RLE;
}

// One RLE byte: a run of up to 16 pixels that must stay within the row.
static void decode_run(uint8_t byte)
{
    Image *img = uploading();
    int run = (byte >> 4) + 1;
    uint8_t color = byte & 0x0F;
    if (up.x + run > img->width) {
        char why[80];
        snprintf(why, sizeof why, "RLE run of %d at x=%u crosses the end of row %u", run, up.x,
                 up.y);
        upload_fail(why);
        return;
    }
    uint8_t *row = &img->pixels[(size_t)up.y * (size_t)image_stride(img)];
    for (int i = 0; i < run; i++, up.x++) {
        uint8_t *b = &row[up.x / 2];
        *b = up.x % 2 == 0 ? (uint8_t)((*b & 0x0F) | color << 4) : (uint8_t)((*b & 0xF0) | color);
    }
    if (up.x == img->width) {
        up.x = 0;
        if (++up.y == img->height)
            up.state = UPLOAD_DONE;
    }
}

void images_upload_data(const uint8_t *data, size_t n)
{
    while (n > 0) {
        switch (up.state) {
        case UPLOAD_IDLE:
            fprintf(stderr, "images: %zu upload bytes with no upload in progress (bug)\n", n);
            return;
        case UPLOAD_DRAIN:
            return;
        case UPLOAD_HEADER: {
            size_t take = FVB_HEADER_SIZE - up.header_len < n ? FVB_HEADER_SIZE - up.header_len : n;
            memcpy(&up.header[up.header_len], data, take);
            up.header_len += take;
            data += take;
            n -= take;
            if (up.header_len == FVB_HEADER_SIZE)
                start_pixels();
            break;
        }
        case UPLOAD_RAW: {
            Image *img = uploading();
            size_t total = (size_t)image_stride(img) * img->height;
            size_t take = total - up.data_len < n ? total - up.data_len : n;
            memcpy(&img->pixels[up.data_len], data, take);
            up.data_len += take;
            data += take;
            n -= take;
            if (up.data_len == total)
                up.state = UPLOAD_DONE;
            break;
        }
        case UPLOAD_RLE:
            decode_run(*data++);
            n--;
            break;
        case UPLOAD_DONE:
            upload_fail("RLE data goes on after the last pixel");
            return;
        }
    }
}

void images_upload_end(void)
{
    switch (up.state) {
    case UPLOAD_DONE: {
        const Image *img = uploading();
        printf("images: slot %u: %ux%u %s", up.slot, img->width, img->height,
               up.format == FVB_RAW ? "raw" : "RLE");
        if (img->transparent != FVB_NO_TRANSPARENCY)
            printf(", transparent %u", img->transparent);
        printf("\n");
        break;
    }
    case UPLOAD_RAW:
    case UPLOAD_RLE:
        upload_fail("file ends before the last pixel");
        break;
    case UPLOAD_HEADER:   // only if size < header, already rejected
    case UPLOAD_DRAIN:
    case UPLOAD_IDLE:
        break;
    }
    up.state = UPLOAD_IDLE;
}

// ---- Slots ------------------------------------------------------------------

void images_delete(uint16_t slot)
{
    if (slot >= IMAGE_SLOTS) {
        fprintf(stderr, "images: delete of slot %u ignored: slots are 0-%d\n", slot,
                IMAGE_SLOTS - 1);
        return;
    }
    slot_free(&slots[slot]);
}

void images_delete_all(void)
{
    if (up.state != UPLOAD_IDLE && up.state != UPLOAD_DRAIN)
        upload_fail("abandoned by a mode switch");
    up.state = UPLOAD_IDLE;
    for (int i = 0; i < IMAGE_SLOTS; i++)
        slot_free(&slots[i]);
}

// ---- Drawing ----------------------------------------------------------------

static uint8_t image_pixel(const Image *img, int x, int y)
{
    uint8_t b = img->pixels[(size_t)y * (size_t)image_stride(img) + (size_t)x / 2];
    return x % 2 == 0 ? b >> 4 : b & 0x0F;
}

void images_draw(Framebuffer *fb, int16_t x, int16_t y, uint16_t slot)
{
    images_draw_ex(fb, x, y, slot, &(ImageOptions){ 0 });
}

void images_draw_ex(Framebuffer *fb, int16_t x, int16_t y, uint16_t slot, const ImageOptions *opt)
{
    const Image *img = image_in(slot);
    if (img == nullptr)
        return;

    // The part of the image used, clipped to it: [rx, rx + w) x [ry, ry + h).
    int rx = 0, ry = 0, w = img->width, h = img->height;
    if (opt->region) {
        int x1 = opt->rx + opt->rw < w ? opt->rx + opt->rw : w;
        int y1 = opt->ry + opt->rh < h ? opt->ry + opt->rh : h;
        rx = opt->rx;
        ry = opt->ry;
        w = x1 - rx;
        h = y1 - ry;
        if (w <= 0 || h <= 0)
            return;
    }
    int rotation = opt->rotation & 3;

    if (rotation == 0 && !opt->flip_h) {
        // Whole rows, in order or upside down.
        for (int v = 0; v < h; v++) {
            int dy = y + v;
            if (dy < fb->clip.view.top)
                continue;
            if (dy >= fb->clip.view.bottom)
                break;
            int sy = ry + (opt->flip_v ? h - 1 - v : v);
            fb_draw_packed(fb, x, (int16_t)dy,
                           &img->pixels[(size_t)sy * (size_t)image_stride(img)], rx, w,
                           img->transparent);
        }
        return;
    }

    // Pixel by pixel, over the part of the result that is on screen.
    int out_w = rotation % 2 == 0 ? w : h;
    int out_h = rotation % 2 == 0 ? h : w;
    const FbRect *view = &fb->clip.view;
    int u0 = x < view->left ? view->left - x : 0;
    int u1 = x + out_w > view->right ? view->right - x : out_w;
    int v0 = y < view->top ? view->top - y : 0;
    int v1 = y + out_h > view->bottom ? view->bottom - y : out_h;
    for (int v = v0; v < v1; v++) {
        for (int u = u0; u < u1; u++) {
            // Undo the rotation, then the flips, to find the source pixel.
            int fx, fy;
            switch (rotation) {
            case 0:  fx = u;         fy = v;         break;
            case 1:  fx = v;         fy = h - 1 - u; break;
            case 2:  fx = w - 1 - u; fy = h - 1 - v; break;
            default: fx = w - 1 - v; fy = u;         break;
            }
            int sx = opt->flip_h ? w - 1 - fx : fx;
            int sy = opt->flip_v ? h - 1 - fy : fy;
            uint8_t c = image_pixel(img, rx + sx, ry + sy);
            if (c != img->transparent)
                fb_set_pixel(fb, (int16_t)(x + u), (int16_t)(y + v), c);
        }
    }
}
