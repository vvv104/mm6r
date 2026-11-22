#include "mm6r/assets/smacker_video.h"

#include <smacker.h>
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
