#include "mm6r/app/loading_screen.h"

#include "mm6r/core/log.h"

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
    if (done < 1.0f) {
        return 0;
    }
    const double timed = leastSeconds > 0.0 ? std::floor(seconds * steps / leastSeconds) : steps;
    return static_cast<int>(std::clamp(timed, 0.0, static_cast<double>(steps)));
}

void LoadingScreen::update(float seconds) noexcept {
    if (m_done < 1.0f) {
        return;
    }
    if (m_counting) {
        m_seconds += static_cast<double>(seconds);
    }
    m_counting = true;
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
    return m_done >= 1.0f && m_seconds >= static_cast<double>(m_layout.leastSeconds) + step;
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

} // namespace mm6r::app
