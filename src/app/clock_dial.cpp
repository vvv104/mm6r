#include "mm6r/app/clock_dial.h"

#include "mm6r/ui/clock_face.h"
#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <string_view>
#include <tuple>
#include <utility>

namespace mm6r::app {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr core::Rgba8 kInk{.r = 78, .g = 46, .b = 20, .a = 255};
// At night the face and its writing steel grey, sharply from six in the
// evening to six in the morning, so that a dungeon's hours tell morning from
// evening (the user's design); the moon as it is.
constexpr core::Rgba8 kNightInk{.r = 44, .g = 50, .b = 58, .a = 255};
constexpr int kNightFrom = 18;
constexpr int kNightTo = 6;
constexpr std::ptrdiff_t kMostTexts = 32; // of the date kept drawn
constexpr std::string_view kTextKey = "#text:";

// The hands' lengths (shares of the face's radius), the hour's to the
// minute's as on the clock the user's picture shows, and how far above the
// face they are (a share of its radius).
constexpr float kMinuteLength = 0.82f;
constexpr float kHourLength = kMinuteLength * 0.58f;
constexpr float kLift = 0.012f;

// A hash of the strokes (FNV-1a over their numbers).
std::uint32_t strokesHash(const std::vector<ui::ClockStroke>& strokes) {
    std::uint32_t hash = 2166136261U;
    for (const auto& stroke : strokes) {
        for (const float value : {stroke.from.x, stroke.from.y, stroke.to.x, stroke.to.y}) {
            const auto bits = std::bit_cast<std::uint32_t>(value);
            for (unsigned shift = 0; shift < 32U; shift += 8U) {
                hash = (hash ^ ((bits >> shift) & 0xFFU)) * 16777619U;
            }
        }
    }
    return hash;
}

// A hash of a picture (FNV-1a over its size and alpha).
std::uint32_t pictureHash(const core::Image& picture) {
    std::uint32_t hash = 2166136261U;
    const auto add = [&hash](std::uint32_t value) {
        for (unsigned shift = 0; shift < 32U; shift += 8U) {
            hash = (hash ^ ((value >> shift) & 0xFFU)) * 16777619U;
        }
    };
    add(picture.width());
    add(picture.height());
    for (const auto& pixel : picture.pixels()) {
        hash = (hash ^ pixel.a) * 16777619U;
    }
    return hash;
}

} // namespace

