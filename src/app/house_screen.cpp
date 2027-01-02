#include "mm6r/app/house_screen.h"

#include "mm6r/ui/coloured_text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

// The original's frame, which the screen is laid out against: 640x480, the
// panel of a house the 172 pixels on the right.
constexpr float kReferenceHeight = 480.0f;
constexpr float kMargin = 6.0f;
constexpr float kLineGap = 3.0f;
// The width of the panel, in the original's units.
constexpr float kColumnWidth = 172.0f;
// Where the party at the bottom of the screen begins, as a share of its height
// (ui/layouts/party.json): what the house shows at the bottom stays above it.
constexpr float kPartyTop = 0.75f;
// The row of the house's name at the top, in the original's units.
constexpr float kTopRow = 24.0f;
// The size of the portraits of icons.lod, for a person whose portrait is not known.
constexpr IVec2 kPortraitSize{63, 73};

// Colours (0xRRGGBBAA): the panel is the world's shade of 06, its texts
// those of the original's panel.
constexpr u32 kShadow = 0x000000E0;
constexpr u32 kWhite = 0xFFFFFFFF;
constexpr u32 kOwner = 0x40B0FFFF;
constexpr u32 kSelected = 0xFFFF40FF;
constexpr u32 kNoPortrait = 0x40404080;
// The shade (kTextShade) is under the panel and what was said, not under
// the name at the top, half a margin round it.
constexpr float kShadeRoom = 0.5f; // of the margin
// The key of the video's sound in the mixer (a movie's is -1, the title's -2).
constexpr int kVideoSound = -3;

// Text over the picture: a dark shadow a font pixel down and right, then the text.
void drawText(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
              std::string_view text, Vec2 origin, float scale, u32 rgba) {
    for (const auto& [offset, colour] : {std::pair{scale, kShadow}, std::pair{0.0f, rgba}}) {
        const auto glyphs =
            font.layout(text, {std::round(origin.x + offset), std::round(origin.y + offset)}, scale);
        std::vector<render::Canvas::Quad> quads;
        quads.reserve(glyphs.size());
        for (const auto& g : glyphs) {
            quads.push_back({.position = g.position,
                             .size = g.size,
                             .uvMin = g.uvMin,
                             .uvMax = g.uvMax,
                             .chinese = g.chinese});
        }
        canvas.draw(texture, quads, colour);
    }
}

// How lines of text are put against their room.
enum class Side : std::uint8_t { Centre, Right };

// `text` wrapped in `width`, at each line break too, its parts marked with
// a colour of their own in it (ui::coloured), the rest in `rgba`.
std::vector<std::vector<ui::ColouredRun>> wrapped(const assets::FontAtlas& font, std::string_view text,
                                                  float width, float scale, u32 rgba) {
    if (text.empty()) {
        return {};
    }
    return ui::wrapParagraphs(ui::colouredRuns(text, rgba), width,
                              [&font, scale](std::string_view part) { return font.width(part, scale); });
}

// How wide a line of runs is.
float lineWidth(const assets::FontAtlas& font, const std::vector<ui::ColouredRun>& line, float scale) {
    std::string plain;
    for (const auto& run : line) {
        plain += run.text;
    }
    return font.width(plain, scale);
}

// A line of runs from `origin`, each in its colour.
void drawRuns(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
              const std::vector<ui::ColouredRun>& line, Vec2 origin, float scale) {
    for (const auto& run : line) {
        drawText(canvas, font, texture, run.text, origin, scale, run.colour);
        origin.x += font.width(run.text, scale);
    }
}

// Lines of `text` wrapped in `width` from `top`, centred in it or against
// its right edge (`left + width`); returns the y below them.
float drawLines(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
                std::string_view text, float left, float width, float top, float scale, u32 rgba, Side side) {
    const float lineHeight = (static_cast<float>(font.height()) + kLineGap) * scale;
    for (const auto& line : wrapped(font, text, width, scale, rgba)) {
        const float room = width - lineWidth(font, line, scale);
        const float x = left + (side == Side::Centre ? room / 2.0f : room);
        drawRuns(canvas, font, texture, line, {x, top}, scale);
        top += lineHeight;
    }
    return top;
}

} // namespace

Cover fitRect(IVec2 image, IVec2 frame) {
    if (image.x <= 0 || image.y <= 0 || frame.x <= 0 || frame.y <= 0) {
        return {};
    }
    const float scale = std::min(static_cast<float>(frame.x) / static_cast<float>(image.x),
                                 static_cast<float>(frame.y) / static_cast<float>(image.y));
    const Vec2 size{static_cast<float>(image.x) * scale, static_cast<float>(image.y) * scale};
    return {.position = {(static_cast<float>(frame.x) - size.x) / 2.0f,
                         (static_cast<float>(frame.y) - size.y) / 2.0f},
            .size = size};
}

