#include "mm6r/app/house_screen.h"

#include <algorithm>
#include <array>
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

// Colours (0xRRGGBBAA): the panel is the world's shade of 06, its texts
// those of the original's panel.
constexpr u32 kPanel = 0x000000B0;
constexpr u32 kBand = 0x000000A0;
constexpr u32 kWhite = 0xFFFFFFFF;
constexpr u32 kOwner = 0x40B0FFFF;
constexpr u32 kSelected = 0xFFFF40FF;

void drawText(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
              std::string_view text, Vec2 origin, float scale, u32 rgba) {
    const auto glyphs = font.layout(text, origin, scale);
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
                                               std::string_view portrait) {
    std::unique_ptr<HouseScreen> screen(new HouseScreen());
    if (!video.empty()) {
        if (const auto bytes = catalog.video(video)) {
            if (auto decoded = assets::SmackerVideo::open(bytes.value())) {
                screen->m_video.emplace(std::move(decoded).value());
                screen->m_frame = render::Texture(screen->m_video->frame(), render::Texture::Filter::Linear);
            }
        }
    }
    if (!portrait.empty()) {
        if (const auto image = catalog.icon(portrait)) {
            screen->m_portrait = render::Texture(image.value(), render::Texture::Filter::Linear);
        }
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

void HouseScreen::draw(render::Canvas& canvas, IVec2 viewport, const assets::FontAtlas& font,
                       const render::Texture& fontTexture, const HouseContent& content) const {
    const float scale = static_cast<float>(viewport.y) / kReferenceHeight;
    const Vec2 frame{static_cast<float>(viewport.x), static_cast<float>(viewport.y)};
    // The interior instead of the view of the world.
    if (m_frame.valid()) {
        const auto cover = coverRect(m_frame.size(), viewport);
        const std::array<render::Canvas::Quad, 1> quad{
            render::Canvas::Quad{.position = cover.position, .size = cover.size}};
        canvas.draw(m_frame, quad);
    } else {
        canvas.fill({0.0f, 0.0f}, frame, 0x000000FF);
    }

    // The panel of the house on the right.
    const float panelWidth = kPanelWidth * scale;
    const float left = frame.x - panelWidth;
    const float margin = kMargin * scale;
    const float inner = panelWidth - (2.0f * margin);
    canvas.fill({left, 0.0f}, {panelWidth, frame.y}, kPanel);
    float y =
        drawCentred(canvas, font, fontTexture, content.name, left + margin, inner, margin, scale, kWhite);
    y = std::max(y, kPortraitTop * scale);
    if (m_portrait.valid()) {
        const Vec2 size{static_cast<float>(m_portrait.size().x) * scale,
                        static_cast<float>(m_portrait.size().y) * scale};
        const std::array<render::Canvas::Quad, 1> quad{
            render::Canvas::Quad{.position = {left + ((panelWidth - size.x) / 2.0f), y}, .size = size}};
        canvas.draw(m_portrait, quad);
        y += size.y + margin;
    }
    y = drawCentred(canvas, font, fontTexture, content.owner, left + margin, inner, y, scale, kOwner);
    y += margin * 2.0f;
    if (!content.notice.empty()) {
        y = drawCentred(canvas, font, fontTexture, content.notice, left + margin, inner, y, scale, kWhite);
        y += margin;
    }
    for (std::size_t i = 0; i < content.choices.size(); ++i) {
        y = drawCentred(canvas, font, fontTexture, content.choices[i], left + margin, inner, y, scale,
                        i == content.selected ? kSelected : kWhite);
        y += margin;
    }
    const float lineHeight = (static_cast<float>(font.height()) + kLineGap) * scale;
    drawCentred(canvas, font, fontTexture, content.exit, left + margin, inner, frame.y - lineHeight - margin,
                scale, kWhite);

    // What was last said, on a band at the bottom of the interior.
    if (!content.message.empty()) {
        const float width = left - (4.0f * margin);
        const auto lines = font.wrap(content.message, width, scale);
        const float height = (static_cast<float>(lines.size()) * lineHeight) + (2.0f * margin);
        const float top = frame.y - height - margin;
        canvas.fill({margin, top}, {left - (2.0f * margin), height}, kBand);
        float lineTop = top + margin;
        for (const auto line : lines) {
            drawText(canvas, font, fontTexture, line, {2.0f * margin, lineTop}, scale, kWhite);
            lineTop += lineHeight;
        }
    }
}

} // namespace mm6r::app
