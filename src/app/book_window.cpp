#include "mm6r/app/book_window.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

constexpr float kFrameHeight = 480.0f;
// The book's top under the map's name, as the character window's.
constexpr float kTop = 30.0f;
// Where the original lays the page of time out on its book (measured on its
// screen: the book at 8, 8; its picture at 47, 22; the rows from 78, 67 every
// 44, their values from 177; the moon at 266, 198; the title in the middle of
// the picture's banner): from the book's top left.
// The cover added above the pages: the rows of the cover below them turned
// over, each column's colour brought to the cover's top rows there (the
// shadow below the pages, the ornament at the left brown above and gold
// below), averaged over the columns about it; over the top right corner,
// whose stack of pages and clasp stay the original's, plain cover from
// further left (not a piece of the bottom clasp, of another shape), coloured
// as the column left of the corner.
constexpr u32 kCoverFrom = 334;
constexpr float kCover = 10.0f;
constexpr u32 kCornerX = 400;
constexpr u32 kPlainShift = 120;
constexpr u32 kLitRows = 3;
constexpr int kLitHalf = 6;
constexpr Vec2 kPicture{39.0f, 14.0f + kCover};
constexpr Vec2 kMoon{258.0f, 190.0f + kCover};
constexpr float kWordX = 70.0f;
constexpr float kValueX = 169.0f;
constexpr float kFirstRow = 59.0f + kCover;
constexpr float kRowStep = 44.0f;
constexpr Vec2 kTitleMiddle{229.0f, 36.0f + kCover};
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
    const auto added = static_cast<u32>(kCover);
    if (!book || !text || !title || book.value().height() < kCoverFrom + added ||
        book.value().width() <= kCornerX) {
        return nullptr;
    }
    // The cover above the pages, which the original's frame hid.
    const auto& picture = book.value();
    const u32 width = picture.width();
    const auto turnedAt = [&](u32 x, u32 y) {
        return picture.at(x >= kCornerX ? x - kPlainShift : x, picture.height() - 1 - y);
    };
    // Each column's sums of the top rows and of the turned ones, per channel;
    // the corner's columns as the one left of it.
    std::vector<std::array<double, 3>> top(width);
    std::vector<std::array<double, 3>> turned(width);
    for (u32 x = 0; x < width; ++x) {
        const u32 at = std::min(x, kCornerX - 1);
        for (u32 y = 0; y < kLitRows; ++y) {
            const auto& p = picture.at(at, y);
            top[x] = {top[x][0] + (p.r / double{kLitRows}), top[x][1] + (p.g / double{kLitRows}),
                      top[x][2] + (p.b / double{kLitRows})};
        }
        for (u32 y = 0; y < added; ++y) {
            const auto p = turnedAt(at, y);
            turned[x] = {turned[x][0] + (p.r / double{added}), turned[x][1] + (p.g / double{added}),
                         turned[x][2] + (p.b / double{added})};
        }
    }
    std::vector<std::array<float, 3>> gain(width);
    for (u32 x = 0; x < width; ++x) {
        std::array<double, 3> up{};
        std::array<double, 3> down{};
        for (int d = -kLitHalf; d <= kLitHalf; ++d) {
            const auto at = static_cast<i64>(x) + d;
            if (at < 0 || std::cmp_greater_equal(at, width)) {
                continue;
            }
            for (std::size_t c = 0; c < 3; ++c) {
                up.at(c) += top[static_cast<std::size_t>(at)].at(c);
                down.at(c) += turned[static_cast<std::size_t>(at)].at(c);
            }
        }
        for (std::size_t c = 0; c < 3; ++c) {
            gain[x].at(c) = down.at(c) > 0.0 ? static_cast<float>(up.at(c) / down.at(c)) : 1.0f;
        }
    }
    const auto lit = [](u8 v, float by) {
        return static_cast<u8>(std::min(255.0f, std::round(static_cast<float>(v) * by)));
    };
    core::Image whole(width, picture.height() + added);
    for (u32 y = 0; y < whole.height(); ++y) {
        for (u32 x = 0; x < width; ++x) {
            if (y >= added) {
                whole.at(x, y) = picture.at(x, y - added);
                continue;
            }
            const auto p = turnedAt(x, y);
            const auto& g = gain[x];
            whole.at(x, y) =
                core::Rgba8{.r = lit(p.r, g[0]), .g = lit(p.g, g[1]), .b = lit(p.b, g[2]), .a = p.a};
        }
    }
    std::unique_ptr<BookWindow> window(new BookWindow());
    window->m_catalog = &catalog;
    window->m_book = render::Texture(whole, render::Texture::Filter::Linear);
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

void BookWindow::drawTime(render::Canvas& canvas, IVec2 viewport, const TimePage& page) {
    if (!m_title || !m_text) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    const assets::FontAtlas& textFont = *m_text;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    // Text at a whole multiple of the font's pixels, as all the screen's text.
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    const auto draw = [&](const render::Texture& texture, Vec2 at) {
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f});
    if (const auto* picture = icon("TIME_BG")) {
        draw(*picture, kPicture);
    }
    if (const auto* moon = page.moon.empty() ? nullptr : icon(page.moon)) {
        draw(*moon, kMoon);
    }
    const float titleWidth = titleFont.width(page.title, textScale);
    const float titleHeight = static_cast<float>(titleFont.height()) * textScale;
    write(canvas, titleFont, m_titleTexture, page.title,
          m_position + (kTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
    for (std::size_t i = 0; i < page.rows.size(); ++i) {
        const float y = kFirstRow + (kRowStep * static_cast<float>(i));
        write(canvas, textFont, m_textTexture, page.rows[i].first, m_position + (Vec2(kWordX, y) * scale),
              textScale, kRowInk);
        write(canvas, textFont, m_textTexture, page.rows[i].second, m_position + (Vec2(kValueX, y) * scale),
              textScale, kRowInk);
    }
}

} // namespace mm6r::app