Cover fitRect(IVec2 image, IVec2 frame, float room) {
    auto fit = fitRect(image, frame);
    // In the middle of the room left of the panel; wider than it, from the
    // left edge, the rest under the panel (the user's look).
    fit.position.x = std::max((room - fit.size.x) / 2.0f, std::min(0.0f, fit.position.x));
    return fit;
}

Cover boxLeftOf(Vec2 box, float frameHeight, Vec2 frame, float right, float bottom) {
    if (box.x <= 0.0f || box.y <= 0.0f || frameHeight <= 0.0f) {
        return {};
    }
    Vec2 size = box * (frame.y / frameHeight);
    if (const float room = std::max(0.0f, right); size.x > room) {
        size *= room / size.x;
    }
    return {.position = {(right - size.x) / 2.0f, std::max(0.0f, (frame.y * bottom) - size.y)}, .size = size};
}

void HouseScreen::uploadFrame() {
    const auto& image = m_video->frame();
    m_frame = render::Texture(image, render::Texture::Filter::Linear);
    // Average large regions, then let linear filtering blend their colours across the margins.
    m_backdrop = render::Texture(core::shrunk(image, 5, 4), render::Texture::Filter::Linear);
}

std::unique_ptr<HouseScreen> HouseScreen::open(const assets::AssetCatalog& catalog, std::string_view video,
                                               std::span<const std::string> portraits, audio::Mixer* mixer) {
    std::unique_ptr<HouseScreen> screen(new HouseScreen());
    if (!video.empty()) {
        if (const auto bytes = catalog.video(video)) {
            if (auto decoded = assets::SmackerVideo::open(bytes.value())) {
                screen->m_video.emplace(std::move(decoded).value());
                screen->uploadFrame();
                // The music waits while the video shows (found in the exe:
                // held at 0x4a640b, let go on at 0x4a5d7f).
                if (mixer != nullptr) {
                    screen->m_mixer = mixer;
                    mixer->pauseMusic(true);
                }
            }
            if (mixer != nullptr) {
                if (auto sound = assets::SmackerVideo::sound(bytes.value());
                    sound && !sound.value().empty()) {
                    screen->m_mixer = mixer;
                    screen->m_sound =
                        std::make_shared<const std::vector<std::byte>>(std::move(sound).value());
                    (void)mixer->once(kVideoSound, screen->m_sound);
                }
            }
        }
    }
    // One for each person; an empty one where the portrait is not known.
    for (const auto& portrait : portraits) {
        const auto image = portrait.empty() ? core::Result<core::Image>(core::makeError("no portrait", ""))
                                            : catalog.icon(portrait);
        screen->m_portraits.emplace_back(
            image ? render::Texture(image.value(), render::Texture::Filter::Linear) : render::Texture());
    }
    return screen;
}

HouseScreen::~HouseScreen() {
    if (m_mixer != nullptr) {
        m_mixer->stop(kVideoSound);
        if (m_video) {
            m_mixer->pauseMusic(false);
        }
    }
}

core::Result<void> HouseScreen::update(float seconds) {
    if (!m_video || m_video->frameSeconds() <= 0.0) {
        ++m_rounds;
        return {};
    }
    m_frameTime += static_cast<double>(seconds);
    bool changed = false;
    while (m_frameTime >= m_video->frameSeconds()) {
        m_frameTime -= m_video->frameSeconds();
        const bool round = m_video->frameIndex() + 1 >= m_video->frameCount();
        m_rounds += round ? 1 : 0;
        if (auto next = m_video->next(); !next) {
            return next.error();
        }
        // Its sound again from the start with it (the user's account of the
        // original: a training hall's swords heard all the while).
        if (round && m_mixer != nullptr) {
            (void)m_mixer->once(kVideoSound, m_sound);
        }
        changed = true;
    }
    if (changed) {
        uploadFrame();
    }
    return {};
}

HouseHit HouseScreen::hit(Vec2 point) const {
    for (const auto& area : m_areas) {
        if (point.x >= area.position.x && point.y >= area.position.y &&
            point.x < area.position.x + area.size.x && point.y < area.position.y + area.size.y) {
            return area.what;
        }
    }
    return {};
}

float panelWidth(Vec2 frame) noexcept {
    return kColumnWidth * frame.y / kReferenceHeight;
}

