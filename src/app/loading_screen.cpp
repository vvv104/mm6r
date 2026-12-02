#include "mm6r/app/loading_screen.h"

#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/core/log.h"
#include "mm6r/ui/layout.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <span>
#include <utility>

namespace mm6r::app {

namespace {

constexpr Vec2 kScreen(640.0f, 480.0f);

std::optional<Vec2> pointOf(const nlohmann::json& object, const char* key) {
    const auto value = object.find(key);
    if (value == object.end() || !value->is_array() || value->size() != 2 || !(*value)[0].is_number() ||
        !(*value)[1].is_number()) {
        return std::nullopt;
    }
    return Vec2((*value)[0].get<float>(), (*value)[1].get<float>());
}

std::optional<std::array<std::string, 2>> pairOf(const nlohmann::json& object, const char* key) {
    const auto value = object.find(key);
    if (value == object.end() || !value->is_array() || value->size() != 2 || !(*value)[0].is_string() ||
        !(*value)[1].is_string()) {
        return std::nullopt;
    }
    return std::array<std::string, 2>{(*value)[0].get<std::string>(), (*value)[1].get<std::string>()};
}

render::Texture pictureOf(const assets::AssetCatalog& catalog, const std::string& name,
                          bool keyIndex0 = false) {
    auto image = catalog.icon(name, keyIndex0);
    if (!image) {
        core::logger("app")->warn("{}", image.error().message);
        return {};
    }
    return {image.value(), render::Texture::Filter::Linear};
}

} // namespace

core::Result<LoadingLayout> parseLoadingLayout(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("not a JSON object", std::string(source));
    }
    const auto text = [&root](const char* key) {
        const auto value = root.find(key);
        return value != root.end() && value->is_string() ? value->get<std::string>() : std::string();
    };
    const auto number = [&root](const char* key) {
        const auto value = root.find(key);
        return value != root.end() && value->is_number() ? value->get<float>() : 0.0f;
    };
    LoadingLayout out;
    out.picture = text("picture");
    out.ball = text("ball");
    const auto caster = pairOf(root, "caster");
    const auto target = pairOf(root, "target");
    const auto casterAt = pointOf(root, "casterAt");
    const auto targetAt = pointOf(root, "targetAt");
    const auto ballFrom = pointOf(root, "ballFrom");
    const auto ballSpan = pointOf(root, "ballSpan");
    out.indoorSteps = static_cast<int>(number("indoorSteps"));
    out.outdoorSteps = static_cast<int>(number("outdoorSteps"));
    out.leastSeconds = number("leastSeconds");
    // The ball flies over steps - 3 steps: at least one.
    constexpr int kLeastSteps = 4;
    if (out.picture.empty() || out.ball.empty() || !caster || !target || !casterAt || !targetAt ||
        !ballFrom || !ballSpan || out.indoorSteps < kLeastSteps || out.outdoorSteps < kLeastSteps ||
        out.leastSeconds < 0.0f) {
        return core::makeError("pictures, places, steps of 4 or more and least seconds are required",
                               std::string(source));
    }
    out.bar = text("bar");
    out.glass = text("glass");
    const auto barAt = pointOf(root, "barAt");
    const auto glassAt = pointOf(root, "glassAt");
    const auto fillAt = pointOf(root, "fillAt");
    const auto fillSize = pointOf(root, "fillSize");
    const auto viewMiddle = pointOf(root, "viewMiddle");
    const auto fillColour = ui::parseColor(text("fillColour"));
    if (out.bar.empty() || out.glass.empty() || !barAt || !glassAt || !fillAt || !fillSize || !viewMiddle ||
        !fillColour) {
        return core::makeError("the bar's pictures, places and colour are required", std::string(source));
    }
    out.barAt = *barAt;
    out.glassAt = *glassAt;
    out.fillAt = *fillAt;
    out.fillSize = *fillSize;
    out.fillColour = *fillColour;
    out.viewMiddle = *viewMiddle;
    out.caster = *caster;
    out.target = *target;
    out.casterAt = *casterAt;
    out.targetAt = *targetAt;
    out.ballFrom = *ballFrom;
    out.ballSpan = *ballSpan;
    return out;
}

