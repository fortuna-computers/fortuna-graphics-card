// GUI mode's window table (doc/modules/gui.md): the windows the host's
// window manager drives, the drawing target, and what needs repainting.
// Knows nothing about command bytes or events: src/comm/gui_commands.c turns
// commands into these calls and exposures into Expose events.
//
// Windows share the framebuffer and own no pixels: each one shows what no
// window above it covers (its visible region, region.h). Drawing into the
// target is clipped to the target part's visible region through the
// framebuffer's clip; whatever shows up again (create, destroy) is filled
// with the window's background and reported to repaint.
//
// Each window's insets split it into a frame (the ring the host's window
// manager decorates) and a client area (the application's); exposures and
// drawing go to one part at a time, in that part's coordinates.
//
// One window has the focus (the keyboard's); a press raises and focuses
// the window under the pointer (gui_press), found by gui_hit.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

#ifndef FORTUNA_GUI_MAX_WINDOWS
#define FORTUNA_GUI_MAX_WINDOWS 32
#endif

// Grab width inside: px of the client area along each framed edge where a
// left press reaches the frame's zones (gui_edge_zone), so thin borders are
// easy to grab without drawing them wider.
#ifndef FORTUNA_GUI_GRAB_INSIDE
#define FORTUNA_GUI_GRAB_INSIDE 5
#endif

// Placement by the card: each new window a step down and right of the
// previous one (gui.md § Automatic placement).
#ifndef FORTUNA_GUI_CASCADE_STEP
#define FORTUNA_GUI_CASCADE_STEP 24
#endif

static_assert(FORTUNA_GUI_MAX_WINDOWS >= 1 && FORTUNA_GUI_MAX_WINDOWS <= 255,
              "FORTUNA_GUI_MAX_WINDOWS counts the root and must fit the info query's byte");

enum {
    GUI_ROOT = 0,
    GUI_ROOT_BACKGROUND = 0,   // black on entering GUI mode (gui_set_background)
    GUI_BACKGROUND_NONE = 255, // the card doesn't fill exposed areas
    GUI_EXPOSE_RECTS = 4,      // more for one part: one rectangle around them all
    GUI_PLACE_AUTO = -32768,   // x and y both: the card places the window
};

// Window flags (create): the protocol's bits.
enum {
    GUI_FLAG_POPUP = 1 << 0,    // stacks above every normal window
    GUI_FLAG_MOTION = 1 << 1,   // mouse-motion events (also 0x96)
    GUI_FLAG_ON_TOP = 1 << 2,   // reserved (always on top, a later version)
};

typedef enum { GUI_PART_CLIENT = 0, GUI_PART_FRAME = 1 } GuiPart;

typedef struct {
    int16_t x, y;
    uint16_t w, h;
} GuiRect;

// Frame widths around the client area. All 0: no frame. Larger than the
// window: the client area is empty and the frame is the whole window.
typedef struct {
    uint16_t top, left, bottom, right;
} GuiInsets;

// What a new window is (create).
typedef struct {
    uint16_t id;
    GuiRect rect;          // outer rectangle on screen; x = y = GUI_PLACE_AUTO:
                           // the card places it, w = h = 0: the default size
    uint8_t background;    // GUI_BACKGROUND_NONE: not filled
    uint8_t flags;         // GUI_FLAG_POPUP, GUI_FLAG_MOTION
    GuiInsets insets;      // all 0 for a popup (the caller checks)
} GuiWindowSpec;

// An area of a window that needs repainting, already filled with the
// window's background, in the part's coordinates. count: exposures still to
// come for that window (0 = last); one window's come in a row.
typedef void (*GuiExposeFn)(uint16_t window, GuiPart part, GuiRect area, uint8_t count);

// The geometry the card chose for a window (placement, default size),
// reported before its exposures.
typedef void (*GuiConfiguredFn)(uint16_t window, GuiRect rect);

// The focus moved from previous to window (a press, set focus, or the
// focused window destroyed). Reported before the exposures the same change
// causes, so a host repaints them with the new focus.
typedef void (*GuiFocusFn)(uint16_t window, uint16_t previous);

