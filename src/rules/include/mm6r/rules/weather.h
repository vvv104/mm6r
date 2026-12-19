#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/rules/random.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The weather of the outdoor maps (08-gameplay-systems.md; the `weather`
// object of a rules file). Read from the exe: the sky an outdoor map is
// given as the party comes to it (0x46df0d to 0x46e051), and how foggy each
// map is and the kinds of its fog (0x47c270, the chances at 0x4c1f18); when
// and how thick the fog lies is our own (deviations W21).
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
    // the fog begins and where it is whole) in turn. The exe rolls them once
    // a day; ours weighs by them how often a map's fog lies and how thick.
    std::size_t nameAt = 0;
    std::string columns;
    std::string rows;
    std::vector<std::vector<std::vector<int>>> chances; // by row, column, kind
    struct Kind {
        int start = 0;
        int end = 0;
    };
    std::vector<Kind> kinds;
    std::array<int, 3> colour{}; // RGB 0..255
    int levels = 0;              // the deepest fog's level ...
    int levelsAll = 1;           // ... of all the levels (the sky's in fog)

    // Our own weather (the user's design, not the exe's): the states of the
    // sky, from clear to overcast, each how much of it the clouds cover
    // (0..1) and how large they are (0 small .. 1 large); the climates, each
    // of the tile sets of the ground (dtile.bin) under it, the chances of the
    // states of the sky in 100 and the chance in 100 of rain under the last
    // (overcast) one. The weather is drawn anew each `changeHours`, keeping
    // the last `keep` times in 100, and goes from one to the next smoothly.
    struct SkyState {
        float cover = 0.0f;
        float cloudSize = 0.0f;
    };
    std::vector<SkyState> skyStates;
    struct Climate {
        std::string name;
        std::vector<int> tileSets;
        std::vector<int> chances; // of each sky state
        int rain = 0;
        int fog = 0; // the chance in 100 of a night's fog on a map of `fogNorm`
    };
    std::vector<Climate> climates;
    double changeHours = 1.0;
    int keep = 0;
    float climateReach = 0.0f; // the ground within it of the party counts
    // The rain: at least `drizzle` (0..1), up to 1 a downpour.
    float drizzle = 0.0f;
    // Our own fog. Its thickness 0..1 lies where `steps` say (each a
    // thickness, where the fog begins and where it is whole; between them
    // linearly), none below the first's. A night's fog may form between the
    // hours `forms` (counted from the evening's midnight, past 24 the next
    // morning) and begins to lift between `lifts`, coming and going in
    // `ramp` hours. Its chance: the climate's, times the map's chances in all
    // over `fogNorm`, times `cloudy` under a sky covered past `clearBelow` as
    // it forms, times `afterRain` if it rained in the `rainedHours` before.
    // By day it lies only under the rainy sky state, `dayShare` of the
    // night's chance, at most `dayThickness`. The wind thins it from
    // `calmBelow` of its strength to none at `windGone`; a downpour to
    // 1 - `rainThins`.
    struct FogStep {
        float thickness = 0.0f;
        float start = 0.0f;
        float end = 0.0f;
    };
    std::vector<FogStep> steps;
    std::array<double, 2> forms{};
    std::array<double, 2> lifts{};
    double ramp = 1.0;
    float fogNorm = 1.0f;
    float clearBelow = 1.0f;
    float cloudy = 1.0f;
    float afterRain = 1.0f;
    double rainedHours = 0.0;
    float dayShare = 0.0f;
    float dayThickness = 0.0f;
    float calmBelow = 0.0f;
    float windGone = 1.0f;
    float rainThins = 0.0f;
};

// The weather at a moment: how much of the sky the clouds cover and how
// large they are (WeatherRules::SkyState), how hard it rains (0..1), and
// whether it snows (a map's script makes snow, under an overcast sky), and
// whither the wind blows (x east, y north; a unit vector, shorter while it
// turns) and how strongly (0 calm .. 1), and how thick the fog is (0..1;
// fogAt).
struct WeatherNow {
    float cover = 0.0f;
    float cloudSize = 0.0f;
    float rain = 0.0f;
    bool snow = false;
    Vec2 wind{1.0f, 0.0f};
    float windStrength = 0.0f;
    float fog = 0.0f;
};

// The climate of the rules the tile set `tileSet` is of; nullopt for none
// (the water).
[[nodiscard]] std::optional<std::size_t> climateOf(const WeatherRules& rules, int tileSet);

// The weather over the map stored in `file` at `hours` since the first
// day's midnight, for a game of `seed`, under the climates of the rules in
// the shares `climates` (by their order; all 0: the first): the same for
// the same arguments; a map's weather does not follow another's. It rains
// only as the sky is overcast past the state before the rainy one. The fog
// as WeatherRules says, more often on a map whose chances are more.
[[nodiscard]] WeatherNow weatherAt(const WeatherRules& rules, std::span<const float> climates,
                                   std::uint64_t seed, std::string_view file, double hours);

// A map's fog: where it begins and where it is whole (map units from the eye).
struct Fog {
    int start = 0;
    int end = 0;
    friend bool operator==(const Fog&, const Fog&) = default;
};

// Where a fog of `thickness` begins and is whole (WeatherRules::steps);
// nullopt for none.
[[nodiscard]] std::optional<Fog> fogAt(const WeatherRules& rules, float thickness);

// The sky of an outdoor map as the party comes to it: `first` on the first
// visit (`leftDay` none); else, come on the day of the month it was left
// (`leftDay`, `today`: days counted from the first, by `daysPerMonth`), the
// one it had (`stored`, or `first` if none); else one drawn anew.
[[nodiscard]] std::string pickSky(const WeatherRules& rules, std::string_view first, std::string_view stored,
                                  std::optional<std::uint64_t> leftDay, std::uint64_t today, int daysPerMonth,
                                  const Random& random);

// The exe's chances of the fog of the map stored in `file`, of 100, one for
// each of the rules' kinds.
[[nodiscard]] std::vector<int> fogChances(const WeatherRules& rules, std::string_view file);

// How much of the fog's colour covers what lies `distance` from the eye:
// none before its start, the deepest level beyond its end, linearly between,
// as a share of all the levels (found in the exe: 0x46b885 to 0x46b8e9).
[[nodiscard]] float fogShare(const WeatherRules& rules, const Fog& fog, float distance) noexcept;

[[nodiscard]] core::Result<WeatherRules> parseWeatherRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
