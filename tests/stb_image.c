// The one translation unit that compiles stb_image's implementation.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR   // no float conversions, so no libm
#define STBI_NO_HDR
#include "stb_image.h"
