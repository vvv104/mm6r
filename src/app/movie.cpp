#include "mm6r/app/movie.h"

#include "mm6r/core/log.h"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

// The key of a video's sound in the mixer.
constexpr int kVideoSound = -1;

} // namespace

std::unique_ptr<Movie> Movie::open(const assets::AssetCatalog& catalog, std::string_view name,
                                   audio::Mixer* mixer) {
    if (const auto bytes = catalog.video(name)) {
        if (auto decoded = assets::SmackerVideo::open(bytes.value())) {
            std::unique_ptr<Movie> movie(new Movie(std::move(decoded).value(), mixer));
            // Its sound with it, from its start.
            if (mixer != nullptr) {
                if (auto sound = assets::SmackerVideo::sound(bytes.value());
                    sound && !sound.value().empty()) {
                    (void)mixer->once(kVideoSound, std::make_shared<const std::vector<std::byte>>(
                                                       std::move(sound).value()));
                }
            }
            return movie;
        }
    }
    core::logger("app")->warn("{}: the video cannot be played", name);
    return nullptr;
}

Movie::Movie(assets::SmackerVideo video, audio::Mixer* mixer)
    : m_video(std::move(video)), m_mixer(mixer), m_frame(m_video.frame(), render::Texture::Filter::Linear) {
    // The music waits while the video shows (found in the exe: held at
    // 0x4a65bc, let go on at 0x4a5d7f).
    if (m_mixer != nullptr) {
        m_mixer->pauseMusic(true);
    }
}

Movie::~Movie() {
    if (m_mixer != nullptr) {
        m_mixer->stop(kVideoSound);
        m_mixer->pauseMusic(false);
    }
}

bool Movie::update(float seconds) {
    if (m_video.frameSeconds() <= 0.0) {
        return false;
    }
    m_frameTime += static_cast<double>(seconds);
    bool changed = false;
    while (m_frameTime >= m_video.frameSeconds()) {
        m_frameTime -= m_video.frameSeconds();
        // After the last frame it ends (next() would begin it again).
        if (m_video.frameIndex() + 1 >= m_video.frameCount() || !m_video.next()) {
            return false;
        }
        changed = true;
    }
    if (changed) {
        m_frame = render::Texture(m_video.frame(), render::Texture::Filter::Linear);
    }
    return true;
}

void Movie::draw(render::Canvas& canvas, IVec2 viewport) const {
    constexpr Vec2 kScreen(640.0f, 480.0f);
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = frame.y / kScreen.y;
    canvas.fill({0.0f, 0.0f}, frame, 0x000000FFU);
    const render::Canvas::Quad quad{.position = Vec2((frame.x - (kScreen.x * scale)) / 2.0f, 0.0f),
                                    .size = kScreen * scale};
    canvas.draw(m_frame, std::span(&quad, 1));
}

} // namespace mm6r::app
