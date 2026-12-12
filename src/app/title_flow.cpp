#include "mm6r/app/title_flow.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>

namespace mm6r::app {

namespace {

std::optional<Vec2> pointOf(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        return std::nullopt;
    }
    return Vec2(value[0].get<float>(), value[1].get<float>());
}

std::string textOf(const nlohmann::json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

float numberOf(const nlohmann::json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_number() ? found->get<float>() : 0.0f;
}

// The buttons of `object`'s "buttons"; false if any is not one.
template <std::size_t N>
bool readButtons(const nlohmann::json& object, std::array<TitleButton, N>& buttons) {
    const auto list = object.find("buttons");
    if (list == object.end() || !list->is_array() || list->size() != N) {
        return false;
    }
    for (std::size_t i = 0; i < N; ++i) {
        const auto& b = (*list)[i];
        if (!b.is_object()) {
            return false;
        }
        const auto at = pointOf(b.value("at", nlohmann::json()));
        const auto size = pointOf(b.value("size", nlohmann::json()));
        if (!at || !size) {
            return false;
        }
        buttons[i].position = *at;
        buttons[i].size = *size;
        if (const auto key = textOf(b, "key"); !key.empty()) {
            buttons[i].key = platform::keyNamed(key);
            if (!buttons[i].key) {
                return false;
            }
        }
        buttons[i].pressed = textOf(b, "pressed");
    }
    return true;
}

} // namespace

bool TitleButton::contains(Vec2 point) const noexcept {
    return point.x >= position.x && point.y >= position.y && point.x < position.x + size.x &&
           point.y < position.y + size.y;
}

core::Result<TitleLayout> parseTitleLayout(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("not a JSON object", std::string(source));
    }
    const auto at = [source](std::string_view key) { return std::format("{}: {}", source, key); };
    TitleLayout out;
    const auto intro = root.find("intro");
    if (intro == root.end() || !intro->is_array() ||
        !std::ranges::all_of(*intro, [](const nlohmann::json& v) { return v.is_string(); })) {
        return core::makeError("a list of videos is required", at("intro"));
    }
    out.intro = intro->get<std::vector<std::string>>();
    out.credits = textOf(root, "credits");

    const auto title = root.find("title");
    if (title == root.end() || !title->is_object() || !readButtons(*title, out.titleButtons)) {
        return core::makeError("a picture and four buttons are required", at("title"));
    }
    out.title = textOf(*title, "picture");
    out.hover = textOf(*title, "hover");
    out.hoverLetters = textOf(*title, "letters");
    out.hoverFrames = static_cast<int>(numberOf(*title, "frames"));
    out.hoverStep = numberOf(*title, "step");
    if (out.title.empty() || out.hoverLetters.size() != out.titleButtons.size() || out.hoverFrames < 1 ||
        out.hoverStep <= 0.0f) {
        return core::makeError("a picture, a letter for each button, frames and a step are required",
                               at("title"));
    }

    const auto segue = root.find("segue");
    if (segue == root.end() || !segue->is_object() || !readButtons(*segue, out.segueButtons)) {
        return core::makeError("a picture and two buttons are required", at("segue"));
    }
    out.segue = textOf(*segue, "picture");
    out.scroll = textOf(*segue, "scroll");
    out.story = textOf(*segue, "text");
    out.font = textOf(*segue, "font");
    if (const auto sound = segue->find("sound"); sound != segue->end() && sound->is_number_unsigned()) {
        out.storySound = sound->get<std::uint32_t>();
    }
    const auto window = pointOf(segue->value("window", nlohmann::json()));
    const auto windowSize = pointOf(segue->value("windowSize", nlohmann::json()));
    const auto colour = segue->find("colour");
    const bool rgb = colour != segue->end() && colour->is_array() && colour->size() == 3 &&
                     std::ranges::all_of(*colour, [](const nlohmann::json& c) {
                         return c.is_number_unsigned() && c.get<unsigned>() <= 255U;
                     });
    if (out.segue.empty() || out.scroll.empty() || out.story.empty() || out.font.empty() || !window ||
        !windowSize || !rgb) {
        return core::makeError("pictures, a text, a font, a window and a colour are required", at("segue"));
    }
    out.window = *window;
    out.windowSize = *windowSize;
    out.wrap = numberOf(*segue, "wrap");
    out.lineLess = static_cast<int>(numberOf(*segue, "lineLess"));
    out.colour = ((*colour)[0].get<u32>() << 24U) | ((*colour)[1].get<u32>() << 16U) |
                 ((*colour)[2].get<u32>() << 8U) | 0xFFU;
    out.scrollWait = numberOf(*segue, "scrollWait");
    out.scrollStep = numberOf(*segue, "scrollStep");
    if (out.wrap <= 0.0f || out.scrollStep <= 0.0f) {
        return core::makeError("a wrap and a scroll step are required", at("segue"));
    }
    return out;
}

int hoverFrame(double seconds, double step, int frames) noexcept {
    if (frames <= 1 || step <= 0.0 || seconds < 0.0) {
        return 0;
    }
    const auto period = static_cast<long long>(frames - 1) * 2;
    const auto n = static_cast<long long>(std::floor(seconds / step)) % period;
    return static_cast<int>(n < frames ? n : period - n);
}

int scrolled(double seconds, double wait, double step, int most) noexcept {
    if (seconds < wait || step <= 0.0) {
        return 0;
    }
    const double steps = 1.0 + std::floor((seconds - wait) / step);
    return static_cast<int>(std::min(steps, static_cast<double>(std::max(most, 0))));
}

TitleFlow::TitleFlow(std::size_t videos) noexcept
    : m_stage(videos > 0 ? Stage::Intro : Stage::Title), m_videos(videos) {}

void TitleFlow::videoEnded() noexcept {
    if (m_stage == Stage::Intro && ++m_video < m_videos) {
        return;
    }
    if (m_stage == Stage::Intro || m_stage == Stage::Credits) {
        m_stage = Stage::Title;
    }
}

void TitleFlow::escape() noexcept {
    if (m_stage == Stage::Intro || m_stage == Stage::Credits || m_stage == Stage::Segue ||
        m_stage == Stage::Load) {
        m_stage = Stage::Title;
    }
}

void TitleFlow::choose(Choice choice) noexcept {
    if (m_stage != Stage::Title) {
        return;
    }
    switch (choice) {
    case Choice::New:
        m_stage = Stage::Segue;
        break;
    case Choice::Credits:
        m_stage = Stage::Credits;
        break;
    case Choice::Exit:
        m_stage = Stage::Done;
        m_outcome = Outcome::Quit;
        break;
    case Choice::Load:
        m_stage = Stage::Load;
        break;
    }
}

void TitleFlow::start(Start start) noexcept {
    if (m_stage != Stage::Segue) {
        return;
    }
    m_stage = Stage::Done;
    m_outcome = start == Start::Create ? Outcome::Create : Outcome::QuickStart;
}

} // namespace mm6r::app
