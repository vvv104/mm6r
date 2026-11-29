#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace mm6r::rules {

// Where and when a new game starts: mechanics facts of the exe
// (08-gameplay-systems.md), the `newGame` object of a rules file such as
// rules/mm6.json. The party stands at the "Party Start" decoration of the map.
struct NewGame {
    std::string map;   // file of the map, as MapStats.txt names it (oute3.odm)
    float hour = 0.0f; // time of day, 0 to 24
    int gold = 0;      // the party's (read from the exe; none if not given)
    int food = 0;
};

// Reads `newGame` from the text of a rules file: `map` a *.odm or *.blv
// file name, `hour` from 0 up to 24. `source` names the file in errors.
[[nodiscard]] core::Result<NewGame> parseNewGame(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<NewGame> loadNewGame(const std::filesystem::path& file);

} // namespace mm6r::rules
