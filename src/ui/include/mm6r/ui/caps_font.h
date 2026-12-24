#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::ui {

// The original's gold small capitals (06-ui-overlay.md): letters cut out of
// the pictures that have them painted on (the Controls screen's labels) and
// lifted off their marble, set into words of our own. ui/caps.json gives
// where each letter is (no pixels of the original are kept): a letter is one
// or more pieces of a picture, each the box of its gold down to the baseline
// of the line it is on, put at its place in the letter. Every word starts
// with a big letter, small ones after it (a big one it has not: the small
// one); nothing is scaled. The letters stand on one baseline, `gap` between
// their gold, `space` between words.
class CapsFont {
public:
    struct Piece {
        std::string image;         // an icon of icons.lod
        std::array<int, 4> crop{}; // x, y, width, height in its pixels
        std::array<int, 2> at{};   // its top left in the letter
    };
    struct Glyph {
        std::vector<Piece> pieces;
        int height = 0; // down to the baseline: the lowest of its pieces' bottoms
    };
    // A letter set: its picture's box in units (pixels of the original), the
    // top of the line at 0, the gold of the first letter at 0.
    struct Set {
        char letter = 0;
        bool big = false;
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
    };
    // The icons by name, for its pieces.
    using Icons = std::function<std::optional<core::Image>(const std::string&)>;

    // Fields: `space`, `gap`, `glyphs` and `bigGlyphs` (a letter to its
    // pieces: each `image`, `crop` and optionally `at`).
    [[nodiscard]] static core::Result<CapsFont> parse(std::string_view json, std::string_view source);

    // Its letters' pictures made from `icons` (liftLetter); a letter whose
    // piece is not there is left out.
    void prepare(const Icons& icons);

    // Whether every letter of `text` is among those prepared (a word's first big or small, the
    // others small; a space aside), case aside.
    [[nodiscard]] bool covers(std::string_view text) const;
    // `text` set (its letters made capitals); nothing for what it does not cover.
    [[nodiscard]] std::vector<Set> layout(std::string_view text) const;
    // The width of `text`'s gold set, in units.
    [[nodiscard]] float width(std::string_view text) const;
    // The height of a line: the tallest letter's.
    [[nodiscard]] int lineHeight() const noexcept { return m_lineHeight; }
    // The picture of a letter prepared, or null.
    [[nodiscard]] const core::Image* picture(char letter, bool big) const;

private:
    struct Made {
        core::Image image;
        int left = 0;  // its gold's first column
        int right = 0; // and last
        int height = 0;
    };
    [[nodiscard]] const Made* made(char letter, bool big) const;

    int m_space = 0;
    int m_gap = 0;
    int m_lineHeight = 0;
    std::map<char, Glyph> m_glyphs;
    std::map<char, Glyph> m_bigGlyphs;
    std::map<char, Made> m_small;
    std::map<char, Made> m_big;
};

// A painted letter lifted off the stone round it: `crop` of `source` and two
// more columns and rows for its dark edge. Its gold grows from the bright
// gold (far from grey) to the paler gold joined to it, leaving out the small
// bits of a neighbour at its sides; the pixels right round its gold as dark
// as the print's edge (darker than the marble) are kept as they are, its edge
// and shadow; the rest, the marble, is clear. `left` and
// `right`: the columns of its gold. Empty if the crop is not in `source` or
// has no gold.
struct Lifted {
    core::Image image;
    int left = 0;
    int right = 0;
};
[[nodiscard]] Lifted liftLetter(const core::Image& source, const std::array<int, 4>& crop);

} // namespace mm6r::ui
