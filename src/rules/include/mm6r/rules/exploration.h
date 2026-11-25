#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// What of an outdoor map the party has seen, for its map (the book of the
// map): a mechanics fact of the exe, measured in the original
// (08-gameplay-systems.md), the `exploration` object of a rules file such as
// rules/mm6.json. The map is a grid of `cells` x `cells` square cells of
// `cell` units, rows from the north, columns from the west; the party in the
// cell at column cells/2 + floor(x / cell), row cells/2 - floor(y / cell).
// Every moment the party sees the cells about its own whose offsets of
// column and row are each within a reach's from..to and whose squared
// distance (in cells) is at most its radiusSquared: fully, or in part.
struct Exploration {
    float cell = 0.0f;
    int cells = 0;
    struct Reach {
        int radiusSquared = 0;
        int from = 0;
        int to = 0;
    };
    Reach full;
    Reach partial;
};

// Reads `exploration` from the text of a rules file; every field is
// required: the cell and the cells positive, the cells even, each reach's
// from at most 0 and its to at least 0, its radiusSquared not negative.
// `source` names the file in errors.
[[nodiscard]] core::Result<Exploration> parseExploration(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Exploration> loadExploration(const std::filesystem::path& file);

} // namespace mm6r::rules
