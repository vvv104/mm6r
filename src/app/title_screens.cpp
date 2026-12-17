#include "mm6r/app/title_screens.h"

#include "mm6r/core/log.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

constexpr Vec2 kScreen(640.0f, 480.0f);
// The key of the story's sound in the mixer (a movie's is -1).
constexpr int kStorySound = -2;

render::Texture pictureOf(const assets::AssetCatalog& catalog, const std::string& name) {
    if (name.empty()) {
        return {};
    }
    auto image = catalog.icon(name);
    if (!image) {
        core::logger("app")->warn("{}", image.error().message);
        return {};
    }
    return {image.value(), render::Texture::Filter::Linear};
}

// The story's text: its parts (ended by a zero) as lines.
std::vector<std::string_view> partsOf(std::string_view text) {
    std::vector<std::string_view> parts;
    while (!text.empty()) {
        const auto end = text.find_first_of(std::string_view("\0\n", 2));
        parts.push_back(text.substr(0, end));
        if (end == std::string_view::npos) {
            break;
        }
        text.remove_prefix(end + 1);
    }
    return parts;
}

} // namespace

std::unique_ptr<TitleScreens> TitleScreens::open(const assets::AssetCatalog& catalog, TitleLayout layout,
                                                 bool intro, audio::Mixer* mixer, audio::Wave storySound,
                                                 MusicPlayer* music) {
    return std::unique_ptr<TitleScreens>(
        new TitleScreens(catalog, std::move(layout), intro, mixer, std::move(storySound), music));
}

TitleScreens::~TitleScreens() {
    if (m_mixer != nullptr) {
        m_mixer->stop(kStorySound);
    }
}

TitleScreens::TitleScreens(const assets::AssetCatalog& catalog, TitleLayout layout, bool intro,
                           audio::Mixer* mixer, audio::Wave storySound, MusicPlayer* music)
    : m_catalog(&catalog), m_mixer(mixer), m_storySound(std::move(storySound)), m_music(music),
      m_layout(std::move(layout)), m_flow(intro ? m_layout.intro.size() : 0) {
    m_title = pictureOf(catalog, m_layout.title);
    for (int f = 0; f < m_layout.hoverFrames; ++f) {
        auto& frame = m_hover.emplace_back();
        for (std::size_t b = 0; b < frame.size(); ++b) {
            frame[b] =
                pictureOf(catalog, std::format("{}{:02}{}", m_layout.hover, f, m_layout.hoverLetters[b]));
        }
    }
    m_segue = pictureOf(catalog, m_layout.segue);
    m_scroll = pictureOf(catalog, m_layout.scroll);
    m_scrollSize = Vec2(m_scroll.size());
    for (std::size_t b = 0; b < m_pressed.size(); ++b) {
        m_pressed[b] = pictureOf(catalog, m_layout.segueButtons[b].pressed);
    }
    if (auto font = catalog.font(m_layout.font)) {
        m_font = assets::FontAtlas::build(font.value());
        m_fontTexture = render::Texture(m_font.image(), render::Texture::Filter::Point);
    } else {
        core::logger("app")->warn("{}", font.error().message);
    }
    if (auto story = catalog.iconFile(m_layout.story)) {
        const auto& bytes = story.value();
        const std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        for (const auto part : partsOf(text)) {
            const auto lines = m_font.wrap(part, m_layout.wrap, 1.0f);
            if (lines.empty()) {
                m_story.emplace_back();
            }
            for (const auto line : lines) {
                m_story.emplace_back(line);
            }
        }
    } else {
        core::logger("app")->warn("{}", story.error().message);
    }
    followStage();
}

