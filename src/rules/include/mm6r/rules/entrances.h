#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace mm6r::rules {

// The pictures of the panels of entrances and of the ways out of dungeons
// (08): facts of the exe, measured in the original, the `entrances` object
// of a rules file such as rules/mm6.json. The dialog a MoveToMap names picks
// the picture (icons.lod): 1 the Abandoned Temple's way in (Castle), 5
// Goblinwatch's (ISTAIRDN), 6 the ways out of dungeons (ISTAIRUP), 8
// Goblinwatch's (Outside).
struct Entrances {
    std::map<std::uint8_t, std::string> pictures; // by the dialog
    // The maps a move naming no entrance goes into rather than out of (the
    // exe's two caves), by their file in lower case, with the row of
    // Trans.txt their panel tells.
    std::map<std::string, std::uint32_t, std::less<>> enteredWithout;

    // The picture for the dialog `dialog`: as measured, else none (empty).
    [[nodiscard]] std::string_view pictureOf(std::uint8_t dialog) const noexcept;
};

// Reads `entrances` from the text of a rules file: an object with `pictures`
// (an object of dialogs, 1 to 255, to names); a file without it has none.
// `source` names the file in errors.
[[nodiscard]] core::Result<Entrances> parseEntrances(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Entrances> loadEntrances(const std::filesystem::path& file);

} // namespace mm6r::rules
