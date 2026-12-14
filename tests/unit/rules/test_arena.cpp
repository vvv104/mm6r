#include "mm6r/rules/arena.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <ostream>
#include <set>
#include <utility>
#include <vector>

using mm6r::rules::arenaMonsterLevels;
using mm6r::rules::arenaMonsters;

namespace {

const mm6r::rules::ArenaRules& arena() {
    static const auto kRules = [] {
        auto loaded = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
        REQUIRE(loaded.ok());
        return std::move(loaded).value().arena;
    }();
    return kRules;
}

// A kind of every level from 1 on.
std::vector<int> everyLevel() {
    std::vector<int> levels;
    for (int level = 1; level <= 200; ++level) {
        levels.push_back(level);
    }
    return levels;
}

} // namespace

TEST_CASE("arena: the monsters' levels by the party's highest, read from the exe") {
    const auto& levels = arena().levels;
    REQUIRE(levels.size() == 4);
    CHECK(arenaMonsterLevels(arena(), levels[0], 15) == std::pair{7, 15});
    CHECK(arenaMonsterLevels(arena(), levels[1], 15) == std::pair{7, 22});
    CHECK(arenaMonsterLevels(arena(), levels[2], 15) == std::pair{7, 30});
    CHECK(arenaMonsterLevels(arena(), levels[3], 15) == std::pair{15, 30});
    // From 1 to 100.
    CHECK(arenaMonsterLevels(arena(), levels[0], 1) == std::pair{1, 1});
    CHECK(arenaMonsterLevels(arena(), levels[3], 150) == std::pair{100, 100});
}

TEST_CASE("arena: how many monsters, of at most six kinds, read from the exe") {
    const auto levels = everyLevel();
    constexpr std::array<std::pair<std::size_t, std::size_t>, 4> kCounts{
        {{6, 8}, {6, 12}, {10, 20}, {20, 20}}};
    for (std::size_t i = 0; i < kCounts.size(); ++i) {
        const auto& level = arena().levels.at(i);
        const auto none = [](std::size_t) { return std::size_t{0}; };
        const auto last = [](std::size_t count) { return count - 1; };
        CHECK(arenaMonsters(arena(), level, 20, levels, none).size() == kCounts.at(i).first);
        CHECK(arenaMonsters(arena(), level, 20, levels, last).size() == kCounts.at(i).second);
        std::size_t turn = 0;
        const auto found = arenaMonsters(arena(), level, 20, levels,
                                         [&turn](std::size_t count) { return (turn += 7) % count; });
        CHECK(std::set<int>(found.begin(), found.end()).size() <= 6);
        const auto [weakest, strongest] = arenaMonsterLevels(arena(), level, 20);
        CHECK(std::ranges::all_of(
            found, [&](int kind) { return kind >= weakest && kind <= strongest; })); // the kind is its level
    }
    // Never a kind past the last that fights there; none of the level, no fight.
    std::vector<int> high(200, 1);
    high[171] = 50;
    CHECK(arenaMonsters(arena(), arena().levels[3], 50, high, [](std::size_t) {
              return std::size_t{0};
          }).empty());
}

TEST_CASE("parseArena names what does not read") {
    CHECK_FALSE(mm6r::rules::parseArena("{}", "x.json").ok());
    CHECK_FALSE(mm6r::rules::parseArena(R"({"arena": {"map": 1}})", "x.json").ok());
}