void TitleScreens::followStage() {
    // A video that cannot be played ends at once.
    for (;;) {
        const auto stage = m_flow.stage();
        if (stage != m_timed) {
            m_timed = stage;
            m_seconds = 0.0;
            m_held.reset();
            if (m_mixer != nullptr) {
                m_mixer->stop(kStorySound);
                if (stage == TitleFlow::Stage::Segue && m_storySound) {
                    (void)m_mixer->once(kStorySound, m_storySound);
                }
            }
            // The title's music each time it is come to, the story's as the
            // segue opens; on to the Load window and the party's making it
            // goes on (found in the exe).
            if (m_music != nullptr) {
                if (stage == TitleFlow::Stage::Title) {
                    m_music->title();
                } else if (stage == TitleFlow::Stage::Segue) {
                    m_music->story();
                }
            }
        }
        if (stage != TitleFlow::Stage::Intro && stage != TitleFlow::Stage::Credits) {
            m_movie.reset();
            m_playing = stage;
            return;
        }
        if (stage == m_playing && m_flow.video() == m_playingVideo && m_movie) {
            return;
        }
        m_playing = stage;
        m_playingVideo = m_flow.video();
        m_movie.reset(); // its sound stopped before the next one's begins
        m_movie = Movie::open(
            *m_catalog,
            stage == TitleFlow::Stage::Intro ? m_layout.intro.at(m_flow.video()) : m_layout.credits, m_mixer);
        if (m_movie) {
            return;
        }
        m_flow.videoEnded();
    }
}

void TitleScreens::update(float seconds) {
    m_seconds += static_cast<double>(seconds);
    if (m_movie && !m_movie->update(seconds)) {
        m_movie.reset();
        m_flow.videoEnded();
        followStage();
    }
}

Vec2 TitleScreens::onScreen(Vec2 pointer) const noexcept {
    return (pointer - m_origin) / m_scale;
}

void TitleScreens::press(TitleFlow::Choice choice) {
    m_flow.choose(choice);
    followStage();
}

bool TitleScreens::handle(const platform::Event& event, Vec2 pointer) {
    using Type = platform::Event::Type;
    m_pointer = onScreen(pointer);
    const auto stage = m_flow.stage();
    if (event.type == Type::KeyDown) {
        if (event.key == platform::Key::Escape) {
            m_flow.escape();
            followStage();
            return true;
        }
        if (event.repeat) {
            return true;
        }
        if (stage == TitleFlow::Stage::Title) {
            for (std::size_t b = 0; b < m_layout.titleButtons.size(); ++b) {
                if (m_layout.titleButtons[b].key == event.key) {
                    press(static_cast<TitleFlow::Choice>(b));
                    break;
                }
            }
        } else if (stage == TitleFlow::Stage::Segue) {
            for (std::size_t b = 0; b < m_layout.segueButtons.size(); ++b) {
                if (m_layout.segueButtons[b].key == event.key) {
                    m_flow.start(static_cast<TitleFlow::Start>(b));
                    followStage();
                    break;
                }
            }
        }
        return true;
    }
    if (event.button != platform::MouseButton::Left) {
        return event.type == Type::MouseDown || event.type == Type::MouseUp;
    }
    if (event.type == Type::MouseDown && stage == TitleFlow::Stage::Title) {
        for (std::size_t b = 0; b < m_layout.titleButtons.size(); ++b) {
            if (m_layout.titleButtons[b].contains(m_pointer)) {
                press(static_cast<TitleFlow::Choice>(b));
                break;
            }
        }
        return true;
    }
    // The segue's buttons show themselves pressed while held and act when
    // let go over them.
    if (event.type == Type::MouseDown && stage == TitleFlow::Stage::Segue) {
        for (std::size_t b = 0; b < m_layout.segueButtons.size(); ++b) {
            if (m_layout.segueButtons[b].contains(m_pointer)) {
                m_held = b;
            }
        }
        return true;
    }
    if (event.type == Type::MouseUp && m_held) {
        const auto held = *m_held;
        m_held.reset();
        if (stage == TitleFlow::Stage::Segue && m_layout.segueButtons.at(held).contains(m_pointer)) {
            m_flow.start(static_cast<TitleFlow::Start>(held));
            followStage();
        }
        return true;
    }
    return event.type == Type::MouseDown || event.type == Type::MouseUp;
}

void TitleScreens::drawPicture(render::Canvas& canvas, const render::Texture& texture, Vec2 at,
                               Vec2 size) const {
    if (!texture.valid()) {
        return;
    }
    const render::Canvas::Quad quad{.position = m_origin + (at * m_scale), .size = size * m_scale};
    canvas.draw(texture, std::span(&quad, 1));
}

