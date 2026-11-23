#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What a house looks like: column 4 of 2DEvents.txt numbers it, from 1, in a
// table of the exe that gives each picture its video (the interior, or the
// picture of an entrance), the background of its panel and the portrait of
// its proprietor.
struct HousePicture {
    std::string video; // its name in anims/*.vid
    int panel = 0;     // the background of the panel, EVPAN<n> in icons.lod
    int portrait = 0;  // the proprietor's portrait, NPC<n> in icons.lod; 0 none
};

// A mechanics fact (08-gameplay-systems.md), the `housePictures` array of a
// rules file such as rules/mm6.json, in that order.
struct HousePictures {
    std::vector<HousePicture> pictures;

    // Picture `picture`; null when there is none.
    [[nodiscard]] const HousePicture* of(int picture) const;
};

// Reads `housePictures` from the text of a rules file: an array of objects
// with a "video" name and "panel" and "portrait" numbers. A file without it
// has none. `source` names the file in errors.
[[nodiscard]] core::Result<HousePictures> parseHousePictures(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<HousePictures> loadHousePictures(const std::filesystem::path& file);

} // namespace mm6r::rules
