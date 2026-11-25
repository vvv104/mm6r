#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace mm6r::rules {

// The pictures of the panels of entrances and of the ways out of dungeons
// (08): facts of the exe, measured in the original, the `entrances` object
// of a rules file such as rules/mm6.json. 2DEvents.txt names a kind of
// picture for an entrance ("Dungeon"), the exe draws one of its own for it
// (the Abandoned Temple: Castle); the way out of a dungeon shows a staircase.
struct Entrances {
    std::map<std::string, std::string, std::less<>> icons; // by the kind 2DEvents.txt names
    std::string exit;                                      // the way out's

    // The picture (icons.lod) for the kind `named`: as measured, else the name itself.
    [[nodiscard]] std::string_view iconOf(std::string_view named) const noexcept;
};

// Reads `entrances` from the text of a rules file: an object with `icons`
// (an object of names to names) and `exit` (a name); a file without it has
// none. `source` names the file in errors.
[[nodiscard]] core::Result<Entrances> parseEntrances(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Entrances> loadEntrances(const std::filesystem::path& file);

} // namespace mm6r::rules
