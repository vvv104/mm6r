#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace mm6r::app {

// The books of the original's panel, opened as windows (06): the open book
// (Book; its cover above the pages, cut off by the original's frame, made as
// deep as below them by its bottom strip turned over) against the left edge
// of the screen, its left page going off it, its way out the original's tab
// at the bottom edge of its cover,
// under the map's name and above the faces, at the original's scale of the
// height; its page as the original lays it out on its book. For now the page
// of time (Time in Enroth): its picture (TIME_BG), the title in the script
// (Book2.FNT), six rows of a word and a value (Book.FNT) and the moon.
// Needs `catalog` for its whole life.
class BookWindow {
public:
    // Nothing without the book's picture or its fonts.
    static std::unique_ptr<BookWindow> open(const assets::AssetCatalog& catalog);

    // What the page of time shows: the title, the six rows (Time, Day,
    // Month, Year, Moon, Location: the word and its value) and the moon's
    // picture (icons.lod; none: no moon).
    struct TimePage {
        std::string title;
        std::array<std::pair<std::string, std::string>, 6> rows;
        std::string moon;
    };

    // Draws the book with the page of time over a frame of `viewport` pixels.
    void drawTime(render::Canvas& canvas, IVec2 viewport, const TimePage& page);
    // Whether `point` (pixels) is on the book as last drawn; on its way out:
    // the original's tab (TABEXIT) at the edge of its cover.
    [[nodiscard]] bool contains(Vec2 point) const noexcept;
    [[nodiscard]] bool exitAt(Vec2 point) const noexcept;

private:
    BookWindow() = default;
    const render::Texture* icon(const std::string& name);

    const assets::AssetCatalog* m_catalog = nullptr;
    render::Texture m_book;                   // its picture, the cover above the pages made whole
    render::Texture m_exit;                   // TABEXIT
    std::optional<assets::FontAtlas> m_text;  // Book.FNT
    std::optional<assets::FontAtlas> m_title; // Book2.FNT
    render::Texture m_textTexture;
    render::Texture m_titleTexture;
    std::array<std::pair<std::string, render::Texture>, 2> m_icons; // the page's picture and the moon
    Vec2 m_position{0.0f};
    Vec2 m_size{0.0f};
    Vec2 m_exitAt{0.0f};
    Vec2 m_exitSize{0.0f};
};

} // namespace mm6r::app
