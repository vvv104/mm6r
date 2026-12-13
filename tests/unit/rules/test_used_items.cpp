#include "mm6r/rules/ruleset.h"
#include "mm6r/rules/used_items.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string_view>

using mm6r::rules::Character;
using mm6r::rules::Statistic;
using mm6r::rules::useItem;

namespace {

const mm6r::rules::Ruleset& ruleset() {
    static const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    return rules.value();
}

std::size_t condition(std::string_view key) {
    const auto& all = ruleset().characters.conditions;
    const auto found = std::ranges::find(all, key, &mm6r::rules::ConditionDef::key);
    REQUIRE(found != all.end());
    return static_cast<std::size_t>(found - all.begin());
}

constexpr int kDeck = 447;
constexpr int kHorseshoe = 463;
constexpr std::int64_t kNow = 1000;

} // namespace

TEST_CASE("useItem: the Magic Horseshoe gives two skill points and is gone, read from the exe") {
    Character who;
    who.skillPoints = 3;
    const auto use = useItem(ruleset().usedItems, kHorseshoe, who, 0, 1, kNow);
    REQUIRE(use.has_value());
    CHECK(who.skillPoints == 5);
    CHECK(use->item->gone);
    CHECK(use->item->sound == 217);
    CHECK(use->item->text == 125);
}

TEST_CASE("useItem: the instruments only sound and stay, read from the exe") {
    for (const auto& [number, sound] :
         {std::pair{461, 218U}, {462, 215U}, {475, 219U}, {478, 216U}, {479, 217U}}) {
        CAPTURE(number);
        Character who;
        const auto use = useItem(ruleset().usedItems, number, who, 5, 7, kNow);
        REQUIRE(use.has_value());
        CHECK_FALSE(use->item->gone);
        CHECK(use->item->sound == sound);
        CHECK(use->raised == 0);
        CHECK(std::ranges::all_of(who.conditions, [](auto c) { return c == 0; }));
    }
}

TEST_CASE("useItem: the Deck of Fate raises what the month stands for by its week, read from the exe") {
    Character who;
    auto use = useItem(ruleset().usedItems, kDeck, who, 0, 1, kNow); // the first week of January
    REQUIRE(use.has_value());
    CHECK(use->item->gone);
    CHECK(use->raised == 1);
    CHECK(who.statistics.at(static_cast<std::size_t>(Statistic::Might)) == 1);
    use = useItem(ruleset().usedItems, kDeck, who, 4, 28, kNow); // the last of May
    CHECK(use->raised == 4);
    CHECK(who.statistics.at(static_cast<std::size_t>(Statistic::Accuracy)) == 4);
    // From August on the resistances, as the saves order them.
    for (int month = 7; month < 12; ++month) {
        CAPTURE(month);
        Character one;
        REQUIRE(useItem(ruleset().usedItems, kDeck, one, month, 8, kNow).has_value());
        CHECK(one.resistances.at(static_cast<std::size_t>(month) - 7) == 2);
    }
}

TEST_CASE("useItem: on some days the Deck of Fate strikes who drew, read from the exe") {
    for (const auto& [day, key] : {std::pair{7, "eradicated"},
                                   {21, "eradicated"},
                                   {13, "dead"},
                                   {27, "dead"},
                                   {5, "stoned"},
                                   {26, "stoned"}}) {
        CAPTURE(day);
        Character who;
        const auto use = useItem(ruleset().usedItems, kDeck, who, 2, day, kNow);
        REQUIRE(use.has_value());
        CHECK(use->struck);
        CHECK(who.conditions.at(condition(key)) == kNow);
    }
    Character who;
    CHECK_FALSE(useItem(ruleset().usedItems, kDeck, who, 2, 6, kNow)->struck);
}

TEST_CASE("useItem: any other item does nothing") {
    Character who;
    CHECK_FALSE(useItem(ruleset().usedItems, 1, who, 0, 7, kNow).has_value());
}

TEST_CASE("pilgrimage: the months of the shrines, read from the exe") {
    const auto& months = ruleset().pilgrimage.months;
    CHECK(months.at(0).statistic == Statistic::Might);
    CHECK(months.at(6).statistic == Statistic::Luck);
    // Electricity comes before cold here, unlike the Deck of Fate's.
    CHECK(months.at(8).resistance == 2);
    CHECK(months.at(9).resistance == 1);
}

TEST_CASE("parseUsedItems and parsePilgrimage name what does not read") {
    const auto& characters = ruleset().characters;
    CHECK_FALSE(mm6r::rules::parseUsedItems("{}", "x.json", characters).ok());
    CHECK_FALSE(mm6r::rules::parseUsedItems(R"({"usedItems": {"reaction": 1}})", "x.json", characters).ok());
    CHECK_FALSE(mm6r::rules::parsePilgrimage(R"({"pilgrimage": {"topic": 41}})", "x.json").ok());
}