LoadingShown loadingShown(const LoadingLayout& layout, int step, int steps, float ballWidth) noexcept {
    if (step == 0 || step == 1) {
        return {.what = LoadingShown::What::Caster,
                .frame = static_cast<std::size_t>(step),
                .at = layout.casterAt};
    }
    if (step == steps - 1 || step == steps) {
        return {.what = LoadingShown::What::Target,
                .frame = static_cast<std::size_t>(step - (steps - 1)),
                .at = layout.targetAt};
    }
    if (step > 1 && step < steps - 1) {
        // As the exe: the step's share of the span, cut to whole pixels.
        const auto share = static_cast<float>(step - 1) / static_cast<float>(steps - 3);
        const Vec2 span(layout.ballSpan.x - (2.0f * ballWidth), layout.ballSpan.y);
        const Vec2 at = layout.ballFrom + (span * share);
        return {.what = LoadingShown::What::Ball, .frame = 0, .at = Vec2(std::trunc(at.x), std::trunc(at.y))};
    }
    return {};
}

int loadingStep(float done, double seconds, double leastSeconds, int steps) noexcept {
    const double worked = done >= 1.0f
                              ? steps
                              : std::min(static_cast<double>(steps - 1),
                                         std::floor(static_cast<double>(std::max(done, 0.0f)) * steps));
    const double timed = leastSeconds > 0.0 ? std::floor(seconds * steps / leastSeconds) : steps;
    return static_cast<int>(std::clamp(std::min(worked, timed), 0.0, static_cast<double>(steps)));
}

float barFill(int step, int steps, float span) noexcept {
    if (steps <= 0) {
        return 0.0f;
    }
    return std::trunc(static_cast<float>(std::clamp(step, 0, steps)) * span / static_cast<float>(steps));
}

void LoadingScreen::update(float seconds) noexcept {
    m_seconds += static_cast<double>(seconds);
    if (loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps) == m_steps) {
        m_lastSeconds += static_cast<double>(seconds);
    }
}

LoadingScreen::LoadingScreen(const assets::AssetCatalog& catalog, LoadingLayout layout, bool indoor)
    : m_layout(std::move(layout)), m_steps(indoor ? m_layout.indoorSteps : m_layout.outdoorSteps) {
    m_picture = pictureOf(catalog, m_layout.picture);
    for (std::size_t i = 0; i < 2; ++i) {
        m_caster.at(i) = pictureOf(catalog, m_layout.caster.at(i));
        m_target.at(i) = pictureOf(catalog, m_layout.target.at(i));
    }
    // The exe draws the ball with palette index 0 clear.
    m_ball = pictureOf(catalog, m_layout.ball, /*keyIndex0=*/true);
}

bool LoadingScreen::finished() const noexcept {
    // The last step stays a step's time.
    const double step = static_cast<double>(m_layout.leastSeconds) / m_steps;
    return m_done >= 1.0f && loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps) == m_steps &&
           m_lastSeconds >= step;
}

void LoadingScreen::draw(render::Canvas& canvas, IVec2 viewport) const {
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = frame.y / kScreen.y;
    const Vec2 origin((frame.x - (kScreen.x * scale)) / 2.0f, 0.0f);
    canvas.fill({0.0f, 0.0f}, frame, 0x000000FFU);
    const auto put = [&](const render::Texture& texture, Vec2 at, Vec2 size) {
        if (texture.valid()) {
            const render::Canvas::Quad quad{.position = origin + (at * scale), .size = size * scale};
            canvas.draw(texture, std::span(&quad, 1));
        }
    };
    put(m_picture, {0.0f, 0.0f}, kScreen);
    const int step = loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps);
    const auto shown = loadingShown(m_layout, step, m_steps, static_cast<float>(m_ball.size().x));
    switch (shown.what) {
    case LoadingShown::What::Caster:
        put(m_caster.at(shown.frame), shown.at, Vec2(m_caster.at(shown.frame).size()));
        break;
    case LoadingShown::What::Target:
        put(m_target.at(shown.frame), shown.at, Vec2(m_target.at(shown.frame).size()));
        break;
    case LoadingShown::What::Ball:
        put(m_ball, shown.at, Vec2(m_ball.size()));
        break;
    case LoadingShown::What::Nothing:
        break;
    }
}

