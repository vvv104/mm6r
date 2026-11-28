#pragma once

#include "mm6r/core/types.h"
#include "mm6r/ui/layout.h"

#include <string>
#include <string_view>
#include <vector>

namespace mm6r::ui {

// What a right click held on a portrait of the party shows (06): the face,
// "Roderick the Paladin", the hit and spell points, the condition and the
// quick spell, then the character's spells in effect, laid out as the exe.
struct CharacterCard {
    // A piece of a line in the colour of `colour`: higher, lower or low (the
    // current points against the full), mild, serious or grave (the
    // condition); empty, the font's own.
    struct Run {
        std::string text;
        std::string colour;
    };
    std::string face; // its picture now
    std::string title;
    std::vector<std::vector<Run>> lines;
    std::string activeSpells;        // "Active Spells: None"
    std::vector<std::string> spells; // each with its time left (none until spells, M8)
};

// The colour (RGBA) of a run's `colour` (read from the exe): the points
// above the full green, below it light yellow, low red; a condition green
// when mild, yellow when serious, red when grave; white else.
[[nodiscard]] u32 cardInk(std::string_view colour) noexcept;

// The card of a character from `character`, the bindings of their window
// (characterBindings, of the card's percent of red: rules::QuickReferenceRules),
// `severity` the colour of their main condition (rules::conditionSeverity),
// and their `face` now.
[[nodiscard]] CharacterCard characterCard(const Bindings& character, std::string_view severity,
                                          std::string face);

} // namespace mm6r::ui
