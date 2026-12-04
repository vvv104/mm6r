#pragma once

#include "mm6r/core/result.h"

#include <string_view>

namespace mm6r::rules {

// How the game's sounds are heard (the `sounds` object of rules/mm6.json,
// read from the exe, 08). A sound of the world is as loud as the party
// stands near it: full where it is, falling evenly to nothing at `hearing`
// map units away, and to one side as it is to that side of the party.
//
// A monster makes its sounds of dmonlist.bin as it begins an action: its
// attack as it strikes, shoots or casts, its death as it begins to die, its
// hit as it is stunned; and, by chance (in a hundred), its hit as it begins
// to go at the party (`pursuing`), its fidget as it begins to fidget
// (`fidgeting`) or to stand (`standing`).
struct SoundRules {
    float hearing = 0.0f;
    int pursuing = 0;
    int fidgeting = 0;
    int standing = 0;
};

[[nodiscard]] core::Result<SoundRules> parseSoundRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
