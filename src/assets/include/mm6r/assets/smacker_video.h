#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace mm6r::assets {

// A Smacker video (03-data-formats.md: the videos of anims/*.vid) decoded
// frame by frame with libsmacker; its sound decoded whole apart (sound).
// The bytes passed to open must outlive the video.
class SmackerVideo {
public:
    // Fails on bytes that are not a Smacker file.
    static core::Result<SmackerVideo> open(std::span<const std::byte> bytes);
    // The sound of the video, its first audio track, as a WAV file (PCM as
    // the track has it); empty if it has none. Fails as open does.
    static core::Result<std::vector<std::byte>> sound(std::span<const std::byte> bytes);

    SmackerVideo(SmackerVideo&&) noexcept;
    SmackerVideo& operator=(SmackerVideo&&) noexcept;
    SmackerVideo(const SmackerVideo&) = delete;
    SmackerVideo& operator=(const SmackerVideo&) = delete;
    ~SmackerVideo();

    [[nodiscard]] u32 width() const noexcept { return m_width; }
    [[nodiscard]] u32 height() const noexcept { return m_height; }
    [[nodiscard]] std::size_t frameCount() const noexcept { return m_frameCount; }
    [[nodiscard]] double frameSeconds() const noexcept { return m_frameSeconds; }
    // Which frame `frame` shows, 0 the first.
    [[nodiscard]] std::size_t frameIndex() const noexcept { return m_frame; }

    // The current frame in RGBA, opaque.
    [[nodiscard]] const core::Image& frame() const noexcept { return m_image; }

    // Decodes the next frame; after the last, the first again.
    core::Result<void> next();

private:
    struct Closer {
        void operator()(void* video) const noexcept;
    };

    SmackerVideo() = default;
    void decode();

    std::unique_ptr<void, Closer> m_video;
    u32 m_width = 0;
    u32 m_height = 0;
    bool m_doubledLines = false; // the file stores every other line
    std::size_t m_frameCount = 0;
    double m_frameSeconds = 0.0;
    std::size_t m_frame = 0;
    core::Image m_image;
};

} // namespace mm6r::assets
