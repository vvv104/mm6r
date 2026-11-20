#include "mm6r/render/shader_blob.h"

namespace mm6r::render {

std::span<const std::uint8_t> findShader(const shaders::Blob* table, std::string_view profile) {
    for (const shaders::Blob* blob = table; blob->profile != nullptr; ++blob) {
        if (profile == blob->profile) {
            return {blob->data, blob->size};
        }
    }
    return {};
}

} // namespace mm6r::render
