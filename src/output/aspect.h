// Monitor-shape rules shared by every output (output.h): which resolutions
// each shape shows, and the screen a framebuffer is shown on.
#pragma once

#include "output/output.h"

#include <stdio.h>

enum {
    OUTPUT_SCREEN_HEIGHT = 480,
    OUTPUT_SCREEN_WIDTH_4_3 = 640,    // signal 640x480@60
    OUTPUT_SCREEN_WIDTH_16_9 = 848,   // signal 848x480@60
    // 4:3 picture on a 16:9 screen: black on each side
    OUTPUT_PILLAR = (OUTPUT_SCREEN_WIDTH_16_9 - OUTPUT_SCREEN_WIDTH_4_3) / 2,
};

static inline bool output_resolution_is_wide(FbResolution resolution)
{
    return resolution >= FB_RES_848X480 && resolution < FB_RES_COUNT;
}

// The 4:3 resolution with the same rows: 848x480 -> 640x480, 848x240 ->
// 640x240, 424x240 -> 320x240; a 4:3 one stays.
static inline FbResolution output_narrow_resolution(FbResolution resolution)
{
    return output_resolution_is_wide(resolution)
               ? (FbResolution)(resolution - FB_RES_848X480 + FB_RES_640X480)
               : resolution;
}

static inline uint8_t output_aspect_resolutions(OutputAspect aspect)
{
    uint8_t narrow = 1u << FB_RES_640X480 | 1u << FB_RES_640X240 | 1u << FB_RES_320X240;
    uint8_t wide = 1u << FB_RES_848X480 | 1u << FB_RES_848X240 | 1u << FB_RES_424X240;
    return aspect == OUTPUT_ASPECT_16_9 ? narrow | wide : narrow;
}

static inline int output_screen_width(OutputAspect aspect)
{
    return aspect == OUTPUT_ASPECT_16_9 ? OUTPUT_SCREEN_WIDTH_16_9 : OUTPUT_SCREEN_WIDTH_4_3;
}

// Whether `aspect` can replace the current one while `shown` is on screen
// (null: nothing shown yet); logs why not.
static inline bool output_aspect_allowed(OutputAspect aspect, const Framebuffer *shown)
{
    if (aspect != OUTPUT_ASPECT_4_3 && aspect != OUTPUT_ASPECT_16_9) {
        fprintf(stderr, "output: unknown aspect ratio %d\n", (int)aspect);
        return false;
    }
    if (aspect == OUTPUT_ASPECT_4_3 && shown != nullptr && output_resolution_is_wide(shown->resolution)) {
        fprintf(stderr, "output: 4:3 rejected while a 16:9 resolution (%dx%d) is shown\n",
                shown->width, shown->height);
        return false;
    }
    return true;
}

// Auto (task 14.2): the monitor's shape from its EDID. The preferred mode
// comes first: it is a flat panel's native one, and every OS uses it, so a
// wrong one gets noticed (the screen size is only informative, and the
// bench monitor gets it wrong). The screen size only when there is no
// preferred mode. 16:9 from a width/height ratio of 1.5 up (16:10 too), 4:3
// below (5:4 too). False when the EDID gives neither.
static inline bool output_aspect_from_edid(const Edid *edid, OutputAspect *out)
{
    unsigned w = 0, h = 0;
    if (edid->has_preferred && edid->preferred.width > 0 && edid->preferred.height > 0) {
        w = edid->preferred.width;
        h = edid->preferred.height;
    } else if (edid->width_cm > 0 && edid->height_cm > 0) {
        w = edid->width_cm;
        h = edid->height_cm;
    } else {
        return false;
    }
    *out = 2 * w >= 3 * h ? OUTPUT_ASPECT_16_9 : OUTPUT_ASPECT_4_3;
    return true;
}