// Where the window table reports what changes.
typedef struct {
    GuiExposeFn expose;
    GuiConfiguredFn configured;
    GuiFocusFn focus;
} GuiReports;

// Enters GUI mode on fb (already switched to its resolution): creates the
// root (the whole screen, insets 0), fills it with its background, targets
// its client area, gives it the focus and reports one exposure for it. The
// cascade of placed windows starts again at the top-left.
void gui_enter(Framebuffer *fb, const GuiReports *reports);

// Destroys every window (any mode switch). Does nothing outside GUI mode.
void gui_leave(void);

bool gui_active(void);

// Creates a window on top of its layer (popups above normal windows) and
// exposes what shows of it. When the spec asks for placement by the card
// or the default size, the chosen geometry is reported first (configured):
// the default size is half the screen each way; placed windows cascade from
// (step, step), a step down and right each, starting again at (step, step)
// when the next one would leave the screen. Returns false, after logging, when the id is 0
// or in use, or the table is full. Byte-level checks (flags, sizes) are the
// caller's.
bool gui_create(const GuiWindowSpec *spec);

// Destroys a window and exposes what it uncovers; destroying the target
// leaves no target. Destroying the focused window gives the focus to the
// topmost normal window left (popups skipped), else the root. Returns
// false, after logging, for the root or an unknown id.
bool gui_destroy(uint16_t id);

// Gives a window new insets; the whole window is exposed again (both
// parts, filled with its background). Returns false, after logging, for the
// root, a popup or an unknown id. The same insets again change nothing.
bool gui_set_insets(uint16_t id, GuiInsets insets);

// The color the window's newly visible areas are filled with from now on
// (GUI_BACKGROUND_NONE: not filled); the root's too. Fills and exposes
// nothing now. Returns false, after logging, for an unknown id; the same
// color again changes nothing.
bool gui_set_background(uint16_t id, uint8_t color);

// Moves or resizes a window (configure), keeping its place in the stack.
// A move (same size) copies the pixels it showed and still shows, and
// exposes only what shows of it that it didn't show before; a resize
// exposes all of it. Either way the windows below get what it uncovers.
// Returns false, after logging, for the root or an unknown id. The same
// rectangle again changes nothing. Byte-level checks (sizes) are the caller's.
bool gui_configure(uint16_t id, GuiRect rect);

// The ids of the windows, root first, bottom to top (up to max); returns
// how many.
int gui_window_ids(uint16_t *ids, int max);

// A part's whole area in its own coordinates ((0, 0), its width and
// height); empty for an unknown window or an empty part.
GuiRect gui_part_area(uint16_t window, GuiPart part);

// Drawing commands then draw into this part of the window, with no clip
// rectangle. Returns false, after logging, when the window doesn't exist or
// the part is unknown: no target is left then.
bool gui_set_target(uint16_t window, GuiPart part);

// Drawing into the target is then clipped to this rectangle (the target
// part's coordinates) as well as to what the part shows; an empty one draws
// nothing. It follows the window when it moves, and lasts until the next
// gui_set_target, the target's destruction or a mode switch. Returns false,
// after logging, when there is no target.
bool gui_set_clip(GuiRect clip);

// Whether a target is set (false: drawing commands are dropped).
bool gui_has_target(void);

// Whether drawing into the target can change anything: the target is a
// double-buffered client area (its back buffer), or some of the target
// part shows (false for an empty part, such as the root's frame, or one
// covered by other windows).
bool gui_target_visible(void);

// What drawing commands draw into: the screen framebuffer (clipped to the
// target), or, when the target is a double-buffered client area, its back
// buffer as a framebuffer of the client's size, clipped to the clip
// rectangle. Valid until the windows or the target change (and across a
// defragment only if asked again).
Framebuffer *gui_target_fb(void);

