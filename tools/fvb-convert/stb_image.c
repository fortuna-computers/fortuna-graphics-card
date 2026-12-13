// The converter's stb_image translation unit: the three input formats only.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"

// And the PNG writer, for --to-png.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
