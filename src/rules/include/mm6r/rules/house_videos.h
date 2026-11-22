#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// Which video a house shows (its interior, or the picture of an entrance):
// column 4 of 2DEvents.txt numbers it in a table of the exe, from 1. A
// mechanics fact (08-gameplay-systems.md), the `houseVideos` array of a rules
// file such as rules/mm6.json: the videos' names in anims/*.vid, in that order.
struct HouseVideos {
    std::vector<std::string> names;

    // The video of picture `picture`; empty when there is none.
    [[nodiscard]] std::string_view of(int picture) const;
};

// Reads `houseVideos` from the text of a rules file: an array of names. A
// file without it has none. `source` names the file in errors.
[[nodiscard]] core::Result<HouseVideos> parseHouseVideos(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<HouseVideos> loadHouseVideos(const std::filesystem::path& file);

} // namespace mm6r::rules
