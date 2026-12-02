// Frame zones (doc/modules/gui.md § Zones): rectangles on a window's frame
// that the WM defines, each with an action: move, resize by an edge or a
// corner, or button N. Zones live in numbered sets, one per window style;
// each window points at one set (windows.h, gui_set_zone_set).
//
// A zone's corners are in frame coordinates, each coordinate anchored on its
// own, so a zone follows its window's size: start (x1, y1) >= 0 counts from
// the left/top, < 0 from the right/bottom; end (x2, y2), exclusive, > 0
// counts from the left/top, <= 0 from the right/bottom (0 = the edge).
#pragma once

#include "windows.h"

#include <stdint.h>

#ifndef FORTUNA_GUI_ZONE_SETS
#define FORTUNA_GUI_ZONE_SETS 8
#endif
#ifndef FORTUNA_GUI_MAX_ZONES
#define FORTUNA_GUI_MAX_ZONES 16
#endif

enum {
    GUI_ZONE_SET_NONE = 255,   // a window with no zones (popups, the root)
    GUI_ZONE_MOVE = 1,
    GUI_ZONE_RESIZE_TOP = 2,
    GUI_ZONE_RESIZE_BOTTOM_RIGHT = 9,   // 2..9: top, bottom, left, right, then the corners
    GUI_ZONE_BUTTON = 0x80,             // 0x80 + N: button N (0-127)
};

struct GuiZone {
    int16_t x1, y1, x2, y2;
    uint8_t action;
};

// Every set empty (entering GUI mode).
void gui_zones_clear(void);

// Replaces a set's zones (count may be 0: an empty set). Returns false,
// after logging, when the set number is out of range, count is too large
// or an action is reserved; the set is then left as it was.
bool gui_zones_define(uint8_t set, const GuiZone *zones, int count);

// The zone's rectangle on a frame of w x h, in frame coordinates; empty
// (w or h 0) when it resolves to nothing.
GuiRect gui_zone_rect(const GuiZone *zone, uint16_t w, uint16_t h);

// Whether (x, y), in frame coordinates, is in the zone on a frame of w x h.
bool gui_zone_contains(const GuiZone *zone, uint16_t w, uint16_t h, int x, int y);

// The first zone of a set holding (x, y) on a frame of w x h; false when
// none does (or set is GUI_ZONE_SET_NONE).
bool gui_zones_find(uint8_t set, uint16_t w, uint16_t h, int x, int y, GuiZone *zone);

