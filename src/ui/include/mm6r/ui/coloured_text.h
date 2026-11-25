#pragma once

#include "mm6r/core/types.h"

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

} // namespace mm6r::ui
