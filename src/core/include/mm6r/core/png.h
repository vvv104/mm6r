#pragma once

#include "mm6r/core/image.h"

#include <cstddef>
#include <vector>

namespace mm6r::core {

// Encodes an image as a PNG file: 8-bit RGBA, no interlacing, every row
// with filter type 0. For debug dumps and tools; not tuned for size.
[[nodiscard]] std::vector<std::byte> encodePng(const Image& image);

} // namespace mm6r::core
