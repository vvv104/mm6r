#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/random.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The weather of the outdoor maps (08-gameplay-systems.md; the `weather`
// object of a rules file). Read from the exe: the sky an outdoor map is
// given as the party comes to it (0x46df0d to 0x46e051) and the fog it may
// have (0x47c270, the chances at 0x4c1f18), both kept in the map's state.
struct WeatherRules {
    // The sky: `skyName` and the number in `skyDigits` digits; one of
    // `rareSkies` `rareChance` times in 100, else one of `usualSkies`.
    std::string skyName;
    int skyDigits = 2;
    std::vector<int> rareSkies;
    int rareChance = 0;
    std::vector<int> usualSkies;
    // The fog: a map's chances by the letters of its file's name at
    // `nameAt` (one of `columns`; any other the last one) and after it (one of
    // `rows`, else the row after them): of 100, for each of `kinds` (where
    // the fog begins and where it is whole) in turn.
    std::size_t nameAt = 0;
    std::string columns;
    std::string rows;
    std::vector<std::vector<std::vector<int>>> chances; // by row, column, kind
    struct Kind {
        int start = 0;
        int end = 0;
    };
    std::vector<Kind> kinds;
    int rollHour = 0;            // rolled again each day as the clock passes it, outdoors
    int seenFrom = 0;            // seen from that hour
    int seenUntil = 0;           // to before that one
    std::array<int, 3> colour{}; // RGB 0..255
    int levels = 0;              // the deepest fog's level ...
    int levelsAll = 1;           // ... of all the levels (the sky's in fog)
};

// A map's fog: where it begins and where it is whole (map units from the eye).
struct Fog {
    int start = 0;
    int end = 0;
    friend bool operator==(const Fog&, const Fog&) = default;
};

// The sky of an outdoor map as the party comes to it: `first` on the first
// visit (`leftDay` none); else, come on the day of the month it was left
// (`leftDay`, `today`: days counted from the first, by `daysPerMonth`), the
// one it had (`stored`, or `first` if none); else one drawn anew.
[[nodiscard]] std::string pickSky(const WeatherRules& rules, std::string_view first, std::string_view stored,
                                  std::optional<std::uint64_t> leftDay, std::uint64_t today, int daysPerMonth,
                                  const Random& random);

// The fog of the map stored in `file` rolled anew; nullopt for none.
[[nodiscard]] std::optional<Fog> rollFog(const WeatherRules& rules, std::string_view file,
                                         const Random& random);

// How much of the fog's colour covers what lies `distance` from the eye:
// none before its start, the deepest level beyond its end, linearly between,
// as a share of all the levels (found in the exe: 0x46b885 to 0x46b8e9).
[[nodiscard]] float fogShare(const WeatherRules& rules, const Fog& fog, float distance) noexcept;

// Whether the fog is seen at `hour` (0 to below 24; found in the exe:
// 0x47a2d9, the night draws none).
[[nodiscard]] bool fogSeen(const WeatherRules& rules, float hour) noexcept;

[[nodiscard]] core::Result<WeatherRules> parseWeatherRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
