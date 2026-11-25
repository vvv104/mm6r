#include "mm6r/app/clock_dial.h"

#include "mm6r/ui/clock_face.h"
#include "mm6r/ui/shapes.h"

#include <array>
#include <cmath>
#include <format>
#include <future>
#include <numbers>

namespace mm6r::app {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr u32 kRim = 0xA0A0A0FF; // as the map's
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
    const auto keyOf = [&](int at) {
        return std::format("clock-hand:{}:{}:{}:{:.1f}:{:.2f}", kind, pixels, at, length, width);
    };
    const auto makeOf = [catalog = m_catalog, pixels, length, width](const std::string& key, int at) {
        return catalog->made().get(
            key, [&] { return ui::silverHand(pixels, static_cast<float>(at) * kPi / 30.0f, length, width); });
    };
    const auto key = keyOf(place);
    auto found = m_textures.find(key);
    if (found == m_textures.end()) {
        core::Image image;
        if (auto pending = m_pending.find(key); pending != m_pending.end()) {
            image = pending->second.get();
            m_pending.erase(pending);
        } else {
            image = makeOf(key, place);
        }
        found = m_textures.emplace(key, render::Texture(image, render::Texture::Filter::Linear)).first;
    }
    // The next place, made on another thread meanwhile.
    constexpr int kPlaces = 60;
    const int next = (place + 1) % kPlaces;
    if (auto nextKey = keyOf(next); !m_textures.contains(nextKey) && !m_pending.contains(nextKey)) {
        m_pending.emplace(nextKey, std::async(std::launch::async, makeOf, nextKey, next));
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
    // The rim, raised, as the map's.
    const auto size = static_cast<int>(std::lround(2.0f * radius));
    const auto key = std::format("ring:{}x{}:{}", size, size, rim);
    if (const auto* ring =
            made(key, [&] { return ui::ovalRing(static_cast<u32>(size), static_cast<u32>(size), rim); })) {
        const std::array<render::Canvas::Quad, 1> one{
            {{.position = centre - Vec2(radius), .size = Vec2(static_cast<float>(size))}}};
        canvas.draw(*ring, one, kRim);
    }
}

} // namespace mm6r::app
