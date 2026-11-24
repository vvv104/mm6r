// The one place the code of stb_image, a header-only library from Conan, is
// compiled: PNG only, for the images the game keeps (made_images.cpp).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