void TitleScreens::drawStory(render::Canvas& canvas) const {
    const Vec2 window = m_layout.window;
    const Vec2 size = m_layout.windowSize;
    const int most = std::max(0, static_cast<int>(m_scrollSize.y - size.y));
    const auto top = static_cast<float>(scrolled(m_seconds, m_layout.scrollWait, m_layout.scrollStep, most));
    if (m_scroll.valid() && m_scrollSize.y > 0.0f) {
        const render::Canvas::Quad quad{
            .position = m_origin + (window * m_scale),
            .size = size * m_scale,
            .uvMin = {0.0f, top / m_scrollSize.y},
            .uvMax = {std::min(1.0f, size.x / m_scrollSize.x), (top + size.y) / m_scrollSize.y}};
        canvas.draw(m_scroll, std::span(&quad, 1));
    }
    if (!m_fontTexture.valid()) {
        return;
    }
    // The lines on the scroll picture, each cut to the window.
    const auto step = static_cast<float>(m_font.height() - m_layout.lineLess);
    const auto cut = [&](float down, u32 rgba) {
        std::vector<render::Canvas::Quad> quads;
        for (std::size_t i = 0; i < m_story.size(); ++i) {
            const float y = (static_cast<float>(i) * step) + down - top;
            if (y + static_cast<float>(m_font.height()) <= 0.0f || y >= size.y) {
                continue;
            }
            const float x = (size.x - m_font.width(m_story[i], 1.0f)) / 2.0f;
            for (auto glyph : m_font.layout(m_story[i], {x, y}, 1.0f)) {
                const float from = std::max(glyph.position.y, 0.0f);
                const float to = std::min(glyph.position.y + glyph.size.y, size.y);
                if (to <= from || glyph.size.y <= 0.0f) {
                    continue;
                }
                const float v = (glyph.uvMax.y - glyph.uvMin.y) / glyph.size.y;
                quads.push_back({.position = m_origin + ((window + Vec2(glyph.position.x, from)) * m_scale),
                                 .size = Vec2(glyph.size.x, to - from) * m_scale,
                                 .uvMin = {glyph.uvMin.x, glyph.uvMin.y + ((from - glyph.position.y) * v)},
                                 .uvMax = {glyph.uvMax.x, glyph.uvMin.y + ((to - glyph.position.y) * v)}});
            }
        }
        canvas.draw(m_fontTexture, quads, rgba);
    };
    cut(1.0f, 0x000000FFU);
    cut(0.0f, m_layout.colour);
}

void TitleScreens::draw(render::Canvas& canvas, IVec2 viewport) {
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    m_scale = frame.y / kScreen.y;
    m_origin = Vec2((frame.x - (kScreen.x * m_scale)) / 2.0f, 0.0f);
    canvas.fill({0.0f, 0.0f}, frame, 0x000000FFU);
    switch (m_flow.stage()) {
    case TitleFlow::Stage::Intro:
    case TitleFlow::Stage::Credits:
        if (m_movie) {
            m_movie->draw(canvas, viewport);
        }
        break;
    case TitleFlow::Stage::Title:
        drawPicture(canvas, m_title, {0.0f, 0.0f}, kScreen);
        for (std::size_t b = 0; b < m_layout.titleButtons.size(); ++b) {
            const auto& button = m_layout.titleButtons[b];
            if (!button.contains(m_pointer) || m_hover.empty()) {
                continue;
            }
            const auto f =
                static_cast<std::size_t>(hoverFrame(m_seconds, m_layout.hoverStep, m_layout.hoverFrames));
            const auto& lit = m_hover.at(f).at(b);
            drawPicture(canvas, lit, button.position, Vec2(lit.size()));
        }
        break;
    case TitleFlow::Stage::Segue:
        drawPicture(canvas, m_segue, {0.0f, 0.0f}, kScreen);
        drawStory(canvas);
        if (m_held && m_layout.segueButtons.at(*m_held).contains(m_pointer)) {
            const auto& button = m_layout.segueButtons.at(*m_held);
            const auto& pressed = m_pressed.at(*m_held);
            drawPicture(canvas, pressed, button.position, Vec2(pressed.size()));
        }
        break;
    case TitleFlow::Stage::Load: // the Load window draws its own picture over it
    case TitleFlow::Stage::Done:
        break;
    }
}

} // namespace mm6r::app
