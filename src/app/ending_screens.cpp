#include "mm6r/app/ending_screens.h"

#include "mm6r/core/log.h"

#include <span>
#include <string_view>
#include <utility>

namespace mm6r::app {

namespace {

constexpr Vec2 kScreen(640.0f, 480.0f);
// Where the texts go (read from the exe): in a box, each line in its middle,
// at such a height of it.
constexpr Vec2 kBox(75.0f, 60.0f);
constexpr Vec2 kBoxSize(495.0f, 338.0f);
constexpr float kTitleTop = 35.0f;
constexpr float kPeopleTop = 46.0f; // and a line of the font
constexpr float kPeopleLess = 2.0f; // between them
constexpr float kStoryTop = 110.0f; // of one lost
constexpr float kStoryMore = 7.0f;  // of one won: five lines so much taller
constexpr float kStoryLines = 5.0f;
constexpr float kTimeLess = 5.0f; // two lines and so much above the bottom
constexpr u32 kInk = 0x000000FF;

} // namespace

std::unique_ptr<EndingScreens> EndingScreens::open(const assets::AssetCatalog& catalog,
                                                   const rules::StoryRules::Ending& ending,
                                                   EndingContent content, audio::Mixer* mixer) {
    return std::unique_ptr<EndingScreens>(new EndingScreens(catalog, ending, std::move(content), mixer));
}

EndingScreens::EndingScreens(const assets::AssetCatalog& catalog, const rules::StoryRules::Ending& ending,
                             EndingContent content, audio::Mixer* mixer)
    : m_catalog(&catalog), m_mixer(mixer), m_ending(ending), m_content(std::move(content)),
      m_flow(ending.videos.size()) {
    if (auto picture = catalog.icon(m_ending.picture)) {
        m_picture = render::Texture(picture.value(), render::Texture::Filter::Linear);
    } else {
        core::logger("app")->warn("{}", picture.error().message);
    }
    if (auto font = catalog.font("endgame.fnt")) {
        m_font = assets::FontAtlas::build(font.value());
        m_fontTexture = render::Texture(m_font.image(), render::Texture::Filter::Linear);
    } else {
        core::logger("app")->warn("{}", font.error().message);
    }
    if (auto story = catalog.iconFile(m_ending.text + ".str")) {
        const auto& bytes = story.value();
        std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        while (!text.empty()) {
            const auto end = text.find('\0');
            const auto lines = m_font.wrap(text.substr(0, end), kBoxSize.x, 1.0f);
            if (lines.empty()) {
                m_story.emplace_back();
            }
            m_story.insert(m_story.end(), lines.begin(), lines.end());
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        }
    } else {
        core::logger("app")->warn("{}", story.error().message);
    }
    followFlow();
}

void EndingScreens::followFlow() {
    m_movie.reset(); // its sound stopped before the next one's begins
    while (!m_movie && m_flow.showsVideo()) {
        m_movie = Movie::open(*m_catalog, m_ending.videos.at(m_flow.video()), m_mixer);
        if (!m_movie) {
            m_flow.videoEnded();
        }
    }
}

void EndingScreens::update(float seconds) {
    if (m_movie && !m_movie->update(seconds)) {
        m_flow.videoEnded();
        followFlow();
    }
    m_flow.update(seconds);
}

void EndingScreens::handle(const platform::Event& event) {
    using Type = platform::Event::Type;
    if (event.type != Type::MouseDown && (event.type != Type::KeyDown || event.repeat)) {
        return;
    }
    if (m_movie) {
        // Escape ends a video (read from the exe); the rest does nothing.
        if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            m_flow.videoEnded();
            followFlow();
        }
        return;
    }
    m_flow.press();
}

void EndingScreens::draw(render::Canvas& canvas, IVec2 viewport) const {
    if (m_movie) {
        m_movie->draw(canvas, viewport);
        return;
    }
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = frame.y / kScreen.y;
    const Vec2 origin((frame.x - (kScreen.x * scale)) / 2.0f, 0.0f);
    canvas.fill({0.0f, 0.0f}, frame, 0x000000FFU);
    if (m_picture.valid()) {
        const render::Canvas::Quad quad{.position = origin, .size = kScreen * scale};
        canvas.draw(m_picture, std::span(&quad, 1));
    }
    if (!m_fontTexture.valid()) {
        return;
    }
    const auto height = static_cast<float>(m_font.height());
    std::vector<render::Canvas::Quad> quads;
    const auto line = [&](std::string_view text, float top) {
        const float left = (kBoxSize.x - m_font.width(text, 1.0f)) / 2.0f;
        for (const auto& glyph : m_font.layout(text, kBox + Vec2(left, top), 1.0f)) {
            quads.push_back({.position = origin + (glyph.position * scale),
                             .size = glyph.size * scale,
                             .uvMin = glyph.uvMin,
                             .uvMax = glyph.uvMax});
        }
    };
    line(m_content.title, kTitleTop);
    float top = kPeopleTop + height;
    for (const auto& person : m_content.people) {
        line(person, top);
        top += height - kPeopleLess;
    }
    top = m_ending.won ? (height + kStoryMore) * kStoryLines : kStoryTop;
    for (const auto& part : m_story) {
        line(part, top);
        top += height;
    }
    line(m_content.time, kBoxSize.y - (2.0f * height) - kTimeLess);
    line(m_content.score, kBoxSize.y);
    canvas.draw(m_fontTexture, quads, kInk);
}

} // namespace mm6r::app
