#include "mm6r/rules/ruleset.h"
#include "mm6r/rules/story.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <string>

using mm6r::rules::endingScore;

namespace {

const mm6r::rules::StoryRules& story() {
    static const auto kRules = [] {
        auto loaded = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
        REQUIRE(loaded.ok());
        return std::move(loaded).value().story;
    }();
    return kRules;
}

} // namespace

TEST_CASE("story: the houses that end the game, read from the exe") {
    REQUIRE(story().endingOf(600) != nullptr);
    CHECK(story().endingOf(600)->won);
    CHECK(story().endingOf(600)->videos.size() == 3);
    REQUIRE(story().endingOf(601) != nullptr);
    CHECK_FALSE(story().endingOf(601)->won);
    CHECK(story().endingOf(168) == nullptr);
    CHECK(story().reactor.lost == 601);
}

TEST_CASE("story: what the Seer gives back and the places of the sewer") {
    CHECK(story().lost.items.size() == 25);
    CHECK(std::ranges::find(story().lost.items, story().lost.first,
                            &std::pair<std::int32_t, std::int32_t>::second) != story().lost.items.end());
    CHECK(story().exitPlaces.size() == 6);
    CHECK(story().reactor.monsters.size() == 16);
}

TEST_CASE("endingScore: the time played and the experience of all a day, read from the exe") {
    constexpr std::int64_t kDay = 24 * 60;
    const std::array<std::int64_t, 4> experience{1000, 2000, 3000, 4000};
    const auto score = endingScore(((336 * 2) + 28 + 5) * kDay + 100, experience, 28, 12);
    CHECK(score.years == 2);
    CHECK(score.months == 1);
    CHECK(score.days == 5);
    CHECK(score.score == 10000 / 705);
    // Within the first day the experience as it is.
    CHECK(endingScore(60, experience, 28, 12).score == 10000);
}

TEST_CASE("parseStory names what does not read") {
    CHECK_FALSE(mm6r::rules::parseStory("{}", "x.json").ok());
    CHECK_FALSE(mm6r::rules::parseStory(R"({"story": {"endings": [{"won": 1}]}})", "x.json").ok());
}
