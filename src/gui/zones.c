#include "zones.h"

#include <stdio.h>

static_assert(FORTUNA_GUI_ZONE_SETS >= 1 && FORTUNA_GUI_ZONE_SETS < GUI_ZONE_SET_NONE,
              "zone set numbers are a byte, 255 meaning none");

static struct {
    GuiZone zones[FORTUNA_GUI_MAX_ZONES];
    int count;
} sets[FORTUNA_GUI_ZONE_SETS];

void gui_zones_clear(void)
{
    for (int s = 0; s < FORTUNA_GUI_ZONE_SETS; s++)
        sets[s].count = 0;
}

static bool action_valid(uint8_t action)
{
    return (action >= GUI_ZONE_MOVE && action <= GUI_ZONE_RESIZE_BOTTOM_RIGHT)
           || action >= GUI_ZONE_BUTTON;
}

bool gui_zones_define(uint8_t set, const GuiZone *zones, int count)
{
    const char *why = set >= FORTUNA_GUI_ZONE_SETS ? "no such set"
                      : count > FORTUNA_GUI_MAX_ZONES ? "too many zones"
                                                      : nullptr;
    for (int i = 0; why == nullptr && i < count; i++)
        if (!action_valid(zones[i].action)) {
            fprintf(stderr, "gui: zone %d has reserved action %u\n", i, zones[i].action);
            why = "reserved action";
        }
    if (why != nullptr) {
        fprintf(stderr, "gui: zone set %u (%d zones) dropped: %s (%d sets of up to %d)\n", set,
                count, why, FORTUNA_GUI_ZONE_SETS, FORTUNA_GUI_MAX_ZONES);
        return false;
    }
    for (int i = 0; i < count; i++)
        sets[set].zones[i] = zones[i];
    sets[set].count = count;
    printf("gui: zone set %u defined, %d zone%s\n", set, count, count == 1 ? "" : "s");
    return true;
}

// A start coordinate counts from the near edge when >= 0, the far one when
// < 0; an end coordinate from the near edge when > 0, the far one when <= 0.
static int start_at(int v, int size) { return v >= 0 ? v : size + v; }
static int end_at(int v, int size) { return v > 0 ? v : size + v; }

GuiRect gui_zone_rect(const GuiZone *zone, uint16_t w, uint16_t h)
{
    int x1 = start_at(zone->x1, w), x2 = end_at(zone->x2, w);
    int y1 = start_at(zone->y1, h), y2 = end_at(zone->y2, h);
    if (x2 <= x1 || y2 <= y1)
        return (GuiRect){};
    return (GuiRect){ (int16_t)x1, (int16_t)y1, (uint16_t)(x2 - x1), (uint16_t)(y2 - y1) };
}

bool gui_zone_contains(const GuiZone *zone, uint16_t w, uint16_t h, int x, int y)
{
    GuiRect r = gui_zone_rect(zone, w, h);
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

bool gui_zones_find(uint8_t set, uint16_t w, uint16_t h, int x, int y, GuiZone *zone)
{
    if (set >= FORTUNA_GUI_ZONE_SETS)
        return false;
    for (int i = 0; i < sets[set].count; i++)
        if (gui_zone_contains(&sets[set].zones[i], w, h, x, y)) {
            *zone = sets[set].zones[i];
            return true;
        }
    return false;
}
