#include "mm6r/rules/treasure_gold.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <ostream>
#include <string>

namespace {

mm6r::rules::TreasureGold mm6Gold() {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto rules = mm6r::rules::parseTreasureGold(text, "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("treasureGold: the six levels read from the exe") {
    const auto rules = mm6Gold();
    REQUIRE(rules.levels.size() == 6);
    CHECK(rules.levels[0].least == 50);
    CHECK(rules.levels[0].most == 100);
    CHECK(rules.levels[0].item == 197);
    CHECK(rules.levels[3].least == 500);
    CHECK(rules.levels[3].most == 1000);
    CHECK(rules.levels[3].item == 198);
    CHECK(rules.levels[5].least == 2000);
    CHECK(rules.levels[5].most == 5000);
    CHECK(rules.levels[5].item == 199);
}

TEST_CASE("goldPile: the pile of the highest level the gold reaches") {
    const auto rules = mm6Gold();
    CHECK_FALSE(mm6r::rules::goldPile(rules, 0).has_value());
    CHECK(mm6r::rules::goldPile(rules, 7) == std::optional<std::uint32_t>(197)); // below all: the smallest
    CHECK(mm6r::rules::goldPile(rules, 199) == std::optional<std::uint32_t>(197));
    CHECK(mm6r::rules::goldPile(rules, 200) == std::optional<std::uint32_t>(198));
    CHECK(mm6r::rules::goldPile(rules, 999) == std::optional<std::uint32_t>(198));
    CHECK(mm6r::rules::goldPile(rules, 1000) == std::optional<std::uint32_t>(199));
    CHECK(mm6r::rules::goldPile(rules, 1000000) == std::optional<std::uint32_t>(199));
}