void HouseScreen::draw(render::Canvas& canvas, IVec2 viewport, const assets::FontAtlas& font,
                       const render::Texture& fontTexture, const HouseContent& content) {
    m_areas.clear();
    m_panelLeft = static_cast<float>(viewport.x);
    const float scale = static_cast<float>(viewport.y) / kReferenceHeight;
    // Text in whole multiples of the font's pixels, which keeps its one-pixel
    // strokes whole, rounded down as everywhere else (ui::Painter): the same
    // size as the rest of the screen's text.
    const float textScale = std::max(1.0f, std::floor(scale));
    const Vec2 frame{static_cast<float>(viewport.x), static_cast<float>(viewport.y)};
    const float margin = kMargin * scale;
    const float lineHeight = (static_cast<float>(font.height()) + kLineGap) * textScale;
    // The interior over the whole screen, as the world is outside; the rest
    // hangs over it (06): the name at the top, the people at the top right,
    // what they offer below them, what was said at the bottom, the way out.
    if (!content.overWorld) {
        canvas.fill({0.0f, 0.0f}, frame, 0x000000FF);
    }
    if (m_frame.valid() && !content.overWorld) {
        // Left of the panel where it is shown, the whole frame where only the name is.
        const float room = content.nameOnly ? frame.x : frame.x - margin - panelWidth(frame);
        const auto fit = fitRect(m_frame.size(), viewport, room);
        if (m_backdrop.valid() && (fit.size.x < frame.x || fit.size.y < frame.y)) {
            const std::array<render::Canvas::Quad, 1> backdrop{
                render::Canvas::Quad{.position = {0.0f, 0.0f}, .size = frame}};
            canvas.draw(m_backdrop, backdrop);
        }
        const std::array<render::Canvas::Quad, 1> quad{
            render::Canvas::Quad{.position = fit.position, .size = fit.size}};
        canvas.draw(m_frame, quad);
    }
    const float shadeRoom = margin * kShadeRoom;
    // A box under lines of text from `top`, `width` wide in the middle of `left` to `left + room`.
    const auto shade = [&](float left, float room, float width, float top, float bottom) {
        const float x = left + ((room - width) / 2.0f) - shadeRoom;
        canvas.fill({std::floor(x), std::floor(top - shadeRoom)},
                    {std::ceil(width + (2.0f * shadeRoom)), std::ceil(bottom - top + (2.0f * shadeRoom))},
                    kTextShade);
    };
    const auto widestLine = [&](std::string_view text, float width) {
        float most = 0.0f;
        for (const auto& line : wrapped(font, text, width, textScale, kWhite)) {
            most = std::max(most, lineWidth(font, line, textScale));
        }
        return most;
    };
    drawLines(canvas, font, fontTexture, content.name, 0.0f, frame.x, margin, textScale, kWhite,
              Side::Centre);
    if (content.nameOnly) {
        return;
    }

    // The people, each with the name under the portrait as in the original,
    // and below them a notice and the choices, or what is said while a box is
    // open, and the way out at the bottom: an imagined panel at the right,
    // everything in the middle of its width, the people and the texts from
    // its top under the house's name (a window without a frame). Where the
    // texts would not fit, without the gaps
    // between them; where the people would not fit, their portraits smaller.
    // The panel always as wide as the original's, against the right edge,
    // whatever it holds (the user's look: the original's never changes).
    const float right = frame.x - margin;
    const float column = panelWidth(frame);
    const float columnLeft = right - column;
    m_panelLeft = columnLeft;
    const float top = kTopRow * scale;
    const float exitTop = (frame.y * kPartyTop) - lineHeight - margin;
    const float bottom = exitTop - margin;
    const auto linesTall = [&](std::string_view text, float textSize) {
        return static_cast<float>(wrapped(font, text, column, textSize, kWhite).size()) *
               (static_cast<float>(font.height()) + kLineGap) * textSize;
    };
    float shrink = 1.0f; // of the portraits, where they would not fit
    const auto portraitSize = [&](std::size_t index) {
        const IVec2 pixels = m_portraits[index].valid() ? m_portraits[index].size() : kPortraitSize;
        return Vec2{static_cast<float>(pixels.x), static_cast<float>(pixels.y)} * (scale * shrink);
    };
    float faces = 0.0f; // the portraits' height
    float names = 0.0f; // the rest of the people's
    for (std::size_t n = 0; n < content.portraits.size(); ++n) {
        if (content.portraits[n] < m_portraits.size()) {
            faces += portraitSize(content.portraits[n]).y;
            names += (n < content.names.size() ? linesTall(content.names[n], textScale) : 0.0f) + margin;
        }
    }
    std::vector<std::string_view> texts;
    if (!content.notice.empty()) {
        texts.emplace_back(content.notice);
    }
    for (const auto& choice : content.choices) {
        texts.emplace_back(choice);
    }
    if (content.boxOpen && !content.message.empty()) {
        texts.emplace_back(content.message);
    }
    const auto tall = [&](float textSize, float gap) {
        float height = texts.empty() ? 0.0f : margin;
        for (const auto text : texts) {
            height += linesTall(text, textSize) + gap;
        }
        return height;
    };
    const float columnScale = textScale;
    const float gap = top + faces + names + tall(textScale, margin) > bottom ? 0.0f : margin;
    if (const float room = bottom - top - names - tall(columnScale, gap); faces > 0.0f && faces > room) {
        constexpr float kSmallest = 0.4f;
        shrink = std::max(kSmallest, room / faces);
        faces *= shrink;
    }
    // The panel's box, from the first portrait to the way out.
    shade(columnLeft, column, column, top, exitTop + lineHeight);
    float y = top;
    for (std::size_t n = 0; n < content.portraits.size(); ++n) {
        const auto index = content.portraits[n];
        if (index >= m_portraits.size()) {
            continue;
        }
        const auto& portrait = m_portraits[index];
        const Vec2 size = portraitSize(index);
        const Vec2 at{columnLeft + ((column - size.x) / 2.0f), y};
        const std::array<render::Canvas::Quad, 1> quad{render::Canvas::Quad{.position = at, .size = size}};
        if (portrait.valid()) {
            canvas.draw(portrait, quad);
        } else {
            canvas.fill(at, size, kNoPortrait);
        }
        m_areas.push_back(
            {.position = at, .size = size, .what = {.kind = HouseHit::Kind::Portrait, .index = index}});
        y += size.y;
        if (n < content.names.size()) {
            y = drawLines(canvas, font, fontTexture, content.names[n], columnLeft, column, y, textScale,
                          kOwner, Side::Centre);
        }
        y += margin;
    }
    if (!texts.empty()) {
        y += margin;
    }
    if (!content.notice.empty()) {
        y = drawLines(canvas, font, fontTexture, content.notice, columnLeft, column, y, columnScale, kWhite,
                      Side::Centre);
        y += gap;
    }
    for (std::size_t i = 0; i < content.choices.size(); ++i) {
        const float choiceTop = y;
        y = drawLines(canvas, font, fontTexture, content.choices[i], columnLeft, column, y, columnScale,
                      i == content.selected && !content.exitLit ? kSelected : kWhite, Side::Centre);
        m_areas.push_back({.position = {columnLeft, choiceTop},
                           .size = {column, y - choiceTop},
                           .what = {.kind = HouseHit::Kind::Choice, .index = i}});
        y += gap;
    }
    // With a box open, what the merchant says under the choices, so that
    // they stay where they are as it changes (the user's look).
    if (content.boxOpen && !content.message.empty()) {
        (void)drawLines(canvas, font, fontTexture, content.message, columnLeft, column, y, columnScale,
                        kWhite, Side::Centre);
    }

    // The way out at the bottom right.
    m_areas.push_back({.position = {columnLeft, exitTop},
                       .size = {column, lineHeight},
                       .what = {.kind = HouseHit::Kind::Exit}});
    drawLines(canvas, font, fontTexture, content.exit, columnLeft, column, exitTop, textScale,
              content.exitLit ? kSelected : kWhite, Side::Centre);

    // What was last said, over the bottom of the picture in its middle.
    // In the middle of the screen, or left of the panel where they would meet.
    if (!content.boxOpen && !content.message.empty()) {
        float room = frame.x;
        float width = frame.x * 0.6f;
        if (const float free = columnLeft - (2.0f * margin); ((frame.x + width) / 2.0f) > free) {
            room = columnLeft - margin;
            width = std::min(width, room - (2.0f * margin));
        }
        const auto lines = wrapped(font, content.message, width, textScale, kWhite);
        float said = (frame.y * kPartyTop) - (static_cast<float>(lines.size()) * lineHeight) -
                     (2.0f * margin) - lineHeight;
        shade(0.0f, room, widestLine(content.message, width), said,
              said + (static_cast<float>(lines.size()) * lineHeight));
        for (const auto& line : lines) {
            drawRuns(canvas, font, fontTexture, line,
                     {(room - lineWidth(font, line, textScale)) / 2.0f, said}, textScale);
            said += lineHeight;
        }
    }
}

} // namespace mm6r::app
