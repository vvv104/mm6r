#pragma once

#include "mm6r/core/image.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace mm6r::assets {

// The version of how the images are made: raised whenever the drawing of one
// changes, so that they are kept in a directory of their own and made anew.
inline constexpr int kMadeVersion = 2;

// Images the game makes itself (the overlay's rings, tubes, frames, round
// buttons) kept as PNG files in a directory beside the game's data, so that
// each is made once and only read after (07-asset-pipeline.md). They are a
// working set, loose files, to be packed once the interface is settled.
// The image of a PNG file; nullopt if there is none or it does not decode.
[[nodiscard]] std::optional<core::Image> readPngFile(const std::filesystem::path& path);

class MadeImages {
public:
    // `directory` empty: nothing is kept, every image is made anew.
    explicit MadeImages(std::filesystem::path directory = {}) : m_directory(std::move(directory)) {}

    // The image `key` names: read from its file when there is one, else
    // made by `make` and written there (a failure to write only loses the
    // keeping). The key holds everything the image depends on, its size too.
    [[nodiscard]] core::Image get(std::string_view key, const std::function<core::Image()>& make) const;

    // The file of `key` in the directory: its letters, digits, '-', '_' and
    // '.' kept, any other character made '_', then ".png".
    [[nodiscard]] static std::string fileName(std::string_view key);

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return m_directory; }

private:
    std::filesystem::path m_directory;
};

} // namespace mm6r::assets
