#pragma once

#include "mm6r/core/types.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::ui {

// Coloured parts of a label's text (06): a part between kColourMark followed
// by its colour as six hex digits (RRGGBB) and kColourEnd is drawn in that
// colour, the rest in the label's. Game texts hold neither mark.
inline constexpr char kColourMark = '\x1F';
inline constexpr char kColourEnd = '\x1E';

// `text` marked to be drawn in `rgba` (its alpha left out: as the label's).
[[nodiscard]] std::string coloured(std::string_view text, u32 rgba);

// A run of text in one colour.
struct ColouredRun {
    std::string text;
    u32 colour = 0;
};
// The runs of `text`, those not marked in `base`; the marks are left out, an
// unfinished mark ends the text.
[[nodiscard]] std::vector<ColouredRun> colouredRuns(std::string_view text, u32 base);

// `runs` broken between words into lines at most `width` wide as `measure`
// measures a text (a word wider than a line on a line of its own), each
// line its runs; the spaces at the breaks left out.
[[nodiscard]] std::vector<std::vector<ColouredRun>>
wrapRuns(const std::vector<ColouredRun>& runs, float width,
         const std::function<float(std::string_view)>& measure);

// `text` (with the marks of its colours) broken into lines at most `width`
// wide as `measure` measures a text without marks: only after a comma that
// stands outside brackets and is followed by a space, the comma kept at the
// end of its line, so that one part ("Homo Sapiens (Expert Fireworks)")
// stays whole; a part wider than a line on a line of its own. Each line with
// the marks of its colours (those of `base` left unmarked).
[[nodiscard]] std::vector<std::string> breakAtCommas(std::string_view text, u32 base, float width,
                                                     const std::function<float(std::string_view)>& measure);

// `runs` broken at each line break into paragraphs, each wrapped as by
// wrapRuns; a paragraph of nothing but spaces an empty line.
[[nodiscard]] std::vector<std::vector<ColouredRun>>
wrapParagraphs(const std::vector<ColouredRun>& runs, float width,
               const std::function<float(std::string_view)>& measure);

} // namespace mm6r::ui
