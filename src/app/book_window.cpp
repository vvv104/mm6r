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
// The cover added above the pages: the rows of the cover below them turned
// over; the bottom right clasp turned over in place of the top right one,
// cut off (right of the pages, so many rows down); both lightened by how much
// darker the cover is below the pages than above them (the shadow).
constexpr u32 kCoverFrom = 334;
constexpr float kCover = 10.0f;
constexpr u32 kClaspX = 415;
constexpr u32 kClaspRows = 60;
// Left of it, over the top of the pages, the cut off end of the top clasp: covered alike.
constexpr u32 kClaspEndX = 405;
constexpr u32 kClaspEndRows = 17;
constexpr u32 kLitX0 = 100;
constexpr u32 kLitX1 = 380;
constexpr u32 kLitRows = 3;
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
    if (!book || !text || !title || book.value().height() <= kClaspRows || book.value().width() <= kLitX1) {
        return nullptr;
    }
    // The cover above the pages, which the original's frame hid.
    const auto& picture = book.value();
    const auto mean = [&](u32 y0, u32 y1) {
        double sum = 0.0;
        for (u32 y = y0; y < y1; ++y) {
            for (u32 x = kLitX0; x < kLitX1; ++x) {
                const auto& p = picture.at(x, y);
                sum += p.r + p.g + p.b;
            }
        }
        return sum / static_cast<double>((y1 - y0) * (kLitX1 - kLitX0));
    };
    const double below = mean(kCoverFrom, picture.height());
    const float light = below > 0.0 ? static_cast<float>(mean(0, kLitRows) / below) : 1.0f;
    const auto lit = [&](core::Rgba8 p) {
        const auto up = [&](u8 v) {
            return static_cast<u8>(std::min(255.0f, std::round(static_cast<float>(v) * light)));
        };
        return core::Rgba8{.r = up(p.r), .g = up(p.g), .b = up(p.b), .a = p.a};
    };
    const auto added = static_cast<u32>(kCover);
    core::Image whole(picture.width(), picture.height() + added);
    for (u32 y = 0; y < whole.height(); ++y) {
        for (u32 x = 0; x < whole.width(); ++x) {
            const bool turned =
                y < added || (x >= kClaspX && y < kClaspRows) || (x >= kClaspEndX && y < kClaspEndRows);
            whole.at(x, y) = turned ? lit(picture.at(x, picture.height() - 1 - y)) : picture.at(x, y - added);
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