// Scroll (0x2E) in the target part, within the clip rectangle, with the
// command's signs (positive dx: contents move left, positive dy: up).
// A double-buffered client area scrolls its back buffer, what comes in is
// filled with color. On screen, pixels are copied only where source and
// destination both show; the others get color, and those whose source was
// in the part but didn't show (covered, off the screen) are reported as
// exposures. Returns false, after logging, when there is no target.
bool gui_scroll(int dx, int dy, uint8_t color);

// ---- Double buffering (protocol.md § Window double buffer) --------------------

// Turns a window's double buffering on or off. On: two buffers the size of
// its client area are taken from the slot arena, both holding what the
// client area shows (covered parts: its background, black for none), and
// the whole client area is reported as one exposure. From then on the
// card repaints the client area from the front buffer, without exposures,
// except when the buffers are made again for a new client size (configure,
// insets), filled with the background and reported whole; if those don't
// fit, the window goes back to a single buffer (logged). Off: the buffers
// are freed, the screen keeps what it shows. Returns false, after logging,
// for an unknown id or when the buffers don't fit (the window stays as it
// was). The same state again changes nothing.
bool gui_set_double_buffer(uint16_t id, bool on);

bool gui_has_double_buffer(uint16_t id);
bool gui_window_exists(uint16_t id);

// The swap, called at the VSync: the window's back buffer becomes the
// front one and is copied to what its client area shows, top rows first.
// A single-buffered window: nothing to do. Returns false, after logging,
// for an unknown id.
bool gui_swap_window(uint16_t id);

// "Frame shown" events after the window's swaps: on or off (off when
// created). Returns false, after logging, for an unknown id.
bool gui_set_frame_events(uint16_t id, bool on);
bool gui_wants_frame_events(uint16_t id);

// ---- Focus and input ---------------------------------------------------------

// Where a screen point lands: the topmost window there, the part (client
// unless the point is in the frame), and the point in that part's
// coordinates. The root's client area when no other window is there.
typedef struct {
    uint16_t window;
    GuiPart part;
    int16_t x, y;
} GuiHit;

GuiHit gui_hit(int x, int y);

// A window's outer rectangle on screen; false for an unknown window.
bool gui_window_rect(uint16_t window, GuiRect *rect);

// A window's insets; false for an unknown window.
bool gui_window_insets(uint16_t window, GuiInsets *insets);

// Where a window part's (0, 0) is on screen; false for an unknown window.
bool gui_part_origin(uint16_t window, GuiPart part, int *x, int *y);

uint16_t gui_focus(void);

// Set focus: the window gets the focus (reported if it moves) and is
// raised to the top of its layer, exposing what was covered of it. Returns
// false, after logging, for an unknown id.
bool gui_set_focus(uint16_t id);

// A mouse button pressed on a window: raised and focused, as with
// gui_set_focus, except a popup, which is only raised (the focus stays).
void gui_press(uint16_t id);

// Mouse-motion events for a window: on or off (0x96, or the create flag).
// Returns false, after logging, for an unknown id.
bool gui_set_motion(uint16_t id, bool on);

// Whether a window wants motion events (false for an unknown id).
bool gui_wants_motion(uint16_t id);

// ---- Zones (zones.h) -------------------------------------------------------

// The zone set a window's frame uses (new normal windows: set 0), or
// GUI_ZONE_SET_NONE. Returns false, after logging, for the root, a popup,
// an unknown window or set.
bool gui_set_zone_set(uint16_t id, uint8_t set);

typedef struct GuiZone GuiZone;

// The first zone of the window's set holding (x, y), in frame coordinates
// (the press is known to be in the frame); false for none, or a window
// with no frame or that doesn't exist.
bool gui_frame_zone(uint16_t window, int x, int y, GuiZone *zone);

// A left press in a client area (hit) within FORTUNA_GUI_GRAB_INSIDE px of
// an edge that has a frame: if a zone holds the frame pixel just beyond
// that edge (a corner first, then either edge alone), hit becomes that
// frame pixel and zone that zone. False otherwise (hit unchanged).
bool gui_edge_zone(GuiHit *hit, GuiZone *zone);
