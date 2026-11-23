#include "mm6r/app/house_screen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace mm6r::app {

namespace {

// The original's frame, which the screen is laid out against: 640x480, the
// panel of a house the 172 pixels on the right.
constexpr float kReferenceHeight = 480.0f;
constexpr float kPanelWidth = 172.0f;
constexpr float kMargin = 6.0f;
constexpr float kPortraitTop = 28.0f;
constexpr float kLineGap = 3.0f;
// The size of the portraits of icons.lod, for a person whose portrait is not known.
constexpr IVec2 kPortraitSize{63, 73};

// Colours (0xRRGGBBAA): the panel is the world's shade of 06, its texts
// those of the original's panel.
constexpr u32 kPanel = 0x000000B0;
constexpr u32 kBand = 0x000000A0;
constexpr u32 kWhite = 0xFFFFFFFF;
constexpr u32 kOwner = 0x40B0FFFF;
constexpr u32 kSelected = 0xFFFF40FF;
constexpr u32 kNoPortrait = 0x40404080;

void drawText(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
              std::string_view text, Vec2 origin, float scale, u32 rgba) {
    const auto glyphs = font.layout(text, {std::round(origin.x), std::round(origin.y)}, scale);
    std::vector<render::Canvas::Quad> quads;
    quads.reserve(glyphs.size());
    for (const auto& g : glyphs) {
        quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
    }
    canvas.draw(texture, quads, rgba);
}

// Lines of `text` centred between `left` and `left + width` from `top`;
// returns the y below them.
float drawCentred(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
                  std::string_view text, float left, float width, float top, float scale, u32 rgba) {
    const float lineHeight = (static_cast<float>(font.height()) + kLineGap) * scale;
    for (const auto line : font.wrap(text, width, scale)) {
        const float x = left + ((width - font.width(line, scale)) / 2.0f);
        drawText(canvas, font, texture, line, {x, top}, scale, rgba);
        top += lineHeight;
    }
    return top;
}

} // namespace

Cover coverRect(IVec2 image, IVec2 frame) {
    if (image.x <= 0 || image.y <= 0 || frame.x <= 0 || frame.y <= 0) {
        return {};
    }
    const float scale = std::max(static_cast<float>(frame.x) / static_cast<float>(image.x),
                                 static_cast<float>(frame.y) / static_cast<float>(image.y));
    const Vec2 size{static_cast<float>(image.x) * scale, static_cast<float>(image.y) * scale};
    return {.position = {(static_cast<float>(frame.x) - size.x) / 2.0f,
                         (static_cast<float>(frame.y) - size.y) / 2.0f},
            .size = size};
}

