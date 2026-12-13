#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace mm6r::app {

// `name` (Windows-1252, as the original's fonts and files) with the typed
// `text` (UTF-8) after it, up to `longest` letters; what the fonts have no
// letter for is left out.
[[nodiscard]] std::string withTyped(std::string name, std::string_view text, std::size_t longest);

} // namespace mm6r::app
