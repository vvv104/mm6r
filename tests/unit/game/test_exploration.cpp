#include "mm6r/game/exploration.h"

#include <doctest/doctest.h>

#include <ostream>
#include <vector>

using mm6r::game::ExploredMap;
using Seen = mm6r::game::ExploredMap::Seen;

namespace {

// As measured in the original (rules/mm6.json).
const mm6r::rules::Exploration kRules{.cell = 512.0f,
                                      .cells = 88,
                                      .full = {.radiusSquared = 49, .from = -7, .to = 7},
                                      .partial = {.radiusSquared = 100, .from = -10, .to = 9}};

int count(const ExploredMap& map, Seen seen) {
    int n = 0;
    for (int row = 0; row < map.cells(); ++row) {
        for (int column = 0; column < map.cells(); ++column) {
            n += map.at(column, row) == seen ? 1 : 0;
        }
    }
    return n;
}

} // namespace

TEST_CASE("ExploredMap puts the party in the cell of the original's grid") {
    // Measured: the party at 1536, -10398 saw about column 47, row 65.
    CHECK(ExploredMap::cellOf({1536.0f, -10398.0f, 0.0f}, kRules) == mm6r::IVec2(47, 65));
    CHECK(ExploredMap::cellOf({0.0f, 0.0f, 0.0f}, kRules) == mm6r::IVec2(44, 44));
    CHECK(ExploredMap::cellOf({-1.0f, -1.0f, 0.0f}, kRules) == mm6r::IVec2(43, 45));
}

TEST_CASE("ExploredMap sees as much as the original saw from one place") {
    ExploredMap map;
    CHECK(map.see({1536.0f, -10398.0f, 0.0f}, kRules));
    REQUIRE(map.cells() == 88);
    // The original's save: 149 cells seen fully, 315 at all.
    CHECK(count(map, Seen::Fully) == 149);
    CHECK(count(map, Seen::Fully) + count(map, Seen::Partly) == 315);
    CHECK(map.at(47, 65) == Seen::Fully);
    CHECK(map.at(47 + 7, 65) == Seen::Fully);
    CHECK(map.at(47 + 8, 65) == Seen::Partly);
    CHECK(map.at(47 - 10, 65) == Seen::Partly); // to the west and north ten cells,
    CHECK(map.at(47 + 10, 65) == Seen::No);     // to the east and south nine
    CHECK(map.at(47, 65 - 10) == Seen::Partly);
    CHECK(map.at(47, 65 + 10) == Seen::No);
    const auto changes = map.changes();
    CHECK_FALSE(map.see({1536.0f, -10398.0f, 0.0f}, kRules)); // nothing new
    CHECK(map.changes() == changes);
}

TEST_CASE("ExploredMap keeps a cell seen fully and stays inside its grid") {
    ExploredMap map;
    (void)map.see({0.0f, 0.0f, 0.0f}, kRules);
    (void)map.see({9.0f * 512.0f, 0.0f, 0.0f}, kRules); // its reach in part over cells seen fully
    CHECK(map.at(44 + 7, 44) == Seen::Fully);
    (void)map.see({-22000.0f, 22000.0f, 0.0f}, kRules); // at the north-west corner
    CHECK(map.at(0, 0) == Seen::Fully);
    CHECK(map.at(-1, 0) == Seen::No);
}

TEST_CASE("ExploredMap reads a save's grids") {
    std::vector<bool> full(88 * 88);
    std::vector<bool> partial(88 * 88);
    full[(88 * 3) + 2] = true;
    partial[(88 * 3) + 2] = true;
    partial[(88 * 3) + 3] = true;
    const auto map = ExploredMap::fromGrids(88, full, partial);
    CHECK(map.at(2, 3) == Seen::Fully);
    CHECK(map.at(3, 3) == Seen::Partly);
    CHECK(map.at(4, 3) == Seen::No);
    CHECK(ExploredMap::fromGrids(88, std::vector<bool>(5), partial).at(2, 3) == Seen::No);
}
