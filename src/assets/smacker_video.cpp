#include "mm6r/assets/smacker_video.h"

#include <array>
#include <cstdint>
#include <smacker.h>
#include <string_view>
#include <utility>

namespace mm6r::assets {

using core::makeError;
using core::Result;

void SmackerVideo::Closer::operator()(void* video) const noexcept {
    smk_close(static_cast<smk>(video));
}

SmackerVideo::SmackerVideo(SmackerVideo&&) noexcept = default;
SmackerVideo& SmackerVideo::operator=(SmackerVideo&&) noexcept = default;
SmackerVideo::~SmackerVideo() = default;

Result<SmackerVideo> SmackerVideo::open(std::span<const std::byte> bytes) {
    constexpr std::size_t kSignatureBytes = 4;
    if (bytes.size() < kSignatureBytes) {
        return makeError("not a Smacker video", "too short");
    }
    // libsmacker reads the buffer without changing it.
    smk video = smk_open_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                static_cast<unsigned long>(bytes.size()));
    if (video == nullptr) {
        return makeError("not a Smacker video", "smk_open_memory");
    }
    SmackerVideo result;
    result.m_video.reset(video);
    unsigned long frame = 0;
    unsigned long frames = 0;
    double microsecondsPerFrame = 0.0;
    unsigned long width = 0;
    unsigned long height = 0;
    unsigned char yScale = SMK_FLAG_Y_NONE;
    if (smk_info_all(video, &frame, &frames, &microsecondsPerFrame) < 0 ||
        smk_info_video(video, &width, &height, &yScale) < 0 || frames == 0 || width == 0 || height == 0) {
        return makeError("a Smacker video without frames", "smk_info_all");
    }
    result.m_width = static_cast<u32>(width);
    result.m_doubledLines = yScale != SMK_FLAG_Y_NONE;
    result.m_height = static_cast<u32>(result.m_doubledLines ? height * 2 : height);
    result.m_frameCount = frames;
    result.m_frameSeconds = microsecondsPerFrame / 1'000'000.0;
    smk_enable_all(video, SMK_VIDEO_TRACK);
    if (smk_first(video) < 0) {
        return makeError("the first frame does not decode", "smk_first");
    }
    result.decode();
    return result;
}

namespace {

void putNumber(std::vector<std::byte>& out, std::uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
    }
}

void putTag(std::vector<std::byte>& out, std::string_view tag) {
    for (const char c : tag) {
        out.push_back(static_cast<std::byte>(c));
    }
}

} // namespace

Result<std::vector<std::byte>> SmackerVideo::sound(std::span<const std::byte> bytes) {
    constexpr std::size_t kSignatureBytes = 4;
    if (bytes.size() < kSignatureBytes) {
        return makeError("not a Smacker video", "too short");
    }
    const std::unique_ptr<void, Closer> opened(smk_open_memory(
        reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<unsigned long>(bytes.size())));
    auto* video = static_cast<smk>(opened.get());
    if (video == nullptr) {
        return makeError("not a Smacker video", "smk_open_memory");
    }
    unsigned long frame = 0;
    unsigned long frames = 0;
    double microsecondsPerFrame = 0.0;
    unsigned char tracks = 0;
    std::array<unsigned char, 7> channels{};
    std::array<unsigned char, 7> bits{};
    std::array<unsigned long, 7> rates{};
    if (smk_info_all(video, &frame, &frames, &microsecondsPerFrame) < 0 ||
        smk_info_audio(video, &tracks, channels.data(), bits.data(), rates.data()) < 0) {
        return makeError("a Smacker video without its header", "smk_info_audio");
    }
    std::vector<std::byte> out;
    if ((tracks & SMK_AUDIO_TRACK_0) == 0 || channels[0] == 0 || bits[0] == 0 || rates[0] == 0) {
        return out;
    }
    // The first track alone, the video left undecoded.
    smk_enable_all(video, SMK_AUDIO_TRACK_0);
    std::vector<std::byte> samples;
    for (unsigned long f = 0; f < frames; ++f) {
        if ((f == 0 ? smk_first(video) : smk_next(video)) < 0) {
            return makeError("the sound does not decode", "smk_next");
        }
        const unsigned char* chunk = smk_get_audio(video, 0);
        const unsigned long size = smk_get_audio_size(video, 0);
        if (chunk != nullptr && size > 0) {
            const auto* first = reinterpret_cast<const std::byte*>(chunk);
            samples.insert(samples.end(), first, first + size);
        }
    }
    // A WAV file: RIFF, its format chunk (PCM) and its data.
    constexpr std::uint32_t kFormatBytes = 16;
    constexpr std::uint32_t kHeaderBytes = 36;
    const auto count = static_cast<std::uint32_t>(channels[0]);
    const auto depth = static_cast<std::uint32_t>(bits[0]);
    const auto rate = static_cast<std::uint32_t>(rates[0]);
    const std::uint32_t block = count * (depth / 8U);
    const auto size = static_cast<std::uint32_t>(samples.size());
    out.reserve(samples.size() + kHeaderBytes + 8U);
    putTag(out, "RIFF");
    putNumber(out, kHeaderBytes + size, 4);
    putTag(out, "WAVE");
    putTag(out, "fmt ");
    putNumber(out, kFormatBytes, 4);
    putNumber(out, 1, 2); // PCM
    putNumber(out, count, 2);
    putNumber(out, rate, 4);
    putNumber(out, rate * block, 4);
    putNumber(out, block, 2);
    putNumber(out, depth, 2);
    putTag(out, "data");
    putNumber(out, size, 4);
    out.insert(out.end(), samples.begin(), samples.end());
    return out;
}

Result<void> SmackerVideo::next() {
    auto* video = static_cast<smk>(m_video.get());
    const char state = m_frame + 1 < m_frameCount ? smk_next(video) : smk_first(video);
    if (state < 0) {
        return makeError("a frame does not decode", "smk_next");
    }
    m_frame = m_frame + 1 < m_frameCount ? m_frame + 1 : 0;
    decode();
    return {};
}

void SmackerVideo::decode() {
    smk video = static_cast<smk>(m_video.get());
    const unsigned char* palette = smk_get_palette(video);
    const unsigned char* indices = smk_get_video(video);
    if (m_image.width() != m_width || m_image.height() != m_height) {
        m_image = core::Image(m_width, m_height);
    }
    for (u32 y = 0; y < m_height; ++y) {
        const u32 source = m_doubledLines ? y / 2 : y;
        for (u32 x = 0; x < m_width; ++x) {
            const std::size_t index = indices[(std::size_t{source} * m_width) + x];
            const unsigned char* rgb = palette + (index * 3);
            m_image.at(x, y) = {.r = rgb[0], .g = rgb[1], .b = rgb[2], .a = 255};
        }
    }
}

} // namespace mm6r::assets
