#include "mm6r/data/font.h"

#include <format>
#include <string>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderBytes = 0x20;
constexpr std::size_t kGlyphCount = 256;
constexpr std::size_t kMetricsBytes = 12;
constexpr std::size_t kOffsetsAt = kHeaderBytes + (kGlyphCount * kMetricsBytes);
constexpr std::size_t kPixelsAt = kOffsetsAt + (kGlyphCount * 4);
constexpr std::size_t kHeightAt = 5;

std::uint32_t u32At(std::span<const std::byte> bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(bytes[at + i]) << (8U * i);
    }
    return value;
}

} // namespace

Result<Font> Font::parse(std::span<const std::byte> bytes, std::string_view source) {
    if (bytes.size() < kPixelsAt) {
        return makeError("too short for a font", std::string(source));
    }
    Font font;
    font.m_first = static_cast<std::uint8_t>(bytes[0]);
    font.m_last = static_cast<std::uint8_t>(bytes[1]);
    font.m_height = static_cast<int>(bytes[kHeightAt]);
    const auto pixels = bytes.subspan(kPixelsAt);
    font.m_pixels.reserve(pixels.size());
    for (const auto b : pixels) {
        font.m_pixels.push_back(static_cast<std::uint8_t>(b));
    }
    for (std::size_t c = font.m_first; c <= font.m_last; ++c) {
        const std::size_t at = kHeaderBytes + (c * kMetricsBytes);
        Metrics metrics{.before = static_cast<std::int32_t>(u32At(bytes, at)),
                        .width = static_cast<std::int32_t>(u32At(bytes, at + 4)),
                        .after = static_cast<std::int32_t>(u32At(bytes, at + 8)),
                        .offset = u32At(bytes, kOffsetsAt + (c * 4))};
        const auto size = static_cast<std::size_t>(metrics.width) * static_cast<std::size_t>(font.m_height);
        if (metrics.width < 0 || metrics.offset + size > font.m_pixels.size()) {
            return makeError("a glyph runs past the end", std::format("{}: character {}", source, c));
        }
        font.m_metrics[c] = metrics;
    }
    return font;
}

Font::Glyph Font::glyph(std::uint8_t c) const noexcept {
    if (c < m_first || c > m_last) {
        return {};
    }
    const auto& metrics = m_metrics[c];
    const auto size = static_cast<std::size_t>(metrics.width) * static_cast<std::size_t>(m_height);
    return {.before = metrics.before,
            .width = metrics.width,
            .after = metrics.after,
            .pixels = std::span<const std::uint8_t>(m_pixels).subspan(metrics.offset, size)};
}

int Font::width(std::string_view text) const noexcept {
    int total = 0;
    for (const char c : text) {
        const auto g = glyph(static_cast<std::uint8_t>(c));
        total += g.before + g.width + g.after;
    }
    return total;
}

} // namespace mm6r::data
