// The demo's paintings as FVB files in flash (paintings.c, made by
// tools/demo-art/paintings.py with fvb-convert).
#pragma once

#include <stddef.h>
#include <stdint.h>

// The Great Wave off Kanagawa, 640x430, Floyd-Steinberg.
extern const uint8_t art_great_wave[];
extern const size_t art_great_wave_size;

// American Gothic, 320x386, Floyd-Steinberg.
extern const uint8_t art_american_gothic[];
extern const size_t art_american_gothic_size;

// The farmer's face, 84x100, three ways: nearest color, 4x4 Bayer,
// Floyd-Steinberg.
extern const uint8_t art_gothic_face_none[];
extern const size_t art_gothic_face_none_size;
extern const uint8_t art_gothic_face_ordered[];
extern const size_t art_gothic_face_ordered_size;
extern const uint8_t art_gothic_face_fs[];
extern const size_t art_gothic_face_fs_size;
