#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// Resting and waiting (08): facts of the exe (ADR-0013), the `rest` object
// of a rules file such as rules/mm6.json. Conditions by their index in the
// order of saves (rules::Character::conditions).
struct RestRules {
    // No rest with a hostile monster nearer than this (map units; the exe's
    // approximate length of the way to it), outdoors and indoors; monsters in
    // `notHostileStates` (their AI state: dying, dead, gone) do not count.
    int hostileOutdoors = 0;
    int hostileIndoors = 0;
    std::vector<int> notHostileStates;
    // The food Rest & Heal takes: indoors; outdoors by the tile set under the
    // party, `otherFood` on the others, in the air or on a building.
    int indoorsFood = 0;
    int otherFood = 0;
    std::map<std::uint16_t, int> tileSetFood;
    // Hirelings of these professions take this off it, each once; at least
    // `leastFood`.
    std::map<std::uint32_t, int> hirelingFood;
    int leastFood = 1;
    // Rest & Heal lasts `healMinutes`; Wait until Dawn waits for `dawnHour`
    // o'clock; the others `hourWait` and `minutesWait` minutes. Time passes
    // `minutesPerFrame` a frame, `framesPerSecond` of them whatever is drawn
    // (the exe's each drawn frame: as on a machine of its time).
    int healMinutes = 0;
    int dawnHour = 0;
    // A tavern's room: Rest & Heal without food until `roomAfterDawn`
    // minutes after the dawn Wait until Dawn waits for.
    int roomAfterDawn = 0;
    int hourWait = 0;
    int minutesWait = 0;
    int minutesPerFrame = 0;
    int framesPerSecond = 0;
    // The heal: those in `noHeal` are not healed; the others lose `clears`
    // and get their full hit and spell points, divided by the first of
    // `divisors` whose condition is set; `noSpellPoints` leaves none.
    std::vector<std::size_t> clears;
    std::vector<std::size_t> noHeal;
    struct Divisor {
        std::vector<std::size_t> conditions;
        int by = 1;
    };
    std::vector<Divisor> divisors;
    std::vector<std::size_t> noSpellPoints;
    // Asleep while resting.
    std::size_t sleep = 0;
    // An encounter as Rest & Heal begins (read from the exe, 0x42c6f7): one
    // in 100 under the map's MapStats.txt percent, one of its three
    // monsters by their shares comes as a spawn point makes it, at a place
    // `tries` times rolled round the party: `from` + a roll below `spread`
    // away, outdoors out of every building by its radius and `clearOfModels`
    // (the exe's own test is the other way round: deviations), indoors in
    // the party's sector on a floor within `floorReach` of its height. None
    // comes with no monster of the map standing that counts (not dying, dead
    // or gone, not turned to stone or paralysed, not of the `notCounted`
    // families of `kindsPerFamily` kinds each). Then the rest is over: one of
    // the four wakes, `minutesFrom` and a roll below `minutesSpread` pass, no
    // food is taken, nothing is healed; the status line says GLOBAL.TXT
    // `text` and the sound `sound` plays.
    struct Encounter {
        int tries = 0;
        int outdoorsFrom = 0;
        int outdoorsSpread = 0;
        int clearOfModels = 0;
        int indoorsFrom = 0;
        int indoorsSpread = 0;
        int floorReach = 0;
        std::vector<int> notCounted;
        int kindsPerFamily = 1;
        int minutesFrom = 0;
        int minutesSpread = 1;
        std::size_t text = 0;
        std::uint32_t sound = 0;
    };
    Encounter encounter;
    // Not resting: each day at `missedHour` the count of days without rest
    // grows; from `weakFrom` on everyone gets `weak` and a food is eaten (with
    // none, hit points / (days + 1) + 1); above `harmAbove`, besides, the
    // bonuses go and each one not in `noHeal` dies one in `deadPercent` × days
    // (hit and spell points 0), else goes `insane` one in `insanePercent` × days.
    int missedHour = 0;
    int weakFrom = 0;
    std::size_t weak = 0;
    int harmAbove = 0;
    int deadPercent = 0;
    int insanePercent = 0;
    std::size_t dead = 0;
    std::size_t insane = 0;
};

[[nodiscard]] core::Result<RestRules> parseRestRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<RestRules> loadRestRules(const std::filesystem::path& file);

// The food Rest & Heal takes: `indoors`, else by `tileSet` under the party
// (nullopt: in the air or on a building), less what the hirelings of
// `professions` take off.
[[nodiscard]] int restFood(const RestRules& rules, bool indoors, std::optional<std::uint16_t> tileSet,
                           std::span<const std::uint32_t> professions);

// The minutes Wait until Dawn waits from `hour`:`minute`: to dawnHour o'clock,
// of the next day from dawnHour o'clock on.
[[nodiscard]] int minutesToDawn(const RestRules& rules, int hour, int minute);

// Rest & Heal on `character`: its bonuses and the spells on it go, however
// long they would last (read from the exe); unless it is in `noHeal`, it
// loses `clears` and gets its full hit and spell points — `fullPoints` of it
// then — divided as `divisors` say.
void restHeal(const RestRules& rules, Character& character,
              const std::function<std::pair<int, int>(const Character&)>& fullPoints);

// A day without rest: `days` is the count after it grew. The party's `food`
// may be eaten; `now` is when conditions begin (game ticks).
void missRest(const RestRules& rules, std::span<Character> characters, std::int32_t& food, int days,
              std::int64_t now, std::mt19937& random);

} // namespace mm6r::rules
