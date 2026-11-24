#include "mm6r/assets/made_images.h"

#include "mm6r/core/png.h"

#include <cstddef>
#include <fstream>
#include <iterator>
#include <optional>
#include <stb_image.h>
#include <system_error>
#include <vector>

namespace mm6r::assets {

namespace {

// The image of a PNG file; nullopt if there is none or it does not decode.
std::optional<core::Image> readPng(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    int width = 0;
    int height = 0;
    int channels = 0;
    constexpr int kRgba = 4;
    stbi_uc* pixels =
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()),
                              &width, &height, &channels, kRgba);
    if (pixels == nullptr) {
        return std::nullopt;
    }
    core::Image image(static_cast<u32>(width), static_cast<u32>(height));
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            const std::size_t at = ((std::size_t{y} * image.width()) + x) * kRgba;
            image.at(x, y) = {.r = pixels[at], .g = pixels[at + 1], .b = pixels[at + 2], .a = pixels[at + 3]};
        }
    }
    stbi_image_free(pixels);
    return image;
}

void writePng(const std::filesystem::path& path, const core::Image& image) {
    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);
    const auto bytes = core::encodePng(image);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

std::string MadeImages::fileName(std::string_view key) {
    std::string name;
    name.reserve(key.size() + 4);
    for (const char c : key) {
        const bool kept = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                          c == '-' || c == '_' || c == '.';
        name.push_back(kept ? c : '_');
    }
    return name + ".png";
}

core::Image MadeImages::get(std::string_view key, const std::function<core::Image()>& make) const {
    if (m_directory.empty()) {
        return make();
    }
    const auto path = m_directory / fileName(key);
    if (auto read = readPng(path)) {
        return std::move(*read);
    }
    auto image = make();
    writePng(path, image);
    return image;
}

} // namespace mm6r::assets