MapChangeBar::MapChangeBar(const assets::AssetCatalog& catalog, LoadingLayout layout, bool indoor)
    : m_catalog(&catalog), m_layout(std::move(layout)),
      m_steps(indoor ? m_layout.indoorSteps : m_layout.outdoorSteps) {
    m_bar = pictureOf(catalog, m_layout.bar);
    m_glassGroup = catalog.frames().findGroup(m_layout.glass);
    if (!m_glassGroup) {
        core::logger("app")->warn("no sprite group {}", m_layout.glass);
        return;
    }
    // Its pictures once, as they go round: the sprites of sprites.lod in
    // their frames' palettes (icons.lod has pictures of the same names on a
    // cyan ground, which the exe does not draw here).
    const auto& frames = catalog.frames().frames();
    for (std::size_t i = *m_glassGroup; i < frames.size(); ++i) {
        const auto& name = frames[i].sprite;
        if (std::ranges::find(m_glass, name, &decltype(m_glass)::value_type::first) == m_glass.end()) {
            auto image = catalog.sprite(name, frames[i].paletteId);
            if (!image) {
                core::logger("app")->warn("{}", image.error().message);
            }
            m_glass.emplace_back(name, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                             : render::Texture());
        }
        if (!frames[i].hasMore()) {
            break;
        }
    }
}

void MapChangeBar::update(float seconds) noexcept {
    m_seconds += static_cast<double>(seconds);
    if (loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps) == m_steps) {
        m_lastSeconds += static_cast<double>(seconds);
    }
}

bool MapChangeBar::finished() const noexcept {
    const double step = static_cast<double>(m_layout.leastSeconds) / m_steps;
    return m_done >= 1.0f && loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps) == m_steps &&
           m_lastSeconds >= step;
}

void MapChangeBar::draw(render::Canvas& canvas, IVec2 viewport) const {
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = frame.y / kScreen.y;
    const Vec2 origin = (frame / 2.0f) - (m_layout.viewMiddle * scale);
    const auto put = [&](const render::Texture& texture, Vec2 at) {
        if (texture.valid()) {
            const render::Canvas::Quad quad{.position = origin + (at * scale),
                                            .size = Vec2(texture.size()) * scale};
            canvas.draw(texture, std::span(&quad, 1));
        }
    };
    put(m_bar, m_layout.barAt);
    // The sand glass by the time it has been shown, its middle at glassAt
    // (the exe's sprite drawing with its flag 0x800: x less half the width
    // and y less half the height, each plus one).
    if (m_glassGroup) {
        const auto shown = assets::spriteImage(m_catalog->frames(), *m_glassGroup, m_seconds, 0);
        const auto picture = std::ranges::find(m_glass, shown.sprite, &decltype(m_glass)::value_type::first);
        if (picture != m_glass.end() && picture->second.valid()) {
            const Vec2 size(picture->second.size());
            const Vec2 half(std::trunc(size.x / 2.0f), std::trunc(size.y / 2.0f));
            put(picture->second, m_layout.glassAt - Vec2(half.x, size.y - half.y) + Vec2(1.0f, 1.0f));
        }
    }
    const int step = loadingStep(m_done, m_seconds, m_layout.leastSeconds, m_steps);
    const float width = barFill(step, m_steps, m_layout.fillSize.x);
    if (width > 0.0f) {
        canvas.fill(origin + (m_layout.fillAt * scale), Vec2(width, m_layout.fillSize.y) * scale,
                    m_layout.fillColour);
    }
}

} // namespace mm6r::app
