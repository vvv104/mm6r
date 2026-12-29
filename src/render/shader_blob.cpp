#include "mm6r/render/shader_blob.h"

#include "mm6r/shaders/fireshadow.h"
#include "mm6r/shaders/world.h"

namespace mm6r::render {

std::span<const std::uint8_t> findShader(const shaders::Blob* table, std::string_view profile) {
    for (const shaders::Blob* blob = table; blob->profile != nullptr; ++blob) {
        if (profile == blob->profile) {
            return {blob->data, blob->size};
        }
    }
    return {};
}

namespace {

// Reads a shader's bytes in order, little-endian; past their end it fails and
// stays failed.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : m_bytes(bytes) {}

    [[nodiscard]] bool failed() const noexcept { return m_failed; }

    void skip(std::size_t count) {
        if (m_failed || count > m_bytes.size() - m_at) {
            m_failed = true;
            return;
        }
        m_at += count;
    }

    std::uint32_t number(std::size_t bytes) {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < bytes; ++i) {
            if (m_failed || m_at >= m_bytes.size()) {
                m_failed = true;
                return 0;
            }
            value |= static_cast<std::uint32_t>(m_bytes[m_at++]) << (8U * i);
        }
        return value;
    }

private:
    std::span<const std::uint8_t> m_bytes;
    std::size_t m_at = 0;
    bool m_failed = false;
};

constexpr std::size_t kAlignment = 256;

std::size_t aligned(std::size_t bytes) {
    return (bytes + kAlignment - 1) / kAlignment * kAlignment;
}

} // namespace

std::optional<std::uint16_t> uniformBytes(std::span<const std::uint8_t> shader) {
    // Its kind (V, F or C, then SH) and the version of the format.
    if (shader.size() < 4 || (shader[0] != 'V' && shader[0] != 'F' && shader[0] != 'C') || shader[1] != 'S' ||
        shader[2] != 'H') {
        return std::nullopt;
    }
    const unsigned version = shader[3];
    constexpr unsigned kFirstKnown = 6;
    if (version < kFirstKnown) {
        return std::nullopt;
    }
    Reader read(shader);
    read.skip(4 + 4 + 4); // the kind, the hash of the input and of the output
    const std::uint32_t count = read.number(2);
    for (std::uint32_t i = 0; i < count && !read.failed(); ++i) {
        read.skip(read.number(1)); // the name
        read.skip(1 + 1 + 2 + 2);  // its type, count, register and registers
        constexpr unsigned kTextureData = 8;
        constexpr unsigned kTextureFormat = 10;
        if (version >= kTextureData) {
            read.skip(1 + 1); // the texture's kind and dimension
        }
        if (version >= kTextureFormat) {
            read.skip(2); // and its format
        }
    }
    read.skip(read.number(4) + 1);                           // the code, and a zero after it
    read.skip(2 * static_cast<std::size_t>(read.number(1))); // the attributes
    const std::uint32_t bytes = read.number(2);
    if (read.failed()) {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(bytes);
}

namespace {

std::optional<std::size_t> drawUniformBytes(const shaders::Blob* vertexTable,
                                            const shaders::Blob* fragmentTable, std::string_view profile) {
    const auto vertex = uniformBytes(findShader(vertexTable, profile));
    const auto fragment = uniformBytes(findShader(fragmentTable, profile));
    if (!vertex || !fragment) {
        return std::nullopt;
    }
    return aligned(*vertex) + aligned(*fragment);
}

} // namespace

std::optional<std::size_t> worldDrawUniformBytes(std::string_view profile) {
    return drawUniformBytes(shaders::kShader_vs_world, shaders::kShader_fs_world, profile);
}

std::optional<std::size_t> fireShadowDrawUniformBytes(std::string_view profile) {
    return drawUniformBytes(shaders::kShader_vs_fireshadow, shaders::kShader_fs_fireshadow, profile);
}

} // namespace mm6r::render
