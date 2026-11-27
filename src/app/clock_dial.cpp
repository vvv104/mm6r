#include "mm6r/app/clock_dial.h"

#include "mm6r/ui/clock_face.h"
#include "mm6r/ui/shapes.h"

#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <future>
#include <numbers>
#include <string_view>

namespace mm6r::app {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr std::string_view kBezel = "clock_ring.png";
constexpr float kRimWidth = 4.0f;
constexpr core::Rgba8 kInk{.r = 78, .g = 46, .b = 20, .a = 255};
constexpr std::size_t kMostTexts = 32; // of the date kept drawn

} // namespace

ClockDial::ClockDial(const assets::AssetCatalog& catalog) : m_catalog(&catalog) {
    if (auto font = catalog.font("book2.fnt")) {
        m_script = std::move(font).value();
    }
    if (auto engraving = catalog.icon("TIME_BG")) {
        m_engraving = std::move(engraving).value();
    }
}

bool ClockDial::contains(Vec2 point) const noexcept {
    const Vec2 d = point - m_centre;
    return m_radius > 0.0f && ((d.x * d.x) + (d.y * d.y)) <= m_radius * m_radius;
}

const render::Texture* ClockDial::made(const std::string& key, const auto& make) {
    auto found = m_textures.find(key);
    if (found == m_textures.end()) {
        found = m_textures
                    .emplace(key, render::Texture(m_catalog->made().get(key, make),
                                                  render::Texture::Filter::Linear))
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

const render::Texture* ClockDial::text(const std::string& text, float height) {
    if (!m_script) {
        return nullptr;
    }
    const auto key = std::format("#text:{}:{}:bold", text, std::lround(height));
    auto found = m_textures.find(key);
    if (found == m_textures.end()) {
        // The date changes once a day: what is no longer shown goes.
        if (m_textures.size() > kMostTexts) {
            std::erase_if(m_textures, [](const auto& entry) { return entry.first.starts_with("#text:"); });
        }
        found = m_textures
                    .emplace(key, render::Texture(ui::scriptText(*m_script, text, height, kInk, true),
                                                  render::Texture::Filter::Linear))
                    .first;
    }
    return &found->second;
}

const render::Texture* ClockDial::hand(char kind, int place, u32 pixels, float length, float width) {
    constexpr int kPlaces = 60;
    const auto handKey = std::format("clock-hand:{}:{}:{:.1f}:{:.2f}", kind, pixels, length, width);
    const auto keyOf = [=](int at) {
        return std::format("clock-hand:{}:{}:{}:{:.1f}:{:.2f}", kind, pixels, at, length, width);
    };
    const auto drawOf = [pixels, length, width](int at) {
        return ui::silverHand(pixels, static_cast<float>(at) * kPi / 30.0f, length, width);
    };
    const auto makeOf = [catalog = m_catalog, drawOf](const std::string& key, int at) {
        return catalog->made().get(key, [&] { return drawOf(at); });
    };
    const auto key = keyOf(place);
    auto found = m_textures.find(key);
    if (found != m_textures.end()) {
        return found->second.valid() ? &found->second : nullptr;
    }
    auto pending = m_pending.find(handKey);
    if (pending == m_pending.end()) {
        // All the hand's places, on another thread.
        pending = m_pending
                      .emplace(handKey, std::async(std::launch::async,
                                                   [keyOf, makeOf] {
                                                       std::vector<core::Image> images;
                                                       images.reserve(kPlaces);
                                                       for (int at = 0; at < kPlaces; ++at) {
                                                           images.push_back(makeOf(keyOf(at), at));
                                                       }
                                                       return images;
                                                   }))
                      .first;
    }
    if (pending->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto images = pending->second.get();
        m_pending.erase(pending);
        for (int at = 0; at < kPlaces; ++at) {
            m_textures.try_emplace(keyOf(at), images.at(static_cast<std::size_t>(at)),
                                   render::Texture::Filter::Linear);
        }
        found = m_textures.find(key);
    } else {
        // Not made yet: this place at once, drawn (its file is the other
        // thread's to write).
        found =
            m_textures.emplace(key, render::Texture(drawOf(place), render::Texture::Filter::Linear)).first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

void ClockDial::draw(render::Canvas& canvas, const Reading& reading, Vec2 centre, float radius, float scale) {
    m_centre = centre;
    m_radius = radius;
    if (!m_script || m_engraving.width() == 0) {
        return;
    }
    const auto quad = [&](const render::Texture& texture, Vec2 middle, Vec2 size) {
        const std::array<render::Canvas::Quad, 1> one{{{.position = middle - (size / 2.0f), .size = size}}};
        canvas.draw(texture, one);
    };
    const float rim = kRimWidth * scale;
    const float faceRadius = radius - (rim * 0.5f);
    const auto facePixels = static_cast<u32>(std::max(1L, std::lround(2.0f * faceRadius)));
    // The face.
    if (const auto* face = made(std::format("clock-face:{}", facePixels),
                                [&] { return ui::clockFace(m_engraving, *m_script, facePixels); })) {
        quad(*face, centre, Vec2(static_cast<float>(facePixels)));
    }
    // The moon under twelve.
    if (!reading.moon.empty()) {
        const auto moonPixels = static_cast<u32>(std::max(1L, std::lround(faceRadius * 0.4f)));
        const auto* moon = made(std::format("clock-moon:{}:{}", reading.moon, moonPixels), [&] {
            auto picture = m_catalog->icon(reading.moon);
            return picture ? ui::circleCut(picture.value(), moonPixels) : core::Image(1, 1);
        });
        if (moon != nullptr) {
            quad(*moon, centre + Vec2(0.0f, -faceRadius * 0.38f), Vec2(static_cast<float>(moonPixels)));
        }
    }
    // The date in the script: the day at nine, the month at three, the year at six.
    const float dateHeight = faceRadius * 0.24f; // bold, larger than the hours
    for (const auto& [words, at] : std::array<std::pair<std::string, Vec2>, 3>{
             {{std::to_string(reading.day), Vec2(-faceRadius * 0.46f, 0.0f)},
              {reading.month.substr(0, 3), Vec2(faceRadius * 0.44f, 0.0f)},
              {std::to_string(reading.year), Vec2(0.0f, faceRadius * 0.44f)}}}) {
        if (const auto* written = text(words, dateHeight)) {
            quad(*written, centre + at, Vec2(written->size()));
        }
    }
    // The hands, each made for each of its 60 places: the hour's moves on a
    // place every 12 minutes.
    for (const auto* texture : {hand('h', ((reading.hour % 12) * 5) + (reading.minute / 12), facePixels,
                                     faceRadius * 0.55f, radius * 0.03f),
                                hand('m', reading.minute, facePixels, faceRadius * 0.82f, radius * 0.024f)}) {
        if (texture != nullptr) {
            quad(*texture, centre, Vec2(static_cast<float>(facePixels)));
        }
    }
    // The bezel, a picture of ours (ui/images), its outer edge the circle's.
    if (!m_bezelLoaded) {
        if (auto picture = m_catalog->icon(kBezel)) {
            m_bezel = render::Texture(picture.value(), render::Texture::Filter::Linear);
        }
        m_bezelLoaded = true;
    }
    if (m_bezel.valid()) {
        quad(m_bezel, centre, Vec2(2.0f * radius));
    }
}

} // namespace mm6r::app
