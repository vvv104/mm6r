#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// What of the story the exe itself does, not the scripts (08; read from the
// exe): the `story` object of a rules file such as rules/mm6.json.
struct StoryRules {
    // Letting the party into one of these houses ends the game: the videos
    // one after another, then a picture with the text of `<text>.str`.
    struct Ending {
        std::uint32_t house = 0;
        bool won = false;
        std::vector<std::string> videos;
        std::string picture;
        std::string text;
    };
    std::vector<Ending> endings;
    // GLOBAL.TXT of the picture of one won, in this order: its title, who
    // each is, the words of the time taken, the year, years, month, months,
    // day and days of it, the score.
    std::array<std::size_t, 10> endingTexts{};
    // GLOBAL.TXT of the box after it.
    std::vector<std::size_t> thanksTexts;

    // A house whose video plays once and lets the party into another:
    // entered by one carrying `item`, or (`moved`) once a person is moved
    // while in it. Without a `film` the house's own plays to its end.
    struct Film {
        std::uint32_t house = 0;
        std::int32_t item = 0;
        bool moved = false;
        std::string film;
        std::uint32_t then = 0;
    };
    std::vector<Film> films;

    // Where a house's way on comes out (data::House::exitQuest below 0, the
    // first -1): x, y, z and the yaw in the original's 2048 a turn.
    std::vector<std::array<int, 4>> exitPlaces;

    // A monster's death that sets a quest bit.
    struct Death {
        int kind = 0;
        std::int32_t quest = 0;
        std::uint32_t sound = 0;
    };
    Death queen;
    // The Reactor's: without `item` with the party the game is lost, else
    // monsters come (the map's kind, its variant, x, y, z), doors move (id,
    // state) and the party is put at `place` (x, y, yaw). Till `escaped` is
    // set, leaving its map or dying loses the game and nothing is saved.
    struct Reactor {
        Death death;
        std::string map;
        std::int32_t item = 0;
        std::int32_t escaped = 0;
        std::uint32_t lost = 0; // the ending's house
        std::vector<std::array<int, 5>> monsters;
        std::vector<std::array<int, 2>> doors;
        std::array<int, 3> place{};
    };
    Reactor reactor;

    // The reply the stables have while quest bit `asked` is set and theirs
    // (`firstQuest` the first stable's) is not; all of them set `agreed`.
    struct Vote {
        std::uint32_t topic = 0; // npctopic.txt
        std::size_t text = 0;    // npctext.txt
        std::uint32_t firstHouse = 0;
        std::uint32_t houses = 0;
        std::int32_t asked = 0;
        std::int32_t firstQuest = 0;
        std::int32_t agreed = 0;
    };
    Vote vote;

    // Asked about what was lost, the first of the items whose quest bit is
    // set and which nobody has is given back; before them all `first`, with
    // quest bit `firstAfter` set and the Reactor not escaped.
    struct Lost {
        std::uint32_t topic = 0;
        std::size_t foundText = 0;
        std::size_t noneText = 0;
        std::int32_t first = 0;
        std::int32_t firstAfter = 0;
        std::vector<std::pair<std::int32_t, std::int32_t>> items; // the bit, the item
    };
    Lost lost;

    // A person with the party, quest bit `quest` set, runs the event of
    // GLOBAL.EVT once the party has slept.
    struct Escape {
        std::uint32_t npc = 0;
        std::int32_t quest = 0;
        std::uint32_t event = 0;
    };
    Escape escape;

    // Let into a house with a picture of the rulers' (from, to) with such a
    // reputation or a lower one, the party goes to prison instead.
    struct Prison {
        std::array<int, 2> pictures{};
        int reputation = 0;
        std::uint32_t house = 0;
        int days = 0;
        std::size_t award = 0;
        std::size_t text = 0; // npctext.txt
    };
    Prison prison;

    // The ending of `house`, null if it ends nothing.
    [[nodiscard]] const Ending* endingOf(std::uint32_t house) const noexcept;
};

[[nodiscard]] core::Result<StoryRules> parseStory(std::string_view json, std::string_view source);

// What the party is told of the game it won (read from the exe).
struct EndingScore {
    int years = 0;
    int months = 0;
    int days = 0;
    std::uint64_t score = 0; // the experience of all a day, of a day at least
};
[[nodiscard]] EndingScore endingScore(std::int64_t minutesPlayed, std::span<const std::int64_t> experience,
                                      int daysPerMonth, int monthsPerYear) noexcept;

} // namespace mm6r::rules