ClockDial::ClockDial(const assets::AssetCatalog& catalog, std::vector<ui::ClockStroke> strokes)
    : m_catalog(&catalog), m_strokes(std::move(strokes)) {
    if (auto hand = catalog.icon("clock_hand_hour.png")) {
        m_hourHand = std::move(hand).value();
    }
    if (auto hand = catalog.icon("clock_hand_minute.png")) {
        m_minuteHand = std::move(hand).value();
    }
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

const render::Texture* ClockDial::text(const std::string& text, float height, bool night) {
    if (!m_script) {
        return nullptr;
    }
    const auto key =
        std::format("{}{}:{}:bold{}", kTextKey, text, std::lround(height), night ? ":night" : "");
    auto found = m_textures.find(key);
    if (found == m_textures.end()) {
        // The date changes once a day: what is no longer shown goes.
        const auto isText = [](const auto& entry) { return entry.first.starts_with(kTextKey); };
        if (std::ranges::count_if(m_textures, isText) > kMostTexts) {
            std::erase_if(m_textures, isText);
        }
        found = m_textures
                    .emplace(key, render::Texture(
                                      ui::scriptText(*m_script, text, height, night ? kNightInk : kInk, true),
                                      render::Texture::Filter::Linear))
                    .first;
    }
    return &found->second;
}

void ClockDial::draw(render::Canvas& canvas, const Reading& reading, Vec2 centre, float radius) {
    m_centre = centre;
    m_radius = radius;
    if (!m_script || m_engraving.width() == 0) {
        return;
    }
    const auto quad = [&](const render::Texture& texture, Vec2 middle, Vec2 size) {
        const std::array<render::Canvas::Quad, 1> one{{{.position = middle - (size / 2.0f), .size = size}}};
        canvas.draw(texture, one);
    };
    const float faceRadius = radius;
    const auto facePixels = static_cast<u32>(std::max(1L, std::lround(2.0f * faceRadius)));
    const bool night = reading.hour >= kNightFrom || reading.hour < kNightTo;
    // The face, steel grey at night.
    // The key holds the strokes too: changed ones are drawn anew.
    if (const auto* face = made(
            std::format("clock-face:{}:{:08x}{}", facePixels, strokesHash(m_strokes), night ? ":night" : ""),
            [&] {
                auto day = ui::clockFace(m_engraving, m_strokes, facePixels);
                return night ? ui::steeled(day) : day;
            })) {
        quad(*face, centre, Vec2(static_cast<float>(facePixels)));
    }
    // The moon under twelve.
    if (!reading.moon.empty()) {
        const auto moonPixels =
            static_cast<u32>(std::max(1L, std::lround(faceRadius * 2.0f * ui::kClockMoonRadius)));
        const auto* moon = made(std::format("clock-moon:{}:{}", reading.moon, moonPixels), [&] {
            auto picture = m_catalog->icon(reading.moon);
            return picture ? ui::circleCut(picture.value(), moonPixels) : core::Image(1, 1);
        });
        if (moon != nullptr) {
            quad(*moon, centre + Vec2(0.0f, -faceRadius * ui::kClockMoonAbove),
                 Vec2(static_cast<float>(moonPixels)));
        }
    }
    // The date in the script: the day and the month a little below the middle, left and right of
    // the hands' hub, the year at six.
    const float dateHeight = faceRadius * 0.24f; // bold, larger than the hours
    for (const auto& [words, at] : std::array<std::pair<std::string, Vec2>, 3>{
             {{std::to_string(reading.day), Vec2(-faceRadius * 0.39f, faceRadius * 0.14f)},
              {reading.month.substr(0, 3), Vec2(faceRadius * 0.37f, faceRadius * 0.14f)},
              {std::to_string(reading.year), Vec2(0.0f, faceRadius * 0.44f)}}}) {
        if (const auto* written = text(words, dateHeight, night)) {
            quad(*written, centre + at, Vec2(written->size()));
        }
    }
    // The hands, flat, cut out of sheet metal and painted glossy black,
    // turned to the time (render::Canvas::lacquer) from their covers, made once for each size: the hour's
    // moves on with the minutes.
    const float hourTurn =
        (static_cast<float>(reading.hour % 12) + (static_cast<float>(reading.minute) / 60.0f)) * kPi / 6.0f;
    const float minuteTurn = static_cast<float>(reading.minute) * kPi / 30.0f;
    for (const auto& [kind, turn, silhouette, share] :
         std::array<std::tuple<char, float, const core::Image*, float>, 2>{
             {{'h', hourTurn, &m_hourHand, kHourLength}, {'m', minuteTurn, &m_minuteHand, kMinuteLength}}}) {
        if (silhouette->width() == 0) {
            continue;
        }
        const float length = faceRadius * share;
        // The key holds the silhouette too: a changed picture is made anew.
        const auto key =
            std::format("clock-hand:{}:{}:{:.1f}:{:08x}", kind, facePixels, length, pictureHash(*silhouette));
        if (const auto* surface = made(key, [&] { return ui::handCover(facePixels, *silhouette, length); })) {
            canvas.lacquer(*surface,
                           {.position = centre - Vec2(static_cast<float>(facePixels) / 2.0f),
                            .size = Vec2(static_cast<float>(facePixels))},
                           turn, kLift * faceRadius);
        }
    }
    // The watch glass over it all.
    canvas.dome({.position = centre - Vec2(radius), .size = Vec2(2.0f * radius)});
}

} // namespace mm6r::app
