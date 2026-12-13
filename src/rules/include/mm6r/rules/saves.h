#pragma once

#include "mm6r/core/result.h"

#include <string>
#include <string_view>

namespace mm6r::rules {

// The saves of the game: facts of the exe (08-gameplay-systems.md), the
// `saves` object of a rules file.
struct SaveRules {
    int slots = 0;        // save000.mm6 on
    int autosaveText = 0; // GLOBAL.TXT: the autosave's name in the Load window
    int emptyText = 0;    // GLOBAL.TXT: a place in the Save window with no save
    // The map where the game is not saved, by the player or by itself (the
    // Arena), and what is said there (GLOBAL.TXT).
    std::string never;
    int neverText = 0;
    // The sky of an outdoor map the party is on for the first time (a
    // texture of bitmaps.lod): a save must name one, the original shows it.
    std::string firstSky;
};

// Reads `saves` from the text of a rules file; `source` names it in errors.
[[nodiscard]] core::Result<SaveRules> parseSaveRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
