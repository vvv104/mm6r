#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The mark shown on a monster the party's blow, shot or spell hurt (the
// `hitMarks` object of rules/mm6.json, read from the exe): the sprite group
// `group` of dsft.bin once through, its middle `rise` of the monster's height
// up it, less what its kind lowers it by.
struct HitMarkRules {
    // From `damage` on, up to the next one's, the mark's size goes evenly
    // from `from` to `to`; the last one's stays at its `from`.
    struct Size {
        int damage = 0;
        float from = 0.0f;
        float to = 0.0f;
    };
    // The kinds (dmonlist.bin's numbers) from `first` to `last`.
    struct Lower {
        std::uint32_t first = 0;
        std::uint32_t last = 0;
        float by = 0.0f;
    };
    std::string group; // empty: no marks
    float rise = 0.0f;
    std::vector<Size> sizes;
    std::vector<Lower> lower;
    // The group of the mark of a weapon's element (WeaponPower::element),
    // shown as well, `elementSize` large whatever its damage.
    std::map<std::string, std::string, std::less<>> elements;
    float elementSize = 0.0f;

    // The size of the mark of `damage`; 0 for none.
    [[nodiscard]] float sizeOf(int damage) const;
    // How high up a monster of `kind`, `height` tall, its middle is.
    [[nodiscard]] float heightOn(std::uint32_t kind, float height) const;
};

// None in the rules: no marks.
[[nodiscard]] core::Result<HitMarkRules> parseHitMarks(std::string_view json, std::string_view source);

} // namespace mm6r::rules
