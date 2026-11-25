#include "mm6r/app/book_window.h"

#include <algorithm>
#include <cmath>

namespace mm6r::app {

namespace {

constexpr float kFrameHeight = 480.0f;
// The book's top under the map's name, as the character window's.
constexpr float kTop = 30.0f;
// Where the original lays the page of time out on its book (measured on its
// screen: the book at 8, 8; its picture at 47, 22; the rows from 78, 67 every
// 44, their values from 177; the moon at 266, 198; the title in the middle of
// the picture's banner): from the book's top left.
// The cover added above the pages: the rows of the cover below them, turned over.
constexpr u32 kCoverFrom = 331;
constexpr float kCover = 13.0f;
constexpr Vec2 kPicture{39.0f, 14.0f + kCover};
constexpr Vec2 kMoon{258.0f, 190.0f + kCover};
constexpr float kWordX = 70.0f;
constexpr float kValueX = 169.0f;
constexpr float kFirstRow = 59.0f + kCover;
constexpr float kRowStep = 44.0f;
constexpr Vec2 kTitleMiddle{229.0f, 36.0f + kCover};
// The way out where the original has it (360, 332 of its screen).
constexpr Vec2 kExit{352.0f, 324.0f + kCover};
constexpr u32 kTitleInk = 0xFFFFFFFF;
constexpr u32 kRowInk = 0x201810FF;

void write(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
           std::string_view text, Vec2 origin, float scale, u32 ink) {
    const auto glyphs = font.layout(text, {std::round(origin.x), std::round(origin.y)}, scale);
    std::vector<render::Canvas::Quad> quads;
    quads.reserve(glyphs.size());
    for (const auto& g : glyphs) {
        quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
    }
    canvas.draw(texture, quads, ink);
}

} // namespace

std::unique_ptr<BookWindow> BookWindow::open(const assets::AssetCatalog& catalog) {
    auto book = catalog.icon("Book");
    auto text = catalog.font("book.fnt");
    auto title = catalog.font("book2.fnt");
    auto exit = catalog.icon("TABEXIT");
    if (!book || !text || !title || !exit || book.value().height() <= kCoverFrom) {
        return nullptr;
    }
    // The cover above the pages: the original's frame hid it; as deep as
    // below them, its bottom strip turned over.
    const auto& picture = book.value();
    const auto added = static_cast<u32>(kCover);
    core::Image whole(picture.width(), picture.height() + added);
    for (u32 y = 0; y < whole.height(); ++y) {
        for (u32 x = 0; x < whole.width(); ++x) {
            const u32 from = y < added ? picture.height() - 1 - y : y - added;
            whole.at(x, y) = picture.at(x, y < added ? std::max(kCoverFrom, from) : from);
        }
    }
    std::unique_ptr<BookWindow> window(new BookWindow());
    window->m_catalog = &catalog;
    window->m_book = render::Texture(whole, render::Texture::Filter::Linear);
    window->m_exit = render::Texture(exit.value(), render::Texture::Filter::Linear);
    window->m_text = assets::FontAtlas::build(text.value());
    window->m_title = assets::FontAtlas::build(title.value());
    window->m_textTexture = render::Texture(window->m_text->image(), render::Texture::Filter::Point);
    window->m_titleTexture = render::Texture(window->m_title->image(), render::Texture::Filter::Point);
    return window;
}

const render::Texture* BookWindow::icon(const std::string& name) {
    for (auto& [held, texture] : m_icons) {
        if (held == name) {
            return texture.valid() ? &texture : nullptr;
        }
    }
    // A page holds its picture and the moon: the one not asked for last goes.
    auto& slot = m_icons[0].first.empty() || m_icons[1].first == name ? m_icons[0] : m_icons[1];
    auto image = m_catalog->icon(name);
    slot = {name,
            image ? render::Texture(image.value(), render::Texture::Filter::Linear) : render::Texture()};
    return slot.second.valid() ? &slot.second : nullptr;
}

bool BookWindow::exitAt(Vec2 point) const noexcept {
    return point.x >= m_exitAt.x && point.y >= m_exitAt.y && point.x < m_exitAt.x + m_exitSize.x &&
           point.y < m_exitAt.y + m_exitSize.y;
}

bool BookWindow::contains(Vec2 point) const noexcept {
    return point.x >= m_position.x && point.y >= m_position.y && point.x < m_position.x + m_size.x &&
           point.y < m_position.y + m_size.y;
}

void BookWindow::drawTime(render::Canvas& canvas, IVec2 viewport, const TimePage& page) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    // Text at a whole multiple of the font's pixels, as all the screen's text.
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_size = Vec2(m_book.size()) * scale;
    const auto draw = [&](const render::Texture& texture, Vec2 at) {
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f});
    draw(m_exit, kExit);
    m_exitAt = m_position + (kExit * scale);
    m_exitSize = Vec2(m_exit.size()) * scale;
    if (const auto* picture = icon("TIME_BG")) {
        draw(*picture, kPicture);
    }
    if (const auto* moon = page.moon.empty() ? nullptr : icon(page.moon)) {
        draw(*moon, kMoon);
    }
    const float titleWidth = m_title->width(page.title, textScale);
    const float titleHeight = static_cast<float>(m_title->height()) * textScale;
    write(canvas, *m_title, m_titleTexture, page.title,
          m_position + (kTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
    for (std::size_t i = 0; i < page.rows.size(); ++i) {
        const float y = kFirstRow + (kRowStep * static_cast<float>(i));
        write(canvas, *m_text, m_textTexture, page.rows[i].first, m_position + (Vec2(kWordX, y) * scale),
              textScale, kRowInk);
        write(canvas, *m_text, m_textTexture, page.rows[i].second, m_position + (Vec2(kValueX, y) * scale),
              textScale, kRowInk);
    }
}

} // namespace mm6r::app
