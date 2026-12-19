// The one place the code of stb_image, a header-only library from Conan, is
// compiled: PNG and JPEG, for the images the game keeps (made_images.cpp)
// and the pictures of the art pack's models (model.cpp).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb_image.h>
