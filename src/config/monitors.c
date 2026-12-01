// The aspect ratio per monitor (task 14.5): format in config.h.
#include "config.h"

#include "config_storage.h"
#include "crc32.h"

#include <stdio.h>
#include <string.h>

enum {
    VERSION = 1,
    HEADER_SIZE = 7,   // magic, version, count
    ENTRY_SIZE = 6,    // maker, product, aspect
    CRC_SIZE = 4,
    BLOB_MAX = HEADER_SIZE + CONFIG_MONITORS * ENTRY_SIZE + CRC_SIZE,
};

static_assert((int)BLOB_MAX <= (int)CONFIG_MONITORS_MAX);

static const uint8_t magic[4] = { 'F', 'M', 'O', 'N' };

typedef struct {
    MonitorId id;
    OutputAspect aspect;
} Entry;

static struct {
    bool loaded;
    Entry entries[CONFIG_MONITORS];   // most recent first
    int count;
} list;

static bool same_monitor(const MonitorId *a, const MonitorId *b)
{
    return a->product == b->product && memcmp(a->maker, b->maker, 3) == 0;
}

static size_t encode(uint8_t *blob)
{
    memcpy(blob, magic, sizeof magic);
    blob[4] = VERSION & 0xFF;
    blob[5] = VERSION >> 8;
    blob[6] = (uint8_t)list.count;
    uint8_t *p = blob + HEADER_SIZE;
    for (int i = 0; i < list.count; i++, p += ENTRY_SIZE) {
        memcpy(p, list.entries[i].id.maker, 3);
        p[3] = (uint8_t)list.entries[i].id.product;
        p[4] = (uint8_t)(list.entries[i].id.product >> 8);
        p[5] = (uint8_t)list.entries[i].aspect;
    }
    uint32_t crc = config_crc32(blob, (size_t)(p - blob));
    for (int i = 0; i < CRC_SIZE; i++)
        p[i] = (uint8_t)(crc >> (8 * i));
    return (size_t)(p - blob) + CRC_SIZE;
}

// Fills the list from a stored blob; false (logged) when it is damaged.
static bool decode(const uint8_t *blob, size_t size)
{
    if (size < HEADER_SIZE + CRC_SIZE || memcmp(blob, magic, sizeof magic) != 0) {
        fprintf(stderr, "config: stored monitor list unreadable (%zu bytes), ignored\n", size);
        return false;
    }
    int count = blob[6];
    size_t body = HEADER_SIZE + (size_t)count * ENTRY_SIZE;
    if (count > CONFIG_MONITORS || body + CRC_SIZE != size) {
        fprintf(stderr, "config: stored monitor list has %d monitors in %zu bytes, ignored\n",
                count, size);
        return false;
    }
    uint32_t crc = (uint32_t)blob[body] | (uint32_t)blob[body + 1] << 8 |
                   (uint32_t)blob[body + 2] << 16 | (uint32_t)blob[body + 3] << 24;
    if (crc != config_crc32(blob, body)) {
        fprintf(stderr, "config: stored monitor list fails the checksum, ignored\n");
        return false;
    }
    const uint8_t *p = blob + HEADER_SIZE;
    for (int i = 0; i < count; i++, p += ENTRY_SIZE) {
        Entry *e = &list.entries[i];
        memcpy(e->id.maker, p, 3);
        e->id.maker[3] = '\0';
        e->id.product = (uint16_t)(p[3] | p[4] << 8);
        e->aspect = p[5] == OUTPUT_ASPECT_16_9 ? OUTPUT_ASPECT_16_9 : OUTPUT_ASPECT_4_3;
    }
    list.count = count;
    return true;
}

static void load(void)
{
    if (list.loaded)
        return;
    list.loaded = true;
    uint8_t blob[CONFIG_MONITORS_MAX];
    size_t size = config_storage_read(CONFIG_AREA_MONITORS, blob, sizeof blob);
    if (size > 0 && decode(blob, size))
        printf("config: %d monitor%s with a saved aspect ratio\n", list.count,
               list.count == 1 ? "" : "s");
}

static int find(const MonitorId *monitor)
{
    for (int i = 0; i < list.count; i++)
        if (same_monitor(&list.entries[i].id, monitor))
            return i;
    return -1;
}

bool config_monitor_aspect(const MonitorId *monitor, OutputAspect *out)
{
    load();
    int i = find(monitor);
    if (i < 0)
        return false;
    *out = list.entries[i].aspect;
    return true;
}

bool config_save_monitor_aspect(const MonitorId *monitor, bool automatic, OutputAspect aspect)
{
    load();
    int i = find(monitor);
    if (automatic && i < 0)
        return true;                               // nothing to remove
    if (!automatic && i == 0 && list.entries[0].aspect == aspect)
        return true;                               // already first, same choice
    if (i >= 0) {                                  // out of its place
        memmove(&list.entries[i], &list.entries[i + 1],
                (size_t)(list.count - i - 1) * sizeof list.entries[0]);
        list.count--;
    }
    if (!automatic) {                              // in front; the last drops out when full
        int keep = list.count < CONFIG_MONITORS ? list.count : CONFIG_MONITORS - 1;
        memmove(&list.entries[1], &list.entries[0], (size_t)keep * sizeof list.entries[0]);
        list.entries[0] = (Entry){ *monitor, aspect };
        list.count = keep + 1;
    }
    uint8_t blob[BLOB_MAX];
    size_t size = encode(blob);
    if (!config_storage_write(CONFIG_AREA_MONITORS, blob, size)) {
        fprintf(stderr, "config: aspect ratio of monitor %s %04X not saved\n", monitor->maker,
                monitor->product);
        return false;
    }
    printf("config: monitor %s %04X: %s saved (%d in the list)\n", monitor->maker,
           monitor->product, automatic ? "Auto" : aspect == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3",
           list.count);
    return true;
}