std::unique_ptr<HouseScreen> HouseScreen::open(const assets::AssetCatalog& catalog, std::string_view video,
                                               std::string_view panel,
                                               std::span<const std::string> portraits) {
    std::unique_ptr<HouseScreen> screen(new HouseScreen());
    if (!video.empty()) {
        if (const auto bytes = catalog.video(video)) {
            if (auto decoded = assets::SmackerVideo::open(bytes.value())) {
                screen->m_video.emplace(std::move(decoded).value());
                screen->m_frame = render::Texture(screen->m_video->frame(), render::Texture::Filter::Linear);
            }
        }
    }
    if (!panel.empty()) {
        if (const auto image = catalog.icon(panel)) {
            screen->m_panel = render::Texture(image.value(), render::Texture::Filter::Linear);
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

core::Result<void> HouseScreen::update(float seconds) {
    if (!m_video || m_video->frameSeconds() <= 0.0) {
        return {};
    }
    m_frameTime += static_cast<double>(seconds);
    bool changed = false;
    while (m_frameTime >= m_video->frameSeconds()) {
        m_frameTime -= m_video->frameSeconds();
        if (auto next = m_video->next(); !next) {
            return next.error();
        }
        changed = true;
    }
    if (changed) {
        m_frame = render::Texture(m_video->frame(), render::Texture::Filter::Linear);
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

void HouseScreen::draw(render::Canvas& canvas, IVec2 viewport, const assets::FontAtlas& font,
                       const render::Texture& fontTexture, const HouseContent& content) {
    m_areas.clear();
    const float scale = static_cast<float>(viewport.y) / kReferenceHeight;
    // Text in whole multiples of the font's pixels, which keeps its one-pixel strokes whole.
    const float textScale = std::max(1.0f, std::round(scale));
    const Vec2 frame{static_cast<float>(viewport.x), static_cast<float>(viewport.y)};
    // The interior instead of the view of the world, all of it left of the
    // panel: what stands on its right (the smith of the Knife Shoppe) stays
    // in sight.
    const float panelWidth = kPanelWidth * scale;
    const float left = frame.x - panelWidth;
    canvas.fill({0.0f, 0.0f}, frame, 0x000000FF);
    if (m_frame.valid()) {
        const auto cover = coverRect(m_frame.size(), {static_cast<int>(left), viewport.y});
        const std::array<render::Canvas::Quad, 1> quad{
            render::Canvas::Quad{.position = cover.position, .size = cover.size}};
        canvas.draw(m_frame, quad);
    }

    // The panel of the house on the right.
    const float margin = kMargin * scale;
    const float inner = panelWidth - (2.0f * margin);
    canvas.fill({left, 0.0f}, {panelWidth, frame.y}, kPanel);
    // The house's background over the panel's width, keeping its proportions.
    if (m_panel.valid()) {
        const float height =
            panelWidth * static_cast<float>(m_panel.size().y) / static_cast<float>(m_panel.size().x);
        const std::array<render::Canvas::Quad, 1> quad{
            render::Canvas::Quad{.position = {left, 0.0f}, .size = {panelWidth, height}}};
        canvas.draw(m_panel, quad);
    }
    float y =
        drawCentred(canvas, font, fontTexture, content.name, left + margin, inner, margin, textScale, kWhite);
    y = std::max(y, kPortraitTop * scale);
    // The people in the house side by side, smaller where they do not fit.
    std::vector<std::size_t> shown;
    for (const auto index : content.portraits) {
        if (index < m_portraits.size()) {
            shown.push_back(index);
        }
    }
    if (!shown.empty()) {
        const auto count = static_cast<float>(shown.size());
        const float room = (inner - ((count - 1.0f) * margin)) / count;
        float x = 0.0f;
        float tallest = 0.0f;
        std::vector<Vec2> sizes;
        for (const auto index : shown) {
            const auto& portrait = m_portraits[index];
            const IVec2 pixels = portrait.valid() ? portrait.size() : kPortraitSize;
            const Vec2 native{static_cast<float>(pixels.x) * scale, static_cast<float>(pixels.y) * scale};
            const float fit = std::min(1.0f, room / native.x);
            sizes.push_back(native * fit);
            x += native.x * fit;
            tallest = std::max(tallest, native.y * fit);
        }
        x = left + ((panelWidth - (x + ((count - 1.0f) * margin))) / 2.0f);
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const std::array<render::Canvas::Quad, 1> quad{
                render::Canvas::Quad{.position = {x, y}, .size = sizes[i]}};
            if (m_portraits[shown[i]].valid()) {
                canvas.draw(m_portraits[shown[i]], quad);
            } else {
                canvas.fill({x, y}, sizes[i], kNoPortrait);
            }
            m_areas.push_back({.position = {x, y},
                               .size = sizes[i],
                               .what = {.kind = HouseHit::Kind::Portrait, .index = shown[i]}});
            x += sizes[i].x + margin;
        }
        y += tallest + margin;
    }
    y = drawCentred(canvas, font, fontTexture, content.owner, left + margin, inner, y, textScale, kOwner);
    y += margin * 2.0f;
    if (!content.notice.empty()) {
        y = drawCentred(canvas, font, fontTexture, content.notice, left + margin, inner, y, textScale,
                        kWhite);
        y += margin;
    }
    for (std::size_t i = 0; i < content.choices.size(); ++i) {
        const float top = y;
        y = drawCentred(canvas, font, fontTexture, content.choices[i], left + margin, inner, y, textScale,
                        i == content.selected ? kSelected : kWhite);
        m_areas.push_back({.position = {left, top},
                           .size = {panelWidth, y - top},
                           .what = {.kind = HouseHit::Kind::Choice, .index = i}});
        y += margin;
    }
    const float lineHeight = (static_cast<float>(font.height()) + kLineGap) * textScale;
    const float exitTop = frame.y - lineHeight - margin;
    m_areas.push_back({.position = {left, exitTop},
                       .size = {panelWidth, lineHeight},
                       .what = {.kind = HouseHit::Kind::Exit}});
    drawCentred(canvas, font, fontTexture, content.exit, left + margin, inner, exitTop, textScale, kWhite);

    // What was last said, on a band at the bottom of the interior.
    if (!content.message.empty()) {
        const float width = left - (4.0f * margin);
        const auto lines = font.wrap(content.message, width, textScale);
        const float height = (static_cast<float>(lines.size()) * lineHeight) + (2.0f * margin);
        const float top = frame.y - height - margin;
        canvas.fill({margin, top}, {left - (2.0f * margin), height}, kBand);
        float lineTop = top + margin;
        for (const auto line : lines) {
            drawText(canvas, font, fontTexture, line, {2.0f * margin, lineTop}, textScale, kWhite);
            lineTop += lineHeight;
        }
    }
}

} // namespace mm6r::app
